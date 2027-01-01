#!/bin/bash
#
# Run TitanDP on a parity test case and compare its files with the v5
# baseline from run_v5_baseline.sh (plan M8; tests doc section 8).
#
# TitanDP runs with TitanDP.parity, the counterpart of Titan.parity,
# over the same time range. Then, for each day's files:
#
#   1. compare_titan_titandp.py: the v5 NetCDF conversion against the
#      TitanDP storms and tracks files, value by value, with the plan's
#      D5 tolerances, tracks matched through their storms.
#   2. A print diff: PrintTitanDP -v5 -both -full of the TitanDP files
#      against the baseline's PrintTitanFiles dump of the conversion.
#      The values print with fewer digits than the files hold, so any
#      difference here is also a difference in step 1; it checks the
#      printing and the layout. The expected differences are left
#      out: the file time, max_complex_track_num, the scan index
#      entry offset of a scan with no track entries (fill in the v5
#      conversion, -1 in TitanDP), and the values of the hail metric
#      set v5 did not compute (zero in v5, which holds one set in a
#      union; TitanDP stores both), which are blanked in both dumps.
#
# Output, in $TITANDP_PARITY_RUN:
#   storms/    TitanDP storms and tracks files
#   print/     PrintTitanDP -v5 dumps, YYYYMMDD.v5.txt
#   titandp.log, compare.log
#
# Usage: run_titandp_parity.sh [-c]
#   -c  compare only: rerun the comparisons on the existing output
#
# Environment (defaults in brackets):
#   TITANDP_PARITY_DATA   input data root   [$HOME/data/TitanDP]
#   TITANDP_PARITY_OUT    the v5 baseline   [$TITANDP_PARITY_DATA/titan/v5_window]
#   TITANDP_PARITY_RUN    TitanDP output    [$TITANDP_PARITY_DATA/titandp/parity]
#   PARITY_START, PARITY_END, PARITY_AUTO_RESTART  as for
#                         run_v5_baseline.sh; must match the baseline
#   TITANDP_PARITY_EXTRA  a partial params file appended to
#                         TitanDP.parity, e.g. TitanDP.dp_all_on to
#                         check that the enhanced storm properties
#                         leave the v5 values unchanged   [none]
#   TITANDP_BUILD         build tree        [build/debug of this checkout]
#
# Exits 0 if every day agrees, 1 otherwise.

set -euo pipefail

here=$(cd "$(dirname "$0")" && pwd -P)
top=$(cd "$here/../../../../../.." && pwd)
build=${TITANDP_BUILD:-$top/build/debug}
apps=$build/codebase/apps/titan/src
titandp=$apps/TitanDP/TitanDP
print=$apps/PrintTitanDP/PrintTitanDP

build_libs=$(find "$build/codebase/libs" -name 'lib*.so' -printf '%h\n' | sort -u | paste -sd:)
export LD_LIBRARY_PATH=$build_libs${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}

export TITANDP_PARITY_DATA=${TITANDP_PARITY_DATA:-$HOME/data/TitanDP}
base=${TITANDP_PARITY_OUT:-$TITANDP_PARITY_DATA/titan/v5_window}
export TITANDP_PARITY_RUN=${TITANDP_PARITY_RUN:-$TITANDP_PARITY_DATA/titandp/parity}
out=$TITANDP_PARITY_RUN
start=${PARITY_START:-2015 06 25 22 00 00}
end=${PARITY_END:-2015 06 26 02 00 00}

compare_only=0
if [ "${1:-}" = "-c" ]; then
  compare_only=1
elif [ $# -gt 0 ]; then
  sed -n '/^# Usage/,/^# Environment/p' "$0" | sed '$d; s/^# \{0,1\}//' >&2
  exit 1
fi
if [ ! -e "$base/.titandp_parity_baseline" ]; then
  echo "run_titandp_parity: no v5 baseline in $base;" \
       "run run_v5_baseline.sh first" >&2
  exit 1
fi

# As in run_v5_baseline.sh: delete only a directory this script made.
marker=.titandp_parity_run
if [ $compare_only -eq 1 ]; then
  [ -e "$out/$marker" ] || { echo "run_titandp_parity: no run in $out" >&2; exit 1; }
else
  if [ -e "$out" ]; then
    if [ -e "$out/$marker" ]; then
      rm -rf "$out"
    elif [ -n "$(ls -A "$out")" ]; then
      echo "ERROR: $out exists, is not empty, and was not made by this" \
           "script. Not deleting it." >&2
      exit 1
    fi
  fi
  mkdir -p "$out/storms" "$out/print"
  touch "$out/$marker"

  # The params: TitanDP.parity, plus the daily restart if asked for,
  # as run_v5_baseline.sh does for Titan, plus any extra params.
  params=$here/TitanDP.parity
  extra=${TITANDP_PARITY_EXTRA:-}
  if [ "${PARITY_AUTO_RESTART:-0}" = 1 ] || [ -n "$extra" ]; then
    params=$out/TitanDP.params
    { cat "$here/TitanDP.parity"
      if [ "${PARITY_AUTO_RESTART:-0}" = 1 ]; then
        echo "auto_restart = TRUE;"
        echo "restart_time = { 0, 0 };"
        echo "restart_overlap_period = 3600;"
      fi
      if [ -n "$extra" ]; then
        cat "$extra"
      fi
    } > "$params"
  fi

  echo "run_titandp_parity: TitanDP, $start to $end"
  t0=$(date +%s)
  "$titandp" -params "$params" -start "$start" -end "$end" \
    > "$out/titandp.log" 2>&1
  echo "  done in $(( $(date +%s) - t0 )) s"
fi

# lines of a print diff other than the expected file time and
# max_complex_track_num
unexpected() {
  diff "$1" "$2" | grep '^[<>]' |
    grep -vE '^[<>] +(File +:|max_complex_track_num :)' || true
}

# Blank, in a print dump, the values of the hail metric set the v5
# baseline did not compute: by its union type, the NEXRAD HDA lines
# (union HAIL) or the Titan hail lines (union NEXRAD HDA). The lines
# stay, so the layout is still compared.
hail_mask() {
  local union
  union=$(grep -m1 'Storm properties union type :' "$1" |
          sed -E 's/.*: *//')
  case "$union" in
    HAIL) sed -E 's/^( +(POH \(%\)|SHI \(Jm-1s-1\)|POSH \(%\)|MEHS \(mm\)) +:).*/\1 (not in v5)/' ;;
    NEXRAD*) sed -E 's/^( +(vihm_from_maxz \(kg\/m2\)|Hail mass aloft \(ktons\)|Waldvogel probability of hail|FOKR storm category) +:).*/\1 (not in v5)/' ;;
    *) cat ;;
  esac
}

compare() {
  local status=0 day nc
  for nc in "$base"/netcdf/titan_*.nc; do
    day=$(basename "$nc" .nc); day=${day#titan_}
    if [ ! -e "$out/storms/$day.titandp.storms.nc" ]; then
      echo "$day: FAIL: no TitanDP storms file"
      status=1
      continue
    fi
    "$here/compare_titan_titandp.py" "$nc" "$out/storms/$day.titandp.storms.nc" ||
      status=1
    "$print" -f "$out/storms/$day.titandp.storms.nc" -v5 -both -full \
      2> /dev/null | hail_mask "$base/print/titan_$day.nc.txt" \
      > "$out/print/$day.v5.txt"
    # the v5 dump, with the no-entries offset as TitanDP writes it
    sed -E 's:^( +[0-9]{4}/[0-9]{2}/[0-9]{2} [0-9:]{8} 0) -999999$:\1 -1:' \
      "$base/print/titan_$day.nc.txt" |
      hail_mask "$base/print/titan_$day.nc.txt" > "$out/print/$day.v5base.txt"
    local n
    n=$(unexpected "$out/print/$day.v5base.txt" "$out/print/$day.v5.txt" |
        wc -l)
    if [ "$n" -eq 0 ]; then
      echo "$day: print diff OK ($(wc -l < "$out/print/$day.v5.txt")" \
           "lines; only the expected differences)"
    else
      echo "$day: print diff FAIL: $n unexpected lines, first:"
      unexpected "$out/print/$day.v5base.txt" "$out/print/$day.v5.txt" |
        head -10
      status=1
    fi
  done
  return $status
}

set +e
compare 2>&1 | tee "$out/compare.log"
status=${PIPESTATUS[0]}
set -e
if [ $status -eq 0 ]; then
  echo "run_titandp_parity: OK"
else
  echo "run_titandp_parity: FAILED, see $out/compare.log"
fi
exit $status
