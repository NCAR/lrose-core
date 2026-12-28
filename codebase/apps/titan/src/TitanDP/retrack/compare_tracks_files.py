#!/usr/bin/env python3
#
# compare_tracks_files.py - check that two TitanDP tracks files are the
# same (plan M9, R6): a retracked file against the real-time one.
#
# Every group, dimension, variable (type, dimensions, attributes and
# raw values, fill included) and attribute must be identical, except
# what records how and when the file was written:
#
#   file_time      the time of the write
#   modify_code    counts the writes: once per scan in real time,
#                  once in a retrack
#   tag            global attribute, set by TitanDP -mode RETRACK -tag
#
# Floats are compared bit for bit, NaN equal to NaN, not within a
# tolerance: retracking must give the same file (design doc §4.4).
#
# Usage: compare_tracks_files.py [-n N] a.titandp.tracks.nc b.titandp.tracks.nc
#   -n N  print at most N differences (default 20)
# Exits 0 if the files agree, 1 if they differ, 2 on usage errors.

import argparse
import sys

import netCDF4
import numpy as np

SKIP_VARS = {'/': {'file_time', 'modify_code'}}
SKIP_ATTS = {'/': {'tag'}}


class Diffs:
    def __init__(self, limit):
        self.limit = limit
        self.items = []
        self.nvalues = 0

    def add(self, text):
        self.items.append(text)


def same_values(a, b):
    if a.dtype != b.dtype or a.shape != b.shape:
        return False
    if a.dtype.kind == 'f':
        # bit for bit, so NaN == NaN and -0.0 != 0.0
        return a.tobytes() == b.tobytes()
    if a.dtype.kind == 'O':
        return all(np.array_equal(x, y) for x, y in zip(a.ravel(), b.ravel()))
    return np.array_equal(a, b)


def atts(obj, skip):
    return {k: obj.getncattr(k) for k in obj.ncattrs() if k not in skip}


def same_att(x, y):
    if isinstance(x, np.ndarray) or isinstance(y, np.ndarray):
        x, y = np.asarray(x), np.asarray(y)
        return same_values(x, y)
    return type(x) == type(y) and x == y


def compare_group(ga, gb, d):
    path = ga.path
    pfx = '' if path == '/' else path
    skipv = SKIP_VARS.get(path, set())
    skipa = SKIP_ATTS.get(path, set())

    aa, ab = atts(ga, skipa), atts(gb, skipa)
    for k in sorted(set(aa) | set(ab)):
        if k not in aa or k not in ab:
            d.add(f'{path}: attribute {k} only in {"b" if k in ab else "a"}')
        elif not same_att(aa[k], ab[k]):
            d.add(f'{path}: attribute {k}: {aa[k]!r} vs {ab[k]!r}')

    for k in sorted(set(ga.dimensions) | set(gb.dimensions)):
        if k not in ga.dimensions or k not in gb.dimensions:
            d.add(f'{path}: dimension {k} only in one file')
        elif len(ga.dimensions[k]) != len(gb.dimensions[k]):
            d.add(f'{path}: dimension {k}: {len(ga.dimensions[k])} vs '
                  f'{len(gb.dimensions[k])}')

    for k in sorted(set(ga.variables) | set(gb.variables)):
        if k in skipv:
            continue
        if k not in ga.variables or k not in gb.variables:
            d.add(f'{path}: variable {k} only in one file')
            continue
        va, vb = ga.variables[k], gb.variables[k]
        if va.dtype != vb.dtype or va.dimensions != vb.dimensions:
            d.add(f'{pfx}/{k}: type or dimensions differ: '
                  f'{va.dtype}{va.dimensions} vs {vb.dtype}{vb.dimensions}')
            continue
        xa, xb = atts(va, set()), atts(vb, set())
        for n in sorted(set(xa) | set(xb)):
            if n not in xa or n not in xb or not same_att(xa[n], xb[n]):
                d.add(f'{pfx}/{k}: attribute {n} differs')
        va.set_auto_maskandscale(False)
        vb.set_auto_maskandscale(False)
        a, b = np.atleast_1d(va[...]), np.atleast_1d(vb[...])
        d.nvalues += a.size
        if not same_values(a, b):
            if a.shape != b.shape:
                d.add(f'{pfx}/{k}: shape {a.shape} vs {b.shape}')
            else:
                if a.dtype.kind == 'f':
                    neq = a.view(np.uint8).reshape(a.shape + (-1,)) != \
                          b.view(np.uint8).reshape(b.shape + (-1,))
                    neq = neq.any(axis=-1)
                else:
                    neq = a != b
                idx = np.argwhere(neq)
                first = tuple(idx[0]) if len(idx) else ()
                d.add(f'{pfx}/{k}: {len(idx)} values differ, first at '
                      f'{first}: {a[first]!r} vs {b[first]!r}')

    for k in sorted(set(ga.groups) | set(gb.groups)):
        if k not in ga.groups or k not in gb.groups:
            d.add(f'{path}: group {k} only in one file')
        else:
            compare_group(ga.groups[k], gb.groups[k], d)


def main():
    p = argparse.ArgumentParser(
        description='Check that two TitanDP tracks files are the same.')
    p.add_argument('-n', type=int, default=20,
                   help='max differences to print (default 20)')
    p.add_argument('a')
    p.add_argument('b')
    try:
        args = p.parse_args()
    except SystemExit:
        sys.exit(2)

    d = Diffs(args.n)
    with netCDF4.Dataset(args.a) as fa, netCDF4.Dataset(args.b) as fb:
        compare_group(fa, fb, d)

    print(f'compare_tracks_files: {args.a}')
    print(f'                  vs: {args.b}')
    print(f'  values compared: {d.nvalues}; not compared: '
          f'file_time, modify_code, tag')
    if not d.items:
        print('  OK: identical')
        return 0
    print(f'  DIFFER: {len(d.items)} differences')
    for t in d.items[:d.limit]:
        print('    ' + t)
    if len(d.items) > d.limit:
        print(f'    ... {len(d.items) - d.limit} more')
    return 1


if __name__ == '__main__':
    sys.exit(main())
