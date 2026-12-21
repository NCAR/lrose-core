# Image2Mdv

Converts image files into MDV files holding one RGBA image field
(`Mdvx::ENCODING_RGBA32`), for display as images by Lucid and CIDD:
background relief or land-use maps, for example.

The image is read with Qt (`QImage`, QtCore and QtGui only; no display
needed). PNG, JPEG, BMP and GIF work with a standard Qt install; TIFF
needs the Qt imageformats plugins (`qt6-qtimageformats` on RHEL-family
and Fedora, `qt6-image-formats-plugins` on Debian and Ubuntu).

## Usage

```
Image2Mdv -f front_range.png -outdir $DATA_DIR/mdv/relief \
  -time "2015 06 25 00 00 00"
Image2Mdv -i image.jpg -o /tmp/image.mdv
Image2Mdv -params Image2Mdv.params        # realtime_mode = TRUE
```

`Image2Mdv -h` lists the arguments; `Image2Mdv -print_params` the
parameters.

## Grid

The grid comes from a world file next to the image, if there is one
(`front_range.png` + `front_range.pgw`; also `.jgw`, `.tfw`, `.pngw`,
`.wld`), or else from the `grid` parameter. Both give the centre of the
upper-left pixel and the pixel size, in degrees for `PROJ_LATLON` and
km otherwise (world files for projected images are taken as metres;
see `world_file_in_meters`). Rotated world files are rejected.

## Output format

Native MDV by default (`output_format = OUTPUT_MDV`), which CIDD and
older LROSE builds read. `OUTPUT_NCF` writes MDV NetCDF: the RGBA field
is a 32-bit int variable marked `mdv_encoding_type = "RGBA32"`, read
back as RGBA by the Mdv library from December 2026 on. Earlier
versions of the library wrote RGBA fields to NetCDF as floats,
corrupting the colours, so older builds cannot use either the NetCDF
files from this version or their own.

## Test images

`scripts/make_srtm_relief.py` makes a shaded-relief PNG and world file
from SRTM elevation tiles. See its header for the KFTG (Colorado Front
Range) example.

## Changes from the earlier Image2Mdv

The earlier version, built on Imlib2, is in
`deprecated/apps/ingest/src/Image2Mdv`. Its parameter files mostly
still load. Differences:

- `debug` is now `DEBUG_OFF`, `DEBUG_NORM` or `DEBUG_VERBOSE`, not
  TRUE/FALSE.
- `log_dir` and `create_image_mdv_file` (the red-channel data mode) are
  gone.
- The projections `ARTCC`, `POLAR_ST_ELLIP`, `CYL_EQUIDIST` and
  `POLAR_RADAR` are gone; `TRANS_MERCATOR`, `ALBERS` and `LAMBERT_AZIM`
  are new. Projections are set up through `MdvxProj`; the meaning of
  `param1` to `param4` for each is in the `in_projection` help.
- Fixed: `proj.param2` was written to two projection parameters,
  `param3` to the wrong one and `param4` not at all; the south edge
  of the grid was one pixel too far south; a file that failed to load
  was still processed.
- New: world files; the image's own alpha channel (`use_image_alpha`);
  `set_RGB_transparent`; `data_time_source` and `-time`;
  `valid_period_secs`; `output_format`; several images in one run
  with `-f`.
- Compression is gzip, not bzip2.
