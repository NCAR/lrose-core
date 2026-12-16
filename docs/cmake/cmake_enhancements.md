# CMake configuration: review and enhancements

A review of the lrose-core CMake configuration (December 2026), on
branch `cmake-legacy-makefiles`. It lists bugs found, what was fixed,
and improvements still open. For the overall transition, see
[cmake_transition_status.md](./cmake_transition_status.md); the
"Deferred: CMake work" list there overlaps with section 3 below.

Overall the design is sound: `cmake/LroseSelect.cmake` is clean, the
presets are a good interface for lrose-bootstrap, and the per-target
problems come mostly from the generated boilerplate in each
`CMakeLists.txt`.

## Terms

- **Manifest**: a `CMakeLists.txt` that only lists which libraries or
  apps to build, with no build rules of its own. This is a project
  term, not a CMake one.
  - Library manifest: `codebase/libs/CMakeLists.txt`, one
    `lrose_add_lib(<dir>)` line per library (31).
  - App manifests: the 22 `codebase/apps/<category>/src/CMakeLists.txt`
    files, one `lrose_add_app(<dir>)` line per app (534).
  - `codebase/apps/CMakeLists.txt` steps into each category with
    `add_subdirectory()`, and has one entry itself,
    `lrose_add_app(scripts)`.
- **Per-target `CMakeLists.txt`**: e.g.
  `codebase/libs/toolsa/src/CMakeLists.txt` or
  `codebase/apps/Radx/src/RadxConvert/CMakeLists.txt`. Sources, include
  paths, link libraries and install rules for one library or app.

"Add it to its manifest" means adding the `lrose_add_lib()` /
`lrose_add_app()` line, not editing the target's own `CMakeLists.txt`.

## 1. Bugs

| Bug | Status |
|---|---|
| `set(CMAKE_PREFIX_PATH ".../codebase/build/cmake")` pointed at a directory that does not exist, and as a plain variable it hid `-DCMAKE_PREFIX_PATH=...` from the command line. | Fixed: removed. |
| On Linux, `set(CMAKE_EXE_LINKER_FLAGS "-Wl,--enable-new-dtags")` replaced the flags, dropping `LDFLAGS` (conda, Debian, Spack) and `-DCMAKE_EXE_LINKER_FLAGS`. | Fixed: `string(APPEND ...)`. |
| `set(CMAKE_VERBOSE_MAKEFILE OFF)` hid `-DCMAKE_VERBOSE_MAKEFILE=ON`. | Fixed: removed (OFF is the default). |
| `set(CMAKE_IGNORE_PREFIX_PATH ...)` hid a value given with `-D`. | Fixed: `list(APPEND ...)`. |
| `find_package(NETCDF)` matched netCDF-C's `netCDFConfig.cmake` only on a case-insensitive file system (macOS). On Linux it found nothing, and builds relied on the hard-coded `/usr/...` fallbacks in every `CMakeLists.txt`. | Fixed: `find_package(netCDF)`. The per-target files already use the `netCDF_INCLUDE_DIR`, `netCDF_LIB_DIR` and `netCDF_INSTALL_PREFIX` variables that config file sets. Not tested on Linux. |
| `CMAKE_DISABLE_FINE_PACKAGE_OpenGL` (typo for `FIND`), in HawkEye, HawkEdit, IpsEye, Lucid, Sprite and qtplot. Applies to mamba builds on macOS only. | Fixed spelling. Not exercised: in the `mamba-macos` builds tested so far, Qt is not found, so these targets are left out. If a mamba build with Qt then fails to find Qt6Gui (which looks for OpenGL), remove these lines instead. |
| `message(FATAL_ERROR, "Qt not found.")` in the same 6 files: the comma makes it a plain message. Unreachable now that `REQUIRES QT` gates these targets. | Fixed: removed, so nobody makes it fatal by mistake. |
| `CMAKE_C_COMPILER_NAMES` / `CMAKE_CXX_COMPILER_NAMES` set after `project()`, so they had no effect. | Fixed: removed. |
| `foreach(_variableName ${_variableNames})` debug loops iterated over a variable that was never set. | Fixed: removed. |
| `CMAKE_MODULE_PATH` pointed at `build/cmake/` (via `${CMAKE_SOURCE_DIR}/..`, which is outside the tree when configuring from the root), which holds no modules. | Fixed: appends the top-level `cmake/` directory. |
| `FETCHCONTENT_QUIET` set, but FetchContent is not used. | Fixed: removed. |
| `cmake_minimum_required(VERSION 3.7)` in `CMakeLists.txt` and `codebase/CMakeLists.txt`: CMake 4 warns, and every policy since 3.7 used the old behaviour. | Fixed: 3.16 (Ubuntu 20.04's CMake, and what the Qt targets already required). Not higher, so older Linux hosts can still configure without a preset. The presets need 3.21 anyway. The CMP0071 setting is now implied; CMP0100 is set with `if(POLICY ...)`. |
| `makeTdrpParams()` / `makeTdrpSingleton()` hard-coded `${CMAKE_BINARY_DIR}/codebase/apps/tdrp/src/tdrp_gen/tdrp_gen`, which breaks with `CMAKE_RUNTIME_OUTPUT_DIRECTORY` or a multi-config generator, and used shell syntax (`export ... && cd ... &&`). | Fixed: `$<TARGET_FILE:tdrp_gen>`, `WORKING_DIRECTORY`, `cmake -E env`, one shared helper. |
| A library left out of a partial build was linked silently from an earlier install: targets link LROSE libraries by bare name (`link_libraries(toolsa)`), with `${CMAKE_INSTALL_PREFIX}/lib` on the link path. | Fixed: configure now fails, listing each target and the LROSE library it links that is not in the build (`_lrose_check_lib_links()` in `LroseSelect.cmake`). The install-prefix include and link paths were removed on 2026-12-15 (see section 3). |

### TDRP: tracked Params files (decided: keep them)

- **Decision (2026-12-15): the generated TDRP classes stay checked
  in**: `Params.cc` / `Params.hh` (489 pairs under `codebase/`, and 252
  `Params.cc` in `deprecated/`, which is not built) and the other
  classes with a generation rule (`HeaderParams`, `FiltAlgParams`, the
  library parameter classes). They are the easiest place to read an
  app's parameters, on GitHub or in a fresh clone, without building.
  See "Decisions" in the status file.
- **Done (2026-12-15, fcb3094f7)**: all of them regenerated with the
  current `tdrp_gen`. The differences were generator changes only (for
  example, the copy constructor no longer calls `source.sync()`); no
  parameter definitions changed. Builds no longer rewrite tracked
  files. Not regenerated: the 6 Lucid `C*_P` classes, whose rules are
  commented out, so they still have older output.
- `makeTdrpParams()` writes `Params.cc` / `Params.hh` into the source
  tree when the `paramdef` is newer; the output matches the checked-in
  files.
- Rule: edit the `paramdef`, regenerate, and commit the generated
  files with it. After a change to `tdrp_gen` output, regenerate and
  commit them all.
- Not added, on purpose: a dependency on the `tdrp_gen` file. It would
  rerun `tdrp_gen` and recompile `Params` for every app whenever
  `tdrp_gen` is rebuilt. With the checked-in files kept current, the
  rule above covers the only case it would catch.
- Considered and rejected: generating `Params.*` into the build tree
  and removing the tracked copies. Both builds were tested and work
  that way (see the history file), but it loses the readable copies.
- Done (2026-12-15): a malformed optional item in a `paramdef` (e.g.
  no `;` after `p_descr`) now makes `tdrp_gen` fail, so the build
  stops. Before, it printed a `TDRP_ERROR` but exited 0 and wrote the
  class with that field empty.
- Still open (status file, "Deferred: CMake work", item 3): pass an
  explicit target name instead of `${PROJECT_NAME}`.

## 2. Mamba build isolation (open)

In the `mamba-macos` build caches, `HDF5_C_LIBRARY_hdf5` is
`/opt/homebrew/lib/libhdf5.dylib`, and Qt and netCDF are not found by
CMake, despite `CMAKE_SYSTEM_IGNORE_PREFIX_PATH` listing
`/opt/homebrew`. The build links because each target adds
`${MINIFORGE_ROOT}/include` and `/lib` by hand.

Suggested:

- Default `MINIFORGE_ROOT` to `$ENV{CONDA_PREFIX}` when set, instead
  of `~/miniforge3`.
- Put it on `CMAKE_PREFIX_PATH` (or `CMAKE_FIND_ROOT_PATH`), so that
  `find_package` finds the environment's HDF5, netCDF and Qt, instead
  of turning off system paths and adding include and link directories
  per target.
- The mamba build used Apple's `/usr/bin/c++`, not conda's compiler.
  That is fine if intended.

## 3. Structural improvements (after go-live)

Matches deferred item 4 of the status file. In order of payoff:

1. **Usage requirements on libraries.** Each library declares
   `target_include_directories(toolsa PUBLIC include)` and
   `target_link_libraries(toolsa PUBLIC didss ...)`; each app then
   needs only `target_link_libraries(RadxConvert PRIVATE dsdata Radx)`.
   - Started (2026-12-13): each library links its dependencies, but
     PRIVATE, to record them in its `.so` (see "Libraries record their
     dependencies" in [cmake_transition_history.md](./cmake_transition_history.md)). Making
     them PUBLIC, with include directories, is what remains.
   - Then install a CMake package (`install(EXPORT ...)` plus
     `LROSEConfig.cmake`), so projects outside lrose-core (vortrac,
     samurai, fractl) use `find_package(LROSE)` and
     `target_link_libraries(vortrac PRIVATE LROSE::Radx)`. CMake then
     works out the full library set and a deterministic link order from
     the recorded dependencies, which also covers the static libraries
     on macOS, where a `.so` cannot carry them. That replaces the
     hand-written `LROSE_LIBRARIES` lists in those projects'
     `lrose-config.cmake`, where library order went wrong (`tdrp`
     before `Radx`, 2026-12-13). One large library was considered
     instead and rejected: every program would pull in Qt, X11, FFTW
     and netCDF, and every change would relink everything.
   - Replaces the 31 `include_directories` lines in every app, which
     include `qtplot`, `cidd` and `rapplot` even when they are not built.
   - Removes duplicated `z` / `bz2` link lines and hand-tuned link order
     (the cause of the MdvCreateConstantFile and ShapeAscii2Map fixes).
   - Lets `LROSE_LIBS` resolve library dependencies, so the samurai
     allowlist shrinks to what samurai links directly.
   - Done separately (2026-12-15): `include_directories(${CMAKE_INSTALL_PREFIX}/include)`,
     `link_directories(${CMAKE_INSTALL_PREFIX}/lib)` and
     `-L${CMAKE_INSTALL_PREFIX}/lib` removed from every target. They
     could pick up stale headers from an earlier install, and put the
     install directory first on a build-tree program's RUNPATH, so it
     loaded the installed libraries instead of the ones just built.
2. **Central dependency discovery with imported targets.**
   `HDF5::HDF5`, `netCDF::netcdf`, `ZLIB::ZLIB`, `BZip2::BZip2`, FFTW,
   `X11::X11`, in one `cmake/LroseDeps.cmake`. Removes the ~50-line
   `MAMBA_BUILD` / `/usr/lib/x86_64-linux-gnu/hdf5/serial` /
   `/usr/local` block copied into about 565 files.
3. **Qt imported targets instead of pkg-config.** `Qt6::Widgets` (or
   `Qt5::...`) instead of `pkg_search_module`. Removes the pkg-config
   requirement for Qt builds, and the per-target `find_package(...
   PATHS /usr /usr/local/opt/qt NO_DEFAULT_PATH)` and Homebrew Cellar
   globs in 6 files.
4. **Compiler settings as properties.** Done (2026-12-13):
   `CMAKE_CXX_STANDARD 17` for Qt5 and Qt6, `CMAKE_CXX_STANDARD_REQUIRED
   ON`, `CMAKE_CXX_EXTENSIONS OFF` instead of `-std=` in
   `CMAKE_CXX_FLAGS`. Still open: `CMAKE_POSITION_INDEPENDENT_CODE ON` instead of `-fPIC`;
   `add_compile_definitions(NO_JASPER_LIB)`.
5. **A thin `lrose_add_executable()` helper** wrapping TDRP generation,
   RPATH and install. Most app `CMakeLists.txt` files shrink to about
   10 lines.
6. **Remove nested `project()` calls**, in `codebase/` and each
   manifest and target (after TDRP no longer uses `${PROJECT_NAME}`).
7. **Installed package config** (`find_package(LROSE)`) if anything
   outside lrose-core needs it; see "`lrose-config`" in the status file.

## 4. Smaller items (open)

- `install(DIRECTORY include/ ... PATTERN "*.h" ...)` in the library
  files has no `FILES_MATCHING`, so the patterns do nothing and every
  file under `include/` is installed, e.g. `CMakeLists.txt.template`,
  `Config.h.in`, `README` and `.txt` files. Some non-header files may be
  wanted (`Mdv/mdv/mf_mdv.inc`, `rapplot/prologues/rapplot.ps`), so
  check before adding `FILES_MATCHING`.
- macOS libraries are forced `STATIC`, so the Linux-only
  `$ORIGIN/../lib` RPATH is fine there. Shared libraries on macOS would
  need `@loader_path/../lib`.
- `enable_testing()` is called, but there are no tests. Add smoke tests
  (e.g. `RadxConvert -h`, `TdrpTest`) or drop it.
- `CMakePresets.json`: add `buildPresets` (`cmake --build --preset
  samurai`), and `"CMAKE_EXPORT_COMPILE_COMMANDS": "ON"` in `base` for
  editors and clang tooling.
- `find_package(netCDF)` prints a warning when netCDF has no CMake
  config (e.g. the mamba build). Harmless; add `QUIET` if it is noise.
