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
#   temp     (S3a, compute_temp_props) the freezing level, -20 C and
#            divergence level heights (highest crossing per column,
#            mean over the storm's projected-area columns), the heights
#            relative to the freezing level, and the volume fractions
#            and volumes in the temperature regions.
#   precip   (S4, when dp_params has dp_precip_flux_source)
#            dp_precip_flux, dp_precip_rate_mean and dp_precip_rate_max
#            over the projected-area columns, from the 2-D QPE or the
#            3-D rate on the plane precip_computation_mode chooses.
#   terrain  (S4, compute_terrain_props) the terrain height under the
#            storm, base and top above it, the lowest beam height, and
#            the coverage and blocked volume fractions.
#   pid      (S5a, compute_pid_props) the weather, non-weather and
#            missing fractions, the group fractions, the per-class
#            fractions (pid_vol_frac), the graupel and hail volume
#            between the freezing and divergence levels, and the hail
#            top, from the class table in dp_params.
#   echo     (S5b, compute_echo_type_props) the convective,
#            stratiform and missing volume fractions, the fraction in
#            each echo type (echo_type_vol_frac), and the same for the
#            projected area, each grid column taking the largest echo
#            type code among the storm's cells in it, from the type
#            table in dp_params.
#   columns  (S6a, compute_zdr_kdp_columns) the ZDR and KDP columns:
#            the storm's cells at or above the threshold with the
#            temperature below the limit, clumped run by run with the
#            ClumpingMgr overlap rule (written anew here); the number
#            of clumps of the minimum volume, and the volume, top, max
#            and depth above the freezing level of the largest.
#   layers   (S6b, compute_layer_props) the layers table's extension
#            columns: temp_mean, the PID and echo type fractions of the
#            layer volume, the dominant PID class, its fraction and the
#            dominant PID group (pid_dominant, pid_dominant_frac,
#            pid_dominant_group, when the file has them), and zdr_mean,
#            kdp_mean, for the groups that are on.
#   hist     (S6c, compute_histograms) the fraction of the storm
#            volume in each bin of each histogram (bins from dp_params,
#            first and last open-ended) and the missing fraction.
#   stats    (S6d, compute_storm_stats) each field statistic column
#            listed in dp_params, over the cells in its region (by the
#            temperature, or the echo type); the percentiles by nearest
#            rank, as TitanDP computes them.
#   winds    (S3b, store_model_winds) at the grid column nearest the
#            projected-area centroid: the steering-layer mean wind, the
#            shear (with the terrain: from the lowest valid level at or
#            above it to shear_layer_depth_km above it; without: from
#            the lowest valid level to that depth above it), the
#            terrain height and shear base, and the U and V profiles.
#
# Assumptions, checked where they can be: the storms were written with
# store_storm_runs TRUE; the grid is flat (equal cell volumes and
# areas), with the input levels equal to the storm grid's; the input
# volume of a scan is named YYYYMMDD_HHMMSS.mdv.cf.nc after its scan
# time, under input_dir/YYYYMMDD; the temperature is the 3-D field in
# the input volume; the field names are those dp_params records.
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

    def read_string(self, path):
        """A scalar NetCDF-4 string variable."""
        gid, vid = self._var(path)
        if vid is None:
            raise RuntimeError(f"{self.path}: no variable {path}")
        ptr = ctypes.c_char_p()
        _check(_lib.nc_get_var_string(gid, vid, ctypes.byref(ptr)),
               f"{self.path}: reading {path}")
        val = ptr.value.decode()
        _lib.nc_free_string(ctypes.c_size_t(1), ctypes.byref(ptr))
        return val

    def read_strings(self, path):
        """A NetCDF-4 string variable, scalar or 1-D, as a list."""
        gid, vid = self._var(path)
        if vid is None:
            raise RuntimeError(f"{self.path}: no variable {path}")
        ndims = ctypes.c_int()
        _check(_lib.nc_inq_varndims(gid, vid, ctypes.byref(ndims)), path)
        n = 1
        if ndims.value > 0:
            dimids = (ctypes.c_int * ndims.value)()
            _check(_lib.nc_inq_vardimid(gid, vid, dimids), path)
            for d in dimids:
                ln = ctypes.c_size_t()
                _check(_lib.nc_inq_dimlen(gid, d, ctypes.byref(ln)), path)
                n *= ln.value
        ptrs = (ctypes.c_char_p * n)()
        _check(_lib.nc_get_var_string(gid, vid, ptrs), f"{self.path}: reading {path}")
        vals = [p.decode() for p in ptrs]
        _lib.nc_free_string(ctypes.c_size_t(n), ptrs)
        return vals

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


def read_field_mdvx(nc, name):
    """A data field as TitanDP holds it: float32 values (returned as
    float64, NaN for missing), unpacked with Mdvx's own arithmetic and
    zero snap. Ncf2MdvField stores a packed int16 (int8) variable as
    ui16 = raw + 32768 (ui08 = raw + 128) with
    bias = add_offset - 32768 * scale_factor (128), computed in double
    and stored as fl32. MdvxField::_int16_to_float32 (_int8_to_float32)
    then computes ui * scale + bias in float32 and sets a value within
    0.05 of a packing step of 0 to 0, unless min_value == max_value.
    Unpacking as raw * scale + offset instead differs by a few parts in
    a million, which decides the snap when a packed zero lies close to
    the 0.05-step threshold."""
    raw = nc.read(name)
    if raw.dtype not in (np.int16, np.int8) or nc.att_double(name, "scale_factor") is None:
        return read_field(nc, name).astype(np.float32).astype(np.float64)
    bad = np.zeros(raw.shape, dtype=bool)
    for att in ("_FillValue", "missing_value"):
        val = nc.att_double(name, att)
        if val is not None:
            bad |= (raw == np.array(val).astype(raw.dtype))
    shift = 32768 if raw.dtype == np.int16 else 128
    scale_d = float(np.float32(nc.att_double(name, "scale_factor")))
    offset_d = float(np.float32(nc.att_double(name, "add_offset", 0.0)))
    scale = np.float32(scale_d)
    bias = np.float32(offset_d - shift * scale_d)
    ui = (raw.astype(np.int32) + shift).astype(np.float32)
    data = (ui * scale).astype(np.float32) + bias
    data = data.astype(np.float32).astype(np.float64)
    vmin = nc.att_double(name, "min_value")
    vmax = nc.att_double(name, "max_value")
    if vmin is None or vmax is None or vmin != vmax:
        data[np.abs(data) < abs(float(scale) * 0.05)] = 0.0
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


class Scan:
    """One scan: its input volume (open), level heights (km), cell
    volume and area, and its storms."""


class Storm:
    """One storm: its gprops index, a label, and its cells and
    projected-area columns as index arrays."""


def iter_scans(args, storms, report):
    """Yield a Scan per scan in the range, with its storms' cells from
    the stored runs. The volume is closed when the next scan starts."""

    scan_time = storms.read("scans/scan_time")
    gp_offset = storms.read("scans/scan_gprops_offset")
    nstorms = storms.read("scans/scan_nstorms")
    minz = storms.read("scans/grid_minz")
    dz = storms.read("scans/grid_dz")
    dx = storms.read("scans/grid_dx")
    dy = storms.read("scans/grid_dy")
    nx = storms.read("scans/grid_nx")
    nz = storms.read("scans/grid_nz")

    runs_offset = storms.read("storms/gprops/runs_offset")
    n_runs = storms.read("storms/gprops/n_runs")
    volume = storms.read("storms/gprops/volume")
    run_ix = storms.read("storms/runs/run_ix")
    run_iy = storms.read("storms/runs/run_iy")
    run_iz = storms.read("storms/runs/run_iz")
    run_len = storms.read("storms/runs/run_len")

    first, last = 0, len(scan_time) - 1
    if args.scans:
        first, last = max(first, args.scans[0]), min(last, args.scans[1])

    for iscan in range(first, last + 1):

        tt = datetime.datetime.fromtimestamp(int(scan_time[iscan]),
                                             datetime.timezone.utc)
        path = os.path.join(args.input_dir, tt.strftime("%Y%m%d"),
                            tt.strftime("%Y%m%d_%H%M%S") + ".mdv.cf.nc")
        sc = Scan()
        sc.iscan = iscan
        sc.path = path
        sc.vol = NcFile(path)
        sc.minz = float(minz[iscan])
        sc.dz = float(dz[iscan])
        sc.nz = int(nz[iscan])
        sc.zlev = sc.minz + sc.dz * np.arange(sc.nz)
        zdim = sc.vol.read("z0").astype(np.float64)
        if not np.allclose(sc.zlev, zdim, atol=1e-3):
            raise RuntimeError(f"{path}: levels differ from the storm grid")
        sc.minx = float(storms.read("scans/grid_minx")[iscan])
        sc.miny = float(storms.read("scans/grid_miny")[iscan])
        sc.dx = float(dx[iscan])
        sc.dy = float(dy[iscan])
        sc.cell_area = float(dx[iscan] * dy[iscan])
        sc.cell_vol = sc.cell_area * sc.dz
        ncol = int(nx[iscan])

        sc.storms = []
        for js in range(int(nstorms[iscan])):
            st = Storm()
            st.ist = int(gp_offset[iscan]) + js
            st.where = f"scan {iscan} storm {js}"
            r0 = int(runs_offset[st.ist])
            r1 = r0 + int(n_runs[st.ist])
            if r1 == r0:
                raise RuntimeError(f"{st.where}: no runs stored"
                                   " (store_storm_runs FALSE?)")
            # every cell of the storm
            st.ix = np.concatenate([np.arange(run_ix[r], run_ix[r] + run_len[r])
                                    for r in range(r0, r1)])
            st.iy = np.repeat(run_iy[r0:r1], run_len[r0:r1])
            st.iz = np.repeat(run_iz[r0:r1], run_len[r0:r1])
            st.ncells = len(st.ix)
            cols = np.unique(st.iy.astype(np.int64) * ncol + st.ix)
            st.cy, st.cx = np.divmod(cols, ncol)

            # the runs must give the storm volume, or the indexes are
            # not what this check assumes
            report.add("(runs give gprops volume)", st.ncells * sc.cell_vol,
                       float(volume[st.ist]), 1e-3 * volume[st.ist], st.where)
            sc.storms.append(st)

        yield sc
        sc.vol.close()


def gprops(storms, names):
    return {name: storms.read("storms/gprops/" + name) for name in names}


def dp_param(storms, name, default=None):
    path = "storms/dp_params/" + name
    if not storms.has(path):
        return default
    gid, vid = storms._var(path)
    xtype = ctypes.c_int()
    _check(_lib.nc_inq_vartype(gid, vid, ctypes.byref(xtype)), path)
    if xtype.value == 12:                       # NC_STRING
        return storms.read_string(path)
    return storms.read(path)[()]


class TempCheck:

    def __init__(self, args, storms):
        self.args = args
        self.div_temp = float(dp_param(storms, "divergence_level_temp_c"))
        self.thresholds = {"freezing": 0.0, "minus20": -20.0,
                           "divergence": self.div_temp}
        self.gp = gprops(storms, (
            "top", "base", "ht_of_dbz_max",
            "dp_freezing_level_ht", "dp_ht_minus20", "dp_divergence_level_ht",
            "dp_top_above_frz", "dp_base_below_frz",
            "dp_ht_of_dbz_max_above_frz",
            "dp_vol_frac_temp_above_0c", "dp_vol_frac_temp_below_0c",
            "dp_vol_frac_mixed_phase_layer", "dp_vol_frac_above_div_level",
            "dp_vol_frac_temp_missing", "dp_vol_above_frz",
            "dp_vol_mixed_phase_layer", "dp_temp_source"))
        self.nstorms = 0

    def scan(self, sc, report):

        gp = self.gp
        temp = read_field(sc.vol, self.args.temp_field)[0]      # drop time
        units = sc.vol.att_text(self.args.temp_field, "units")
        if units in ("K", "degK", "deg_K", "Kelvin", "kelvin"):
            temp = temp - 273.15
        levels = {key: highest_crossing(temp, thr, sc.zlev)
                  for key, thr in self.thresholds.items()}

        for st in sc.storms:
            ist, where = st.ist, st.where
            report.add("dp_temp_source", 1.0,
                       float(gp["dp_temp_source"][ist]), 0.0, where)

            # levels: mean over the projected-area columns, kFound only
            mean = {}
            for key, (height, state) in levels.items():
                sel = state[st.cy, st.cx] == 1
                mean[key] = (float(height[st.cy, st.cx][sel].mean())
                             if sel.any() else None)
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
            iy, ix = st.iy, st.ix
            zc = sc.zlev[st.iz]

            def at_or_above(key):
                height, state = levels[key]
                stt = state[iy, ix]
                ht = np.where(stt == 1, height[iy, ix], 0.0)
                return np.where(stt == 2, True,
                                np.where(stt == 3, False, zc >= ht)), stt == 0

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
                report.add(name, count / st.ncells, float(gp[name][ist]),
                           1e-5, where)
            report.add("dp_vol_above_frz", n_cold * sc.cell_vol,
                       float(gp["dp_vol_above_frz"][ist]),
                       1e-4 * max(1.0, n_cold * sc.cell_vol), where)
            report.add("dp_vol_mixed_phase_layer", n_mixed * sc.cell_vol,
                       float(gp["dp_vol_mixed_phase_layer"][ist]),
                       1e-4 * max(1.0, n_mixed * sc.cell_vol), where)
            self.nstorms += 1

    def summary(self):
        return f"temp: {self.nstorms} storms, divergence level {self.div_temp} C"


RATE_UNITS = ("mm/hr", "mm/h", "mm hr-1", "mm h-1", "mm/hour")


def layer_index(ht, minz, dz, nz):
    """InputMdv's height to layer: nearest level, clamped to the grid."""
    return min(max(int((ht - minz) / dz + 0.5), 0), nz - 1)


class PrecipCheck:

    def __init__(self, args, storms):
        self.source = dp_param(storms, "dp_precip_flux_source")
        self.is3d = self.source == "3D_RATE"
        self.field = dp_param(storms, "field_precip_rate_3d" if self.is3d
                              else "field_qpe_2d")
        self.mode = int(storms.read("storms/precip_computation_mode")[()])
        self.plane_ht = float(storms.read("storms/precip_plane_ht")[()])
        self.base_threshold = float(storms.read("storms/base_threshold")[()])
        self.min_ht = dp_param(storms, "precip_min_ht", args.precip_min_ht)
        self.max_ht = dp_param(storms, "precip_max_ht", args.precip_max_ht)
        self.gp = gprops(storms, ("dp_precip_flux", "dp_precip_rate_mean",
                                  "dp_precip_rate_max"))
        self.nstorms = 0

    def column_rates(self, sc):
        """Per column (ny, nx): the rate in mm/hr, NaN if missing."""
        units = sc.vol.att_text(self.field, "units")
        if units not in RATE_UNITS:
            raise RuntimeError(f"{sc.path}: {self.field} units '{units}'"
                               " are not a rate")
        rate = read_field(sc.vol, self.field)[0]
        # The packed zero: with a packed field, the nearest packed value
        # to 0 decodes here to a little above 0 (5.9e-6 mm/hr for the
        # KFTG QPE_HYBRID), but TitanDP's read (Mdvx) gives 0 for it.
        # Summed over hundreds of columns of light rain, that shifts a
        # small storm's flux by a few parts in 10000, so take a value
        # within half a packing step of 0 as 0.
        half_step = 0.5 * sc.vol.att_double(self.field, "scale_factor", 0.0)
        rate[np.abs(rate) < half_step] = 0.0
        if not self.is3d:
            return rate[0]
        if self.mode in (0, 3):     # column max, lowest available
            k0 = layer_index(self.min_ht, sc.minz, sc.dz, sc.nz)
            k1 = layer_index(self.max_ht, sc.minz, sc.dz, sc.nz)
            sub = rate[k0:k1 + 1]
            valid = ~np.isnan(sub)
            if self.mode == 0:
                out = np.where(valid, sub, -np.inf).max(axis=0)
            else:
                first = valid.argmax(axis=0)
                out = np.take_along_axis(sub, first[None], axis=0)[0]
            out[~valid.any(axis=0)] = np.nan
            return out
        # specified ht, or lowest valid ht (the base_threshold layer)
        ht = self.plane_ht if self.mode == 1 else self.base_threshold
        return rate[layer_index(ht, sc.minz, sc.dz, sc.nz)]

    def scan(self, sc, report):
        gp = self.gp
        rates = self.column_rates(sc)
        for st in sc.storms:
            vals = rates[st.cy, st.cx]
            vals = vals[~np.isnan(vals)]
            if vals.size:
                flux = vals.sum() * sc.cell_area / 3.6
                exp = (flux, float(vals.mean()), float(vals.max()))
            else:
                flux = 0.0
                exp = (None, None, None)
            report.add("dp_precip_flux", exp[0],
                       float(gp["dp_precip_flux"][st.ist]),
                       1e-4 * max(1.0, flux), st.where)
            report.add("dp_precip_rate_mean", exp[1],
                       float(gp["dp_precip_rate_mean"][st.ist]), 1e-3, st.where)
            report.add("dp_precip_rate_max", exp[2],
                       float(gp["dp_precip_rate_max"][st.ist]), 1e-3, st.where)
            self.nstorms += 1

    def summary(self):
        extra = ""
        if self.is3d:
            extra = (f", mode {self.mode}, layers {self.min_ht}-{self.max_ht} km,"
                     f" plane {self.plane_ht} km")
        return (f"precip: {self.nstorms} storms, source {self.source}"
                f" ({self.field}){extra}")


class TerrainCheck:

    def __init__(self, args, storms):
        self.threshold = float(dp_param(storms, "blockage_extinction_threshold"))
        self.fields = {key: dp_param(storms, "field_" + key) for key in
                       ("terrain_ht", "coverage", "beam_ht", "extinction")}
        self.gp = gprops(storms, (
            "top", "base", "dp_terrain_ht_mean", "dp_base_agl", "dp_top_agl",
            "dp_coverage_frac", "dp_lowest_beam_ht_mean", "dp_blocked_frac"))
        self.nstorms = 0

    def height_km(self, sc, key):
        name = self.fields[key]
        units = sc.vol.att_text(name, "units")
        scale = {"km": 1.0, "m": 0.001}.get(units)
        if scale is None:
            raise RuntimeError(f"{sc.path}: {name} units '{units}'")
        return read_field(sc.vol, name)[0] * scale

    def scan(self, sc, report):
        gp = self.gp
        terrain = self.height_km(sc, "terrain_ht")[0]
        beam = self.height_km(sc, "beam_ht")
        # lowest valid beam height per column, at any level
        lowest = np.where(np.isnan(beam), np.inf, beam).min(axis=0)
        lowest[np.isinf(lowest)] = np.nan
        cov = read_field(sc.vol, self.fields["coverage"])[0]
        ext = read_field(sc.vol, self.fields["extinction"])[0]

        for st in sc.storms:
            ist, where = st.ist, st.where
            ter = terrain[st.cy, st.cx]
            ter = ter[~np.isnan(ter)]
            tmean = float(ter.mean()) if ter.size else None
            report.add("dp_terrain_ht_mean", tmean,
                       float(gp["dp_terrain_ht_mean"][ist]), 1e-4, where)
            report.add("dp_base_agl",
                       None if tmean is None else float(gp["base"][ist]) - tmean,
                       float(gp["dp_base_agl"][ist]), 1e-4, where)
            report.add("dp_top_agl",
                       None if tmean is None else float(gp["top"][ist]) - tmean,
                       float(gp["dp_top_agl"][ist]), 1e-4, where)

            low = lowest[st.cy, st.cx]
            low = low[~np.isnan(low)]
            report.add("dp_lowest_beam_ht_mean",
                       float(low.mean()) if low.size else None,
                       float(gp["dp_lowest_beam_ht_mean"][ist]), 1e-4, where)

            cv = cov[st.iz, st.iy, st.ix]
            covered = int(((~np.isnan(cv)) & (cv != 0)).sum())
            report.add("dp_coverage_frac", covered / st.ncells,
                       float(gp["dp_coverage_frac"][ist]), 1e-5, where)
            ex = ext[st.iz, st.iy, st.ix]
            blocked = int((ex > self.threshold).sum())     # NaN -> False
            report.add("dp_blocked_frac", blocked / st.ncells,
                       float(gp["dp_blocked_frac"][ist]), 1e-5, where)
            self.nstorms += 1

    def summary(self):
        return (f"terrain: {self.nstorms} storms, blockage threshold"
                f" {self.threshold}")


class WindCheck:

    def __init__(self, args, storms):
        self.u_field = dp_param(storms, "field_model_u")
        self.v_field = dp_param(storms, "field_model_v")
        self.min_ht = float(dp_param(storms, "model_winds_min_altitude_km"))
        self.max_ht = float(dp_param(storms, "model_winds_max_altitude_km"))
        self.depth = float(dp_param(storms, "shear_layer_depth_km"))
        self.terrain_field = dp_param(storms, "field_terrain_ht")
        self.gp = gprops(storms, (
            "proj_area_centroid_x", "proj_area_centroid_y",
            "dp_model_u_mean", "dp_model_v_mean",
            "dp_shear_0_6km_u", "dp_shear_0_6km_v",
            "dp_model_wind_terrain_ht", "dp_shear_base_ht",
            "model_u_profile", "model_v_profile"))
        self.nstorms = 0

    def scan(self, sc, report):
        gp = self.gp
        u = read_field(sc.vol, self.u_field)[0]
        v = read_field(sc.vol, self.v_field)[0]
        nz, ny, nx = u.shape
        zz = sc.zlev
        terrain = None
        if self.terrain_field is not None:
            units = sc.vol.att_text(self.terrain_field, "units")
            scale = {"km": 1.0, "m": 0.001}[units]
            terrain = read_field(sc.vol, self.terrain_field)[0, 0] * scale
        in_layer = (zz >= self.min_ht) & (zz <= self.max_ht)
        if not in_layer.any():
            mid = 0.5 * (self.min_ht + self.max_ht)
            in_layer[np.argmin(np.abs(zz - mid))] = True

        for st in sc.storms:
            ist, where = st.ist, st.where
            ix = int(np.floor((gp["proj_area_centroid_x"][ist] - sc.minx) / sc.dx + 0.5))
            iy = int(np.floor((gp["proj_area_centroid_y"][ist] - sc.miny) / sc.dy + 0.5))
            exp = {"u": None, "v": None, "su": None, "sv": None,
                   "ter": None, "base": None}
            prof_u = np.full(nz, np.nan)
            prof_v = np.full(nz, np.nan)
            if 0 <= ix < nx and 0 <= iy < ny:
                cu, cv = u[:, iy, ix], v[:, iy, ix]
                ok = ~np.isnan(cu) & ~np.isnan(cv)
                prof_u[ok], prof_v[ok] = cu[ok], cv[ok]
                sel = in_layer & ok
                if sel.any():
                    exp["u"], exp["v"] = float(cu[sel].mean()), float(cv[sel].mean())
                ter = None
                if terrain is not None and not np.isnan(terrain[iy, ix]):
                    ter = float(terrain[iy, ix])
                exp["ter"] = ter
                above = ok if ter is None else ok & (zz >= ter)
                if above.any():
                    kb = int(np.argmax(above))
                    exp["base"] = float(zz[kb])
                    # interpolate over the valid levels from the base up
                    sel = ok & (np.arange(nz) >= kb)
                    zv, uv, vv = zz[sel], cu[sel], cv[sel]
                    top = (zv[0] if ter is None else ter) + self.depth
                    if zv[0] <= top <= zv[-1] + 1e-6:
                        exp["su"] = float(np.interp(top, zv, uv) - uv[0])
                        exp["sv"] = float(np.interp(top, zv, vv) - vv[0])
            for key, name in (("u", "dp_model_u_mean"), ("v", "dp_model_v_mean"),
                              ("su", "dp_shear_0_6km_u"),
                              ("sv", "dp_shear_0_6km_v"),
                              ("ter", "dp_model_wind_terrain_ht"),
                              ("base", "dp_shear_base_ht")):
                report.add(name, exp[key], float(gp[name][ist]), 1e-4, where)
            for prof, name in ((prof_u, "model_u_profile"),
                               (prof_v, "model_v_profile")):
                got = gp[name][ist]
                if len(got) != nz:
                    raise RuntimeError(f"{where}: {name} has {len(got)} levels,"
                                       f" the grid {nz}")
                for kk in range(nz):
                    report.add(name, None if np.isnan(prof[kk]) else float(prof[kk]),
                               float(got[kk]), 1e-5, where)
            self.nstorms += 1

    def summary(self):
        return (f"winds: {self.nstorms} storms, steering layer {self.min_ht}"
                f"-{self.max_ht} km, shear depth {self.depth} km, terrain"
                f" {self.terrain_field or 'not used'}")


class PidCheck:

    GROUPS = ("liquid", "ice", "mixed", "graupel", "hail")

    def __init__(self, args, storms):
        self.args = args
        self.field = dp_param(storms, "field_pid")
        self.div_temp = float(dp_param(storms, "divergence_level_temp_c"))
        codes = dp_param(storms, "pid_class_code")
        self.codes = [] if codes is None else [int(c) for c in np.atleast_1d(codes)]
        self.flags = {g: np.atleast_1d(dp_param(storms, "pid_class_is_" + g)).astype(bool)
                      if self.codes else np.zeros(0, bool) for g in self.GROUPS}
        self.gp = gprops(storms, (
            "pid_vol_frac", "dp_graupel_hail_vol_mixed_phase", "dp_hail_top_ht",
            "dp_pid_weather_frac", "dp_pid_nonweather_frac", "dp_pid_missing_frac") +
            tuple("dp_pid_vol_frac_" + g for g in self.GROUPS))
        self.nstorms = 0

    def scan(self, sc, report):
        gp = self.gp
        pid = read_field(sc.vol, self.field)[0]
        temp = read_field(sc.vol, self.args.temp_field)[0]
        if sc.vol.att_text(self.args.temp_field, "units") in ("K", "degK", "deg_K", "Kelvin", "kelvin"):
            temp = temp - 273.15
        frz_h, frz_s = highest_crossing(temp, 0.0, sc.zlev)
        div_h, div_s = highest_crossing(temp, self.div_temp, sc.zlev)
        ncls = len(self.codes)
        lookup = {c: i for i, c in enumerate(self.codes)}

        for st in sc.storms:
            ist, where = st.ist, st.where
            vals = pid[st.iz, st.iy, st.ix]
            missing = np.isnan(vals) | (np.rint(np.nan_to_num(vals)) == 0)
            code = np.rint(np.nan_to_num(vals)).astype(int)
            cls = np.array([lookup.get(c, -1) for c in code])
            cls[missing] = -2
            n = st.ncells
            n_class = np.array([(cls == i).sum() for i in range(ncls)], float)
            report.add("dp_pid_weather_frac", n_class.sum() / n,
                       float(gp["dp_pid_weather_frac"][ist]), 1e-5, where)
            report.add("dp_pid_nonweather_frac", float((cls == -1).sum()) / n,
                       float(gp["dp_pid_nonweather_frac"][ist]), 1e-5, where)
            report.add("dp_pid_missing_frac", float(missing.sum()) / n,
                       float(gp["dp_pid_missing_frac"][ist]), 1e-5, where)
            for g in self.GROUPS:
                exp = float(n_class[self.flags[g]].sum()) / n if ncls else 0.0
                report.add("dp_pid_vol_frac_" + g, exp,
                           float(gp["dp_pid_vol_frac_" + g][ist]), 1e-5, where)
            if ncls:
                got = gp["pid_vol_frac"][ist]
                for i in range(ncls):
                    report.add("pid_vol_frac", n_class[i] / n, float(got[i]), 1e-5, where)

            # graupel and hail between the freezing and divergence levels
            gh_cls = np.zeros(ncls, bool) if not ncls else (self.flags["graupel"] | self.flags["hail"])
            is_gh = np.array([c >= 0 and gh_cls[c] for c in cls], bool)
            zc = sc.zlev[st.iz]

            def at_or_above(h, s):
                stt = s[st.iy, st.ix]
                ht = np.where(stt == 1, h[st.iy, st.ix], 0.0)
                return np.where(stt == 2, True, np.where(stt == 3, False, zc >= ht)), stt == 0

            cold, nodata = at_or_above(frz_h, frz_s)
            above_div, _ = at_or_above(div_h, div_s)
            n_gh = int((is_gh & ~nodata & cold & ~above_div).sum())
            report.add("dp_graupel_hail_vol_mixed_phase", n_gh * sc.cell_vol,
                       float(gp["dp_graupel_hail_vol_mixed_phase"][ist]),
                       1e-4 * max(1.0, n_gh * sc.cell_vol), where)

            hail_cls = self.flags["hail"] if ncls else np.zeros(0, bool)
            is_hail = np.array([c >= 0 and hail_cls[c] for c in cls], bool)
            exp_top = float(zc[is_hail].max()) if is_hail.any() else None
            report.add("dp_hail_top_ht", exp_top, float(gp["dp_hail_top_ht"][ist]), 1e-4, where)
            self.nstorms += 1

    def summary(self):
        return (f"pid: {self.nstorms} storms, {len(self.codes)} weather classes"
                f" ({self.field}), divergence level {self.div_temp} C")


class EchoTypes:
    """The echo type table from dp_params, and the type of each cell:
    the index in the table, -1 for a code not in it, -2 for no type
    (no value, or code 0)."""

    def __init__(self, storms):
        self.field = dp_param(storms, "field_echo_type_3d")
        codes = dp_param(storms, "echo_type_code")
        self.codes = [] if codes is None else [int(c) for c in np.atleast_1d(codes)]
        n = len(self.codes)
        self.conv = (np.atleast_1d(dp_param(storms, "echo_type_is_convective")).astype(bool)
                     if n else np.zeros(0, bool))
        self.strat = (np.atleast_1d(dp_param(storms, "echo_type_is_stratiform")).astype(bool)
                      if n else np.zeros(0, bool))
        self.lookup = np.full(256, -1, int)
        for i, c in enumerate(self.codes):
            self.lookup[c] = i

    def classify(self, vals):
        """(type index per cell, code per cell, no-type mask)"""
        code = np.rint(np.nan_to_num(vals)).astype(int)
        missing = np.isnan(vals) | (code == 0)
        idx = np.where((code > 0) & (code < 256), self.lookup[np.clip(code, 0, 255)], -1)
        idx[missing] = -2
        return idx, code, missing

    def is_conv(self, idx):
        return np.array([i >= 0 and self.conv[i] for i in idx], bool)

    def is_strat(self, idx):
        return np.array([i >= 0 and self.strat[i] for i in idx], bool)


class EchoCheck:
    """Echo type (S5b, compute_echo_type_props): fractions of the storm
    volume, and of the projected area with one type per grid column,
    the largest code among the storm's cells in it."""

    def __init__(self, args, storms):
        self.types = EchoTypes(storms)
        self.names1 = ("convective_vol_frac", "stratiform_vol_frac",
                       "echo_type_missing_frac", "convective_area_frac",
                       "stratiform_area_frac", "echo_type_missing_area_frac")
        # in gprops.dp, so with the prefix dp_
        names = tuple("dp_" + k for k in self.names1)
        if self.types.codes:
            names += ("echo_type_vol_frac", "echo_type_area_frac")
        self.gp = gprops(storms, names)
        self.nstorms = 0

    def scan(self, sc, report):
        tp = self.types
        echo = read_field(sc.vol, tp.field)[0]
        nt = len(tp.codes)
        for st in sc.storms:
            ist, where = st.ist, st.where
            idx, code, missing = tp.classify(echo[st.iz, st.iy, st.ix])
            n = st.ncells
            n_type = np.array([(idx == i).sum() for i in range(nt)], float)
            exp = {"convective_vol_frac": n_type[tp.conv].sum() / n if nt else 0.0,
                   "stratiform_vol_frac": n_type[tp.strat].sum() / n if nt else 0.0,
                   "echo_type_missing_frac": float(missing.sum()) / n}

            # the largest code per grid column, over the cells with a type
            ncols = len(st.cx)
            col_of_cell = np.searchsorted(st.cy * 1000003 + st.cx,
                                          st.iy.astype(np.int64) * 1000003 + st.ix)
            colmax = np.zeros(ncols, int)
            np.maximum.at(colmax, col_of_cell[~missing], code[~missing])
            cidx = np.where(colmax > 0, tp.lookup[np.clip(colmax, 0, 255)], -2)
            cidx[(colmax >= 256)] = -1
            a_type = np.array([(cidx == i).sum() for i in range(nt)], float)
            exp["convective_area_frac"] = a_type[tp.conv].sum() / ncols if nt else 0.0
            exp["stratiform_area_frac"] = a_type[tp.strat].sum() / ncols if nt else 0.0
            exp["echo_type_missing_area_frac"] = float((cidx == -2).sum()) / ncols
            for k in self.names1:
                report.add("dp_" + k, exp[k], float(self.gp["dp_" + k][ist]), 1e-5, where)
            if nt:
                gv = self.gp["echo_type_vol_frac"][ist]
                ga = self.gp["echo_type_area_frac"][ist]
                for i in range(nt):
                    report.add("echo_type_vol_frac", n_type[i] / n, float(gv[i]), 1e-5, where)
                    report.add("echo_type_area_frac", a_type[i] / ncols, float(ga[i]), 1e-5, where)
            self.nstorms += 1

    def summary(self):
        return (f"echo: {self.nstorms} storms, {len(self.types.codes)} echo types"
                f" ({self.types.field})")


def clump_runs(cand, min_overlap):
    """Label the candidate cells (bool, nz x ny x nx) into clumps, as
    ClumpingMgr::performClumping does: runs along x join if they are in
    adjacent rows of a plane, or the same row of adjacent planes, and
    overlap as EG_overlap decides. Written run by run with a union-find,
    not from the C code. Returns the runs as (iz, iy, x0, x1) and a
    clump label per run (0 to n-1)."""
    nz, ny, nx = cand.shape
    runs = []
    row_runs = {}
    padded = np.zeros((nz, ny, nx + 2), dtype=np.int8)
    padded[:, :, 1:-1] = cand
    edges = np.diff(padded, axis=2)
    for iz, iy in zip(*np.nonzero(cand.any(axis=2))):
        starts = np.nonzero(edges[iz, iy] == 1)[0]
        ends = np.nonzero(edges[iz, iy] == -1)[0] - 1
        idx = []
        for x0, x1 in zip(starts, ends):
            idx.append(len(runs))
            runs.append((int(iz), int(iy), int(x0), int(x1)))
        row_runs[(int(iz), int(iy))] = idx

    parent = list(range(len(runs)))

    def find(a):
        while parent[a] != a:
            parent[a] = parent[parent[a]]
            a = parent[a]
        return a

    delta = 1 - min_overlap

    def overlap(a, b):
        _, _, ab, ae = runs[a]
        _, _, bb, be = runs[b]
        if ab < bb:
            return ae >= bb - delta
        return be >= ab - delta

    for (iz, iy), idx in row_runs.items():
        for other in ((iz, iy + 1), (iz + 1, iy)):
            for a in idx:
                for b in row_runs.get(other, ()):
                    if overlap(a, b):
                        ra, rb = find(a), find(b)
                        if ra != rb:
                            parent[ra] = rb

    roots = {}
    labels = [roots.setdefault(find(i), len(roots)) for i in range(len(runs))]
    return runs, labels


class ColumnCheck:
    """ZDR and KDP columns (S6a): the largest clump of the storm's
    cells at or above the threshold with temperature below the limit."""

    FIELDS = ("zdr", "kdp")

    def __init__(self, args, storms):
        self.args = args
        self.cfg = {}
        for f in self.FIELDS:
            self.cfg[f] = {
                "field": dp_param(storms, "field_" + f),
                "threshold": float(dp_param(storms, f + "_col_threshold")),
                "max_temp_c": float(dp_param(storms, f + "_col_max_temp_c")),
                "min_overlap": int(dp_param(storms, f + "_col_min_overlap")),
                "min_vol": float(dp_param(storms, f + "_col_min_vol_km3")),
            }
        names = []
        for f in self.FIELDS:
            names += ["dp_%s_col_%s" % (f, p) for p in ("n", "vol", "ht", "depth", "max")]
        self.gp = gprops(storms, tuple(names))
        self.nstorms = 0
        self.ncols = {f: 0 for f in self.FIELDS}

    def scan(self, sc, report):
        gp = self.gp
        temp = read_field(sc.vol, self.args.temp_field)[0]
        if sc.vol.att_text(self.args.temp_field, "units") in ("K", "degK", "deg_K", "Kelvin", "kelvin"):
            temp = temp - 273.15
        frz_h, frz_s = highest_crossing(temp, 0.0, sc.zlev)

        for f in self.FIELDS:
            cfg = self.cfg[f]
            # compare in float32, as TitanDP holds the field
            data = read_field(sc.vol, cfg["field"])[0].astype(np.float32)
            thr = np.float32(cfg["threshold"])
            for st in sc.storms:
                ist, where = st.ist, st.where
                x0, y0, z0 = st.ix.min(), st.iy.min(), st.iz.min()
                shape = (st.iz.max() - z0 + 1, st.iy.max() - y0 + 1, st.ix.max() - x0 + 1)
                vals = data[st.iz, st.iy, st.ix]
                tt = temp[st.iz, st.iy, st.ix]
                ok = ~np.isnan(vals) & ~np.isnan(tt)
                ok[ok] = (tt[ok] < cfg["max_temp_c"]) & (vals[ok] >= thr)
                cand = np.zeros(shape, dtype=bool)
                cand[st.iz[ok] - z0, st.iy[ok] - y0, st.ix[ok] - x0] = True
                runs, labels = clump_runs(cand, cfg["min_overlap"])
                nlab = max(labels) + 1 if labels else 0
                size = np.zeros(nlab)
                for r, lab in zip(runs, labels):
                    size[lab] += r[3] - r[2] + 1
                vol = size * sc.cell_vol
                n = int((vol >= cfg["min_vol"]).sum())
                pre = "dp_%s_col_" % f
                report.add(pre + "n", n, float(gp[pre + "n"][ist]), 0.5, where)
                if n == 0:
                    report.add(pre + "vol", 0.0, float(gp[pre + "vol"][ist]), 1e-6, where)
                    for p in ("ht", "depth", "max"):
                        report.add(pre + p, None, float(gp[pre + p][ist]), 0.0, where)
                    continue
                self.ncols[f] += 1
                big = int(np.argmax(vol))
                report.add(pre + "vol", float(vol[big]), float(gp[pre + "vol"][ist]),
                           1e-4 * vol[big], where)
                mine = [r for r, lab in zip(runs, labels) if lab == big]
                top = max(r[0] for r in mine) + z0
                ht = float(sc.zlev[top])
                report.add(pre + "ht", ht, float(gp[pre + "ht"][ist]), 1e-4, where)
                vmax = max(float(data[r[0] + z0, r[1] + y0, r[2] + x0:r[3] + x0 + 1].max())
                           for r in mine)
                report.add(pre + "max", vmax, float(gp[pre + "max"][ist]), 1e-4, where)
                cols = {(r[1] + y0, x) for r in mine for x in range(r[2] + x0, r[3] + x0 + 1)}
                cy = np.array([c[0] for c in cols])
                cx = np.array([c[1] for c in cols])
                found = frz_s[cy, cx] == 1
                depth = ht - float(frz_h[cy, cx][found].mean()) if found.any() else None
                report.add(pre + "depth", depth, float(gp[pre + "depth"][ist]), 1e-4, where)
            self.nstorms += 0 if f != self.FIELDS[0] else len(sc.storms)

    def summary(self):
        parts = ["%s %s (threshold %g, below %g C, overlap %d, min %g km3): %d with a column"
                 % (f, c["field"], c["threshold"], c["max_temp_c"], c["min_overlap"],
                    c["min_vol"], self.ncols[f]) for f, c in self.cfg.items()]
        return f"columns: {self.nstorms} storms; " + "; ".join(parts)


class LayerCheck:
    """Per-layer properties (S6b, compute_layer_props): the layers
    table's extension columns for the groups that are on. Layer 0 is
    the storm's lowest level with cells; every cell in a layer has the
    same volume, so the fractions are cell counts over the layer's."""

    GROUPS = ("liquid", "ice", "mixed", "graupel", "hail")

    def __init__(self, args, storms):
        self.args = args
        self.temp_on = dp_param(storms, "compute_temp_props", 0) == 1
        self.pid_on = dp_param(storms, "compute_pid_props", 0) == 1
        self.cols_on = dp_param(storms, "compute_zdr_kdp_columns", 0) == 1
        self.echo_on = dp_param(storms, "compute_echo_type_props", 0) == 1
        self.offset = storms.read("storms/gprops/layer_props_offset")
        self.nlay = storms.read("storms/gprops/n_layers")
        names = []
        if self.temp_on:
            names.append("temp_mean")
        if self.pid_on:
            names += ["pid_weather_frac", "pid_nonweather_frac", "pid_missing_frac"]
            names += ["pid_vol_frac_" + g for g in self.GROUPS]
            codes = np.atleast_1d(dp_param(storms, "pid_class_code"))
            self.lookup = {int(c): i for i, c in enumerate(codes)}
            self.flags = {g: np.atleast_1d(dp_param(storms, "pid_class_is_" + g)).astype(bool)
                          for g in self.GROUPS}
            self.pid_field = dp_param(storms, "field_pid")
            # the dominant class and group columns (2026-12-30); older
            # files do not have them
            self.dom_on = storms.has("storms/layers/pid_dominant")
            if self.dom_on:
                names += ["pid_dominant", "pid_dominant_frac", "pid_dominant_group"]
                self.codes = [int(c) for c in codes]
        if self.echo_on:
            names += ["convective_frac", "stratiform_frac", "echo_type_missing_frac"]
            self.echo_types = EchoTypes(storms)
        if self.cols_on:
            names += ["zdr_mean", "kdp_mean"]
            self.zdr_field = dp_param(storms, "field_zdr")
            self.kdp_field = dp_param(storms, "field_kdp")
        self.names = names
        self.lay = {n: storms.read("storms/layers/" + n) for n in names}
        self.nstorms = 0
        self.nlayers = 0

    def scan(self, sc, report):
        temp = pid = zdr = kdp = echo = None
        if self.echo_on:
            echo = read_field(sc.vol, self.echo_types.field)[0]
        if self.temp_on:
            temp = read_field(sc.vol, self.args.temp_field)[0]
            if sc.vol.att_text(self.args.temp_field, "units") in ("K", "degK", "deg_K", "Kelvin", "kelvin"):
                temp = temp - 273.15
        if self.pid_on:
            pid = read_field(sc.vol, self.pid_field)[0]
        if self.cols_on:
            zdr = read_field(sc.vol, self.zdr_field)[0]
            kdp = read_field(sc.vol, self.kdp_field)[0]

        for st in sc.storms:
            ist, where = st.ist, st.where
            base = int(st.iz.min())
            nl = int(st.iz.max()) - base + 1
            report.add("(layers: n_layers)", nl, float(self.nlay[ist]), 0.5, where)
            off = int(self.offset[ist])
            for il in range(nl):
                sel = st.iz == base + il
                n = int(sel.sum())
                w = f"{where} layer {il}"
                got = {k: float(v[off + il]) for k, v in self.lay.items()}
                self.nlayers += 1
                if n == 0:
                    for k in self.names:
                        report.add("layer " + k, None, got[k], 0.0, w)
                    continue
                iz, iy, ix = st.iz[sel], st.iy[sel], st.ix[sel]

                def mean(data):
                    v = data[iz, iy, ix]
                    v = v[~np.isnan(v)]
                    return float(v.mean()) if len(v) else None

                if self.temp_on:
                    report.add("layer temp_mean", mean(temp), got["temp_mean"], 1e-4, w)
                if self.echo_on:
                    tp = self.echo_types
                    idx, _, missing = tp.classify(echo[iz, iy, ix])
                    report.add("layer convective_frac", float(tp.is_conv(idx).sum()) / n,
                               got["convective_frac"], 1e-5, w)
                    report.add("layer stratiform_frac", float(tp.is_strat(idx).sum()) / n,
                               got["stratiform_frac"], 1e-5, w)
                    report.add("layer echo_type_missing_frac", float(missing.sum()) / n,
                               got["echo_type_missing_frac"], 1e-5, w)
                if self.cols_on:
                    report.add("layer zdr_mean", mean(zdr), got["zdr_mean"], 1e-4, w)
                    report.add("layer kdp_mean", mean(kdp), got["kdp_mean"], 1e-4, w)
                if self.pid_on:
                    vals = pid[iz, iy, ix]
                    code = np.rint(np.nan_to_num(vals)).astype(int)
                    missing = np.isnan(vals) | (code == 0)
                    cls = np.array([self.lookup.get(c, -1) for c in code])
                    cls[missing] = -2
                    report.add("layer pid_weather_frac", float((cls >= 0).sum()) / n,
                               got["pid_weather_frac"], 1e-5, w)
                    report.add("layer pid_nonweather_frac", float((cls == -1).sum()) / n,
                               got["pid_nonweather_frac"], 1e-5, w)
                    report.add("layer pid_missing_frac", float(missing.sum()) / n,
                               got["pid_missing_frac"], 1e-5, w)
                    gcnt = []
                    for g in self.GROUPS:
                        fl = self.flags[g]
                        cnt = sum(1 for c in cls if c >= 0 and fl[c])
                        gcnt.append(cnt)
                        report.add("layer pid_vol_frac_" + g, cnt / n,
                                   got["pid_vol_frac_" + g], 1e-5, w)
                    if self.dom_on:
                        # the weather class with the most cells, ties to
                        # the first in pid_classes; the group with the
                        # most cells, ties to the first of liquid, ice,
                        # mixed, graupel, hail, numbered 1 to 5; missing
                        # with no weather cells in the layer
                        exp_cls = exp_frac = exp_grp = None
                        if (cls >= 0).any():
                            ncls = np.bincount(cls[cls >= 0], minlength=len(self.codes))
                            best = int(np.argmax(ncls))
                            exp_cls = float(self.codes[best])
                            exp_frac = float(ncls[best]) / n
                            if max(gcnt) > 0:
                                exp_grp = float(int(np.argmax(gcnt)) + 1)
                        report.add("layer pid_dominant", exp_cls,
                                   got["pid_dominant"], 0.0, w)
                        report.add("layer pid_dominant_frac", exp_frac,
                                   got["pid_dominant_frac"], 1e-5, w)
                        report.add("layer pid_dominant_group", exp_grp,
                                   got["pid_dominant_group"], 0.0, w)
            self.nstorms += 1

    def summary(self):
        return (f"layers: {self.nstorms} storms, {self.nlayers} layers;"
                f" columns {', '.join(self.names)}")


class HistCheck:
    """Fixed-bin histograms (S6c, compute_histograms): the fraction of
    the storm volume in each bin, the first and last bins open-ended,
    and the fraction with no value. The values are taken as float32,
    as TitanDP holds them, before binning, so a value on a bin edge
    falls on the same side; and a packed value near 0 is set to 0, as
    Mdvx unpacks it. A value within EDGE_EPS of any other bin edge may
    still land on either side, so it is allowed in either bin."""

    PREFIXES = ("zdr", "kdp", "rhohv", "temp", "convectivity")
    EDGE_EPS = 1e-5

    def __init__(self, args, storms):
        self.args = args
        self.hists = []
        for p in self.PREFIXES:
            lower = dp_param(storms, p + "_hist_bin_lower")
            if lower is None:
                continue
            lower = np.atleast_1d(lower).astype(np.float64)
            field = (args.temp_field if p == "temp" else dp_param(storms, "field_" + p))
            self.hists.append({
                "prefix": p, "field": field, "start": float(lower[0]),
                "width": float(dp_param(storms, p + "_hist_bin_width")),
                "nbins": len(lower)})
        names = []
        for h in self.hists:
            names += [h["prefix"] + "_hist_vol", h["prefix"] + "_hist_missing_frac"]
        self.gp = gprops(storms, tuple(names))
        self.nstorms = 0

    def scan(self, sc, report):
        for h in self.hists:
            # Mdvx sets an unpacked value within 0.05 of a packing step
            # of 0 to 0 (MdvxField::_int16_to_float32), which moves it
            # across the bin edge at 0: use its exact arithmetic
            data = read_field_mdvx(sc.vol, h["field"])[0]
            if h["prefix"] == "temp" and sc.vol.att_text(h["field"], "units") in (
                    "K", "degK", "deg_K", "Kelvin", "kelvin"):
                data = data - 273.15
            pre = h["prefix"]
            got_bins = self.gp[pre + "_hist_vol"]
            got_miss = self.gp[pre + "_hist_missing_frac"]
            for st in sc.storms:
                vals = data[st.iz, st.iy, st.ix]
                valid = ~np.isnan(vals)
                vv = vals[valid]
                ib = np.floor((vv - h["start"]) / h["width"]).astype(int)
                ib = np.clip(ib, 0, h["nbins"] - 1)
                counts = np.bincount(ib, minlength=h["nbins"])
                # A value within EDGE_EPS of an inner bin edge may fall on
                # either side in TitanDP: Mdvx unpacks the packed field
                # with slightly different rounding (seen with KDP at
                # +-0.5). Each such cell widens the tolerance of the two
                # bins it lies between by one cell.
                ie = np.rint((vv - h["start"]) / h["width"]).astype(int)
                near = ((np.abs(vv - (h["start"] + ie * h["width"])) < self.EDGE_EPS)
                        & (ie >= 1) & (ie <= h["nbins"] - 1))
                amb = np.zeros(h["nbins"])
                np.add.at(amb, ie[near] - 1, 1.0)
                np.add.at(amb, ie[near], 1.0)
                n = st.ncells
                for k in range(h["nbins"]):
                    report.add(pre + "_hist_vol", counts[k] / n,
                               float(got_bins[st.ist][k]), 1e-5 + amb[k] / n,
                               f"{st.where} bin {k}")
                report.add(pre + "_hist_missing_frac", float((~valid).sum()) / n,
                           float(got_miss[st.ist]), 1e-5, st.where)
        self.nstorms += len(sc.storms)

    def summary(self):
        parts = ["%s (%s, %d bins of %g from %g)" % (h["prefix"], h["field"], h["nbins"],
                                                    h["width"], h["start"]) for h in self.hists]
        return f"histograms: {self.nstorms} storms; " + ", ".join(parts)


def weighted_nearest_rank(sorted_vals, p):
    """The first value, in increasing order, at which the cumulative
    count reaches p of the total (equal weights on a flat grid), with
    the same relative 1e-9 allowance as TitanDP."""
    n = len(sorted_vals)
    k = int(np.ceil(p * n * (1.0 - 1e-9))) - 1
    return float(sorted_vals[max(0, min(n - 1, k))])


class StatsCheck:
    """Field statistics (S6d, compute_storm_stats): each column listed
    in dp_params, recomputed over the storm's cells in its region. The
    values are taken as float32, as TitanDP holds them, with Mdvx's
    zero snap. Numpy and Mdvx unpack a packed value a few parts in a
    million apart, so a value statistic (min, max, percentile) may
    differ by up to 1% of the field's packing step."""

    def __init__(self, args, storms):
        self.args = args
        self.cols = storms.read_strings("storms/dp_params/storm_stats_column")
        self.fields = storms.read_strings("storms/dp_params/storm_stats_field")
        self.stats = storms.read_strings("storms/dp_params/storm_stats_stat")
        self.regions = storms.read_strings("storms/dp_params/storm_stats_region")
        self.names = {f: dp_param(storms, "field_" + f) for f in set(self.fields)}
        self.div_temp = float(dp_param(storms, "divergence_level_temp_c", -25.0))
        echo_regions = ("CONVECTIVE", "STRATIFORM")
        self.need_echo = any(r in echo_regions for r in self.regions)
        self.need_temp = any(r not in ("ALL",) + echo_regions for r in self.regions)
        if self.need_echo:
            self.echo_types = EchoTypes(storms)
        self.gp = gprops(storms, tuple(self.cols))
        self.nstorms = 0

    def scan(self, sc, report):
        data = {}
        tols = {}
        for f, name in self.names.items():
            vals = read_field_mdvx(sc.vol, name)[0]
            step = abs(sc.vol.att_double(name, "scale_factor", 0.0))
            data[f] = vals
            tols[f] = max(1e-6, 0.01 * step)
        if self.need_temp:
            temp = read_field(sc.vol, self.args.temp_field)[0]
            if sc.vol.att_text(self.args.temp_field, "units") in (
                    "K", "degK", "deg_K", "Kelvin", "kelvin"):
                temp = temp - 273.15
            frz_h, frz_s = highest_crossing(temp, 0.0, sc.zlev)
            div_h, div_s = highest_crossing(temp, self.div_temp, sc.zlev)
        if self.need_echo:
            echo = read_field(sc.vol, self.echo_types.field)[0]

        for st in sc.storms:
            zc = sc.zlev[st.iz]
            masks = {"ALL": np.ones(st.ncells, bool)}
            if self.need_temp:
                def at_or_above(h, s):
                    stt = s[st.iy, st.ix]
                    ht = np.where(stt == 1, h[st.iy, st.ix], 0.0)
                    return np.where(stt == 2, True,
                                    np.where(stt == 3, False, zc >= ht)), stt == 0
                cold, nodata = at_or_above(frz_h, frz_s)
                above_div, _ = at_or_above(div_h, div_s)
                masks["BELOW_FREEZING"] = ~nodata & ~cold
                masks["ABOVE_FREEZING"] = ~nodata & cold
                masks["MIXED_PHASE_LAYER"] = ~nodata & cold & ~above_div
            if self.need_echo:
                tp = self.echo_types
                idx = tp.classify(echo[st.iz, st.iy, st.ix])[0]
                masks["CONVECTIVE"] = tp.is_conv(idx)
                masks["STRATIFORM"] = tp.is_strat(idx)
            for col, f, stat, region in zip(self.cols, self.fields, self.stats, self.regions):
                vals = data[f][st.iz, st.iy, st.ix][masks[region]]
                vals = np.sort(vals[~np.isnan(vals)])
                exp = None
                if len(vals):
                    exp = {"MEAN": lambda: float(vals.mean()),
                           "SD": lambda: float(vals.std()),
                           "MIN": lambda: float(vals[0]),
                           "MAX": lambda: float(vals[-1]),
                           "P10": lambda: weighted_nearest_rank(vals, 0.10),
                           "P50": lambda: weighted_nearest_rank(vals, 0.50),
                           "P90": lambda: weighted_nearest_rank(vals, 0.90)}[stat]()
                tol = 1e-4 if stat in ("MEAN", "SD") else tols[f]
                report.add(col, exp, float(self.gp[col][st.ist]), tol, st.where)
        self.nstorms += len(sc.storms)

    def summary(self):
        return f"stats: {self.nstorms} storms, {len(self.cols)} columns"


def main():
    parser = argparse.ArgumentParser(
        description="Check TitanDP enhanced storm properties against an"
        " independent calculation from the input volumes.")
    parser.add_argument("-scans", nargs=2, type=int, metavar=("FIRST", "LAST"),
                        help="scan range (indexes in the storms file)")
    parser.add_argument("-temp_field", default="TEMP",
                        help="temperature field in the input volumes")
    parser.add_argument("-precip_min_ht", type=float, default=0.0,
                        help="precip_min_ht (km), if the file does not"
                        " record it")
    parser.add_argument("-precip_max_ht", type=float, default=6.0,
                        help="precip_max_ht (km), if the file does not"
                        " record it")
    parser.add_argument("input_dir", help="input volumes, in YYYYMMDD dirs")
    parser.add_argument("storms_file", help="TitanDP YYYYMMDD.titandp.storms.nc")
    args = parser.parse_args()

    storms = NcFile(args.storms_file)
    report = Report()

    checks = []
    if dp_param(storms, "compute_temp_props", 0) == 1:
        checks.append(TempCheck(args, storms))
    if dp_param(storms, "dp_precip_flux_source") is not None:
        checks.append(PrecipCheck(args, storms))
    if dp_param(storms, "compute_terrain_props", 0) == 1:
        checks.append(TerrainCheck(args, storms))
    if dp_param(storms, "compute_pid_props", 0) == 1:
        checks.append(PidCheck(args, storms))
    if dp_param(storms, "compute_echo_type_props", 0) == 1:
        checks.append(EchoCheck(args, storms))
    if dp_param(storms, "store_model_winds", 0) == 1:
        checks.append(WindCheck(args, storms))
    if dp_param(storms, "compute_zdr_kdp_columns", 0) == 1:
        checks.append(ColumnCheck(args, storms))
    if dp_param(storms, "compute_layer_props", 0) == 1:
        checks.append(LayerCheck(args, storms))
    if dp_param(storms, "compute_histograms", 0) == 1:
        checks.append(HistCheck(args, storms))
    if dp_param(storms, "compute_storm_stats", 0) == 1 and \
            storms.has("storms/dp_params/storm_stats_column"):
        checks.append(StatsCheck(args, storms))
    if not checks:
        storms.close()
        print("dpcheck: no checked property group is on in this file")
        return 1

    nscans = 0
    for sc in iter_scans(args, storms, report):
        for check in checks:
            check.scan(sc, report)
        nscans += 1
    storms.close()

    print(f"dpcheck: {nscans} scans")
    for check in checks:
        print("  " + check.summary())
    ok = report.print()
    print("dpcheck: OK" if ok else "dpcheck: FAIL")
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
