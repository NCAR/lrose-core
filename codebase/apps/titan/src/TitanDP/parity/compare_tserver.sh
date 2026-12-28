#!/bin/bash
#
# Server parity (docs/titan/TitanDP_v5_server_design.md, step 3; tests
# doc section 10): TitanServer serving TitanDP files must give what it
# gives for the v5 files of the same days, through the same v5 API
# that Rview, TimeHist and the other DsTitan clients use.
#
# Uses a finished parity run (run_titandp_parity.sh, by default
# 2015-06-25 22:00 to 2015-06-26 02:00 without the daily restart, one
# day file pair) and its v5 baseline. The requests are chosen for that
# window. For each request in the list below, PrintTitanServer runs on:
#
#   1. the v5 baseline storms dir, and the TitanDP storms dir, locally.
#      The outputs must agree apart from the expected differences:
#      the paths (dirInUse, stormPathInUse, trackPathInUse, and the
#      dir in error messages) and the entry offsets (first/prev/this/
#      next_entry_offset), which TitanDP gives as row indexes (design
#      doc §7). A request that fails must fail for both.
#   2. the TitanDP dir through DsTitanServer, started here on a local
#      port: the output must be identical to the local read, which
#      checks the message path (DsTitanMsg). Every other request asks
#      for compressed replies. dirInUse is left out: DsTitanMsg does
#      not return it for a latest-time (ltime) request, for v5 files
#      too.
#
# Then:
#
#   3. mixed formats: a scratch dir of symlinks with v5 files for one
#      day and TitanDP files for the next (the TitanDP pair of the first
#      day, linked under the next day's name: the check fails on the
#      file names, before any data is read), then both formats for one
#      day. Each read must fail and say why.
#   4. optional, v5 serving unchanged: with TITANDP_TSERVER_REF_BIN set,
#      that PrintTitanServer (an older build, run with the libraries in
#      TITANDP_TSERVER_REF_LIB) and this build must print the same,
#      byte for byte, on the v5 dir.
#
# Output, in $TITANDP_PARITY_RUN/tserver (overwritten each run):
#   <request>.v5.txt, .dp.txt, .remote.txt  the outputs
#   mixed/                                  the scratch dir for 3
#   dstitanserver.log
#
# Usage: compare_tserver.sh [-l]
#   -l  local only: skip the DsTitanServer reads
#
# Environment (defaults in brackets):
#   TITANDP_PARITY_DATA   input data root   [$HOME/data/TitanDP]
#   TITANDP_PARITY_OUT    the v5 baseline   [$TITANDP_PARITY_DATA/titan/v5_window]
#   TITANDP_PARITY_RUN    TitanDP output    [$TITANDP_PARITY_DATA/titandp/parity]
#   TITANDP_BUILD         build tree        [build/debug of this checkout]
#   TITANDP_TSERVER_PORT  DsTitanServer port [15446]
#   TITANDP_TSERVER_REF_BIN, TITANDP_TSERVER_REF_LIB  for check 4
#
# Exits 0 if every check passes, 1 otherwise.

set -euo pipefail

here=$(cd "$(dirname "$0")" && pwd -P)
top=$(cd "$here/../../../../../.." && pwd)
build=${TITANDP_BUILD:-$top/build/debug}
pts=$build/codebase/apps/titan/src/PrintTitanServer/PrintTitanServer
dsts=$build/codebase/apps/dsserver/src/DsTitanServer/DsTitanServer

build_libs=$(find "$build/codebase/libs" -name 'lib*.so' -printf '%h\n' | sort -u | paste -sd:)
export LD_LIBRARY_PATH=$build_libs${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}

data=${TITANDP_PARITY_DATA:-$HOME/data/TitanDP}
v5dir=${TITANDP_PARITY_OUT:-$data/titan/v5_window}/storms
run=${TITANDP_PARITY_RUN:-$data/titandp/parity}
dpdir=$run/storms
port=${TITANDP_TSERVER_PORT:-15446}
out=$run/tserver

remote=1
if [ "${1:-}" = "-l" ]; then
  remote=0
elif [ $# -gt 0 ]; then
  sed -n '/^# Usage/,/^# Environment/p' "$0" | sed '$d; s/^# \{0,1\}//' >&2
  exit 1
fi

for day in 20150625; do
  for f in "$v5dir/$day.sh5" "$dpdir/$day.titandp.storms.nc" "$dpdir/$day.titandp.tracks.nc"; do
    if [ ! -e "$f" ]; then
      echo "compare_tserver: missing $f; needs a parity run over the" \
           "default window (tests doc section 8)" >&2
      exit 1
    fi
  done
done
for exe in "$pts" "$dsts"; do
  [ -x "$exe" ] || { echo "compare_tserver: not built: $exe" >&2; exit 1; }
done
mkdir -p "$out"

# The requests: name, then PrintTitanServer arguments. Times are chosen
# from the parity window (25th 22:00 to 26th 02:00, one day file pair,
# no restart): the busiest scan (25th 23:00:46, 12 storms), midnight
# inside one file, times after the end of the data, and times with no
# data within the margin. Track 12 is complex (5 simple tracks); track
# 5 is a simple track in complex track 0, so not a complex track
# number. Names starting "fail_" must fail.

requests=(
  "latest|-mode latest -track_set all_at_time -runs"
  "ltime|-mode ltime"
  "busy_runs|-mode first_before -time 2015_06_25_23_01_00 -track_set all_at_time -runs"
  "busy_layers_hist|-mode first_before -time 2015_06_25_23_01_00 -track_set all_at_time -lprops -hist"
  "busy_no_details|-mode first_before -time 2015_06_25_23_01_00 -track_set all_at_time"
  "busy_current|-mode first_before -time 2015_06_25_23_01_00 -track_set current_entries -lprops -hist -runs -proj_runs"
  "busy_in_file|-mode first_before -time 2015_06_25_23_01_00 -track_set all_in_file -lprops -hist -runs -proj_runs"
  "after_midnight_in_file|-mode closest -time 2015_06_26_01_30_00 -track_set all_in_file -lprops -hist -runs -proj_runs"
  "single_track|-mode first_before -time 2015_06_25_23_01_00 -track_set single_track -track_num 12 -lprops -hist -runs -proj_runs"
  "next_over_midnight|-mode next_scan -time 2015_06_25_23_59_00 -track_set all_at_time -runs"
  "prev_over_midnight|-mode prev_scan -time 2015_06_26_00_10_00 -track_set all_at_time -runs"
  "closest_midnight|-mode closest -time 2015_06_26_00_00_30 -track_set all_at_time -runs"
  "last_hour_25th|-mode first_before -time 2015_06_25_23_30_00 -track_set all_at_time -runs -proj_runs"
  "interval|-mode interval -start 2015_06_25_22_30_00 -end 2015_06_25_23_30_00 -track_set all_at_time -runs"
  "after_end|-mode first_before -time 2015_06_26_02_30_00 -track_set all_at_time"
  "fail_no_data|-mode closest -time 2015_06_20_12_00_00 -margin 600 -track_set all_at_time"
  "fail_bad_track|-mode first_before -time 2015_06_25_23_01_00 -track_set single_track -track_num 99999"
  "fail_not_complex|-mode first_before -time 2015_06_25_23_01_00 -track_set single_track -track_num 5"
)

# split a request's arguments; times are written with _ for spaces
req_args() {
  local -n arr=$1
  arr=()
  local a
  for a in $2; do
    if [[ $a =~ ^[0-9]{4}_ ]]; then
      arr+=("${a//_/ }")
    else
      arr+=("$a")
    fi
  done
}

# an output with the expected differences taken out
normalize() {
  sed -e "s#$2#DIR#g" \
      -e '/^\(dirInUse\|stormPathInUse\|trackPathInUse\):/d' \
      -e '/^ *\(first\|prev\|this\|next\)_entry_offset :/d' "$1"
}

status=0

# 2: a DsTitanServer for the remote reads, stopped on exit

server_pid=""
stop_server() {
  if [ -n "$server_pid" ]; then
    kill "$server_pid" 2> /dev/null || true
    wait "$server_pid" 2> /dev/null || true
  fi
}
trap stop_server EXIT
if [ $remote -eq 1 ]; then
  "$dsts" -port "$port" -noThreads -debug > "$out/dstitanserver.log" 2>&1 &
  server_pid=$!
  sleep 2
  if ! kill -0 "$server_pid" 2> /dev/null; then
    echo "compare_tserver: DsTitanServer did not start on port $port" \
         "(see $out/dstitanserver.log)" >&2
    exit 1
  fi
fi

echo "compare_tserver: v5 $v5dir"
echo "            TitanDP $dpdir"

irequest=0
for req in "${requests[@]}"; do
  name=${req%%|*}
  req_args args "${req#*|}"
  # braces: a crash is reported in the result line, not by the shell
  set +e
  { "$pts" -url "$v5dir" "${args[@]}" > "$out/$name.v5.txt" 2>&1; } 2> /dev/null
  rv5=$?
  { "$pts" -url "$dpdir" "${args[@]}" > "$out/$name.dp.txt" 2>&1; } 2> /dev/null
  rdp=$?
  set -e

  result=OK
  detail=""
  if [[ $name == fail_* ]]; then
    detail="exit v5 $rv5, TitanDP $rdp"
    # 129 to 254 is death by a signal (a crash); a clean error is
    # exit(-1), which is 255
    if [ $rv5 -eq 0 ] || [ $rdp -eq 0 ] ||
       { [ $rv5 -gt 128 ] && [ $rv5 -lt 255 ]; } ||
       { [ $rdp -gt 128 ] && [ $rdp -lt 255 ]; }; then
      result=FAIL
      detail="expected both to fail with an error; $detail"
    fi
  elif [ $rv5 -ne 0 ] || [ $rdp -ne 0 ]; then
    result=FAIL
    detail="exit v5 $rv5, TitanDP $rdp"
  else
    ndiff=$(diff <(normalize "$out/$name.v5.txt" "$v5dir") \
                 <(normalize "$out/$name.dp.txt" "$dpdir") | grep -c '^[<>]' || true)
    if [ "$ndiff" -ne 0 ]; then
      result=FAIL
      detail="$ndiff lines differ beyond the expected"
    fi
  fi

  if [ $remote -eq 1 ] && [[ $name != fail_* ]]; then
    compress=()
    [ $((irequest % 2)) -eq 1 ] && compress=(-compress)
    set +e
    "$pts" -url "titanp:://localhost:$port:$dpdir" "${compress[@]}" \
      "${args[@]}" > "$out/$name.remote.txt" 2>&1
    rrem=$?
    set -e
    if [ $rrem -ne 0 ] ||
       ! cmp -s <(grep -v '^dirInUse:' "$out/$name.dp.txt") \
                <(grep -v '^dirInUse:' "$out/$name.remote.txt"); then
      result=FAIL
      detail="${detail:+$detail; }remote read differs from local (exit $rrem)"
    fi
  fi
  irequest=$((irequest + 1))

  printf '  %-20s %s  (%s lines)%s\n' "$name" "$result" \
         "$(wc -l < "$out/$name.dp.txt")" "${detail:+: $detail}"
  [ $result = OK ] || status=1
done

# 3: mixed formats

mixed=$out/mixed
mkdir -p "$mixed"
find "$mixed" -maxdepth 1 -type l -delete
ln -s "$v5dir"/20150625.* "$mixed"/
ln -s "$dpdir"/20150625.titandp.storms.nc "$mixed"/20150626.titandp.storms.nc
ln -s "$dpdir"/20150625.titandp.tracks.nc "$mixed"/20150626.titandp.tracks.nc
check_mixed() {
  local name=$1 expect=$2
  shift 2
  set +e
  "$pts" -url "$mixed" "$@" > "$out/$name.txt" 2>&1
  local r=$?
  set -e
  if [ $r -ne 0 ] && grep -q "$expect" "$out/$name.txt"; then
    printf '  %-20s OK\n' "$name"
  else
    printf '  %-20s FAIL: exit %s, expected "%s"\n' "$name" "$r" "$expect"
    status=1
  fi
}
check_mixed mixed_across_days "Both v5 and TitanDP storm files among the days read" \
  -mode closest -time "2015 06 26 01 00 00"
check_mixed mixed_latest "Both v5 and TitanDP storm files in dir" -mode latest
ln -s "$dpdir"/20150625.titandp.storms.nc "$dpdir"/20150625.titandp.tracks.nc "$mixed"/
check_mixed mixed_one_day "Both v5 and TitanDP storm files for one day" \
  -mode closest -time "2015 06 25 23 00 00"

# 4: optional, v5 serving against a reference build. The single-track
# error requests are skipped: builds before 2026-12-21 crash on an
# unknown track number and print a shorter error for a non-complex one.

if [ -n "${TITANDP_TSERVER_REF_BIN:-}" ]; then
  for req in "${requests[@]}"; do
    name=${req%%|*}
    req_args args "${req#*|}"
    if [ "$name" = fail_bad_track ] || [ "$name" = fail_not_complex ]; then
      printf '  v5ref %-14s skipped (error output changed 2026-12-21)\n' "$name"
      continue
    fi
    set +e
    { LD_LIBRARY_PATH=${TITANDP_TSERVER_REF_LIB:-} "$TITANDP_TSERVER_REF_BIN" \
        -url "$v5dir" "${args[@]}" > "$out/$name.v5ref.txt" 2>&1; } 2> /dev/null
    set -e
    if cmp -s "$out/$name.v5.txt" "$out/$name.v5ref.txt"; then
      printf '  v5ref %-14s OK\n' "$name"
    else
      printf '  v5ref %-14s FAIL: differs from %s\n' "$name" "$TITANDP_TSERVER_REF_BIN"
      status=1
    fi
  done
fi

if [ $status -eq 0 ]; then
  echo "compare_tserver: OK"
else
  echo "compare_tserver: FAIL"
fi
exit $status
