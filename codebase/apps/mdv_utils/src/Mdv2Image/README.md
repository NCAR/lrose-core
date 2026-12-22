# Mdv2Image

Writes the fields of an MDV file as images, one per field and plane:

- RGBA image fields (`Mdvx::ENCODING_RGBA32`, as written by Image2Mdv)
  keep their own colours and transparency.
- Data fields are coloured with a colour scale: the CIDD/Lucid
  `.colors` files (or Lucid's XML colour maps), read with the `qtplot`
  `ColorMap` class that Lucid uses. Missing data, and values outside
  the scale, are transparent. A field with no colour scale gets a
  rainbow over its data range, with a warning.

Images are written with Qt (`QImage`, QtCore and QtGui only; no display
needed): PNG, JPEG, BMP. TIFFs are written with libtiff, as
deflate-compressed 8-bit RGBA, if the build has it (`libtiff-devel`,
`libtiff-dev`), and otherwise with the Qt imageformats plugins
(`qt6-qtimageformats` or `qt6-image-formats-plugins`). JPEG has no
transparency, so transparent pixels come out black.

## Usage

```
Mdv2Image -f file.mdv -outdir /tmp/images
Mdv2Image -url $DATA_DIR/mdv/relief -time "2015 06 25 00 00 00" -height 600
Mdv2Image -params Mdv2Image.params -f radar.mdv -field DBZ -field ZDR
```

`Mdv2Image -h` lists the arguments; `Mdv2Image -print_params` the
parameters. Colour scales are set with `color_scale_dir` and
`color_scales` (field name and file). `read_composite` writes the
column maximum instead of every plane.

Output names are `field[_yyyymmddhhmmss][_plane].type`, the time with
`include_time_in_fname`, the plane number when the field has more than
one plane.

## World files

With `write_world_file` (default), each image gets a world file
(`.pgw` for PNG, `.jgw` for JPEG, ...) giving the pixel size and the
centre of the upper-left pixel, scaled with the image if `height` is
set. Image2Mdv reads these, so an image can be converted back onto the
same grid. Coordinates are degrees for lat/lon grids, metres for
projected grids (`world_file_in_meters`); there is no world file for
radar polar or vertical-section grids.

## GeoTIFF

With `write_geotiff_tags` (default) and a libtiff build, TIFFs of
lat/lon grids are GeoTIFFs: WGS84 lat/lon (EPSG:4326), PixelIsArea,
with the pixel size and the north-west corner of the image, scaled
with the image if `height` is set. Image2Mdv and GIS tools such as
QGIS and GDAL then place the image without a world file. A lat/lon
field written this way and read back with Image2Mdv gives the same
grid and cells.

Projected grids get no GeoTIFF tags. MDV projections use a spherical
earth; tagged as the usual ellipsoidal systems, the image would be
misplaced, by about 16 km for UTM near 25 N. Their TIFFs carry only
the world file.

## Changes from the earlier Mdv2Image

The earlier version, built on Imlib2, is in
`deprecated/apps/mdv_utils/src/Mdv2Image`. It wrote only RGBA fields:
its colour-scale path for data fields was never finished.

- Data fields are now drawn with colour scales; world files and
  GeoTIFF tags are new.
- Read options kept: reads by path or time, field names or numbers,
  horizontal, vlevel and plane limits, composite, decimation,
  `read_transform_to_linear`. Dropped: `threaded`, `get_mode`,
  `read_set_vlevel_type`, `read_encoding_type`,
  `read_compression_type`, `read_scaling_type`,
  `set_latest_valid_mod_time`, and the forecast search weights and
  constraints. Old parameter files load, with warnings for these.
- Fixed: `output_dir` was joined to the file name without a `/`; the
  name had a trailing `_` when the time was left out.
- New command-line options: `-f` (several files), `-url`, `-time`,
  `-margin`, `-field`, `-height`, `-type`, `-outdir`.
