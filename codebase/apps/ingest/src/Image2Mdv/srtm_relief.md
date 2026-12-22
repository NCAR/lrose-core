# Shaded-relief images from SRTM

`scripts/make_srtm_relief.py` makes a shaded-relief image, with a
world file, from SRTM elevation tiles. The image is on a regular
lat/lon grid, so Image2Mdv can turn it into an RGBA MDV field, such as
a basemap for Lucid (CIDD's land use), from the world file alone. This is the
recommended way to get terrain into an image (see the README):
elevation data is turned into a picture first, then converted.

SRTM is public domain. LROSE projects often have the tiles already
(CartBeamBlock uses them), and making the image ourselves gives a grid
we control exactly, which makes alignment checks easy.

The script needs Python 3 with numpy and Pillow.

## Example: the KFTG (Colorado Front Range) test image

```
make_srtm_relief.py --dem_dir ~/data/TitanDP/Terrain/DEM/SRTM3 \
  --south 37 --north 42 --west -107 --east -102 --decimate 4 \
  --output front_range
```

This writes `front_range.png` (1501 x 1501 RGBA, 12 arc-seconds or
about 370 m per pixel) and `front_range.pgw`. Convert it with:

```
Image2Mdv -f front_range.png -outdir $DATA_DIR/mdv/relief \
  -time "2015 06 26 00 00 00"
```

Image2Mdv takes the grid from the `.pgw` (`in_projection =
PROJ_LATLON`, the default). As a basemap, any data time will do:
Lucid searches for it across about 66 years. As a main field or
overlay, choose a time near the data the image will be shown with, so
that the field's time search finds it.

## Procedure

1. **Join the tiles.** The script reads the `.hgt` tiles covering
   the requested whole-degree box. Each tile covers one degree and is
   named for its south-west corner (`N39W105.hgt`). SRTM3 tiles are
   1201 x 1201 and SRTM1 tiles 3601 x 3601, big-endian 16-bit
   integers, with rows from north to south. Neighbouring tiles share
   their edge rows and columns, so the tiles are placed one degree
   apart with the shared edge overlapping. SRTM1 and SRTM3 tiles
   cannot be mixed. Missing tiles, and SRTM voids (values below
   -1000), become no-data, with a warning for missing tiles.

2. **Thin it out.** `--decimate N` keeps every Nth sample in each
   direction. For SRTM3, 4 gives 12 arc-seconds, about 370 m; 2 gives
   about 185 m, but a 5-degree box is then 3001 x 3001, 36 MB before
   compression.

3. **Shade the slopes.** A standard hillshade, with the sun in the
   north-west (azimuth 315 degrees) at 45 degrees elevation:
   - slopes come from `np.gradient`, with the north-south spacing at
     111,195 m per degree and the east-west spacing scaled by the
     cosine of the box's middle latitude;
   - brightness = sin(sun elevation) cos(slope) +
     cos(sun elevation) sin(slope) cos(sun azimuth - slope direction),
     clipped to 0-1;
   - `--exaggeration` multiplies the heights before the slopes are
     taken, to bring out low relief.

4. **Colour by height.** The elevation, scaled between `--min_elev`
   (default 1000 m) and `--max_elev` (default 4400 m), is interpolated
   through six colours: green plains, tan, brown, olive, grey rock and
   white peaks.

5. **Combine the two.** Each pixel's colour is
   tint x (0.35 + 0.65 x brightness), so slopes facing away from the
   sun keep 35% of their colour. No-data pixels get alpha 0
   (transparent), so the layers beneath show through in the display;
   all others get alpha 255.

6. **Write the image and world file.** `<output>.png` and
   `<output>.pgw`. SRTM samples lie on whole-degree lines, so the
   centre of the upper-left pixel is exactly (north, west), and the
   pixel size is the sample spacing times the decimation (1/300 degree
   for SRTM3 with `--decimate 4`).

## Limits

- **Shading approximations:** the hillshade uses a spherical earth
  and one cos(latitude) for the whole image. That is fine for a
  picture, but it is not a geodetic slope calculation.
- **Colour range:** the default tint range is tuned for the Colorado
  plains and mountains. For other areas set `--min_elev` and
  `--max_elev` to the area's heights; near sea level, for example,
  `--min_elev 0 --max_elev 1500`.
- **Edges:** the outermost row and column get cruder slopes, since
  `np.gradient` can only look one way there.
- **Whole degrees only:** the box is given in whole degrees. To cut a
  smaller area, write the MDV field out with Mdv2Image and
  `read_set_horiz_limits`, then convert it back with Image2Mdv.
