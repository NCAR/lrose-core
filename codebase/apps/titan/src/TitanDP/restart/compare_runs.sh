#!/bin/bash
#
# Compare one day's TitanDP storms and tracks files from two runs, for
# the restart tests (docs/titan/TitanDP_tests.md, section 7).
#
# Dumps both with PrintTitanDP -both -full (committed rows only) and
# diffs them. The file paths and modify_code differ between any two
# runs, and are left out of the comparison.
#
# Usage: compare_runs.sh storms_dir_a storms_dir_b YYYYMMDD [dump_dir]
#   dump_dir: keep the dumps there, as a_YYYYMMDD.txt and b_YYYYMMDD.txt
#
# Environment:
#   PRINT_TITANDP  PrintTitanDP to use [the one in the build tree
#                  $TITANDP_BUILD, default build/debug of this checkout]
#
# Exits 0 if the files match, 1 if they differ (the first differences
# are printed), 2 on a setup error.

set -uo pipefail

if [ $# -lt 3 ] || [ $# -gt 4 ]; then
  sed -n '/^# Usage/,/^# Exits/p' "$0" | sed 's/^# \{0,1\}//' >&2
  exit 2
fi
a=$1 b=$2 day=$3
here=$(cd "$(dirname "$0")" && pwd)
top=$(cd "$here/../../../../../.." && pwd)
build=${TITANDP_BUILD:-$top/build/debug}
print=${PRINT_TITANDP:-$build/codebase/apps/titan/src/PrintTitanDP/PrintTitanDP}

# An app from the build tree must load that tree's libraries, not an
# installed lrose found first on LD_LIBRARY_PATH.
if [ -z "${PRINT_TITANDP:-}" ]; then
  build_libs=$(find "$build/codebase/libs" -name 'lib*.so' -printf '%h\n' | sort -u | paste -sd:)
  export LD_LIBRARY_PATH=$build_libs${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}
fi

dumps=${4:-}
if [ -z "$dumps" ]; then
  dumps=$(mktemp -d)
  trap 'rm -rf "$dumps"' EXIT
fi
mkdir -p "$dumps"

for side in a b; do
  dir=${!side}
  f=$dir/$day.titandp.storms.nc
  if [ ! -e "$f" ]; then
    echo "compare_runs: no $f" >&2
    exit 2
  fi
  if ! "$print" -f "$f" -both -full 2> "$dumps/${side}_$day.err" |
       grep -vE '^ *(path|modify_code|storms_modify_code) = ' \
       > "$dumps/${side}_$day.txt"; then
    echo "compare_runs: PrintTitanDP failed on $f:" >&2
    tail -5 "$dumps/${side}_$day.err" >&2
    exit 2
  fi
done

if diff -q "$dumps/a_$day.txt" "$dumps/b_$day.txt" > /dev/null; then
  echo "compare_runs: $day OK ($(wc -l < "$dumps/a_$day.txt") lines)"
  exit 0
fi
n=$(diff "$dumps/a_$day.txt" "$dumps/b_$day.txt" | grep -c '^[<>]')
echo "compare_runs: $day DIFFERS ($n lines), first differences:"
diff "$dumps/a_$day.txt" "$dumps/b_$day.txt" | head -20
exit 1
