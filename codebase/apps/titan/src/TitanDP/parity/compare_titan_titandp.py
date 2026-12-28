#!/usr/bin/env python3
#
# Parity check between v5 Titan and TitanDP (plan M8,
# docs/titan/TitanDP_implementation_plan.md; tests doc section 8).
#
# Compares a Tstorms2NetCDF conversion of the v5 Titan files for one
# day (titan_YYYYMMDD.nc) with the TitanDP storms and tracks files for
# the same day (YYYYMMDD.titandp.storms.nc, YYYYMMDD.titandp.tracks.nc), run with the
# same params on the same input.
#
# - Scans are matched by time.
# - Storms are matched within a scan: by position, if the centroids
#   agree, otherwise by nearest volume centroid. The storm count per
#   scan must be equal.
# - Every value both files carry is compared, for the scan rows, the
#   storm params, gprops, layers, histograms, runs and projected runs,
#   and the tracking params, entries, simple and complex tracks.
# - Tracks are matched through the storms they hold, not through their
#   numbers: a simple track is identified by its storms, a complex
#   track by the storms of its simple tracks. Parent and child links
#   are compared as links between those identities.
#
# Tolerances (plan decision D5): floats agree if they differ by at most
# 1e-5 relative or 1e-3 absolute, whichever is larger; integers exactly.
#
# Not compared, and listed as expected differences in the output:
# file positions (the row offsets, which are 64-bit in TitanDP, and
# scan and storm indexes, which are compared through the matching),
# values only one format has (lightning counts, verification, the
# gprops union type, the commit counters), the fixed-size v5 parent
# and child arrays (compared as links), max_complex_track_num (v5
# stores the last complex track created, TitanDP the highest present),
# the file write times, and the hail metrics v5 did not compute: v5
# holds one set in a union (gprops_union_type: the Titan metrics, or
# the NEXRAD HDA), and its other set is zero, while TitanDP stores
# both.
#
# Usage: compare_titan_titandp.py [-n N] titan_YYYYMMDD.nc YYYYMMDD.titandp.storms.nc
#   The tracks file is found next to the storms file.
#   -n N  print at most N differences (default 30)
#
# Exits 0 if the files agree, 1 if they differ, 2 on a usage error.

import sys

import netCDF4
import numpy as np

REL_TOL = 1e-5
ABS_TOL = 1e-3

# Storm detail tables: group, gprops offset column, gprops count column
DETAILS = [
    ("layers", "layer_props_offset", "n_layers"),
    ("hist", "dbz_hist_offset", "n_dbz_intervals"),
    ("runs", "runs_offset", "n_runs"),
    ("proj_runs", "proj_runs_offset", "n_proj_runs"),
]

# file positions, compared through the matching instead
POSITIONS = {
    "scans": {"scan_num", "scan_gprops_offset", "scan_first_offset",
              "scan_last_offset"},
    "gprops": {"storm_num", "layer_props_offset", "dbz_hist_offset",
               "runs_offset", "proj_runs_offset"},
    "entries": {"scan_num", "storm_num", "simple_track_num",
                "complex_track_num", "this_entry_offset",
                "prev_entry_offset", "next_entry_offset",
                "next_scan_entry_offset"},
    "simple": {"simple_track_num", "complex_track_num",
               "last_descendant_simple_track_num", "first_entry_offset",
               "parents", "children", "parent", "child",
               "parents_offset", "children_offset", "simples_per_complex",
               "simples_per_complex_offsets", "n_simples_per_complex",
               "start_scan", "end_scan", "last_descendant_end_scan",
               "nparents", "nchildren"},
    "complex": {"complex_track_num", "complex_track_nums", "start_scan",
                "end_scan"},
    "tracks": {"n_simple_tracks", "n_complex_tracks", "n_entries",
               "last_scan_num", "max_simple_track_num",
               "max_complex_track_num", "tracking_modify_code"},
}

EXPECTED = [
    "row offsets and scan/storm/entry indexes: positions in each file, "
    "compared through the storm and track matching",
    "values in only one format: lightning counts, verification, "
    "gprops union type, unit strings (v5); commit counters (TitanDP)",
    "v5 fixed-size parent/child arrays and TitanDP ragged lists: "
    "compared as links between matched tracks",
    "max_complex_track_num: v5 stores the last complex track created, "
    "TitanDP the highest present",
    "file_time: when the files were written",
]

# The two hail metric sets; v5 computed one (its gprops_union_type),
# TitanDP both. UNION_HAIL 1, UNION_NEXRAD_HDA 2 (storm_v5.h).
HAIL_TITAN = {"hail_FOKRcategory", "hail_waldvogelProbability",
              "hail_hailMassAloft", "hail_vihm"}
HAIL_HDA = {"hail_poh", "hail_shi", "hail_posh", "hail_mehs"}


def hail_not_in_v5(v5):
    """The hail columns the v5 file did not compute, and a label."""
    union = int(v5.params.get("gprops_union_type", 0))
    if union == 1:
        return HAIL_HDA, "NEXRAD HDA (v5 computed the Titan hail metrics)"
    if union == 2:
        return HAIL_TITAN, "Titan hail metrics (v5 computed the NEXRAD HDA)"
    return HAIL_TITAN | HAIL_HDA, "all hail metrics (v5 computed none)"



def fill_value(var):
    try:
        return var.getncattr("_FillValue")
    except AttributeError:
        return None


def read_group(g, n=None):
    """The 1-D numeric variables of a group, cut to n rows."""
    out = {}
    for name, var in g.variables.items():
        if var.dtype == str or var.dtype.kind not in "iuf":
            continue
        data = var[...]
        if n is not None and data.ndim >= 1:
            data = data[:n]
        out[name] = data
    return out


class Side:
    """One side of the comparison, read whole."""

    def __init__(self, label, storms_path, tracks_path):
        self.label = label
        with netCDF4.Dataset(storms_path) as nc:
            nc.set_auto_mask(False)
            if "n_scans_committed" in nc.variables:
                nscans = int(nc["n_scans_committed"][...])
            else:
                nscans = int(nc["n_scans"][...])
            nstorms = int(nc["sum_storms"][...])
            self.scans = read_group(nc["scans"], nscans)
            st = nc["storms"]
            self.params = {k: v for k, v in read_group(st).items()
                           if np.ndim(v) == 0}
            self.gprops = {}
            for name, var in st["gprops"].variables.items():
                if var.dtype.kind in "iuf":
                    self.gprops[name] = var[:nstorms]
            self.details = {}
            for grp, _, _ in DETAILS:
                self.details[grp] = read_group(st[grp])
        self.times = self.scans["scan_time"]
        with netCDF4.Dataset(tracks_path) as nc:
            nc.set_auto_mask(False)
            tr = nc["tracks"]
            self.tparams = {k: v for k, v in read_group(tr).items()
                            if np.ndim(v) == 0 or k == "forecast_weights"}
            if "n_entries" in tr.variables:
                nent = int(tr["n_entries"][...])
            else:
                nent = len(tr["entries"].dimensions["n_entries"])
            self.entries = read_group(tr["entries"], nent)
            self.simple = {}
            for name, var in tr["simple"].variables.items():
                if var.dtype.kind in "iuf":
                    self.simple[name] = var[...]
            self.complex = read_group(tr["complex"])
            self.simple_fill = fill_value(tr["simple"]["simple_track_num"])

    def storm_rows(self, iscan):
        first = int(self.scans["scan_gprops_offset"][iscan])
        return first, first + int(self.scans["scan_nstorms"][iscan])

    def detail_rows(self, grp, istorm):
        _, off, cnt = next(d for d in DETAILS if d[0] == grp)
        first = int(self.gprops[off][istorm])
        return first, first + int(self.gprops[cnt][istorm])

    def simple_rows(self):
        """Row index of each simple track, by number."""
        nums = self.simple["simple_track_num"]
        return {int(n): i for i, n in enumerate(nums) if n >= 0}

    def links(self, row, kind):
        """Parent or child simple track numbers of a simple track row."""
        if kind in self.simple and kind + "_offset" in self.simple:
            first = int(self.simple[kind + "_offset"][row])
            n = int(self.simple["n" + kind][row])
            return [int(x) for x in self.simple[kind][first:first + n]]
        # v5: fixed array, [n_simple, max_parents], padded with fill
        arr = self.simple["parent" if kind == "parents" else "child"][row]
        n = int(self.simple["n" + kind][row])
        return [int(x) for x in arr[:n]]


class Report:
    def __init__(self, max_print):
        self.max_print = max_print
        self.ndiff = 0
        self.within = 0
        self.counts = {}
        self.compared = {}
        self.first_time = None
        self.lines = []

    def value(self, table, name, a, b, where, time=None):
        """Compare two arrays of values with the D5 tolerances."""
        a = np.asarray(a)
        b = np.asarray(b)
        self.compared[table] = self.compared.get(table, 0) + a.size
        if a.shape != b.shape:
            self.diff(table, name, where, f"shape {a.shape} vs {b.shape}",
                      time)
            return
        if a.size == 0:
            return
        if a.dtype.kind == "f" or b.dtype.kind == "f":
            af = a.astype(np.float64)
            bf = b.astype(np.float64)
            both_nan = np.isnan(af) & np.isnan(bf)
            tol = np.maximum(REL_TOL * np.maximum(np.abs(af), np.abs(bf)),
                             ABS_TOL)
            bad = ~both_nan & ~(np.abs(af - bf) <= tol)
            # differences that pass the tolerance, counted to show
            # whether parity is exact or only within the tolerance
            near = ~both_nan & ~bad & (af != bf)
            self.within += int(np.count_nonzero(near))
        else:
            bad = a != b
        if np.any(bad):
            i = int(np.argmax(bad.ravel()))
            self.diff(table, name, where,
                      f"{a.ravel()[i]!r} vs {b.ravel()[i]!r}"
                      f" ({int(np.count_nonzero(bad))} of {a.size})", time)

    def diff(self, table, name, where, text, time=None):
        self.ndiff += 1
        key = f"{table}/{name}"
        self.counts[key] = self.counts.get(key, 0) + 1
        if time is not None and (self.first_time is None or
                                 time < self.first_time):
            self.first_time = time
        if len(self.lines) < self.max_print:
            self.lines.append(f"  {key} {where}: {text}")


def tstr(t):
    import time
    return time.strftime("%Y-%m-%d %H:%M:%S", time.gmtime(int(t)))


def match_storms(a, b, ia, ib, rep):
    """Map storm rows of scan ia (side a) to rows of scan ib (side b).
    Returns a list of (row_a, row_b), or None if the counts differ."""
    a0, a1 = a.storm_rows(ia)
    b0, b1 = b.storm_rows(ib)
    t = int(a.times[ia])
    if a1 - a0 != b1 - b0:
        rep.diff("scans", "scan_nstorms", tstr(t),
                 f"{a1 - a0} storms vs {b1 - b0}", t)
        return None
    n = a1 - a0
    ax = a.gprops["vol_centroid_x"][a0:a1]
    ay = a.gprops["vol_centroid_y"][a0:a1]
    bx = b.gprops["vol_centroid_x"][b0:b1]
    by = b.gprops["vol_centroid_y"][b0:b1]
    close = (np.abs(ax - bx) <= ABS_TOL * 10) & (np.abs(ay - by) <= ABS_TOL * 10)
    if np.all(close):
        return [(a0 + k, b0 + k) for k in range(n)]
    # out of order: nearest centroid, each b storm used once
    pairs = []
    used = set()
    for k in range(n):
        d = (bx - ax[k]) ** 2 + (by - ay[k]) ** 2
        for j in np.argsort(d):
            if int(j) not in used:
                used.add(int(j))
                pairs.append((a0 + k, b0 + int(j)))
                break
    rep.diff("gprops", "order", tstr(t), "storms in a different order", t)
    return pairs


def compare_storms(a, b, rep):
    """Scans, storm params, gprops and details. Returns the storm map
    {row in a: row in b} and the scan map {scan index in a: in b}."""
    common = np.intersect1d(a.times, b.times)
    for t in np.setdiff1d(a.times, b.times):
        rep.diff("scans", "scan_time", tstr(t), f"only in {a.label}", int(t))
    for t in np.setdiff1d(b.times, a.times):
        rep.diff("scans", "scan_time", tstr(t), f"only in {b.label}", int(t))

    for name in sorted(set(a.params) & set(b.params)):
        rep.value("params", name, a.params[name], b.params[name], "")

    storm_map = {}
    scan_map = {}
    skip_scans = POSITIONS["scans"]
    skip_gprops = POSITIONS["gprops"] | hail_not_in_v5(a)[0]
    for t in common:
        ia = int(np.nonzero(a.times == t)[0][0])
        ib = int(np.nonzero(b.times == t)[0][0])
        scan_map[ia] = ib
        where = tstr(t)
        for name in sorted(set(a.scans) & set(b.scans) - skip_scans):
            rep.value("scans", name, a.scans[name][ia], b.scans[name][ib],
                      where, int(t))
        pairs = match_storms(a, b, ia, ib, rep)
        if pairs is None:
            continue
        for ra, rb in pairs:
            storm_map[ra] = rb
            sw = f"{where} storm {ra - a.storm_rows(ia)[0]}"
            for name in sorted(set(a.gprops) & set(b.gprops) - skip_gprops):
                rep.value("gprops", name, a.gprops[name][ra],
                          b.gprops[name][rb], sw, int(t))
            for grp, _, _ in DETAILS:
                a0, a1 = a.detail_rows(grp, ra)
                b0, b1 = b.detail_rows(grp, rb)
                da = a.details[grp]
                db = b.details[grp]
                for name in sorted(set(da) & set(db)):
                    rep.value(grp, name, da[name][a0:a1], db[name][b0:b1],
                              sw, int(t))
    return storm_map, scan_map, len(common)


def storm_key(side, scan_index, storm_num):
    """A storm's identity on its own side: its gprops row."""
    return side.storm_rows(scan_index)[0] + storm_num


def track_sets(side):
    """The storms (gprops rows) of each simple track, and the rows of
    each complex track, from the entries."""
    e = side.entries
    simple = {}
    complex_ = {}
    entry_of = {}
    for i in range(len(e["scan_num"])):
        row = storm_key(side, int(e["scan_num"][i]), int(e["storm_num"][i]))
        s = int(e["simple_track_num"][i])
        c = int(e["complex_track_num"][i])
        simple.setdefault(s, set()).add(row)
        complex_.setdefault(c, set()).add(row)
        entry_of[(s, row)] = i
    return simple, complex_, entry_of


def compare_tracks(a, b, storm_map, rep):
    for name in sorted(set(a.tparams) & set(b.tparams) - POSITIONS["tracks"]):
        rep.value("tracking", name, a.tparams[name], b.tparams[name], "")

    sa, ca, ea = track_sets(a)
    sb, cb, eb = track_sets(b)

    # identities: the storms of a track, as rows of side b
    def ident(rows):
        return frozenset(storm_map.get(r, ("a", r)) for r in rows)

    simple_ab = {}
    by_ident_b = {frozenset(v): k for k, v in sb.items()}
    for num, rows in sa.items():
        key = ident(rows)
        if key in by_ident_b:
            simple_ab[num] = by_ident_b[key]
        else:
            rep.diff("simple", "storms", f"simple track {num}",
                     f"no {b.label} track holds the same storms",
                     _row_time(a, min(rows)))
    for num in set(sb) - set(simple_ab.values()):
        rep.diff("simple", "storms", f"simple track {num} ({b.label})",
                 f"no {a.label} track holds the same storms",
                 _row_time(b, min(sb[num])))

    complex_ab = {}
    by_ident_cb = {frozenset(v): k for k, v in cb.items()}
    for num, rows in ca.items():
        key = ident(rows)
        if key in by_ident_cb:
            complex_ab[num] = by_ident_cb[key]
        else:
            rep.diff("complex", "storms", f"complex track {num}",
                     f"no {b.label} track holds the same storms",
                     _row_time(a, min(rows)))
    for num in set(cb) - set(complex_ab.values()):
        rep.diff("complex", "storms", f"complex track {num} ({b.label})",
                 f"no {a.label} track holds the same storms",
                 _row_time(b, min(cb[num])))

    renumbered = sum(1 for k, v in simple_ab.items() if k != v) + \
        sum(1 for k, v in complex_ab.items() if k != v)

    # entries: one per (simple track, storm)
    skip = POSITIONS["entries"]
    names = sorted(set(a.entries) & set(b.entries) - skip)
    for (s, row), i in ea.items():
        if s not in simple_ab or row not in storm_map:
            continue
        j = eb.get((simple_ab[s], storm_map[row]))
        t = _row_time(a, row)
        if j is None:
            rep.diff("entries", "entry", f"simple track {s} {tstr(t)}",
                     f"no {b.label} entry", t)
            continue
        for name in names:
            rep.value("entries", name, a.entries[name][i],
                      b.entries[name][j], f"simple track {s} {tstr(t)}", t)

    # simple tracks: props, complex membership and links
    rows_a = a.simple_rows()
    rows_b = b.simple_rows()
    skip = POSITIONS["simple"]
    names = sorted(set(a.simple) & set(b.simple) - skip)
    for s, sb_num in simple_ab.items():
        ia, ib = rows_a.get(s), rows_b.get(sb_num)
        t = _row_time(a, min(sa[s]))
        where = f"simple track {s}"
        if ia is None or ib is None:
            rep.diff("simple", "row", where, "no track row", t)
            continue
        for name in names:
            rep.value("simple", name, a.simple[name][ia],
                      b.simple[name][ib], where, t)
        ca_num = int(a.simple["complex_track_num"][ia])
        if complex_ab.get(ca_num) != int(b.simple["complex_track_num"][ib]):
            rep.diff("simple", "complex_track_num", where,
                     "in a different complex track", t)
        ld_a = int(a.simple["last_descendant_simple_track_num"][ia])
        ld_b = int(b.simple["last_descendant_simple_track_num"][ib])
        if simple_ab.get(ld_a, ld_a if ld_a < 0 else None) != ld_b:
            rep.diff("simple", "last_descendant_simple_track_num", where,
                     f"{ld_a} vs {ld_b}", t)
        for kind in ("parents", "children"):
            la = sorted(simple_ab.get(x, -1) for x in a.links(ia, kind))
            lb = sorted(b.links(ib, kind))
            if la != lb:
                rep.diff("simple", kind, where,
                         f"{a.links(ia, kind)} vs {lb}", t)

    # complex tracks
    skip = POSITIONS["complex"]
    names = sorted(set(a.complex) & set(b.complex) - skip)
    for c, cb_num in complex_ab.items():
        where = f"complex track {c}"
        t = _row_time(a, min(ca[c]))
        if c >= len(a.complex["complex_track_num"]) or \
           cb_num >= len(b.complex["complex_track_num"]):
            rep.diff("complex", "row", where, "no track row", t)
            continue
        for name in names:
            rep.value("complex", name, a.complex[name][c],
                      b.complex[name][cb_num], where, t)

    return len(simple_ab), len(complex_ab), len(sa), len(sb), \
        len(ca), len(cb), renumbered


def _row_time(side, row):
    """Scan time of a gprops row."""
    offs = side.scans["scan_gprops_offset"]
    i = int(np.searchsorted(offs, row, side="right")) - 1
    return int(side.times[max(i, 0)])


def main():
    args = sys.argv[1:]
    max_print = 30
    if len(args) >= 2 and args[0] == "-n":
        max_print = int(args[1])
        args = args[2:]
    if len(args) != 2:
        print("usage: compare_titan_titandp.py [-n N] titan_YYYYMMDD.nc "
              "YYYYMMDD.titandp.storms.nc", file=sys.stderr)
        sys.exit(2)
    v5_path, dp_path = args
    if not dp_path.endswith(".titandp.storms.nc"):
        print("compare_titan_titandp: the TitanDP file must be "
              "YYYYMMDD.titandp.storms.nc", file=sys.stderr)
        sys.exit(2)
    a = Side("v5", v5_path, v5_path)
    b = Side("TitanDP", dp_path, dp_path.replace(".titandp.storms.nc", ".titandp.tracks.nc"))
    rep = Report(max_print)

    storm_map, _, nscans = compare_storms(a, b, rep)
    ns, nc, nsa, nsb, nca, ncb, renum = compare_tracks(a, b, storm_map, rep)

    print(f"compare_titan_titandp: {v5_path}")
    print(f"                   vs: {dp_path}")
    print(f"  scans: {len(a.times)} v5, {len(b.times)} TitanDP, "
          f"{nscans} matched")
    print(f"  storms: {len(storm_map)} matched")
    print(f"  simple tracks: {nsa} v5, {nsb} TitanDP, {ns} matched; "
          f"complex: {nca} v5, {ncb} TitanDP, {nc} matched; "
          f"{renum} numbered differently")
    print("  values compared: " + ", ".join(
        f"{k} {v}" for k, v in sorted(rep.compared.items())) +
        f"; total {sum(rep.compared.values())}")
    print(f"  values that differ within the tolerance: {rep.within}")
    print("  expected differences, not compared:")
    for e in EXPECTED + ["hail metrics v5 did not compute, zero in v5: " +
                         hail_not_in_v5(a)[1]]:
        print("    - " + e)
    if rep.ndiff == 0:
        print("compare_titan_titandp: OK, no differences beyond tolerance")
        sys.exit(0)
    print(f"  {rep.ndiff} differences beyond tolerance:")
    for k, v in sorted(rep.counts.items(), key=lambda kv: -kv[1]):
        print(f"    {k}: {v}")
    if rep.first_time is not None:
        print(f"  first divergent scan: {tstr(rep.first_time)}")
    print("  first differences:")
    for line in rep.lines:
        print("  " + line)
    print("compare_titan_titandp: DIFFERS")
    sys.exit(1)


if __name__ == "__main__":
    main()
