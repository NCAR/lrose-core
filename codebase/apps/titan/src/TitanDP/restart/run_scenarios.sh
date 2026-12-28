#!/bin/bash
#
# The REALTIME restart scenarios for TitanDP
# (docs/titan/TitanDP_tests.md, section 7, S1-S9).
#
# Each scenario runs TitanDP in REALTIME mode on its own input and
# output directories, fed by feed_volumes.sh, stops and starts it as
# the scenario needs, and then checks its files against the reference
# from run_reference.sh. TitanDP is started with -debug, so each run's
# log shows how it restarted.
#
# Output, in $TITANDP_RESTART_OUT/scenarios/<scenario>:
#   input/       the feeder's directory (links to the volumes)
#   storms/      TitanDP's storms and tracks files
#   run<n>.log   the log of TitanDP's n-th run
#   feed.log, result.log
# and one line per scenario in $TITANDP_RESTART_OUT/scenarios/summary.log.
#
# Usage: run_scenarios.sh scenario ...
#   scenario: S1 S3 S4 S5 S6 S7 S8 S9 (S1 also covers S2), or "all".
#   Scenarios given together run one after another; separate
#   invocations can run at the same time, since each scenario has its
#   own directories.
#
# Environment: as run_reference.sh (TITANDP_RESTART_DATA,
# TITANDP_RESTART_OUT, TITANDP_BUILD). The reference must exist.
#
# Exits 0 if every scenario passes, 1 otherwise.

set -euo pipefail

here=$(cd "$(dirname "$0")" && pwd)
top=$(cd "$here/../../../../../.." && pwd)
export TITANDP_BUILD=${TITANDP_BUILD:-$top/build/debug}
apps=$TITANDP_BUILD/codebase/apps/titan/src
titandp=$apps/TitanDP/TitanDP

build_libs=$(find "$TITANDP_BUILD/codebase/libs" -name 'lib*.so' -printf '%h\n' | sort -u | paste -sd:)
export LD_LIBRARY_PATH=$build_libs${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}

data=${TITANDP_RESTART_DATA:-$HOME/data/TitanDP/mdv/radarCart/kftg}
out_root=${TITANDP_RESTART_OUT:-$HOME/data/TitanDP/titandp/restart}
ref=$out_root/reference/storms
D1=20150625
D2=20150626

if [ $# -eq 0 ]; then
  sed -n '/^# Usage/,/^# Exits/p' "$0" | sed 's/^# \{0,1\}//' >&2
  exit 1
fi
if [ ! -e "$out_root/reference/.titandp_restart_reference" ]; then
  echo "run_scenarios: no reference in $out_root/reference;" \
       "run run_reference.sh first" >&2
  exit 1
fi

# ---------------------------------------------------------------------
# State of the scenario being run

name=        # scenario name
sdir=        # its directory
in=          # TitanDP's input directory, written by the feeder
st=          # TitanDP's storms directory
pid=         # TitanDP's pid while it runs
nrun=0       # number of TitanDP runs so far
fails=0      # failed checks so far
finished=0   # 1 once the scenario has reported its result

# Make a clean scenario directory. As in run_reference.sh, only a
# directory this script made (it holds the marker) is deleted.
setup() {
  name=$1
  sdir=$out_root/scenarios/$name
  local marker=.titandp_restart_scenario
  if [ -e "$sdir" ]; then
    if [ -e "$sdir/$marker" ]; then
      rm -rf "$sdir"
    elif [ -n "$(ls -A "$sdir")" ]; then
      echo "run_scenarios: $sdir exists and was not made by this" \
           "script. Not deleting it." >&2
      exit 1
    fi
  fi
  in=$sdir/input
  st=$sdir/storms
  mkdir -p "$in" "$st"
  touch "$sdir/$marker"
  pid= nrun=0 fails=0 finished=0
  log "$name: started $(date -u '+%F %T')"
}

log() { echo "$*" | tee -a "$sdir/result.log"; }
pass() { log "  ok: $*"; }
fail() { log "  FAIL: $*"; fails=$((fails + 1)); }

# Start TitanDP in REALTIME mode, with the restart params or the
# params file given.
start_titandp() {
  local params=${1:-$here/TitanDP.restart}
  nrun=$((nrun + 1))
  TITANDP_RESTART_INPUT=$in TITANDP_RESTART_STORMS=$st \
    "$titandp" -params "$params" -debug -mode REALTIME \
    > "$sdir/run$nrun.log" 2>&1 &
  pid=$!
  echo "run $nrun: TitanDP started, pid $pid" >> "$sdir/feed.log"
}

# Stop TitanDP with a signal (default TERM) and wait for it to exit.
stop_titandp() {
  local sig=${1:-TERM}
  kill -"$sig" "$pid" 2> /dev/null || true
  wait "$pid" 2> /dev/null || true
  echo "run $nrun: TitanDP stopped with SIG$sig" >> "$sdir/feed.log"
  pid=
}

# unix time in a _latest_data_info.xml, or 0
ldata_time() {
  local xml=$1/_latest_data_info.xml
  [ -e "$xml" ] || { echo 0; return; }
  sed -n 's:.*<unix_time>\([0-9]*\)</unix_time>.*:\1:p' "$xml" | head -1
}

# Wait until TitanDP has started up and processed the latest volume
# fed: its _latest_data_info has reached the input's, and it waits for
# new data (with -debug it logs "Getting new data" then). Both are
# needed: a restart with no new data is caught up at once, but must
# not be stopped before it has read the file and tracked it again. A
# cold start processes up to a day of volumes first, so the timeout is
# long.
wait_caught_up() {
  local timeout=${1:-3600} waited=0 want
  want=$(ldata_time "$in")
  while [ "$(ldata_time "$st")" -lt "$want" ] ||
        ! grep -q "Getting new data" "$sdir/run$nrun.log"; do
    if ! kill -0 "$pid" 2> /dev/null; then
      fail "TitanDP exited before catching up (run $nrun)"
      return 1
    fi
    if [ $waited -ge "$timeout" ]; then
      fail "TitanDP did not catch up in ${timeout}s (run $nrun)"
      return 1
    fi
    sleep 1
    waited=$((waited + 1))
  done
}

# Feeding: present = all at once (before or while TitanDP is stopped);
# instep = one at a time, each after TitanDP has written the one
# before; ahead = one at a time, with a fixed pause and no waiting.
present() { "$here/feed_volumes.sh" -b "$data" "$in" "$1" "$2" >> "$sdir/feed.log"; }
instep()  { "$here/feed_volumes.sh" -w "$st" -t 600 "$data" "$in" "$1" "$2" >> "$sdir/feed.log"; }
ahead()   { "$here/feed_volumes.sh" -p "$3" "$data" "$in" "$1" "$2" >> "$sdir/feed.log"; }

# names YYYYMMDD_hhmmss of the volumes in a time range
volumes() {
  local day
  for day in $(ls "$data" | grep -E '^[0-9]{8}$'); do
    ls "$data/$day" | sed -n 's/\.mdv\.cf\.nc$//p'
  done | awk -v a="$1" -v b="$2" '$0 >= a && $0 <= b'
}

# committed scans in a day's storms file, and a storm param from it
nscans() {
  ncdump -v n_scans_committed "$st/$1.titandp.storms.nc" |
    sed -n 's/^ *n_scans_committed = \([0-9]*\) ;/\1/p'
}
storm_param() {
  ncdump -v "storms/$2" "$st/$1.titandp.storms.nc" |
    sed -n "s/^ *$2 = \\([-0-9.]*\\) ;/\\1/p"
}

# grep count in one run's log
count_in_run() { grep -c -- "$2" "$sdir/run$1.log" || true; }

# Checks
compare_day() {
  if "$here/compare_runs.sh" "$ref" "$st" "$1" "$sdir/dumps" >> "$sdir/result.log" 2>&1; then
    pass "$1 equals the reference ($(nscans "$1") scans)"
  else
    fail "$1 differs from the reference, see result.log"
  fi
}
prefix_day() {
  if "$here/check_overlap.py" --prefix "$st/$1.titandp.storms.nc" "$ref/$1.titandp.storms.nc" \
       >> "$sdir/result.log" 2>&1; then
    pass "$1 ($(nscans "$1") scans) is the start of the reference"
  else
    fail "$1 is not the start of the reference, see result.log"
  fi
}
expect_resumed() {
  if [ "$(count_in_run "$1" "Storms file already contains scans")" -gt 0 ]; then
    pass "run $1 resumed the existing file ($(grep -m1 'already contains' "$sdir/run$1.log" | sed 's/^ *//'))"
  else
    fail "run $1 did not resume the existing file"
  fi
}
expect_new() {
  if [ "$(count_in_run "$1" "Storms file already contains scans")" -eq 0 ]; then
    pass "run $1 started a new file"
  else
    fail "run $1 resumed the file, expected a new one"
  fi
}
check_logs() {
  local n
  n=$(cat "$sdir"/run*.log | grep -c "ERROR" || true)
  if [ "$n" -eq 0 ]; then
    pass "no ERROR in the TitanDP logs"
  else
    fail "$n ERROR lines in the TitanDP logs"
    cat "$sdir"/run*.log | grep "ERROR" | sort | uniq -c | head -5 >> "$sdir/result.log"
  fi
}

finish() {
  [ -n "$pid" ] && stop_titandp
  check_logs
  local verdict=PASS
  [ $fails -eq 0 ] || verdict="FAIL ($fails)"
  log "$name: $verdict, $nrun TitanDP runs, finished $(date -u '+%F %T')"
  echo "$(date -u '+%F %T') $name: $verdict" >> "$out_root/scenarios/summary.log"
  finished=1
  [ $fails -eq 0 ] || exit 3
}

# ---------------------------------------------------------------------
# The scenarios

# S1: cold start mid-day, with the volumes to 25 Jun 10:00 present,
# then the rest of both days fed in step. S2: it runs through midnight
# with no stop, and the 25th's files must not change after the day has
# ended.
S1() {
  setup S1
  present ${D1}_000000 ${D1}_100000
  start_titandp
  wait_caught_up
  instep ${D1}_100001 ${D1}_235959
  local sum1
  sum1=$(cat "$st/$D1".*.nc | md5sum)
  instep ${D2}_000000 ${D2}_235959
  if [ "$(cat "$st/$D1".*.nc | md5sum)" = "$sum1" ]; then
    pass "S2: $D1 files not changed after the day ended"
  else
    fail "S2: $D1 files changed after the day ended"
  fi
  stop_titandp
  compare_day $D1
  compare_day $D2
  finish
}

# S3: several stops and restarts during the 25th. Some with no data
# arriving while stopped, some with volumes arriving while stopped,
# which the restart processes before going on.
S3() {
  setup S3
  present ${D1}_000000 ${D1}_020000
  start_titandp; wait_caught_up
  instep ${D1}_020001 ${D1}_040000
  stop_titandp; start_titandp; wait_caught_up            # run 2
  instep ${D1}_040001 ${D1}_060000
  stop_titandp; present ${D1}_060001 ${D1}_070000        # 14 volumes while stopped
  start_titandp; wait_caught_up                          # run 3
  instep ${D1}_070001 ${D1}_090000
  stop_titandp; start_titandp; wait_caught_up            # run 4
  stop_titandp; start_titandp; wait_caught_up            # run 5, at once
  instep ${D1}_090001 ${D1}_120000
  stop_titandp; present ${D1}_120001 ${D1}_200000        # 56 while stopped
  start_titandp; wait_caught_up                          # run 6
  instep ${D1}_200001 ${D1}_235959
  stop_titandp
  local r
  for r in 2 3 4 5 6; do expect_resumed $r; done
  compare_day $D1
  finish
}

# S4: SIGKILL during the storms and tracks file writes. TitanDP is
# stopped with gdb at a point inside a write, and killed there: so each
# kill lands where it is meant to, which timed kills cannot do (most of
# a scan's time is spent before the write). On restart the uncommitted
# rows must be ignored and overwritten, and the result must not change.
# The kills are on evening volumes, which have many storms.
S4() {
  setup S4
  local lib=$top/codebase/libs/titan/src/TitanDP/io
  local sw=$lib/StormsFileWriter.cc tw=$lib/TracksFileWriter.cc
  # kill points, as file:line found from the source text
  local points=(
    "storms_marked $(src_line "$sw" 'nc::writeColumns<ScanRow>(t.scans')"
    "storms_rows $(src_line "$sw" 'nc::writeColumns<RunRow>(t.projRuns')"
    "storms_counts $(src_line "$sw" 'layout::putCommitScalars(ncid, commit);')"
    "storms_committed $(src_line "$sw" '// 4\.' 1)"
    "tracks_rows $(src_line "$tw" 'layout::putCommitScalars(ncid, commit);')"
    "tracks_closed $(src_line "$tw" 'if (rename(tmpPath.c_str(), _path.c_str()))')"
  )
  present ${D1}_000000 ${D1}_200000
  start_titandp; wait_caught_up
  local vols p label loc i=0 hit=0 unread=0 before after
  vols=($(volumes ${D1}_200001 ${D1}_235959))
  for p in "${points[@]}"; do
    label=${p% *} loc=${p#* }
    v=${vols[$i]}; i=$((i + 1))
    before=$(nscans $D1)
    gdb_kill_at "$loc" "$sdir/gdb_$label.log" || return 1
    ahead "$v" "$v" 0
    local waited=0
    while kill -0 "$pid" 2> /dev/null && [ $waited -lt 300 ]; do
      sleep 1
      waited=$((waited + 1))
    done
    stop_titandp KILL     # if the kill point was not reached
    if grep -q "^Breakpoint 1, " "$sdir/gdb_$label.log"; then
      hit=$((hit + 1))
    else
      fail "kill point $label ($loc) was not reached"
    fi
    after=$(nscans $D1)
    start_titandp; wait_caught_up
    if [ "$(count_in_run $nrun "Cannot read storms file")" -gt 0 ]; then
      unread=$((unread + 1))
      log "  $label: the restart could not read the storms file"
    fi
    log "  killed at $label ($loc): $before scans committed before," \
        "$after after; run $nrun: $(grep -m1 'already contains' \
        "$sdir/run$nrun.log" | sed 's/^ *//')"
  done
  log "  ${#points[@]} kill points, $hit reached; $unread restarts could not read the storms file"
  [ $unread -eq 0 ] || fail "$unread restarts could not read the storms file"
  instep ${vols[$i]} ${D1}_235959
  stop_titandp
  compare_day $D1
  finish
}

# file:line of the first line of a source file that matches a pattern,
# plus an offset in lines
src_line() {
  local n
  n=$(grep -n -m1 -F -e "$2" "$1" | cut -d: -f1)
  [ -n "$n" ] || n=$(grep -n -m1 -e "$2" "$1" | cut -d: -f1)
  echo "$(basename "$1"):$((n + ${3:-0}))"
}

# Attach gdb to TitanDP, with a breakpoint at file:line that kills it
# when reached. Returns once the breakpoint is set and TitanDP runs on
# (gdb -batch does not log "Continuing", so give it a second after the
# breakpoint is set).
gdb_kill_at() {
  gdb -p "$pid" -batch -ex "set breakpoint pending on" \
      -ex "break $1" -ex "continue" -ex "kill" > "$2" 2>&1 &
  local waited=0
  until grep -q "^Breakpoint 1 at " "$2"; do
    if [ $waited -ge 120 ]; then
      fail "gdb did not attach"
      return 1
    fi
    sleep 1
    waited=$((waited + 1))
  done
  sleep 1
}

# S5: stop before midnight; volumes to 26 Jun 02:00 arrive while
# stopped. The restart starts the 26th, from the overlap; the 25th
# misses the volumes after the stop, as in v5.
S5() {
  setup S5
  present ${D1}_000000 ${D1}_233000
  start_titandp; wait_caught_up
  stop_titandp
  present ${D1}_233001 ${D2}_020000
  start_titandp; wait_caught_up
  instep ${D2}_020001 ${D2}_235959
  stop_titandp
  expect_new 2
  prefix_day $D1
  compare_day $D2
  finish
}

# S6: stop just after midnight, when the 26th's file holds only the
# overlap scans and the first new ones; restart, then again at once.
S6() {
  setup S6
  present ${D1}_000000 ${D1}_235959
  start_titandp; wait_caught_up
  instep ${D2}_000000 ${D2}_000500                       # 1 new volume
  stop_titandp; start_titandp; wait_caught_up            # run 2
  instep ${D2}_000501 ${D2}_001000                       # 1 more
  stop_titandp; start_titandp; wait_caught_up            # run 3
  instep ${D2}_001001 ${D2}_235959
  stop_titandp
  expect_resumed 2
  expect_resumed 3
  compare_day $D1
  compare_day $D2
  finish
}

# S7: restarts in the 14-17 UTC gap of the 25th.
S7() {
  setup S7
  present ${D1}_000000 ${D1}_140100                      # to 14:00:25
  start_titandp; wait_caught_up
  stop_titandp; start_titandp; wait_caught_up            # run 2, in the gap
  instep ${D1}_140101 ${D1}_165959                       # 16:36:16
  stop_titandp; start_titandp; wait_caught_up            # run 3
  instep ${D1}_170000 ${D1}_235959
  stop_titandp
  expect_resumed 2
  expect_resumed 3
  compare_day $D1
  finish
}

# S8: the feeder runs ahead of TitanDP, so several volumes arrive while
# one is processed.
S8() {
  setup S8
  present ${D1}_230000 ${D2}_000500                      # overlap + 1
  start_titandp; wait_caught_up
  ahead ${D2}_000501 ${D2}_235959 0.5
  wait_caught_up
  stop_titandp
  compare_day $D2
  finish
}

# S9: restart with a changed storm param: the day's files are started
# new. A further restart with the same changed params resumes them.
S9() {
  setup S9
  local params=$sdir/TitanDP.changed
  cp "$here/TitanDP.restart" "$params"
  echo "low_dbz_threshold = 40;" >> "$params"
  present ${D1}_000000 ${D1}_010000
  start_titandp; wait_caught_up
  stop_titandp
  local n1
  n1=$(nscans $D1)
  start_titandp "$params"; wait_caught_up                # run 2
  instep ${D1}_010001 ${D1}_013000
  stop_titandp
  start_titandp "$params"; wait_caught_up                # run 3
  stop_titandp
  expect_new 2
  expect_resumed 3
  local n2 want
  n2=$(nscans $D1)
  want=$(volumes ${D1}_000000 ${D1}_013000 | wc -l)
  if [ "$n1" -gt 0 ] && [ "$n2" = "$want" ]; then
    pass "$n1 scans before the change; $n2 after, all from the new run"
  else
    fail "scans: $n1 before the change, $n2 after, expected $want"
  fi
  if [ "$(storm_param $D1 low_dbz_threshold)" = 40 ]; then
    pass "the file has low_dbz_threshold 40"
  else
    fail "the file does not have low_dbz_threshold 40"
  fi
  finish
}

# ---------------------------------------------------------------------

mkdir -p "$out_root/scenarios"
list=("$@")
[ "${list[0]}" = all ] && list=(S1 S3 S4 S5 S6 S7 S8 S9)
status=0
for s in "${list[@]}"; do
  case $s in
    S1|S3|S4|S5|S6|S7|S8|S9) ;;
    *) echo "run_scenarios: no scenario $s" >&2; exit 1 ;;
  esac
  # A scenario's checks fail softly. An unexpected error (set -e)
  # ends it; the trap stops its TitanDP and records the abort. The
  # subshell must not be part of a || list, or set -e is ignored in it.
  set +e
  (
    set -e
    trap 'rc=$?
          [ -n "$pid" ] && kill "$pid" 2> /dev/null
          [ $finished -eq 0 ] && echo "$(date -u "+%F %T") $name: ABORTED ($rc)" \
            >> "$out_root/scenarios/summary.log"' EXIT
    $s
  )
  [ $? -eq 0 ] || status=1
  set -e
done
exit $status
