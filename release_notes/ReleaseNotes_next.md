# Build system: CMake

* **CMake is now the build for lrose-core.** The checked-in `CMakeLists.txt` files are the build, and are edited directly. The script that used to generate them from the Makefiles (`createCMakeLists.py`) is retired. Builds must be out of source; CMake stops if asked to build in the source tree.

* **Quick build** - `./run_cmake_build`, at the top of lrose-core, configures into `build/default`, builds with one job per CPU and installs into `~/lrose`. For other choices, see `docs/build/LROSE_cmake_build.manual.md`.

* **Presets** - `cmake --preset default` (everything whose dependencies are found), `debug` (the same as a Debug build, into `build/debug`, for development and gdb), `samurai` (the libraries and apps needed by samurai, without Qt or X11, e.g. for supercomputers) and `mamba-macos`. Presets need CMake 3.21; plain `cmake -S . -B build/default` needs 3.16.

* **Choosing what to build** - `LROSE_ENABLE_QT`, `LROSE_ENABLE_X11`, `LROSE_LIBS`, `LROSE_APPS` and `LROSE_EXCLUDE_APPS`. Configure prints a summary of what will be built, and the reason for anything left out. pkg-config is now needed only for Qt builds.

* **Development from the build directory** - programs in a build directory now load the libraries built there, not those in the install directory, so a changed library can be tested and debugged without installing. Builds no longer search the install directory for headers or libraries, so an earlier install cannot hide changes in the source tree. See "Developing and debugging" in `docs/build/LROSE_cmake_build.manual.md`.

* **C++17** for all targets, with Qt 5 or Qt 6.

* **Shared libraries record their dependencies**, and find the other LROSE libraries beside them (`$ORIGIN`). Programs built outside lrose-core (fractl, vortrac, samurai) now link on Debian and Ubuntu, which link with `--as-needed`.

* **Repository layout** - the top-level `build/` directory has been removed. CMake modules are in `cmake/`, code-maintenance tools in `tools/`, the CMake transition notes in `docs/cmake/`, and the legacy make build in `deprecated/build/`. Builds go in subdirectories of `build/`, which is ignored by git: each preset uses `build/<preset>`, and `run_cmake_build` uses `build/default`.

# Legacy make build (fall-back)

* The Makefiles are now stored as `Makefile.legacy`. The legacy make build is kept for a while as a fall-back, for the full lrose-core build only:

  ```
  tools/build_lrose_legacy.py --prefix ~/lrose
  tools/restoreLegacyMakefiles.py --clean   # when done
  ```

  Package (partial) builds of the legacy system have been removed; use the CMake presets instead. The legacy build will be retired in a future release. The tag `pre-cmake-only` marks the last revision before the move to CMake.

* `lrose-config` and `lib/pkgconfig/lrose.pc` are installed only by the legacy build.

* Fixes: the legacy build no longer needs an earlier LROSE install on `PATH` (it uses the `tdrp_gen` it has just built), and `Params.hh` is now generated before any source that includes it.

# TDRP

* **All generated TDRP classes regenerated** with the current `tdrp_gen` (`Params.cc`/`Params.hh` in every app, and the other TDRP classes such as `HeaderParams` and the library parameter classes). Changes from the newer generator: the copy constructor and assignment operator no longer call `sync()` on the source object, so several threads can copy the same object safely; a `virtual` destructor; `isArgValidN()`; and the usage text shows the `--params` style options. No parameter definitions changed. Builds no longer rewrite these checked-in files.

* **tdrp_gen** - a malformed optional item in a `paramdef` file (for example, no `;` after `p_descr`, `p_help`, `p_header` or `p_text`) is now an error, and stops the build. Before, `tdrp_gen` printed an error but still wrote the class with that field empty.

* The generated files stay checked in, so that an app's parameters can be read without building. After editing a `paramdef` file, regenerate and commit the generated files with it.

* **apps/Radx/RadxSim, apps/mdv_utils/MdvSim and apps/spdb_utils/SpdbSim** - fixed a syntax error in the `paramdef` files, which left the program description empty.

# Titan

* **New: TitanDP** (`apps/titan/TitanDP`), a dual-polarization version of Titan, under development. It identifies and tracks storms on reflectivity, and gives the same storms and tracks as Titan on the test cases. It writes a pair of NetCDF files per day, `YYYYMMDD.titandp.storms.nc` and `YYYYMMDD.titandp.tracks.nc`, and can retrack existing storms files with other tracking parameters (`-mode RETRACK`). The file format will gain columns in later releases; files written now will stay readable. Design and test docs are in `docs/titan`, starting with `TitanDP_plan.md`.
  * **Enhanced storm properties**, each group off by default, so that with all of them off the Titan properties are unchanged: temperature levels and the storm fractions above and below them (`compute_temp_props`), PID class fractions and derived hail and graupel properties (`compute_pid_props`), ECCO echo type fractions (`compute_echo_type_props`), ZDR and KDP columns (`compute_zdr_kdp_columns`), per-layer properties, among them the dominant PID class and group of each layer for time-height plots (`compute_layer_props`), fixed-bin histograms of any field (`compute_histograms`), statistics of any field over each storm (`compute_storm_stats`), terrain and data-quality properties (`compute_terrain_props`), and the model winds at each storm (`store_model_winds`). The precip flux is also computed from a QPE or precip rate field when one is present (`dp_precip_flux`). The input fields other than the reflectivity are listed by role in `ancillary_input_fields`, and are read only when an enabled property needs them.
  * New library code in `libs/titan` (namespace `titan_dp`, headers in `titan/dp`) for the TitanDP data model and files.
  * New apps: `PrintTitanDP` (prints TitanDP files, or with `-v5` in the Titan v5 layout) and `TitanDPTest` (unit tests and timing).

* **New in Lucid: a TITAN storm and track display** for TitanDP files, under development (set `titan_active`; the Titan menu on the main menu bar opens the Plan view settings, Track selection settings, Time history and Data summary windows). It reads the TitanDP day files directly from `titan_data_dir`, draws the storms and tracks in the plan view (shapes, past and future, forecasts, vectors, annotation by any storm property), selects a complex, simple or partial track by clicking or from a track table, can step the time controller scan by scan ("TITAN scans?"), and plots the selected track's properties in a time-history window: time series, time-height images and stacked distributions of any storm column, the dual-polarization properties included. The main menu's "Movie" is now "Time". Titan v5 files are not supported; Rview stays the display for them.

* **Rview, TimeHist and the other `DsTitanServer` clients can show TitanDP output.** `TitanServer` (`libs/titan`) reads TitanDP files as well as Titan v5 files, and serves them in the v5 structures; set the storm data URL to the TitanDP storms directory. A directory holding both formats is an error. The `TitanServer` class layout changed, so programs built outside lrose-core that link `libtitan` must be rebuilt.

* **Titan v5 NetCDF files: groups are now nested as in the TITAN data model** (`TitanData.pdf`). `TitanFile` (`libs/titan`), used by `Tstorms2NetCDF`, wrote every group at the root of the file; `gprops`, `layers`, `hist`, `runs` and `proj_runs` are now inside `storms`, and `simple`, `complex` and `entries` inside `tracks`. lrose-core reads both layouts, and appends to an older file in its own layout. **Other programs that read these files (Python scripts, for example) need to look for the groups in their new place**, or in both.

* **Tstorms2NetCDF** - every file after the first of a multi-file run was written with the previous file's counts. Each input file now gets a new output object.

* **DsTitanServer, PrintTitanServer** - a request for a single track that is not in the tracks file crashed the server; it now returns an error.

* **PrintTitanFiles** - for a NetCDF file, prints storms and tracks by default; `-full` now prints the track scan index (it printed zeros).

* **Titan** - the temperature-override message from the sounding is printed only at the verbose debug level.

# Latest data info and file message queues (FMQ)

* **The `Fmq` base class has moved from `libs/Fmq` to `libs/didss`**, with its storage classes (`FmqDevice`, `FmqDeviceFile`, `FmqDeviceShmem`), so that `LdataInfo` can use it. Include `<didss/Fmq.hh>` in new code; `<Fmq/Fmq.hh>` and the device headers still work, as forwarding headers, and will be removed in a later release. `DsFmq`, `DsRadarQueue` and the other derived classes stay in `libs/Fmq`. The symbols are now in `libdidss`, so programs built outside lrose-core that use FMQs must be rebuilt.
  * Data mapper registration (`setRegisterWithDmap`) is now done by `DsFmq` and its subclasses; on a plain `Fmq` it does nothing, since `libs/didss` cannot call the data mapper client. Code that registers a plain `Fmq` should use `DsFmq`.
  * New: `Fmq::setCreateFormat()` chooses the layout of a queue the object creates (64-bit by default, or the 32-bit layout readable by older builds); `Fmq::getFormat()` and `Fmq::fractionUsed()`.

* **The toolsa FMQ C library (`toolsa/fmq.h`, the `FMQ_*` functions) has been removed.** It was limited to 32-bit sizes and times. Code outside lrose-core that used it should move to the `Fmq` class.

* **LdataInfo** (`_latest_data_info` files) now uses the `Fmq` class for its queue (`_latest_data_info.stat`, `.buf`), so it reads and writes both the 32-bit layout of older builds and the 64-bit layout. An existing queue keeps its layout; a new queue is created in the 64-bit layout, unless `LDATA_FMQ_FORMAT=32` is set. **At a site where older and newer builds read the same directories**, set `LDATA_FMQ_FORMAT=32` until all are upgraded: older builds cannot open a 64-bit queue (their readers fall back to the XML file; their writers report an error writing the queue but still update the XML file, leaving the queue as it is, and newer readers pick up those updates from the XML file).
  * **The old ASCII `_latest_data_info` file is no longer written or read.** Readers use the queue, then `_latest_data_info.xml`. `LDATA_AS_ASCII` and `setUseAscii()` no longer have any effect. The queue entries now hold the XML only, without the old binary struct before it, which all versions decode.
  * A reader now also picks up an update written only to the XML file (for example by the Python `ldata` module), when the queue has no new entry.
  * The Python module `libs/python/src/ldata.py` reads and writes `_latest_data_info.xml` instead of the ASCII file, and runs under Python 2 or 3; `push_spdb_files_ftp.py` pushes the XML file.
  * See `docs/runtime/env_vars.md` for `LDATA_FMQ_FORMAT` and `LDATA_AS_XML`.

* **A reader handles the queue being replaced while it runs.** It now notices a queue removed and recreated with the same sizes (before, it kept reading the removed files, and only got updates from the XML file until restarted), and after reopening the queue for any reason it continues after the last update it delivered instead of delivering that update a second time.

* **apps/scripts: `rm_ldata_fmq_files` and `rm_latest_data_info_files`** clean latest data info files out of a data tree, for example to have writers recreate the queues in the 64-bit layout once all builds at a site are new. `rm_ldata_fmq_files` removes only the queue files and can be run while the system runs; `rm_latest_data_info_files` removes all of them, including the old `_latest_data_info` text files, and should be run with the writers stopped. Both now take directories as arguments (default `.`), with `-n` (list only) and `-a` (all owners). **They no longer remove files named `core`.**

* **apps/didss/FmqPrint** replaces `fmq_print`: it prints the status of a queue in either layout, including which layout it is (`-stats`, the default), or the status and every slot (`-slots`).

* **apps/dsserver/DsFileDist** uses the `Fmq` class for its internal error queue.

* **A corrupt FMQ stat file no longer blocks writers.** A queue whose stat file is not valid in either layout (zeroed, overwritten or empty, for example after a disk filled) is re-created, with a warning, when a writer opens it, as in builds before the 64-bit update. Since that update such a queue could not be opened until its files were removed by hand. Readers still fail on it without changing it. Creating a queue now also reports an error if the queue files cannot be initialized, where before it reported success.

* **Other FMQ fixes** (from a review of the 32-bit and 64-bit handling):
  * Entries in 32-bit layout queues are padded exactly as the toolsa library padded them.
  * A reader in blocking mode no longer writes its read position into a queue that has been re-created under it; the read fails and the reader re-opens the queue.
  * A message too long for a 32-bit layout queue is refused instead of truncated.
  * Shared-memory queues are re-created with the requested sizes, not sizes left over from an old queue.
  * `FmqPrintStat` (was `print_stat`) and `FmqPrint` show the stored magic cookie and the layout; device error messages show 64-bit sizes in full; a spurious "Data was skipped" warning on the first read of an empty blocking queue is gone.
  * `Fmq2Fmq`: `output_buf_size` is now 64-bit, so output queues of 2 GB or more can be created. `FmqMon`: byte counts are 64-bit.

* **GenericQueue trigger messages** are again readable by builds from before the 64-bit update: `fireTrigger()` writes the original 136-byte layout whenever the times are within the 32-bit range (to 2038) and the sender name is under 128 characters, and the 64-bit layout only otherwise. `nextTrigger()` reads both.

# ECCO (convective/stratiform partitioning)

* **Freezing and divergence level heights fixed** - `ConvStratFinder` (libs/radar) and `Ecco` interpolated the height of a temperature from the level above the crossing instead of the level below, so the heights came out one level spacing too high. This changes the ECCO echo types (shallow, mid, deep and the stratiform layers) wherever temperature-based levels are used, in the output of Ecco, EccoStats, RadxCartDP, Radx2Grid and Titan (`identify_convective_regions`).

* **Divergence level default is now -25C** (`deep_threshold_temp`, was -12C), as in the ECCO paper (Dixon and Romatschke 2022, https://doi.org/10.1175/JTECH-D-22-0018.1). Params files that set it keep their value.

# MdvSim

* **apps/mdv_utils/MdvSim** - for NetCDF inputs, copies the files and shifts the times in place (`copy_ncf_inputs`, default TRUE), instead of decoding and re-encoding: about 0.1 s per volume instead of about 40 s, and the data are not quantized again. New `output_time_mode` `ARCHIVE_TIMES` (`-archive_times`) keeps the input times, plus `time_offset_secs`, with `replay_rate` setting only the pace. `time_gen` is shifted only for forecast data or when it equals the centroid time. Warns when a product is more than 2 s late.

# MDV library and images

* **Mdv library: RGBA image fields now survive NetCDF.** Writing MDV as NetCDF (the default format) stored an RGBA image field (`ENCODING_RGBA32`) as floats, corrupting the colours. It is now written as a 32-bit int variable marked `mdv_encoding_type = "RGBA32"` and read back as RGBA. Other fields are written as before. Earlier versions cannot read the RGBA fields back as images, and their own NetCDF RGBA files cannot be recovered; write RGBA data as native MDV (`MDV_WRITE_FORMAT=FORMAT_MDV`) for them. CfRadial output skips RGBA fields, with a warning.

* **apps/mdv_utils/MdvConvert** - `compression_type = COMPRESSION_NONE` (or another explicit type) was ignored for fields whose encoding was kept: a compressed input stayed compressed. It is now applied.

* **apps/ingest/Image2Mdv is back**, rewritten with Qt (`QImage`) in place of Imlib2, which had made it hard to build. It converts PNG, JPEG, BMP and GIF images (TIFF with the Qt imageformats plugins) into RGBA MDV files, for image backgrounds in Lucid and CIDD. The grid can come from a world file (`.pgw`, `.jgw`, ...). Fixes to the projection parameters and to a one-pixel grid offset; older parameter files need `debug` changed to `DEBUG_OFF`/`DEBUG_NORM`/`DEBUG_VERBOSE`. See its `README.md`. `scripts/make_srtm_relief.py` makes shaded-relief test images from SRTM elevation tiles.

* **apps/mdv_utils/Mdv2Image is back**, also rewritten with Qt. It writes each field and plane of an MDV file as an image: RGBA fields with their own colours, data fields through CIDD/Lucid colour scales (new: the old version only wrote RGBA fields). It can write a world file with each image, so Image2Mdv reads the image back onto the same grid. See its `README.md`.

* **Lucid: colour scale labels from the colour scale file.** In a CIDD/RAL `.colors` file, text after `!` on an entry is that entry's label (as in `pid.colors`: `7.5 8.5 #1fa51f !gr/sm-hail`). The qtplot `ColorMap` reader used to fold the label into the colour name, losing it (and turning a named colour with a label, such as `red !rain`, black); it now keeps it as `CmapEntry::label`. Lucid's colour scales show the labels centred in their swatches, in place of the values, when at least half the entries have one, as CIDD did.

# Source layout

* **apps/displays** - `apps/cidd` has been renamed `apps/displays`, and the displays have moved there: Lucid, HawkEye, HawkEdit, IpsEye and Sprite from `apps/radar`, and Rview and TimeHist from `apps/titan`. It also keeps the map and colour-scale utilities that were in `apps/cidd`. App names and installed programs are unchanged.

# Deprecated applications

* **apps/tdrp/tdrp_test, apps/titan/bearing2latlon and apps/titan/verify_grid** - moved to `deprecated/`. They used the old C version of TDRP.

# Compiler warnings

Bugs found from compiler warnings (macOS clang), fixed:

* **Memory errors** - pointers to temporary strings used after the string was freed (`_paramsPath` in 10 apps, libs/FiltAlg); a returned pointer to a local string (HawkEdit); `delete` on arrays from `new[]` (File2Dsr, WrfVIL2Mdv, ProSensing2Dsr); a `memset` over a class with a vtable (libs/rapformats Pirep); a reference member bound to a copy (DsrMerge); `std::string` built from NULL (libs/rapformats Amdar, libs/rapmath, libs/Ncxx, HawkEye, IpsEye).
* **libs/toolsa logging** - the format argument of `LOGPRINT`, `LOG_STREAM_ACCUMULATE`, `LOGF` and `LOG_ACCUMULATEF` is now `const char *`: `va_start` on a `std::string` parameter was undefined.
* **Logic errors** - RadxDealias: the first-guess wind direction was wrong by 180 degrees when U was negative and `sign` was not negative (a float compared with the double `PI`). madis2Spdb: the missing value was replaced by the fill value only when debugging, whatever the status. Metar2Symprod: wind barb ticks were placed with `=-` for `-=`. Gini2Mdv: missing `return` when the mandatory data set was not found. Pirep2Symprod, SpectraPrint, sndgIngest, Grib2toNc and Nexrad2Netcdf: smaller errors.
* **Portability** - printf formats for 64-bit integers; variable-length arrays replaced by `std::vector` (RawIQ2NetCDF, AcPolygonStats, AdvectPolygon, Airep2Spdb). On macOS, the linker's duplicate-library warnings are turned off.

# Packaging and releases

* Binary releases are RPM, DEB, Homebrew and conda packages; binary tarballs are no longer produced. Source tarballs no longer include `deprecated/`.

* The CIDD display has been dropped from the packages and build scripts (Lucid replaces it); the utility apps that were in `apps/cidd` remain, now in `apps/displays`. CentOS is no longer supported by the package scripts.

* Build, packaging and release scripts are in [lrose-bootstrap](https://github.com/NCAR/lrose-bootstrap).

* **New dependency: PROJ** - lrose-bootstrap's `scripts/install_linux_packages.py` now installs the PROJ library and headers (`proj` and `proj-devel`; `libproj-dev` and `proj-bin` on Debian and Ubuntu), ahead of moving the map projections in `libs/euclid` to PROJ. This release does not use PROJ yet; a future release will require it. If you install the dependencies yourself, add PROJ now.
  * RHEL 9 and later, and the distributions based on it (AlmaLinux, Rocky Linux, Oracle Linux): `proj-devel` is in CodeReady Builder, which the script enables for that install only.
  * SLES: PROJ is available only with SUSE Package Hub. If it is missing, the script prints a warning and installs everything else.

* **conda (miniforge) package** - changes in lrose-bootstrap's `miniforge/meta.yaml` and `miniforge/install_mamba_packages.linux`:
  * `qt6-wayland` is no longer a dependency on Linux: lrose-core does not need it to build. The Qt displays (HawkEye, HawkEdit, Lucid, ...) use X11, and on a Wayland desktop run through XWayland, which standard GNOME and KDE desktops provide. To run them natively on Wayland, install it in the environment: `mamba install -c conda-forge qt6-wayland`.
  * The package's runtime dependencies were listed at the wrong level of `meta.yaml`, so conda-build ignored them. They are now under `requirements:`, without the build-only entries and the unused `numpy 1.26` pin, which would have held back numpy and Python in the environment. The only new runtime dependency is `xorg-xauth`, for X11 forwarding over ssh.
