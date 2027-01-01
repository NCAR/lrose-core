#!/bin/bash
#
# The reference run for the TitanDP restart tests
# (docs/titan/TitanDP_tests.md, section 7, R0).
#
# Runs TitanDP in ARCHIVE mode over the test days with auto_restart, so
# each day's files start with the overlap from the day before. Then:
#
#   - tracks the storms files again in RETRACK mode, and checks that
#     the tracks equal the archive run's, and the storms files are not
#     changed;
#   - checks the overlap between each pair of consecutive days
#     (check_overlap.py);
#   - dumps each day with PrintTitanDP -both -full.
#
# Output, in $TITANDP_RESTART_OUT/reference:
#   storms/    the reference storms and tracks files, YYYYMMDD.*.nc
#   retrack/   the same storms files, tracked again
#   print/     PrintTitanDP dumps, YYYYMMDD.txt
#   archive.log, retrack.log, checks.log
#
# Usage: run_reference.sh [-c]
#   -c   checks only: rerun the checks on the existing output
#
# Environment (defaults in brackets):
#   TITANDP_RESTART_DATA   input volumes [$HOME/data/TitanDP/mdv/radarCart/kftg]
#   TITANDP_RESTART_OUT    output root   [$HOME/data/TitanDP/titandp/restart]
#   RESTART_START, RESTART_END  archive time range
#                          [2015 06 25 00 00 00 .. 2015 06 27 00 00 00]
#   TITANDP_BUILD          build tree    [build/debug of this checkout]
#
# Exits 0 if every check passes, 1 otherwise.

set -euo pipefail

here=$(cd "$(dirname "$0")" && pwd)
top=$(cd "$here/../../../../../.." && pwd)
export TITANDP_BUILD=${TITANDP_BUILD:-$top/build/debug}
apps=$TITANDP_BUILD/codebase/apps/titan/src
titandp=$apps/TitanDP/TitanDP
print=$apps/PrintTitanDP/PrintTitanDP

# Apps from the build tree must load that tree's libraries, not an
# installed lrose found first on LD_LIBRARY_PATH.
build_libs=$(find "$TITANDP_BUILD/codebase/libs" -name 'lib*.so' -printf '%h\n' | sort -u | paste -sd:)
export LD_LIBRARY_PATH=$build_libs${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}

data=${TITANDP_RESTART_DATA:-$HOME/data/TitanDP/mdv/radarCart/kftg}
out_root=${TITANDP_RESTART_OUT:-$HOME/data/TitanDP/titandp/restart}
start=${RESTART_START:-2015 06 25 00 00 00}
end=${RESTART_END:-2015 06 27 00 00 00}
out=$out_root/reference

checks_only=0
if [ "${1:-}" = "-c" ]; then
  checks_only=1
elif [ $# -gt 0 ]; then
  sed -n '/^# Usage/,/^# Environment/p' "$0" | sed '$d; s/^# \{0,1\}//' >&2
  exit 1
fi

# Start clean, so old scans never mix with a new reference. Only a
# directory this script made (it holds the marker file) is deleted, so
# a mistyped TITANDP_RESTART_OUT can't remove anything else.
marker=.titandp_restart_reference
if [ $checks_only -eq 1 ]; then
  if [ ! -e "$out/$marker" ]; then
    echo "ERROR: no reference in $out" >&2
    exit 1
  fi
elif [ -e "$out" ]; then
  if [ -e "$out/$marker" ]; then
    rm -rf "$out"
  elif [ -n "$(ls -A "$out")" ]; then
    echo "ERROR: $out exists, is not empty, and was not made by this" \
         "script. Not deleting it." >&2
    exit 1
  fi
fi

# the ARCHIVE run and the RETRACK, into a clean $out
runs() {
  mkdir -p "$out/storms" "$out/retrack" "$out/print"
  touch "$out/$marker"

  # 1. ARCHIVE run. -mode comes last, since -start and -end set
  # mode = ARCHIVE.

  echo "run_reference: archive run, $start to $end"
  t0=$(date +%s)
  TITANDP_RESTART_INPUT=$data TITANDP_RESTART_STORMS=$out/storms \
    "$titandp" -params "$here/TitanDP.restart" \
    -start "$start" -end "$end" -mode ARCHIVE > "$out/archive.log" 2>&1
  echo "  done in $(( $(date +%s) - t0 )) s"

  days=$(cd "$out/storms" && ls *.titandp.storms.nc | sed 's/\.titandp\.storms\.nc$//')
  if [ -z "$days" ]; then
    echo "run_reference: no storms files written, see $out/archive.log" >&2
    exit 1
  fi

  # 2. RETRACK, on copies of the storms files

  for d in $days; do
    cp -p "$out/storms/$d.titandp.storms.nc" "$out/retrack/"
  done
  echo "run_reference: retrack"
  t0=$(date +%s)
  TITANDP_RESTART_INPUT=$data TITANDP_RESTART_STORMS=$out/retrack \
    "$titandp" -params "$here/TitanDP.restart" \
    -start "$start" -end "$end" -mode RETRACK > "$out/retrack.log" 2>&1
  echo "  done in $(( $(date +%s) - t0 )) s"
}

[ $checks_only -eq 1 ] || runs
days=$(cd "$out/storms" && ls *.titandp.storms.nc | sed 's/\.titandp\.storms\.nc$//')

# 3. Checks

checks() {
  local status=0
  for d in $days; do
    "$print" -f "$out/storms/$d.titandp.storms.nc" -both -full \
      > "$out/print/$d.txt" 2> /dev/null
    nscans=$(grep -m1 -E '^ *n_scans_committed = ' "$out/print/$d.txt" |
             sed 's/.*= //')
    echo "$d: $nscans scans"
    if cmp -s "$out/storms/$d.titandp.storms.nc" "$out/retrack/$d.titandp.storms.nc"; then
      echo "$d: retrack left the storms file unchanged"
    else
      echo "$d: FAIL: retrack changed the storms file"
      status=1
    fi
    "$here/compare_runs.sh" "$out/storms" "$out/retrack" "$d" || status=1
  done
  prev=
  for d in $days; do
    if [ -n "$prev" ]; then
      "$here/check_overlap.py" "$out/storms/$prev.titandp.storms.nc" \
                               "$out/storms/$d.titandp.storms.nc" || status=1
    fi
    prev=$d
  done
  if grep -q "ERROR" "$out/archive.log" "$out/retrack.log"; then
    echo "errors in the logs:"
    grep -h "ERROR" "$out/archive.log" "$out/retrack.log" | sort | uniq -c
  fi
  return $status
}

set +e
checks 2>&1 | tee "$out/checks.log"
status=${PIPESTATUS[0]}
set -e

if [ $status -eq 0 ]; then
  echo "run_reference: OK, reference in $out"
else
  echo "run_reference: FAILED, see $out/checks.log"
fi
exit $status
