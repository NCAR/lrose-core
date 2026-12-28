#!/usr/bin/env python3
# ========================================================================
# make_srtm_relief.py
#
# Make a shaded-relief map image, with a world file, from SRTM .hgt
# elevation tiles. The image is on a regular lat/lon grid, so Image2Mdv
# can turn it into an RGBA MDV field (for example a Lucid or CIDD
# background) from the world file alone.
#
# Why SRTM: it is public domain, LROSE projects often have the tiles
# already (CartBeamBlock uses them), and building the image ourselves
# gives a grid we control exactly, which makes alignment checks easy.
#
# Requires numpy and Pillow (PIL).
#
# Example, the KFTG (Colorado Front Range) test image:
#
#   make_srtm_relief.py --dem_dir ~/data/TitanDP/Terrain/DEM/SRTM3 \
#     --south 37 --north 42 --west -107 --east -102 --decimate 4 \
#     --output front_range
#
# writes front_range.png and front_range.pgw.
# ========================================================================

import argparse
import math
import os
import sys

import numpy as np
from PIL import Image

# Elevation (m) colour stops for the tint, suited to the western US
# plains and mountains. Override with --min_elev/--max_elev to stretch.
TINT_STOPS = [0.0, 0.18, 0.35, 0.56, 0.74, 1.0]
TINT_COLORS = np.array([[170, 200, 140], [210, 205, 150], [160, 150, 110],
                        [120, 130, 90], [150, 140, 130], [245, 245, 245]],
                       dtype=np.float64) / 255.0


def tile_name(lat, lon):
    """SRTM tile named for its south-west corner, e.g. N39W105."""
    ns = 'N' if lat >= 0 else 'S'
    ew = 'E' if lon >= 0 else 'W'
    return f"{ns}{abs(lat):02d}{ew}{abs(lon):03d}.hgt"


def read_tile(path):
    """Read one .hgt tile; returns (array, samples per degree).
    SRTM1 tiles are 3601 square, SRTM3 1201 square, big-endian int16,
    rows from north to south; adjacent tiles share their edge rows."""
    nbytes = os.path.getsize(path)
    side = int(round(math.sqrt(nbytes / 2)))
    if side * side * 2 != nbytes:
        sys.exit(f"ERROR - not an SRTM tile: {path}")
    data = np.fromfile(path, dtype='>i2').reshape(side, side)
    return data.astype(np.float32), side - 1


def mosaic(dem_dir, south, north, west, east):
    """Join the tiles covering [south,north] x [west,east] (whole
    degrees). Missing tiles, and SRTM voids, become NaN."""
    per_deg = None
    tiles = {}
    for lat in range(south, north):
        for lon in range(west, east):
            path = os.path.join(dem_dir, tile_name(lat, lon))
            if os.path.exists(path):
                tiles[(lat, lon)], n = read_tile(path)
                if per_deg is None:
                    per_deg = n
                elif n != per_deg:
                    sys.exit("ERROR - mixed SRTM1 and SRTM3 tiles")
    if per_deg is None:
        sys.exit(f"ERROR - no SRTM tiles found in {dem_dir}")
    nrows = (north - south) * per_deg + 1
    ncols = (east - west) * per_deg + 1
    elev = np.full((nrows, ncols), np.nan, dtype=np.float32)
    for (lat, lon), tile in tiles.items():
        r0 = (north - 1 - lat) * per_deg
        c0 = (lon - west) * per_deg
        elev[r0:r0 + per_deg + 1, c0:c0 + per_deg + 1] = tile
    elev[elev < -1000] = np.nan
    missing = (north - south) * (east - west) - len(tiles)
    if missing:
        print(f"WARNING - {missing} tile(s) missing; drawn as no-data",
              file=sys.stderr)
    return elev, per_deg


def shade(elev, dlat_deg, mid_lat, min_elev, max_elev, exaggeration):
    """Hillshade (sun from the north-west, 45 deg up) blended with an
    elevation tint. Returns RGBA uint8; no-data cells get alpha 0."""
    nodata = np.isnan(elev)
    z = np.where(nodata, np.nanmean(elev), elev)
    dy = dlat_deg * 111195.0
    dx = dy * math.cos(math.radians(mid_lat))
    gy, gx = np.gradient(z * exaggeration, dy, dx)
    slope = np.arctan(np.hypot(gx, gy))
    aspect = np.arctan2(-gx, gy)
    az, alt = math.radians(315.0), math.radians(45.0)
    hs = (math.sin(alt) * np.cos(slope) +
          math.cos(alt) * np.sin(slope) * np.cos(az - aspect))
    hs = np.clip(hs, 0.0, 1.0)
    frac = np.clip((z - min_elev) / (max_elev - min_elev), 0.0, 1.0)
    tint = np.stack([np.interp(frac, TINT_STOPS, TINT_COLORS[:, k])
                     for k in range(3)], axis=-1)
    rgb = tint * (0.35 + 0.65 * hs[..., None])
    rgba = np.empty(z.shape + (4,), dtype=np.uint8)
    rgba[..., :3] = np.round(rgb * 255.0).astype(np.uint8)
    rgba[..., 3] = np.where(nodata, 0, 255)
    return rgba


def main():
    parser = argparse.ArgumentParser(
        description="Make a shaded-relief PNG and world file from SRTM tiles")
    parser.add_argument('--dem_dir', required=True,
                        help='directory holding the .hgt tiles')
    parser.add_argument('--south', type=int, required=True)
    parser.add_argument('--north', type=int, required=True)
    parser.add_argument('--west', type=int, required=True)
    parser.add_argument('--east', type=int, required=True)
    parser.add_argument('--decimate', type=int, default=1,
                        help='keep every Nth sample (default 1)')
    parser.add_argument('--min_elev', type=float, default=1000.0,
                        help='elevation (m) at the bottom of the tint')
    parser.add_argument('--max_elev', type=float, default=4400.0,
                        help='elevation (m) at the top of the tint')
    parser.add_argument('--exaggeration', type=float, default=1.0,
                        help='vertical exaggeration for the shading')
    parser.add_argument('--output', required=True,
                        help='output path without extension')
    args = parser.parse_args()

    if args.north <= args.south or args.east <= args.west:
        sys.exit("ERROR - need north > south and east > west")
    if args.decimate < 1:
        sys.exit("ERROR - decimate must be >= 1")

    elev, per_deg = mosaic(args.dem_dir, args.south, args.north,
                           args.west, args.east)
    elev = elev[::args.decimate, ::args.decimate]
    dlat = args.decimate / per_deg
    rgba = shade(elev, dlat, 0.5 * (args.south + args.north),
                 args.min_elev, args.max_elev, args.exaggeration)

    png_path = args.output + '.png'
    Image.fromarray(rgba).save(png_path)

    # SRTM samples sit on whole-degree lines, so the upper-left sample
    # is at (north, west); a world file gives the pixel centre.
    with open(args.output + '.pgw', 'w') as wf:
        wf.write(f"{dlat:.12f}\n0.0\n0.0\n{-dlat:.12f}\n"
                 f"{float(args.west):.12f}\n{float(args.north):.12f}\n")

    print(f"Wrote {png_path} ({rgba.shape[1]} x {rgba.shape[0]}, "
          f"{dlat * 3600.0:g} arc-sec) and {args.output}.pgw")


if __name__ == '__main__':
    main()
