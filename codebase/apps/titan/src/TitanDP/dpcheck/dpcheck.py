#!/usr/bin/env python3
#
# Independent check of TitanDP's enhanced storm properties (storm
# properties plan §8): recompute each property for the storms of a
# storms file, from the input volumes and the storm runs stored in the
# file, and compare with the stored values.
#
# The recomputation is written separately from the C++ code, with
# numpy, so that a shared mistake is unlikely. It reads NetCDF through
# the system libnetcdf with ctypes, so it needs only numpy.
#
# Groups checked so far:
#
#   temp  (S3a, compute_temp_props) the freezing level, -20 C and
#         divergence level heights (highest crossing per column, mean
#         over the storm's projected-area columns), the heights
#         relative to the freezing level, and the volume fractions and
#         volumes in the temperature regions.
#
# Assumptions, checked where they can be: the storms were written with
# store_storm_runs TRUE; the grid is flat (equal cell volumes), with
# the input levels equal to the storm grid's; the input volume of a
# scan is named YYYYMMDD_HHMMSS.mdv.cf.nc after its scan time, under
# input_dir/YYYYMMDD; the temperature is the 3-D field in the input
# volume.
#
# Usage:
#   dpcheck.py [-scans first last] [-temp_field TEMP] input_dir storms_file
#
# Exits 0 if every value agrees within the tolerances, 1 otherwise.

import argparse
import ctypes
import ctypes.util
import datetime
import os
import sys

import numpy as np

# ---------------------------------------------------------------------
# minimal NetCDF reader (libnetcdf through ctypes)

_lib = ctypes.CDLL(ctypes.util.find_library("netcdf") or "libnetcdf.so")
_NC_TYPES = {1: np.int8, 2: np.uint8, 3: np.int16, 4: np.int32,
             5: np.float32, 6: np.float64, 7: np.uint8, 8: np.uint16,
             9: np.uint32, 10: np.int64, 11: np.uint64}
_NC_GLOBAL = -1


_lib.nc_strerror.restype = ctypes.c_char_p


def _check(status, what):
    if status != 0:
        raise RuntimeError(f"{what}: {_lib.nc_strerror(status).decode()}")


class NcFile:
    """Read-only access to variables and attributes, by group path."""

    def __init__(self, path):
        self.path = path
        ncid = ctypes.c_int()
        _check(_lib.nc_open(path.encode(), 0, ctypes.byref(ncid)),
               f"opening {path}")
        self.ncid = ncid.value

    def close(self):
        _lib.nc_close(self.ncid)

    def _group(self, parts):
        gid = self.ncid
        for name in parts:
            sub = ctypes.c_int()
            _check(_lib.nc_inq_grp_ncid(gid, name.encode(), ctypes.byref(sub)),
                   f"{self.path}: group {name}")
            gid = sub.value
        return gid

    def _var(self, path):
        parts = path.strip("/").split("/")
        gid = self._group(parts[:-1])
        vid = ctypes.c_int()
        status = _lib.nc_inq_varid(gid, parts[-1].encode(), ctypes.byref(vid))
        return gid, (vid.value if status == 0 else None)

    def has(self, path):
        try:
            return self._var(path)[1] is not None
        except RuntimeError:
            return False

    def read(self, path):
        """The variable's raw values (no packing applied)."""
        gid, vid = self._var(path)
        if vid is None:
            raise RuntimeError(f"{self.path}: no variable {path}")
        xtype = ctypes.c_int()
        ndims = ctypes.c_int()
        _check(_lib.nc_inq_vartype(gid, vid, ctypes.byref(xtype)), path)
        _check(_lib.nc_inq_varndims(gid, vid, ctypes.byref(ndims)), path)
        dimids = (ctypes.c_int * max(ndims.value, 1))()
        _check(_lib.nc_inq_vardimid(gid, vid, dimids), path)
        shape = []
        for ii in range(ndims.value):
            dlen = ctypes.c_size_t()
            _check(_lib.nc_inq_dimlen(gid, dimids[ii], ctypes.byref(dlen)), path)
            shape.append(dlen.value)
        arr = np.empty(shape, dtype=_NC_TYPES[xtype.value])
        _check(_lib.nc_get_var(gid, vid, arr.ctypes.data_as(ctypes.c_void_p)),
               f"{self.path}: reading {path}")
        return arr

    def att_double(self, path, name, default=None):
        gid, vid = self._var(path)
        val = ctypes.c_double()
        if _lib.nc_get_att_double(gid, vid, name.encode(), ctypes.byref(val)) != 0:
            return default
        return val.value

    def att_text(self, path, name, default=""):
        gid, vid = self._var(path)
        alen = ctypes.c_size_t()
        if _lib.nc_inq_attlen(gid, vid, name.encode(), ctypes.byref(alen)) != 0:
            return default
        buf = ctypes.create_string_buffer(alen.value + 1)
        if _lib.nc_get_att_text(gid, vid, name.encode(), buf) != 0:
            return default
        return buf.value.decode()


def read_field(nc, name):
    """A data field as float64 with NaN for missing, packing applied."""
    raw = nc.read(name)
    data = raw.astype(np.float64)
    bad = np.zeros(raw.shape, dtype=bool)
    for att in ("_FillValue", "missing_value"):
        val = nc.att_double(name, att)
        if val is not None:
            bad |= (raw == np.array(val).astype(raw.dtype))
    scale = nc.att_double(name, "scale_factor", 1.0)
    offset = nc.att_double(name, "add_offset", 0.0)
    data = data * scale + offset
    data[bad] = np.nan
    return data

# ---------------------------------------------------------------------
# the checks


MISSING = -999999.0


class Report:
    """Per column: number compared, max difference, number failing."""

    def __init__(self):
        self.cols = {}

    def add(self, name, expected, got, tol, where):
        ent = self.cols.setdefault(name, {"n": 0, "max": 0.0, "fail": 0,
                                          "first": None})
        ent["n"] += 1
        exp_missing = expected is None
        got_missing = abs(got - MISSING) < 0.5
        if exp_missing or got_missing:
            if exp_missing != got_missing:
                ent["fail"] += 1
                if ent["first"] is None:
                    ent["first"] = f"{where}: expected {expected}, got {got}"
            return
        diff = abs(expected - got)
        ent["max"] = max(ent["max"], diff)
        if diff > tol:
            ent["fail"] += 1
            if ent["first"] is None:
                ent["first"] = f"{where}: expected {expected:.6g}, got {got:.6g}"

    def print(self):
        ok = True
        for name, ent in self.cols.items():
            status = "OK" if ent["fail"] == 0 else "FAIL"
            ok = ok and ent["fail"] == 0
            print(f"  {name:32s} {status:4s} n {ent['n']:5d}"
                  f"  max diff {ent['max']:.3g}  failing {ent['fail']}")
            if ent["first"]:
                print(f"      first: {ent['first']}")
        return ok


def highest_crossing(temp, thr, zlev):
    """Per column (ny, nx): height of the highest crossing of thr, and
    a state: 1 found, 2 below grid, 3 above grid, 0 no data.

    Written as array operations on the whole grid, unlike TempGrid's
    column loop. Missing levels are filled from the nearest valid
    level above before the search, which is what skipping them in a
    top-down scan amounts to.
    """
    nz = temp.shape[0]
    valid = ~np.isnan(temp)
    anyvalid = valid.any(axis=0)

    # forward-fill missing levels from above (top down)
    tfill = temp.copy()
    for iz in range(nz - 2, -1, -1):
        hole = np.isnan(tfill[iz])
        tfill[iz][hole] = tfill[iz + 1][hole]

    warm = tfill >= thr                         # (nz, ny, nx), NaN -> False
    # highest warm level index, -1 if none
    rev = warm[::-1]
    has_warm = rev.any(axis=0)
    k_warm = np.where(has_warm, nz - 1 - rev.argmax(axis=0), -1)

    # top valid level per column
    rev_valid = valid[::-1]
    k_top = np.where(anyvalid, nz - 1 - rev_valid.argmax(axis=0), -1)

    state = np.zeros(temp.shape[1:], dtype=np.int8)
    height = np.full(temp.shape[1:], np.nan)
    state[anyvalid & ~has_warm] = 2
    above = anyvalid & has_warm & (k_warm >= k_top)
    state[above] = 3
    found = anyvalid & has_warm & (k_warm < k_top)
    state[found] = 1

    # the valid level above k_warm: the next level up whose value is
    # valid (the forward fill carries its value down)
    iy, ix = np.nonzero(found)
    kw = k_warm[iy, ix]
    k_above = kw + 1
    while True:
        need = ~valid[k_above, iy, ix]
        if not need.any():
            break
        k_above[need] += 1
    t_lo = temp[kw, iy, ix]
    t_hi = temp[k_above, iy, ix]
    z_lo = zlev[kw]
    z_hi = zlev[k_above]
    height[iy, ix] = z_lo + (t_lo - thr) / (t_lo - t_hi) * (z_hi - z_lo)
    return height, state


def check_temp(args, storms, report):

    div_temp = float(storms.read("storms/dp_params/divergence_level_temp_c"))
    thresholds = {"freezing": 0.0, "minus20": -20.0, "divergence": div_temp}

    scan_time = storms.read("scans/scan_time")
    gp_offset = storms.read("scans/scan_gprops_offset")
    nstorms = storms.read("scans/scan_nstorms")
    minz = storms.read("scans/grid_minz")
    dz = storms.read("scans/grid_dz")
    dx = storms.read("scans/grid_dx")
    dy = storms.read("scans/grid_dy")

    g = "storms/gprops/"
    gp = {name: storms.read(g + name) for name in (
        "runs_offset", "n_runs", "top", "base", "volume", "ht_of_dbz_max",
        "dp_freezing_level_ht", "dp_ht_minus20", "dp_divergence_level_ht",
        "dp_top_above_frz", "dp_base_below_frz", "dp_ht_of_dbz_max_above_frz",
        "dp_vol_frac_temp_above_0c", "dp_vol_frac_temp_below_0c",
        "dp_vol_frac_mixed_phase_layer", "dp_vol_frac_above_div_level",
        "dp_vol_frac_temp_missing", "dp_vol_above_frz",
        "dp_vol_mixed_phase_layer", "dp_temp_source")}
    run_ix = storms.read("storms/runs/run_ix")
    run_iy = storms.read("storms/runs/run_iy")
    run_iz = storms.read("storms/runs/run_iz")
    run_len = storms.read("storms/runs/run_len")

    first, last = 0, len(scan_time) - 1
    if args.scans:
        first, last = max(first, args.scans[0]), min(last, args.scans[1])

    nstorms_checked = 0
    for iscan in range(first, last + 1):

        tt = datetime.datetime.fromtimestamp(int(scan_time[iscan]),
                                             datetime.timezone.utc)
        path = os.path.join(args.input_dir, tt.strftime("%Y%m%d"),
                            tt.strftime("%Y%m%d_%H%M%S") + ".mdv.cf.nc")
        vol = NcFile(path)
        temp = read_field(vol, args.temp_field)[0]      # drop time
        zdim = vol.read("z0").astype(np.float64)
        units = vol.att_text(args.temp_field, "units")
        vol.close()
        if units in ("K", "degK", "deg_K", "Kelvin", "kelvin"):
            temp = temp - 273.15

        zlev = minz[iscan] + dz[iscan] * np.arange(temp.shape[0])
        if not np.allclose(zlev, zdim, atol=1e-3):
            raise RuntimeError(f"{path}: levels differ from the storm grid")

        levels = {key: highest_crossing(temp, thr, zlev)
                  for key, thr in thresholds.items()}
        cell_vol = dx[iscan] * dy[iscan] * dz[iscan]

        for js in range(int(nstorms[iscan])):
            ist = int(gp_offset[iscan]) + js
            where = f"scan {iscan} storm {js}"
            r0 = int(gp["runs_offset"][ist])
            r1 = r0 + int(gp["n_runs"][ist])
            if r1 == r0:
                raise RuntimeError(f"{where}: no runs stored"
                                   " (store_storm_runs FALSE?)")
            # every cell of the storm
            ix = np.concatenate([np.arange(run_ix[r], run_ix[r] + run_len[r])
                                 for r in range(r0, r1)])
            iy = np.repeat(run_iy[r0:r1], run_len[r0:r1])
            iz = np.repeat(run_iz[r0:r1], run_len[r0:r1])
            ncells = len(ix)

            # the runs must give the storm volume, or the indexes are
            # not what this check assumes
            report.add("(runs give gprops volume)", ncells * cell_vol,
                       float(gp["volume"][ist]), 1e-3 * gp["volume"][ist], where)

            report.add("dp_temp_source", 1.0,
                       float(gp["dp_temp_source"][ist]), 0.0, where)

            # levels: mean over the projected-area columns, kFound only
            cols = np.unique(iy.astype(np.int64) * temp.shape[2] + ix)
            cy, cx = np.divmod(cols, temp.shape[2])
            mean = {}
            for key, (height, state) in levels.items():
                sel = state[cy, cx] == 1
                mean[key] = float(height[cy, cx][sel].mean()) if sel.any() else None
            report.add("dp_freezing_level_ht", mean["freezing"],
                       float(gp["dp_freezing_level_ht"][ist]), 1e-3, where)
            report.add("dp_ht_minus20", mean["minus20"],
                       float(gp["dp_ht_minus20"][ist]), 1e-3, where)
            report.add("dp_divergence_level_ht", mean["divergence"],
                       float(gp["dp_divergence_level_ht"][ist]), 1e-3, where)

            frz = mean["freezing"]
            rel = (None, None, None) if frz is None else (
                float(gp["top"][ist]) - frz, frz - float(gp["base"][ist]),
                float(gp["ht_of_dbz_max"][ist]) - frz)
            report.add("dp_top_above_frz", rel[0],
                       float(gp["dp_top_above_frz"][ist]), 1e-3, where)
            report.add("dp_base_below_frz", rel[1],
                       float(gp["dp_base_below_frz"][ist]), 1e-3, where)
            report.add("dp_ht_of_dbz_max_above_frz", rel[2],
                       float(gp["dp_ht_of_dbz_max_above_frz"][ist]), 1e-3, where)

            # regions, by the cell height against its column's levels
            zc = zlev[iz]

            def at_or_above(key):
                height, state = levels[key]
                st = state[iy, ix]
                ht = np.where(st == 1, height[iy, ix], 0.0)
                return np.where(st == 2, True,
                                np.where(st == 3, False, zc >= ht)), st == 0

            cold, nodata = at_or_above("freezing")
            above_div, _ = at_or_above("divergence")
            n_missing = int(nodata.sum())
            n_warm = int((~nodata & ~cold).sum())
            n_cold = int((~nodata & cold).sum())
            n_above_div = int((~nodata & cold & above_div).sum())
            n_mixed = n_cold - n_above_div

            for name, count in (("dp_vol_frac_temp_above_0c", n_warm),
                                ("dp_vol_frac_temp_below_0c", n_cold),
                                ("dp_vol_frac_mixed_phase_layer", n_mixed),
                                ("dp_vol_frac_above_div_level", n_above_div),
                                ("dp_vol_frac_temp_missing", n_missing)):
                report.add(name, count / ncells, float(gp[name][ist]), 1e-5, where)
            report.add("dp_vol_above_frz", n_cold * cell_vol,
                       float(gp["dp_vol_above_frz"][ist]),
                       1e-4 * max(1.0, n_cold * cell_vol), where)
            report.add("dp_vol_mixed_phase_layer", n_mixed * cell_vol,
                       float(gp["dp_vol_mixed_phase_layer"][ist]),
                       1e-4 * max(1.0, n_mixed * cell_vol), where)
            nstorms_checked += 1

    print(f"dpcheck temp: {last - first + 1} scans, {nstorms_checked} storms,"
          f" divergence level {div_temp} C")


def main():
    parser = argparse.ArgumentParser(
        description="Check TitanDP enhanced storm properties against an"
        " independent calculation from the input volumes.")
    parser.add_argument("-scans", nargs=2, type=int, metavar=("FIRST", "LAST"),
                        help="scan range (indexes in the storms file)")
    parser.add_argument("-temp_field", default="TEMP",
                        help="temperature field in the input volumes")
    parser.add_argument("input_dir", help="input volumes, in YYYYMMDD dirs")
    parser.add_argument("storms_file", help="TitanDP YYYYMMDD.storms.nc")
    args = parser.parse_args()

    storms = NcFile(args.storms_file)
    report = Report()
    ran = False
    if storms.has("storms/dp_params/compute_temp_props") and \
       int(storms.read("storms/dp_params/compute_temp_props")) == 1:
        check_temp(args, storms, report)
        ran = True
    storms.close()

    if not ran:
        print("dpcheck: no checked property group is on in this file")
        return 1
    ok = report.print()
    print("dpcheck: OK" if ok else "dpcheck: FAIL")
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
