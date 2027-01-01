#!/bin/bash
#
# Build and run mt_compress_test, then compare the file compressed by
# NcxxMtCompress with the one compressed by netCDF itself.
#
# usage: mt_compress_test.sh <lrose-core build dir> <output dir> [level] [shuffle]
#   e.g. mt_compress_test.sh ~/git/lrose-core/build/release /tmp/mtc 4 0

set -e

BUILD=$1
OUT=$2
LEVEL=${3:-4}
SHUFFLE=${4:-0}
if [ -z "$BUILD" ] || [ -z "$OUT" ]; then
  echo "usage: $0 <lrose-core build dir> <output dir> [level] [shuffle]"
  exit 2
fi

HERE=$(cd "$(dirname "$0")" && pwd)
LIBDIR=$BUILD/codebase/libs/Ncxx/src
mkdir -p "$OUT"

g++ -O2 -std=c++17 -o "$OUT/mt_compress_test" "$HERE/mt_compress_test.cc" \
    -I"$HERE/../src/include" -L"$LIBDIR" -Wl,-rpath,"$LIBDIR" -lNcxx \
    $(nc-config --cflags) $(nc-config --libs) -lhdf5 -lz -lpthread

NCXX_MT_COMPRESS_DEBUG=TRUE "$OUT/mt_compress_test" "$OUT" "$LEVEL" "$SHUFFLE"

status=0
for kind in nc4 classic; do
  echo "== $kind: ncdump -hs, netCDF's compression vs NcxxMtCompress"
  ncdump -hs "$OUT/${kind}_ref.nc" | sed 1d > "$OUT/${kind}_ref.cdl"
  ncdump -hs "$OUT/${kind}_mtc.nc" | sed 1d > "$OUT/${kind}_mtc.cdl"
  if diff "$OUT/${kind}_ref.cdl" "$OUT/${kind}_mtc.cdl"; then
    echo "   headers identical"
  else
    status=1
  fi
  echo "== $kind: h5diff"
  if h5diff "$OUT/${kind}_ref.nc" "$OUT/${kind}_mtc.nc"; then
    echo "   data identical"
  else
    status=1
  fi
  ls -l "$OUT/${kind}_src.nc" "$OUT/${kind}_ref.nc" "$OUT/${kind}_mtc.nc"
done

if [ $status -eq 0 ]; then echo "ALL PASS"; else echo "FAILURES"; fi
exit $status
