#!/bin/bash
#
# check_includes.sh - guardrail for the TitanDP code in libs/titan
# (docs/titan/TitanDP_netcdf_io_design.md, section 3.0).
#
# TitanDP code must stay separate from the v5 Titan code that shares
# the library:
#
#  1. It includes no v5 titan header: every #include <titan/...> must
#     be <titan/dp/...>, and no titan header is included with quotes.
#     This keeps the v5 macros (MAX_PARENTS, N_POLY_SIDES, ...) out of
#     TitanDP translation units.
#  2. It defines no macro except include guards and macros prefixed
#     TITANDP_, since a namespace does not protect against macros.
#  3. It uses no identifier that a v5 titan header defines as a macro
#     (FORECAST_BY_TREND, N_POLY_SIDES, ...). The TitanDP app includes
#     v5 and TitanDP headers together while it is being ported, and a
#     v5 macro would silently rewrite a TitanDP name there.
#
# Usage: check_includes.sh [dir ...] [--app dir ...]
#   Dirs before --app get all three rules; dirs after it get rules 1
#   and 3 only. Rule 2 is for library code, whose headers other code
#   includes; app-private macros (include guards, local constants)
#   cannot leak into other code.
#   Default: this library's TitanDP sources and titan/dp headers, and
#   --app the TitanDP app directory (ported to titan/dp in plan M7).
#
# Exits 0 if all is well, 1 with a list of offending lines otherwise.

set -euo pipefail

here=$(cd "$(dirname "$0")" && pwd)
if [ $# -eq 0 ]; then
  set -- "$here" "$here/../include/titan/dp" \
         --app "$here/../../../../apps/titan/src/TitanDP"
fi

libdirs=()
appdirs=()
inapp=0
for arg in "$@"; do
  if [ "$arg" = "--app" ]; then
    inapp=1
  elif [ $inapp -eq 1 ]; then
    appdirs+=("$arg")
  else
    libdirs+=("$arg")
  fi
done
alldirs=("${libdirs[@]}" "${appdirs[@]}")

status=0

for dir in "${alldirs[@]}"; do
  if [ ! -d "$dir" ]; then
    echo "check_includes: no such directory: $dir" >&2
    status=1
    continue
  fi

  files=$(find "$dir" -type f \( -name '*.hh' -o -name '*.h' -o -name '*.cc' -o -name '*.cpp' \) | sort)
  [ -z "$files" ] && continue

  # 1. includes of titan headers outside titan/dp, with <> or ""
  bad=$(grep -nE '^[[:space:]]*#[[:space:]]*include[[:space:]]*[<"]titan/' $files |
        grep -vE '#[[:space:]]*include[[:space:]]*<titan/dp/' || true)
  # v5 headers have no titan/ prefix when included with quotes
  bad2=$(grep -nE '^[[:space:]]*#[[:space:]]*include[[:space:]]*"(storm|track|storm_v5|track_v5|storm_v6|track_v6|TitanStormFile|TitanTrackFile|TitanData|TitanFile)\.hh?"' $files || true)
  if [ -n "$bad$bad2" ]; then
    echo "check_includes: v5 titan headers included from TitanDP code:"
    printf '%s\n' "$bad" "$bad2" | grep -v '^$' | sed 's/^/  /'
    status=1
  fi

  # 2. macros other than TITANDP_* (include guards are TITANDP_*_HH),
  # in library dirs only
  isapp=0
  for a in "${appdirs[@]}"; do [ "$a" = "$dir" ] && isapp=1; done
  [ $isapp -eq 1 ] && continue
  badm=$(grep -nE '^[[:space:]]*#[[:space:]]*define[[:space:]]+' $files |
         grep -vE '#[[:space:]]*define[[:space:]]+TITANDP_' || true)
  if [ -n "$badm" ]; then
    echo "check_includes: macros not prefixed TITANDP_ in TitanDP code:"
    printf '%s\n' "$badm" | sed 's/^/  /'
    status=1
  fi
done

# 3. identifiers that are v5 macros. The v5 macro names are taken from
# the v5 headers in this library, so the list stays current.
v5inc="$here/../include/titan"
v5macros=$(grep -hoE '^[[:space:]]*#[[:space:]]*define[[:space:]]+[A-Za-z_][A-Za-z0-9_]*' \
             "$v5inc"/*.h "$v5inc"/*.hh | awk '{print $NF}' | sort -u)
for dir in "${alldirs[@]}"; do
  [ -d "$dir" ] || continue
  for f in $(find "$dir" -type f \( -name '*.hh' -o -name '*.h' -o -name '*.cc' -o -name '*.cpp' \) | sort); do
    # identifiers outside // comments and #include lines
    hits=$(sed -e 's://.*$::' -e '/^[[:space:]]*#[[:space:]]*include/d' "$f" |
           grep -oE '\b[A-Za-z_][A-Za-z0-9_]*\b' | sort -u |
           comm -12 - <(printf '%s\n' "$v5macros") || true)
    if [ -n "$hits" ]; then
      echo "check_includes: $f uses names that v5 headers define as macros:"
      printf '%s\n' "$hits" | sed 's/^/  /'
      status=1
    fi
  done
done

if [ $status -eq 0 ]; then
  echo "check_includes: OK"
fi
exit $status
