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

# Servers and security

* **Servers refuse to run with privilege.** Every server built on the dsserver base classes (`DsProcessServer`, `DsThreadedServer`, `ProcessServer`: the `apps/dsserver` servers, `HsrlSim`, `TsFmq2Tcp`) exits at startup if it runs as root or a root group, is setuid or setgid, or (Linux) holds any capability. There is no override; run servers as an ordinary user.

* **DsServerMgr starts only known data servers, and no longer uses a shell.** The translator part of a URL was used as the name of the program to start, and passed to `system()` and `execvp()`, so a client could run shell commands on the server host. DsServerMgr now starts only servers in the DsLocator table, with plain program names, and never the infrastructure or placeholder entries in that table (`DsServerMgr`, `DataMapper`, `procmap`, `servmap`, `CSpareServer`, `DSpareServer`, `spare_*`); other requests get `SERVICE_DENIED`. A stale server is now killed directly (found through `/proc`, `SIGTERM` then `SIGKILL`) instead of with the `snuff` script; this step is skipped on non-Linux systems.

* **procmap and DataMapper: local registration, open status requests.** Both still answer status requests (`print_procmap -host`, `PrintDataMap -host`, SysView, `auto_restart -m`) from any host, so a whole system can be monitored from one point, but they now accept registration, unregistration and deletion only from processes on their own host. Remote registrations get an error reply and a warning in the server's log.

* **`PROCMAP_HOST` and `PROCMAP_HOST2` are no longer used.** Processes always register with the procmap on their own host (`localhost`). If no procmap is running, the registration is skipped at once, as before. `PROCMAP_DIR` is unchanged. `print_procmap`, `procmap_list_kill` and `ProcmapListKill.py` now default to this host. What changes for existing systems:
  * registering with a procmap on another host (`PROCMAP_HOST` or `PROCMAP_HOST2` set to a remote host) no longer works; query the remote host's procmap instead;
  * processes now register with the local procmap even where `PROCMAP_HOST` was left unset to stop them registering (batch runs, tests); this is harmless;
  * `setenv PROCMAP_HOST ...` lines are ignored and can be removed. Scripts that pass `auto_restart -m $PROCMAP_HOST` should use `-m localhost`.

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

# Repository branches

Old branches of lrose-core on GitHub were deleted in January 2027. Each one was checked against master first: either it was fully merged, or its changes are already in master in another form, or they are no longer needed.

* **Fully merged:** `FMQ_64bit_rebased`, `cfrad2-filename-metadata` (PR #152), `warnings-devel` (PR #156).
* **Merged in another form:** `FMQ_64bit` (the 64-bit FMQ, merged as `FMQ_64bit_rebased`), `qt6` (master builds with Qt 5 or Qt 6), `python3` (the build scripts moved to python3; its two macOS `array.h` workarounds were not kept, because they copied a count of bytes, not of elements).
* **No longer needed:** `conda-build` and `mamba_forge_build` (they used `createCMakeLists.py`, which is retired; the conda build is now in lrose-bootstrap), `RadxQpe_UAE` (UAE-specific RadxQpe changes).
* **Pull requests closed with their branches:** #151 `fix-syntax-error` (master fixed `Fm301RadxFile_write.cc` another way) and #113 `qtplot_build_patch` (the qtplot CMake now finds Qt 5 or Qt 6).

If you have a clone, `git fetch --prune` removes the deleted branches from it. Local branches based on them are not affected.
