#!/bin/bash
#
# measure_retrack.sh - time TitanDP's RETRACK mode on larger and
# larger days (plan M9, design §4.8): a real storms file, tiled n x n times per
# scan by TitanDPTest -tile, for each n given. The tiles are far
# apart, so the tracking problem grows in storms per scan, as over a
# mosaic, with the real storms' motion, splits and merges.
#
# Usage: measure_retrack.sh params_file storms_file work_dir n ...
#   params_file  TitanDP params (the tracking params)
#   storms_file  a TitanDP storms file, e.g. a KFTG day
#   work_dir     made if needed; tiled days go in work_dir/tile<n>
#   n ...        the tile counts per side, e.g. 1 2 4 8 16
#
# Environment: TITANDP_BUILD, the build tree [build/debug of this
# checkout], and whatever the params file refers to.
#
# Prints a line per n: storms per scan, retrack time, peak memory.

set -euo pipefail

if [ $# -lt 4 ]; then
  sed -n '/^# Usage/,/^# Environment/p' "$0" | sed '$d; s/^# \{0,1\}//' >&2
  exit 1
fi
params=$1; storms=$2; work=$3; shift 3

here=$(cd "$(dirname "$0")" && pwd)
top=$(cd "$here/../../../../../.." && pwd)
build=${TITANDP_BUILD:-$top/build/debug}
apps=$build/codebase/apps/titan/src
build_libs=$(find "$build/codebase/libs" -name 'lib*.so' -printf '%h\n' | sort -u | paste -sd:)
export LD_LIBRARY_PATH=$build_libs${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}

mkdir -p "$work"
day=$(basename "$storms")
printf '%6s %10s %10s %12s %10s %10s\n' tiles storms per_scan retrack_s rss_MB tile_s
for n in "$@"; do
  dir=$work/tile$n
  mkdir -p "$dir"
  t0=$(date +%s.%N)
  "$apps/TitanDPTest/TitanDPTest" -dir "$dir" -tile "$storms" "$n" "$n" > "$dir/tile.log"
  t1=$(date +%s.%N)
  /usr/bin/time -f '%e %M' -o "$dir/time.txt" \
    "$apps/TitanDP/TitanDP" -params "$params" -mode RETRACK -tag "" \
      -f "$dir/$day" > "$dir/retrack.log" 2>&1
  read -r secs kb < "$dir/time.txt"
  nstorms=$(sed -n 's/.*scans, \([0-9]*\) storms (\([0-9.]*\) per scan).*/\1 \2/p' "$dir/tile.log")
  printf '%6s %10s %10s %12s %10.0f %10.1f\n' "${n}x$n" $nstorms "$secs" \
    "$(echo "$kb / 1024" | bc -l)" "$(echo "$t1 - $t0" | bc -l)"
done
