#!/bin/bash
#
# Feed archived MDV volumes into a directory as if they were arriving
# in real time, for the TitanDP restart tests
# (docs/titan/TitanDP_tests.md, section 7).
#
# For each volume in the time range, in time order, link the file into
# dest_dir/YYYYMMDD/ and then write dest_dir/_latest_data_info, as an
# ingest would. The files are symbolic links, so feeding costs no copy
# time or disk space, and the data keep their original times.
#
# Usage: feed_volumes.sh [options] src_dir dest_dir start end
#   src_dir   volumes in src_dir/YYYYMMDD/YYYYMMDD_hhmmss.<ext>
#   dest_dir  the input directory TitanDP watches
#   start,end inclusive time range, "YYYYMMDD_hhmmss"
#
# Options:
#   -p secs   pause after each volume (default 0)
#   -w dir    in step: before feeding the next volume, wait until
#             TitanDP's dir/_latest_data_info (its storms directory)
#             reaches the time of the volume just fed
#   -t secs   in step: give up waiting after this long (default 120),
#             and exit 2
#   -b        batch: link all volumes, then write _latest_data_info
#             once, for the last one (TitanDP finds them at startup)
#   -e ext    file extension (default mdv.cf.nc)
#
# Exits 0 when all volumes are fed, 1 on a usage or setup error, 2 if
# an in-step wait times out.

set -euo pipefail

pause=0
waitdir=
timeout=120
batch=0
ext=mdv.cf.nc

usage() { sed -n '/^# Usage/,/^# Exits/p' "$0" | sed 's/^# \{0,1\}//' >&2; exit 1; }

while getopts "p:w:t:be:h" opt; do
  case $opt in
    p) pause=$OPTARG ;;
    w) waitdir=$OPTARG ;;
    t) timeout=$OPTARG ;;
    b) batch=1 ;;
    e) ext=$OPTARG ;;
    *) usage ;;
  esac
done
shift $((OPTIND - 1))
[ $# -eq 4 ] || usage
src=$1 dest=$2 start=$3 end=$4
[ -d "$src" ] || { echo "feed_volumes: no directory $src" >&2; exit 1; }
src=$(cd "$src" && pwd)   # the links must be absolute

command -v LdataWriter > /dev/null ||
  { echo "feed_volumes: LdataWriter not found in PATH" >&2; exit 1; }
mkdir -p "$dest"

# The volume names sort in time order, and compare as strings with
# the range limits, since both are YYYYMMDD_hhmmss.
vols=()
for day in $(ls "$src" | grep -E '^[0-9]{8}$'); do
  [[ "${day}_999999" < "$start" || "${day}_000000" > "$end" ]] && continue
  for f in "$src/$day"/*."$ext"; do
    [ -e "$f" ] || continue
    name=$(basename "$f" ".$ext")
    [[ "$name" < "$start" || "$name" > "$end" ]] && continue
    vols+=("$day/$(basename "$f")")
  done
done
if [ ${#vols[@]} -eq 0 ]; then
  echo "feed_volumes: no volumes in $src from $start to $end" >&2
  exit 1
fi

# unix time of a volume path YYYYMMDD/YYYYMMDD_hhmmss.ext
voltime() {
  local n=${1#*/}
  date -u -d "${n:0:8} ${n:9:2}:${n:11:2}:${n:13:2}" +%s
}

# Write _latest_data_info for a volume. LdataWriter takes the time as
# YYYYMMDDhhmmss.
announce() {
  local n=${1#*/}
  LdataWriter -dir "$dest" -ltime "${n:0:8}${n:9:6}" -ext "$ext" \
              -dtype nc -rpath "$1" -writer feed_volumes > /dev/null
}

# Time in TitanDP's _latest_data_info, or 0 if there is none yet.
titandp_time() {
  local xml=$waitdir/_latest_data_info.xml
  [ -e "$xml" ] || { echo 0; return; }
  sed -n 's:.*<unix_time>\([0-9]*\)</unix_time>.*:\1:p' "$xml" | head -1
}

for v in "${vols[@]}"; do
  mkdir -p "$dest/$(dirname "$v")"
  ln -sfn "$src/$v" "$dest/$v"
  [ $batch -eq 1 ] && continue
  announce "$v"
  echo "fed $v"
  if [ -n "$waitdir" ]; then
    t=$(voltime "$v")
    waited=0
    while [ "$(titandp_time)" -lt "$t" ]; do
      if [ $waited -ge "$timeout" ]; then
        echo "feed_volumes: TitanDP did not reach $v in ${timeout}s" >&2
        exit 2
      fi
      sleep 1
      waited=$((waited + 1))
    done
  fi
  [ "$pause" != 0 ] && sleep "$pause"
done

if [ $batch -eq 1 ]; then
  announce "${vols[-1]}"
  echo "fed ${#vols[@]} volumes, to ${vols[-1]}"
fi
exit 0
