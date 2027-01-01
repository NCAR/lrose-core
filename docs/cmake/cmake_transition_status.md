# CMake transition: status

Start here. This file records where the move from the legacy make
system to CMake-only builds stands, what is left to do, and what has
been decided and why. Keep it current: when an open item is done,
remove it here and add a dated entry, with how it was checked, to the
history file.

- [cmake_transition_history.md](./cmake_transition_history.md) - what was done and how it was tested, dated; the pre-go-live plans
- [cmake_transition_plan.md](./cmake_transition_plan.md) - the plan after go-live: next steps, in order, and the decisions they need
- [cmake_enhancements.md](./cmake_enhancements.md) - review of the CMake configuration (2026-12): bugs fixed, improvements still open
- Archived in `deprecated/build/cmake/`: [cmake_transition_plan.txt](../../deprecated/build/cmake/cmake_transition_plan.txt) (original cutover plan, complete), [prepare_for_cmake.txt](../../deprecated/build/cmake/prepare_for_cmake.txt) (bootstrap migration notes, Makefile inventory), [cmake_cleanup.txt](../../deprecated/build/cmake/cmake_cleanup.txt) (target-based modernization ideas). Where they disagree with this file, this file is current.

## Goal

The checked-in `CMakeLists.txt` files are the build. The legacy
Makefiles are kept, renamed to `Makefile.legacy` and stored in
`deprecated/build/legacy_makefiles/`, as a fall-back for users who
still want the make build (`tools/build_lrose_legacy.py`, full build
only). Since 2026-12-22 the legacy build is no longer maintained or
checked: changes go into the `CMakeLists.txt` files only. The
Makefiles will be deleted when the legacy build is retired (see
"Retiring the legacy build").

## Current state

- **Live since 2026-12-14.** lrose-core master (merge 9e523961d) and
  lrose-bootstrap main (d83c4e9) use the CMake-only layout. Both are
  tagged `pre-cmake-only` at their last commit before the merge; use
  bootstrap at that tag to build older releases. The
  `cmake-legacy-makefiles` branches are deleted.
- **CMake build.** 31 libraries (`codebase/libs/CMakeLists.txt`) and
  532 apps (22 category manifests, plus `scripts`), all added with
  `lrose_add_lib()` / `lrose_add_app()`. Presets `default`,
  `release`, `debug`, `debug_release`, `samurai` and `mamba-macos`,
  each building into `build/<preset>`;
  Qt and X11 are optional (see "Build selection").
  C++17. Shared libraries record their LROSE and external
  dependencies, with an `$ORIGIN` RPATH. `run_cmake_build` is the quick
  build (into `build/default`, installed in `$HOME/lrose`).
- **Development** (2026-12-15): no target searches the install
  directory for headers or libraries, so programs in a build
  directory load the libraries built there, and can be run and
  debugged without installing. A syntax error in a `paramdef` stops
  the build.
- **Tested** (details in the history file): full builds on Linux
  (RHEL 9 compatible) and macOS; branch builds and release packaging
  on all 13 release OSs (2026-12-13/14); Qt and X11 off; `samurai` in
  minimal Rocky 9 and openSUSE Leap 15.6 containers, without
  pkg-config, Qt or X11, with samurai built against it; fractl,
  vortrac and samurai built against a full install; source tarballs
  from `git archive`.
- **Layout.** No top-level `build/` (removed 2026-12-15): CMake
  modules in `cmake/`, maintenance tools and the legacy build's entry
  points in `tools/`, these documents in `docs/cmake/`, and the rest
  of the legacy build in `deprecated/build/`.
- **Legacy make build**, kept as a fall-back for the full build only,
  and no longer maintained (2026-12-22): it may drift from the
  CMake build. The 955 `Makefile.legacy` files for `codebase/` are in
  `deprecated/build/legacy_makefiles/codebase/`, under their source
  paths (moved 2026-12-22); the 739 for the deprecated code sit
  beside it in `deprecated/`. `tools/build_lrose_legacy.py` restores
  them as `Makefile` in the source tree. Last built 2026-12-15.
- **TDRP** generated classes stay checked in, regenerated with the
  current `tdrp_gen` on 2026-12-15, so builds no longer rewrite them.
- **lrose-bootstrap** builds with plain cmake and presets, keeps its
  own check scripts and checklists, makes source releases with `git
  archive`, and no longer has CIDD or old-platform files.

## Open items

In rough order. The plan file orders the larger steps.

1. **Tell contributors and users** (go-live step 5): edit
   `CMakeLists.txt` directly, don't run the generator, build out of
   source. Release notes are drafted in
   `release_notes/ReleaseNotes_next.md` (the CMake build,
   `run_cmake_build`, the legacy fall-back and the removal of `build/`).
2. **First real release from bootstrap main.** The release Docker
   builds pull bootstrap main, which now has the new layout. Packaging
   was tested on all 13 OSs only from the branch, with edited copies of
   the Dockerfiles. Run a release from main and check the packages.
3. **Derecho**: ask the users who build there to test the `samurai`
   preset with their compilers, now that `--iscray` and `--isfujitsu`
   are gone (see "Deferred: CMake work", item 2).
4. **Retire the legacy build** (deferred: kept as a fall-back for a
   while). Needs the decisions listed in the plan file (`deprecated/`,
   the qmake `.pro` files). Steps under "Retiring the legacy build".
   Afterwards, remove the `qmake` symlinks from bootstrap's Debian and
   Oracle custom Dockerfiles.
5. **Modernize the CMake configuration**: step 4 of the plan file;
   "Deferred: CMake work" below; the open sections of
   `cmake_enhancements.md` (mamba build isolation, smaller items).
6. **Build selection, step B**, as needed (see "Build selection").
7. **System link directories**: every app still adds `/usr/local/lib`
   (and the netCDF, HDF5 and X11 directories) with
   `link_directories()`, so these come before the build-tree library
   directories on a build-tree program's RUNPATH. An LROSE library left
   in `/usr/local/lib` by an old install would be loaded instead of the
   one just built. Goes away with central dependency discovery
   (imported targets; "Deferred: CMake work", item 4).
8. **`lrose-config`**: confirm that fractl and vortrac don't use it
   (see "`lrose-config`"), then drop it with the legacy build, or
   replace it with an installed CMake package.
9. **CIDD utility apps**: check whether the four apps outside
   `displays/src` that link `libcidd` use it, before removing `libs/cidd`
   (see "CIDD"). The `cidd` category has been renamed `displays`.
10. Optional: move the unbuilt code directories with no
   `CMakeLists.txt` (`libs/forayRal`, `libs/rdi`, `libs/trmm_rsl`,
   `apps/radar/src/TerrainHtServer`, ...; list under "Source trimming"
   in the history file) into `deprecated/`, so source tarballs drop
   them.
11. Found broken, not changed: lrose-bootstrap
    `singularity/lrose_build.def` (wrong script path and options).

## Scripts

| Script | Purpose |
|---|---|
| `tools/build_lrose_legacy.py` | Full legacy build: restores the Makefiles, builds, installs and checks |
| `tools/restoreLegacyMakefiles.py --restore` | Copy each `Makefile.legacy` from `deprecated/build/legacy_makefiles/` to `Makefile` in its source dir, for a legacy build |
| `tools/restoreLegacyMakefiles.py --clean` | Delete each `Makefile` identical to its `.legacy` copy. Lists any that differ, and leaves them. |
| `tools/restoreLegacyMakefiles.py --status` | Report restored, missing and differing Makefiles |
| `deprecated/build/cmake/renameLegacyMakefiles.py` | One-time rename, already run (archived). |
| `deprecated/build/cmake/createCMakeLists.py` | Archived legacy generator. Do not run it: it overwrites hand edits to `CMakeLists.txt`. |

## How to build

Quick build, into `build/default`, installing in `$HOME/lrose`:

```
./run_cmake_build
```

CMake by hand, always out of source:

```
cmake -S . -B build/default -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX=$HOME/lrose
cmake --build build/default -j 8
cmake --install build/default
```

Use one build directory per build type. For development, `cmake
--preset debug` (Debug, `build/debug`), then rebuild the app you are
working on with `cmake --build build/debug --target <app>` and run or
debug it from the build directory, without installing: programs in a
build directory load that directory's libraries. Details in
`docs/build/LROSE_cmake_build.manual.md`, "Developing and debugging".
Keep debug builds out of `/tmp`: on macOS the debug info stays in the
object files, and `/tmp` is cleaned periodically.

Legacy make (fall-back):

```
tools/build_lrose_legacy.py --prefix $HOME/lrose
tools/restoreLegacyMakefiles.py --clean
```

The legacy build compiles in the source tree. Run `--clean` when done,
and before checking out an older revision where `Makefile`s are still
tracked (e.g. `pre-cmake-only`).

## Decisions

| Decision | Reason |
|---|---|
| Rename the Makefiles themselves to `Makefile.legacy`, and delete the templates | The templates did not cover every Makefile. Renaming keeps each Makefile's git history. |
| Visible `.legacy` names, not hidden dot files | The files are kept for reference. Dot files are hidden from `ls`, editors, ripgrep and fd. |
| Keep the `.legacy` files as a fall-back for a while, then delete them | When the legacy build is retired, tag the last revision that has it and delete them. `git show <tag>:<path>/Makefile.legacy` then reads any of them. |
| Store the `codebase/` Makefiles in `deprecated/build/legacy_makefiles/`, and stop maintaining the legacy build (2026-12-22) | The CMake build is settled. Out of `codebase/`, the Makefiles no longer show up beside the code or in searches, and need no matching edits. The tree mirrors `codebase/`, so the restore script still finds each one's source dir. |
| Build into `build/<name>` (2026-12-15) | Until 2026-12-15 `build/` was a tracked directory of build tooling, so builds went to `_build/`. Now each build has its own subdirectory of `build/`: presets use `build/<preset>`, and `run_cmake_build` uses `build/default`, the same tree as the `default` preset. Subdirectories, so that no build tree sits inside another. `_build/` stays in `.gitignore` for older trees. |
| Remove the top-level `build/` directory (done 2026-12-15) | Transition documents to `docs/cmake/`, maintenance tools and `build_lrose_legacy.py` to `tools/`, the rest of the legacy build to `deprecated/build/`. See step 2 of [cmake_transition_plan.md](./cmake_transition_plan.md). |
| Keep the TDRP generated files (`Params.cc`, `Params.hh` and the other TDRP classes) checked in (2026-12-15) | They are the easiest place to read an app's parameters, without building. Both builds would work without them (tested). Edit the `paramdef`, regenerate, and commit both; after a change to `tdrp_gen` output, regenerate and commit them all. |
| Keep the legacy build as an option for a while after go-live, with its includes in `deprecated/build/make_include` | Some users may still want it. Relative include paths make it independent of `LROSE_CORE_DIR` and of `build/`. |
| Retire the Makefiles before modernizing CMake | The checked-in CMakeLists.txt files already build everything. TDRP, imported targets and the other `cmake_cleanup.txt` items do not block retirement. |
| lrose-bootstrap owns build supervision, packaging and releases. lrose-core holds only what its own CMake build needs. | One place for orchestration, no duplicated scripts. See "Repository responsibilities". |
| Drop CIDD (the display) completely, including its Docker image, RPM spec files and 32-bit build | Lucid replaces CIDD. The utility apps in `codebase/apps/cidd/src` stay. |
| No binary tarballs | Binary releases are RPM, DEB, homebrew and conda only. |
| Source tarballs exclude `deprecated/` | It is not built. |
| Merge into master late, after testing everything from the branch | Time for testing before going live, and a short go-live. Bootstrap's `--tag` builds the branch. |
| Bootstrap work goes on a matching branch, merged at go-live, with no support for both layouts at once | Simpler scripts. Only the release maintainer uses the Docker builds, which pull bootstrap's main, so they can be fixed after go-live. |
| Replace `SUB_DIRS` trimming with removing `deprecated/` | Trimming predates `deprecated/`. For the `lrose-core` package it now removes only docs, test data and a few unbuilt directories that CMake never reaches. See "Source trimming". |
| Do not preserve the `_makefiles` package lists. Keep a general conditional-build mechanism: dependency groups, allowlists and presets. | Only samurai (a library-only partial build for supercomputers) and the mamba macOS build (no X11) are needed now. More will probably be needed later, details unknown. See "Build selection". |

## Repository responsibilities

lrose-bootstrap owns build supervision, packaging and releases;
lrose-core holds only what its own CMake build needs. What moved to
bootstrap, and what was deleted from lrose-core, is in the history
file.

### Target interface

lrose-bootstrap uses only these commands from lrose-core, and never calls
a script under `lrose-core/build`:

```
cmake -S <core> -B <build> --preset <name> -DCMAKE_INSTALL_PREFIX=<prefix> [-D<option> ...]
cmake --build <build> -j N
cmake --install <build>        (or --strip)
```

The options and presets are described under "Build selection". The
homebrew `lrose-core.rb` formula already works this way, without a preset.

### Stays in lrose-core

- The CMake tree. CMake modules are in the top-level `cmake/`
  (`LroseSelect.cmake`), and `run_cmake_build` for a quick build.
- Build selection: the `lrose_add_lib()` and `lrose_add_app()` helpers,
  the `LROSE_ENABLE_*`, `LROSE_LIBS`, `LROSE_APPS` and
  `LROSE_EXCLUDE_APPS` options, and `CMakePresets.json`. These name source directories, so they stay with
  the source. See "Build selection".
- The legacy build, until it is retired: `tools/build_lrose_legacy.py`,
  `tools/restoreLegacyMakefiles.py` and `deprecated/build/`.
- Code-maintenance tools that are not build tools, in `tools/`
  (`deprecate/`, `linecount.py`).
- One CMake build guide in `docs/build/`, and user-facing install docs.
- `.gitattributes` `export-ignore` entries, so `git archive` leaves
  `deprecated/` and `Makefile.legacy` files out of source tarballs.

### `lrose-config`

`lrose-config` (and `lib/pkgconfig/lrose.pc`) is generated by
`deprecated/build/scripts/createPkgConfig.py` from
`deprecated/build/templates/lrose-config.template` and
`lrose_libs_order.txt`. Only the legacy build (`tools/build_lrose_legacy.py`)
installs it. The CMake build does not. `build/cmake/lrose-config.cmake`
(2022) was unused, and was deleted in step 3. Nothing in lrose-bootstrap, lrose-displays, lrose-titan,
lrose-devel or homebrew-lrose references it. The homebrew formulas pass
`LROSE_ROOT_DIR` to samurai and fractl instead. samurai does not use
it either: it has its own `cmake/modules/lrose-config.cmake`, which reads
the environment variable `LROSE_INSTALL_DIR` (default
`/usr/local/lrose`), links `kd tdrp Radx Ncxx euclid rapmath toolsa
dataport`, and finds `tdrp_gen` in `$LROSE_INSTALL_DIR/bin`. Not checked:
the fractl and vortrac repositories. If nothing there uses it,
delete it at legacy retirement. If something does, replace it with an
installed CMake package config (`find_package(LROSE)`) during
modernization.

### CIDD

The CIDD display was moved to `deprecated/`. On 2027-01-01
`codebase/apps/cidd` was renamed `codebase/apps/displays`, and the
displays were moved there from `apps/radar` (Lucid, HawkEye, HawkEdit,
IpsEye, Sprite) and `apps/titan` (Rview, TimeHist). It also holds the ten
utility apps that were in `apps/cidd`: CiddParams2JazzXml,
MapCircles, MapGrid, OverlayCreate, Shape2Map, ShapeAscii2Map,
ShapeGridPt2Mdv, fix_map, shapefile2Mapfile, toneDownColorscale. Only
shapefile2Mapfile links `libcidd` and X11. Four apps elsewhere also link
`libcidd`: mdvWindRose, wrfFreezingLevel, wrfLtgPotential,
ASCII2Sounding. Check whether they use it before removing `libs/cidd`.

## Build selection

Replaces the `_makefiles` package lists. None of them are preserved:
lrose-radx, apar, lrose-cidd and the other packages are no longer needed.

### Requirements

Known now:

- **samurai (partial build).** On supercomputers, administrators will
  not install all of the LROSE dependencies. samurai needs a build of
  just the libraries it links, plus `tdrp_gen`, with only the
  dependencies those need.
- **mamba (miniconda) on macOS.** X11 dependencies are not handled
  properly there, so leave out the apps and libraries that need X11.

Not known yet: other conditional builds will probably be needed later.
So the mechanism must be general, and named builds must be cheap to add,
without changing how targets are defined.

Always: report what was left out and why. Never drop a target silently.

### samurai today

From the old `_makefiles/makefile.samurai` package lists and
`deprecated/build/checklists/*_check_list.samurai`:

- Libraries (9): Ncxx, Radx, dataport, euclid, kd, physics, rapmath,
  tdrp, toolsa.
- Apps: the `tdrp` category (the checklist expects `tdrp_gen` and
  `TdrpTest`).
- External headers used by those libraries: netCDF and HDF5 (Ncxx,
  Radx), zlib and bzip2 (Radx, toolsa). No Qt, X11 or fftw.
  `Ncxx/Udunits2.hh` includes `udunits2.h`, but `Udunits2.cc` is not in
  the Ncxx sources.
- `toolsa` includes `didss` headers. That works because the whole source
  tree is present. The `samurai` preset builds, and samurai links
  against it (tested 2026-12-13 in minimal containers; see history).
- samurai's own CMake (samurai c1fb394) requires CMake 3.20. Keep its
  minimum below 3.27: from 3.27, policy CMP0146 removes the FindCUDA
  module, so `find_package(CUDA QUIET)` would find nothing and GPU
  builds would quietly fall back from cuFFTW to FFTW. Raising it needs
  `find_package(CUDAToolkit)` and `CUDA::cufftw` first. Build samurai
  against a `samurai` preset install with
  `env LROSE_INSTALL_DIR=<prefix> cmake -S . -B build ...` (in the
  samurai repository).

### Design

Three layers, all evaluated at configure time.

1. **Dependency groups.** Each library and app manifest entry states the
   dependency groups it needs. A group is enabled when its dependency is
   found, unless turned off. Covers the mamba macOS case.
2. **Allowlists.** `LROSE_LIBS` and `LROSE_APPS`: when set, only the
   listed libraries and apps are added. Empty means all. Covers samurai
   and future partial builds.
3. **Adjustments.** `LROSE_EXCLUDE_APPS` leaves out named apps for one
   build. Apps marked `OPTIONAL` are off by default and added with
   `LROSE_INCLUDE_APPS` (e.g. TerrainHtServer, later).

Helpers in `cmake/LroseSelect.cmake` replace `add_subdirectory()` in
the manifests. Layers 1 and 2, and `LROSE_EXCLUDE_APPS`, are
implemented (step A). `OPTIONAL` and `LROSE_INCLUDE_APPS` are not yet
(step B).

```cmake
# codebase/libs/CMakeLists.txt
lrose_add_lib(toolsa)
lrose_add_lib(qtplot   REQUIRES QT)
lrose_add_lib(rapplot  REQUIRES X11)

# codebase/apps/radar/src/CMakeLists.txt
lrose_add_app(HawkEye  REQUIRES QT)
lrose_add_app(RadxConvert)

# codebase/apps/titan/src/CMakeLists.txt
lrose_add_app(Rview    REQUIRES X11)
```

`lrose_skip()` records the target and reason, and a summary is printed
at the end of configure. A category manifest whose apps are all skipped
adds nothing.

Dependency discovery follows the selection: `codebase/CMakeLists.txt`
looks for a package only when an enabled group needs it, and makes it
required only then. In particular, PkgConfig, Qt and X11 must not be
required for the samurai build.

Controls:

| Option | Effect |
|---|---|
| `LROSE_ENABLE_X11`, `LROSE_ENABLE_QT`, ... | Turn a dependency group on or off. Default ON, except X11 is OFF for `MAMBA_BUILD` on Apple. When ON, the dependency is looked for, and `LROSE_USE_<group>` is set only if it is found; otherwise `LROSE_<group>_REASON` says why. Targets tagged `REQUIRES <group>` are built only if `LROSE_USE_<group>` is true. |
| `LROSE_LIBS`, `LROSE_APPS` | Allowlists for partial builds. Empty means all. |
| `LROSE_EXCLUDE_APPS` | Leave out named apps. |
| `LROSE_SELECTION_VERBOSE` | List each target an allowlist leaves out, instead of a count. |
| `LROSE_INCLUDE_APPS` | Not yet implemented (step B). Add apps marked `OPTIONAL`. |

Library dependencies are not resolved automatically yet: an allowlist
must name every library needed. Libraries now link their dependencies
PRIVATE, so a missing one stops configure with a message (from the
`LINK_LIBRARIES` check in `LroseSelect.cmake`), but is not added. With
PUBLIC usage requirements (see `cmake_enhancements.md` section 3), the
allowlist could shrink to the libraries the client links directly.

### Presets

Named builds live in `CMakePresets.json`, so adding one later is a few
lines and does not change any manifest:

| Preset | Settings |
|---|---|
| `default` | Everything whose dependencies are found. |
| `samurai` | `LROSE_LIBS` = the 9 libraries above; `LROSE_APPS` = `tdrp_gen;TdrpTest`; `LROSE_ENABLE_QT` and `LROSE_ENABLE_X11` off. |
| `mamba-macos` | `MAMBA_BUILD=1`, `LROSE_ENABLE_X11` off. |
| `debug` | Like `default`, with `CMAKE_BUILD_TYPE=Debug` and `CMAKE_EXPORT_COMPILE_COMMANDS=ON`; install directory `~/lrose-debug`, apart from a Release install. |
| `release` | The same settings as `default` (`CMAKE_BUILD_TYPE=Release`, `-O3 -DNDEBUG`), named for the build type. |
| `debug_release` | Like `default`, with `CMAKE_BUILD_TYPE=RelWithDebInfo` (`-O2 -g -DNDEBUG`) and `CMAKE_EXPORT_COMPILE_COMMANDS=ON`; install directory `~/lrose-debug-release`. |

Bootstrap's `--package` chooses the preset (`lrose-core` → `default`,
`samurai` → `samurai`). The lrose-radx, apar and lrose-cidd packages
are gone.

### X11 today

From the checked-in CMakeLists.txt files:

- Seven apps link X11: Rview, TimeHist, shapefile2Mapfile (displays),
  mdvWindRose, wrfFreezingLevel, wrfLtgPotential (mdv_utils),
  ASCII2Sounding (spdb_utils).
- Libraries using X11: `cidd` and `rapplot` (tagged `REQUIRES X11`).
  `qtplot` and `grib2` only add the X11 include path when it is defined,
  so they are not tagged X11 (`qtplot` is tagged `REQUIRES QT`).
  `qtplot`'s `X11ColorMap.cc` holds X11 color names, not X11 calls.
- Lucid linked `rapplot`, unused, and was tagged `REQUIRES QT X11`.
  Since 2026-12-14 it is `REQUIRES QT` and builds with X11 off (see
  "Lucid X11 cleanup" in the history file). Its old CIDD code, which includes `rapplot` and X11
  headers, is now `deprecated/apps/radar/src/Lucid_old`.

### TerrainHtServer (later, if wanted)

An example of an `OPTIONAL` app. Not in `radar/src/CMakeLists.txt` today.
Its `CMakeLists.txt` is incomplete: it lacks the xmlrpc libraries that its
`Makefile.legacy` links (`-lxmlrpc`, `-lxmlrpc++`, `-lxmlrpc_abyss`, ...),
so it would not link if added. Its `Makefile.legacy` lists the RH packages
needed (xmlrpc-c, xmlrpc-c-c++, xmlrpc-c-client, xmlrpc-c-client++,
xmlrpc-c-devel, ...).

### Missing dependencies

CMake checks and reports packages; it does not install them.

- `find_package(... REQUIRED)`, `find_library` and `pkg_check_modules`
  stop configure when a required package is missing. For optional
  dependencies, omit `REQUIRED` and set `LROSE_ENABLE_<X>` from the
  result. xmlrpc-c provides pkg-config files and `xmlrpc-c-config`, so a
  small `FindXMLRPC.cmake` works.
- The `FeatureSummary` module reports found and missing packages, with
  their purpose, at the end of configure:

  ```cmake
  include(FeatureSummary)
  set_package_properties(XMLRPC PROPERTIES
    DESCRIPTION "XML-RPC for C/C++" URL "https://xmlrpc-c.sourceforge.io"
    TYPE OPTIONAL PURPOSE "Needed by TerrainHtServer")
  feature_summary(WHAT ALL)
  ```

- Per-OS install hints are custom messages. Use
  `cmake_host_system_information(RESULT id QUERY DISTRIB_ID)` (CMake 3.22
  or later) for the Linux distribution and `APPLE` for macOS, and print
  the matching `dnf`, `apt`, `brew` or conda command. Keep the hints in
  the dependency module, one place per package.
- Installing packages is bootstrap's job (`install_linux_packages.py`,
  the Docker images, conda and brew lists). vcpkg, Conan or
  `FetchContent` can build dependencies automatically, but are heavy for
  one library, and xmlrpc-c is not a CMake project. Reconsider only if
  several awkward dependencies accumulate.

### Step B

Step A is done (see history). Later, as needed: `OPTIONAL` apps and
`LROSE_INCLUDE_APPS`; `FindXMLRPC.cmake` with install hints and
TerrainHtServer; `FeatureSummary`; more presets.

## Deferred: CMake work

In rough order. See `cmake_cleanup.txt` for detail.

1. **Build selection, step B.** Step A is done. See "Build selection",
   "Step B". None of the `_makefiles` package lists need to be preserved;
   all `_makefiles` directories are deleted at legacy retirement.
2. **Generator options with no CMake equivalent.** `--static`,
   `--withJasper`, `--iscray`, `--isfujitsu` changed generated output.
   The checked-in files are the defaults (shared, no Jasper). Add cache
   options or toolchain files for any that are still needed. `--m32` was
   only for CIDD, which has been dropped.

   `--iscray` and `--isfujitsu` (added 2021, for supercomputer builds,
   e.g. samurai) changed only the C++ flags in the top-level
   `codebase/CMakeLists.txt`:
   - `--iscray`: `-hstd=c++11` / `-hstd=c++17` instead of `-std=...`
     (classic Cray compiler syntax; current Clang-based Cray compilers
     accept `-std=`).
   - `--isfujitsu`: added `-D__fujitsu__`. Its only use was in
     `Ncxx/NcxxPort.hh`, to include `<sys/types.h>`. That include is
     now unconditional (2026-12-13), so the define is no longer needed.
     If a Fujitsu build still fails, the define may still be relevant:
     pass `-DCMAKE_CXX_FLAGS=-D__fujitsu__` (`codebase/CMakeLists.txt`
     appends to `CMAKE_CXX_FLAGS`, so the value is kept).

   The hard-coded `-std=` flags are gone: `codebase/CMakeLists.txt` now
   sets `CMAKE_CXX_STANDARD 17` (see "C++17 everywhere" in the
   history file), so CMake chooses the right flag for each compiler, including the classic Cray compiler,
   and `--iscray` is not needed. After go-live, the Derecho users test
   a `samurai` build with their compilers (see "Open items").
3. **TDRP.** The generated files stay checked in (see Decisions), and
   were all regenerated on 2026-12-15. `makeTdrpParams()` runs
   `$<TARGET_FILE:tdrp_gen>` and writes into the source directory when
   a `paramdef` is newer; the output then matches the checked-in file.
   A syntax error in a `paramdef` now stops the build (2026-12-15; see
   history). Still open: pass an explicit target name instead of
   `${PROJECT_NAME}`.
4. Remove nested `project()` calls (after TDRP), central dependency
   discovery with imported targets, per-library usage requirements, and a
   thin executable helper, per `cmake_cleanup.txt`.

## Retiring the legacy build

When the CMake build is final and bootstrap no longer needs Makefiles:

1. Tag the last revision with a working legacy build, and record the
   tag in the build docs. (`pre-cmake-only` marks the layout before
   go-live; the legacy build kept since then is newer.)
2. Delete (the one list of files kept only for the legacy build):
   - All `Makefile.legacy` files (`deprecated/build/legacy_makefiles/`,
     and those in the deprecated code tree), `deprecated/build/package_makefiles/`
     (the `_makefiles/` directories, archived 2026-12-15) and the
     `_makefiles/` directories in the deprecated code tree.
   - `deprecated/build/`: `make_include/`, `set_build_env/`,
     `templates/`, `checklists/`, and `cmake/` (`createCMakeLists.py`,
     `rm_CMakeLists.py`, `renameLegacyMakefiles.py`).
   - `tools/build_lrose_legacy.py` and `tools/restoreLegacyMakefiles.py`;
     `deprecated/build/scripts/`: `createPkgConfig.py`,
     `checkApps.py`, `checkLibs.py` (bootstrap has its own copies of the
     last two and the checklists); and
     `deprecated/build/scripts/installPackageMakefiles.py`.
   - Docs: `docs/build/LROSE_manual_build.linux.md`,
     `LROSE_manual_build.osx.md`, `LROSE_manual_make_system.md`; update
     the links to them.
   - Possibly `lrose-config` (see "`lrose-config`").
   - The legacy rows in `tools/README.md`, and the legacy section of
     `deprecated/build/README.md`.
3. Remove the `Makefile` entries from `.gitignore`.
4. `deprecated/` has 739 `Makefile.legacy` files and 37 `CMakeLists.txt`
   files, none of them built. Decide whether to keep them as an archive
   or delete them.

## Gotchas

- `LD_LIBRARY_PATH` set to the install directory (e.g. `setenv
  LD_LIBRARY_PATH $LROSE_INSTALL_DIR/lib` in `.cshrc`, common from
  older setups) overrides each program's RUNPATH. Programs in a build
  directory then load the installed libraries, not the ones just
  built. Installed programs do not need it (RUNPATH `$ORIGIN/../lib`),
  nor does the legacy build (static libraries). Unset it.

- On macOS, the `Testing/` rule in `.gitignore` also matches the
  `testing/` directories that hold Makefiles, because the file system
  ignores case. `renameLegacyMakefiles.py` uses `git add -f` for this.
- A lowercase `makefile` left by an old package build
  (`installPackageMakefiles.py`, removed 2026-12-15) overrides
  `Makefile` in GNU make; on macOS it can't coexist with `Makefile`.
  `restoreLegacyMakefiles.py` reports these on macOS and leaves them
  alone; `build_lrose_legacy.py` refuses to run on Linux while any
  exist.
- On Apple Silicon, an x86_64 Python (for example an Intel miniconda
  copied from an older Mac) runs under Rosetta. Every process it starts
  (cmake, make, clang) then builds for x86_64. The link fails with
  undefined netCDF and HDF5 symbols, after warnings such as
  `ld: warning: ignoring file .../libnetcdf.dylib: found architecture
  'arm64', required architecture 'x86_64'`. Check with
  `python3 -c 'import platform; print(platform.machine())'` or
  `sysctl -n sysctl.proc_translated` (1 means Rosetta). Use an arm64
  Python: `/usr/bin/python3`, or Miniforge for arm64.
- `createCMakeLists.py` reverts the files step A edited (the manifests
  and `codebase/CMakeLists.txt`) to plain `add_subdirectory()`. Use it
  only as a check, and discard its output (see "Go-live", step 1, in
  the history file).
