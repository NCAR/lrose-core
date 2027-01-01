#!/usr/bin/env python3
#
# Check the day overlap between two consecutive days' TitanDP files,
# for the restart tests (docs/titan/TitanDP_tests.md, section 7).
#
# With auto_restart, a day's storms file starts with the last
# restart_overlap_period of the day before. Identification depends
# only on the input volume, so the scans the two files share must hold
# identical storms: the same scan rows (apart from the gprops offset),
# and the same gprops, layers, histogram, runs and projected runs for
# each storm. The scan number and the row offsets are positions in
# each file, and are not compared. Only committed rows are read.
#
# Also reports how the later day's tracks start: the overlap gives the
# tracks alive at the day start a history, so some entries at the first
# scan of the day must have history_in_secs > 0.
#
# Usage: check_overlap.py earlier.titandp.storms.nc later.titandp.storms.nc
#   The later day's tracks file is found next to its storms file.
#
#        check_overlap.py --prefix part.titandp.storms.nc full.titandp.storms.nc
#   Checks instead that the scans of part are the first scans of full,
#   one day's file from two runs, with identical storms. For a run that
#   was stopped before the end of a day and missed the rest of it.
#
#        check_overlap.py --within part.titandp.storms.nc full.titandp.storms.nc
#   As --prefix, but the scans of part may be any consecutive scans of
#   full: for a run that started later in the day.
#
# Exits 0 if all checks pass, 1 otherwise.

import os
import sys

import netCDF4
import numpy as np

# storm-level groups, the gprops column holding each storm's offset in
# the group, and the root count of committed rows
DETAIL_GROUPS = [
    ("layers", "layer_props_offset", "sum_layers"),
    ("hist", "dbz_hist_offset", "sum_hist"),
    ("runs", "runs_offset", "sum_runs"),
    ("proj_runs", "proj_runs_offset", "sum_proj_runs"),
]
OFFSET_VARS = {"scan_gprops_offset"} | {g[1] for g in DETAIL_GROUPS}
# per-file position, not data: left out of the comparison
POSITION_VARS = OFFSET_VARS | {"scan_num"}


class StormsFile:
    """Committed contents of one storms file, read whole."""

    def __init__(self, path):
        self.path = path
        with netCDF4.Dataset(path) as nc:
            nc.set_auto_mask(False)
            self.day = nc.getncattr("day")
            nscans = int(nc["n_scans_committed"][...])
            nstorms = int(nc["sum_storms"][...])
            scans = nc["scans"]
            self.scans = {v: scans[v][:nscans] for v in scans.variables}
            gp = nc["storms"]["gprops"]
            self.gprops = {}
            for v in gp.variables:
                var = gp[v]
                if var.dimensions and var.dimensions[0] == "n_storms":
                    self.gprops[v] = var[:nstorms]
            self.details = {}
            for grp, _, count in DETAIL_GROUPS:
                n = int(nc[count][...])
                g = nc["storms"][grp]
                self.details[grp] = {v: g[v][:n] for v in g.variables}
            self.nstorms = nstorms
        self.times = self.scans["scan_time"]

    def storm_range(self, iscan):
        """Rows of the gprops group for a scan."""
        first = int(self.scans["scan_gprops_offset"][iscan])
        if iscan + 1 < len(self.times):
            end = int(self.scans["scan_gprops_offset"][iscan + 1])
        else:
            end = self.nstorms
        return first, end

    def detail_rows(self, grp, offset_var, istorm):
        """Rows of a detail group for one storm: from its offset to the
        next storm's offset, or to the end of the committed rows."""
        first = int(self.gprops[offset_var][istorm])
        if istorm + 1 < self.nstorms:
            end = int(self.gprops[offset_var][istorm + 1])
        else:
            end = len(next(iter(self.details[grp].values())))
        return first, end


def same(a, b):
    """Exact equality, with NaN equal to NaN."""
    if a.shape != b.shape:
        return False
    if a.dtype.kind == "f":
        return bool(np.array_equal(a, b, equal_nan=True))
    return bool(np.array_equal(a, b))


def compare_scan(early, late, i, j, errors):
    t = int(early.times[i])
    for v, col in early.scans.items():
        if v in POSITION_VARS:
            continue
        if not same(col[i:i + 1], late.scans[v][j:j + 1]):
            errors.append(f"scan {t}: scans/{v} differs")
    e0, e1 = early.storm_range(i)
    l0, l1 = late.storm_range(j)
    if e1 - e0 != l1 - l0:
        errors.append(f"scan {t}: {e1 - e0} storms vs {l1 - l0}")
        return 0
    for v, col in early.gprops.items():
        if v in OFFSET_VARS:
            continue
        if not same(col[e0:e1], late.gprops[v][l0:l1]):
            errors.append(f"scan {t}: gprops/{v} differs")
    for k in range(e1 - e0):
        for grp, offset_var, _ in DETAIL_GROUPS:
            a0, a1 = early.detail_rows(grp, offset_var, e0 + k)
            b0, b1 = late.detail_rows(grp, offset_var, l0 + k)
            for v, col in early.details[grp].items():
                if not same(col[a0:a1], late.details[grp][v][b0:b1]):
                    errors.append(f"scan {t} storm {k}: {grp}/{v} differs")
    return e1 - e0


def day_start(day):
    import calendar
    import time
    return calendar.timegm(time.strptime(day, "%Y%m%d"))


def check_tracks(late, errors):
    """Count the entries at the first scan of the later day that have
    history from the overlap."""
    path = late.path.replace(".titandp.storms.nc", ".titandp.tracks.nc")
    if not os.path.exists(path):
        errors.append(f"no tracks file {path}")
        return
    start = day_start(late.day)
    first = np.nonzero(late.times >= start)[0]
    if len(first) == 0:
        errors.append(f"{late.path}: no scans in its day")
        return
    iscan = int(first[0])
    with netCDF4.Dataset(path) as nc:
        nc.set_auto_mask(False)
        ent = nc["tracks"]["entries"]
        scan_num = ent["scan_num"][:]
        hist = ent["history_in_secs"][:]
    at = scan_num == iscan
    carried = int(np.count_nonzero(hist[at] > 0))
    print(f"  first scan of {late.day}: scan {iscan}, "
          f"{int(np.count_nonzero(at))} entries, "
          f"{carried} with history from the overlap")
    if iscan == 0:
        errors.append(f"{late.path}: no overlap scans before the day start")
    elif np.count_nonzero(at) > 0 and carried == 0:
        errors.append(f"{late.day}: no track history from the overlap")


def check_part(part, full, anywhere, errors):
    """The scans of part must be the first scans of full (anywhere:
    any consecutive scans of full), with the same storms."""
    n = len(part.times)
    where = "consecutive" if anywhere else "first"
    print(f"check_overlap: {part.path} ({n} scans) against the {where} "
          f"scans of {full.path} ({len(full.times)} scans)")
    first = 0
    if anywhere and n > 0:
        match = np.nonzero(full.times == part.times[0])[0]
        first = int(match[0]) if len(match) else -1
    if n == 0 or first < 0 or first + n > len(full.times) or \
       not np.array_equal(part.times, full.times[first:first + n]):
        errors.append(f"the scan times are not the {where} scans of the "
                      "full file")
        return
    nstorms = 0
    for i in range(n):
        nstorms += compare_scan(part, full, i, first + i, errors)
    print(f"  scans {first}-{first + n - 1} of the full file, "
          f"{nstorms} storms compared")


def finish(errors):
    if errors:
        for e in errors[:50]:
            print("  FAIL: " + e)
        if len(errors) > 50:
            print(f"  ... and {len(errors) - 50} more")
        print("check_overlap: FAILED")
        sys.exit(1)
    print("check_overlap: OK")


def main():
    args = sys.argv[1:]
    mode = args[0] if args and args[0] in ("--prefix", "--within") else None
    if mode:
        args = args[1:]
    if len(args) != 2:
        print("usage: check_overlap.py [--prefix|--within] "
              "a.titandp.storms.nc b.titandp.storms.nc", file=sys.stderr)
        sys.exit(1)
    errors = []
    if mode:
        check_part(StormsFile(args[0]), StormsFile(args[1]),
                   mode == "--within", errors)
        finish(errors)
        return
    early = StormsFile(args[0])
    late = StormsFile(args[1])

    common = np.intersect1d(early.times, late.times)
    print(f"check_overlap: {early.day} ({len(early.times)} scans) and "
          f"{late.day} ({len(late.times)} scans): "
          f"{len(common)} scans in both")
    if len(common) == 0:
        errors.append("no scans in common")
    else:
        # the shared scans must be the end of the earlier file and the
        # start of the later one
        n = len(common)
        if not (np.array_equal(early.times[-n:], common) and
                np.array_equal(late.times[:n], common)):
            errors.append("the shared scans are not the end of the earlier "
                          "file and the start of the later one")
        nstorms = 0
        for t in common:
            i = int(np.nonzero(early.times == t)[0][0])
            j = int(np.nonzero(late.times == t)[0][0])
            nstorms += compare_scan(early, late, i, j, errors)
        print(f"  {nstorms} storms compared in the shared scans")

    check_tracks(late, errors)
    finish(errors)


if __name__ == "__main__":
    main()
