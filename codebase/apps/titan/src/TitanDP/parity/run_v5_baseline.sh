#!/bin/bash
#
# Run v5 Titan on a parity test case, and save the outputs that
# TitanDP is compared against (docs/titan/TitanDP_implementation_plan.md,
# M0 step 3 and M8):
#
#   $TITANDP_PARITY_OUT/storms/       v5 storm and track files
#   $TITANDP_PARITY_OUT/print/        PrintTitanFiles dumps, per file
#                                     (v5 files and NetCDF conversion)
#   $TITANDP_PARITY_OUT/netcdf/       Tstorms2NetCDF conversion
#
# Usage: run_v5_baseline.sh [bin_dir]
#   bin_dir: directory holding Titan, PrintTitanFiles, Tstorms2NetCDF.
#            Default: the apps in the build tree $TITANDP_BUILD.
#
# Environment (defaults in brackets):
#   TITANDP_PARITY_DATA  input data root  [$HOME/data/TitanDP]
#   TITANDP_PARITY_OUT   output root      [$TITANDP_PARITY_DATA/titan/v5_window]
#   PARITY_START, PARITY_END  time range  [2015 06 25 22 00 00 .. 2015 06 26 02 00 00]
#                        The default window crosses midnight in one
#                        run, giving one day file pair. With
#                        PARITY_AUTO_RESTART=1 the run covers whole days
#                        from the restart before the start (as Titan's
#                        archive mode does), so use the full test days.
#   PARITY_AUTO_RESTART  1: daily restart at 00 UTC with a 1 h overlap,
#                        as in TitanDP's restart tests, so each day's
#                        files can be compared with that reference [0]
#   PARITY_V5_EXTRA      a partial params file appended to Titan.parity,
#                        e.g. hail_detection_mode = NEXRAD_HDA, to make
#                        a baseline for a v5 option   [none]
#   TITANDP_BUILD        build tree       [build/debug of this checkout]

set -euo pipefail

here=$(cd "$(dirname "$0")" && pwd -P)
top=$(cd "$here/../../../../../.." && pwd)
build=${TITANDP_BUILD:-$top/build/debug}
apps=$build/codebase/apps/titan/src
bin_dir=${1:-}

titan=${bin_dir:+$bin_dir/Titan};                 titan=${titan:-$apps/Titan/Titan}
print=${bin_dir:+$bin_dir/PrintTitanFiles};       print=${print:-$apps/PrintTitanFiles/PrintTitanFiles}
tonc=${bin_dir:+$bin_dir/Tstorms2NetCDF};         tonc=${tonc:-$apps/Tstorms2NetCDF/Tstorms2NetCDF}

# Apps from a build tree must load that tree's libraries. An
# LD_LIBRARY_PATH holding an installed lrose (e.g. ~/lrose/lib) takes
# precedence over the apps' RUNPATH, and would silently run the
# installed libtitan instead of the one just built.
if [ -z "$bin_dir" ]; then
  build_libs=$(find "$build/codebase/libs" -name 'lib*.so' -printf '%h\n' | sort -u | paste -sd:)
  export LD_LIBRARY_PATH=$build_libs${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}
fi

export TITANDP_PARITY_DATA=${TITANDP_PARITY_DATA:-$HOME/data/TitanDP}
export TITANDP_PARITY_OUT=${TITANDP_PARITY_OUT:-$TITANDP_PARITY_DATA/titan/v5_window}
start=${PARITY_START:-2015 06 25 22 00 00}
end=${PARITY_END:-2015 06 26 02 00 00}

# Start clean, so old scans never mix with a new baseline. Only a
# directory this script made (it holds the marker file) is deleted, so
# a mistyped TITANDP_PARITY_OUT can't remove anything else.
marker=.titandp_parity_baseline
if [ -e "$TITANDP_PARITY_OUT" ]; then
  if [ -e "$TITANDP_PARITY_OUT/$marker" ]; then
    rm -rf "$TITANDP_PARITY_OUT"
  elif [ -n "$(ls -A "$TITANDP_PARITY_OUT")" ]; then
    echo "ERROR: $TITANDP_PARITY_OUT exists, is not empty, and was not" \
         "made by this script. Not deleting it." >&2
    exit 1
  fi
fi
mkdir -p "$TITANDP_PARITY_OUT"/{storms,print,netcdf}
touch "$TITANDP_PARITY_OUT/$marker"

# The params: Titan.parity, plus the daily restart and any extra
# params if asked for. Later lines of a TDRP file override earlier
# ones.
params=$here/Titan.parity
if [ "${PARITY_AUTO_RESTART:-0}" = 1 ] || [ -n "${PARITY_V5_EXTRA:-}" ]; then
  params=$TITANDP_PARITY_OUT/Titan.params
  { cat "$here/Titan.parity"
    if [ "${PARITY_AUTO_RESTART:-0}" = 1 ]; then
      echo "auto_restart = TRUE;"
      echo "restart_time = { 0, 0 };"
      echo "restart_overlap_period = 3600;"
    fi
    if [ -n "${PARITY_V5_EXTRA:-}" ]; then
      cat "$PARITY_V5_EXTRA"
    fi
  } > "$params"
fi

"$titan" -params "$params" -start "$start" -end "$end" \
  > "$TITANDP_PARITY_OUT/titan.log" 2>&1

# One full dump per storm/track file pair: the detailed modes are what
# PrintTitanDP will be diffed against.
for hdr in "$TITANDP_PARITY_OUT"/storms/*.th5; do
  day=$(basename "$hdr" .th5)
  "$print" -full -f "$hdr" > "$TITANDP_PARITY_OUT/print/$day.tracks.txt" 2>&1
  "$print" -full -f "${hdr%.th5}.sh5" > "$TITANDP_PARITY_OUT/print/$day.storms.txt" 2>&1
done

# File-list mode: the archive-mode search doesn't find the flat
# yyyymmdd.th5 names that Titan writes.
"$tonc" -params "$here/Tstorms2NetCDF.parity" \
  -f "$TITANDP_PARITY_OUT"/storms/*.th5 \
  > "$TITANDP_PARITY_OUT/tonc.log" 2>&1

# Dumps of the NetCDF conversion, for PrintTitanDP -v5 (M4, M6, M8):
# the TitanData print path, which differs in format from the legacy
# .th5/.sh5 dumps above. -both is the default for a .nc file since
# 2026-12-17; it is kept for older PrintTitanFiles builds, which
# printed only the storms.
for nc in "$TITANDP_PARITY_OUT"/netcdf/*.nc; do
  base=$(basename "$nc" .nc)
  "$print" -full -both -f "$nc" > "$TITANDP_PARITY_OUT/print/$base.nc.txt" 2>&1
done

echo "v5 baseline written to $TITANDP_PARITY_OUT"
