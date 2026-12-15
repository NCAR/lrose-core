# CMake transition: status and plan

Start here. This file records where the move from the legacy make system
to CMake-only builds stands, what has been decided and why, and what is
left to do. Update it as work lands.

Background and longer-term design notes:

- [cmake_transition_plan.md](./cmake_transition_plan.md) - the plan after go-live: next steps, in order
- [cmake_transition_plan.txt](../../deprecated/build/cmake/cmake_transition_plan.txt) - original cutover plan (complete)
- [prepare_for_cmake.txt](../../deprecated/build/cmake/prepare_for_cmake.txt) - bootstrap migration notes and Makefile inventory
- [cmake_cleanup.txt](../../deprecated/build/cmake/cmake_cleanup.txt) - target-based CMake modernization ideas
- [cmake_enhancements.md](./cmake_enhancements.md) - review of the CMake configuration (2026-12): bugs fixed, improvements still open

Those files predate the work below. Where they disagree with this file,
this file is current. The three `.txt` files are archived in
`deprecated/build/cmake/`.

Paths: on 2026-12-15 the top-level `build/` directory was removed (see
Done). Entries dated before then use the old paths: `build/cmake/*.md`
is now `docs/cmake/`, `build/scripts/deprecate/` is now
`tools/deprecate/`, and the rest of `build/` is in `deprecated/build/`.

## Goal

The checked-in `CMakeLists.txt` files are the build. The legacy
Makefiles are kept, renamed to `Makefile.legacy`, as a fall-back for
users who still want the make build (`tools/build_lrose_legacy.py`,
full build only). They will be deleted when the legacy build is
retired (see "Retiring the legacy build").

## Next

**Live since 2026-12-14**: `cmake-legacy-makefiles` is merged into
lrose-core master (9e523961d) and lrose-bootstrap main (d83c4e9). Both
repositories are tagged `pre-cmake-only` at the last commit before
the merge. Details are in the sections referenced.

1. Tell contributors and users (go-live step 5), with the docs
   tidy-up. Mention in the release notes: the CMake build
   (`run_cmake_build` for a quick build), the legacy build as a
   fall-back (`tools/build_lrose_legacy.py`), and the removal of the
   top-level `build/` directory.
2. After go-live work, in order: retire the legacy build (deferred:
   it is kept as a fall-back for a while, see Done), remove
   `build/` (done 2026-12-15), clean up lrose-bootstrap (done, apart
   from the items in Done), modernize the CMake configuration. See [cmake_transition_plan.md](./cmake_transition_plan.md),
   which also lists the decisions needed first. TDRP generated files
   stay checked in (decided 2026-12-15; see Decisions).

How the Linux tests were run before go-live: a git worktree of bootstrap's
`cmake-legacy-makefiles` branch, so the main checkout stays on `main`;
`--tag cmake-legacy-makefiles`; and `--prefix`, `--buildDir`,
`--logDir` (or `--releaseDir`) pointing at a scratch directory, so an
existing `~/lrose` install is not touched.

## Done

Branch `cmake-legacy-makefiles`:

- **Makefiles and CMakeLists.txt files brought into sync.**
  Running `createCMakeLists.py` reproduced every checked-in
  `CMakeLists.txt`. Two link-order fixes had been made only in
  `CMakeLists.txt` (MdvCreateConstantFile, 5b2ce3765; ShapeAscii2Map,
  e049d6b95). The ShapeAscii2Map fix was copied back into its Makefile.
  The MdvCreateConstantFile fix was not: d5861aba5 regenerated its
  `CMakeLists.txt` from the unfixed Makefile and undid it, which broke
  the link on Debian and Ubuntu (found by the Docker tests, 2026-12-13;
  now fixed in both files). This test
  predates build selection (step A). Rechecked at f9013d823
  (2026-12-14), in a scratch worktree: the generator changes 55 files,
  all of them hand edits made on purpose since, and no other per-app
  `CMakeLists.txt`:
  - the top-level `CMakeLists.txt`, `codebase/CMakeLists.txt`,
    `codebase/libs/CMakeLists.txt`, `codebase/apps/CMakeLists.txt` and
    the 21 `codebase/apps/<category>/src/CMakeLists.txt` manifests
    (build selection, review fixes, C++17, library link directories);
  - 25 library `CMakeLists.txt`: every library with a
    `target_link_libraries` line (all but dataport, kd, physics,
    shapelib, Solo and tdrp, which call no other library);
  - 5 Qt apps, HawkEdit, HawkEye, IpsEye, Lucid and Sprite (review
    fixes; Lucid also the X11 cleanup). With `qtplot`, one of the 25
    libraries, these are the 6 Qt files.
  The generator also rewrites the `# dir:` comment in every file when
  the checkout is not at a path ending in `lrose-core`; ignore that
  (`git diff -I'^# (scripts )?dir: '`). See "Go-live", step 1.
- **In-source build guard** (3e197e3a7) in `CMakeLists.txt` and
  `codebase/CMakeLists.txt`. CMake stops if the build directory is the
  source directory, because an in-source build writes a `Makefile` into
  every source directory.
- **Generator safeguards** (3e197e3a7). `createCMakeLists.py` no longer
  reads or writes `__makefile.template` files, and exits with a message
  if the legacy Makefiles have not been restored.
- **`.gitignore`**. `_build/` is ignored. The old `build/` entry was
  removed, because it ignored the tracked `build/` directory. Restored
  copies (`/codebase/**/Makefile`, `/deprecated/**/Makefile`) are ignored.
- **Rename** (ed59cefd5). All 1,686 tracked Makefiles under `codebase/`
  (950) and `deprecated/` (736) were renamed to `Makefile.legacy` with
  `git mv` semantics, so `git log --follow` keeps their history. All
  937 `__makefile.template` files were removed. 935 of them were
  identical to their Makefile, and 53 Makefiles in `codebase/` had no
  template. The two that differed are
  `codebase/apps/radar/src/TerrainHtServer/__makefile.template` and
  `deprecated/apps/cidd/src/view_colormap/__makefile.template`; read them
  with `git show 3e197e3a7:<path>` if needed.
- **Build selection, step A** (see "Build selection"):
  - `cmake/LroseSelect.cmake` (new top-level `cmake/` directory, where
    the CMake modules are planned to go) has `lrose_add_lib()`,
    `lrose_add_app()`, the `LROSE_LIBS`, `LROSE_APPS` and
    `LROSE_EXCLUDE_APPS` options, and the summary printed at the end of
    configure. An allowlist name that matches no library or app stops
    configure. Set `LROSE_SELECTION_VERBOSE=ON` to list the targets an
    allowlist leaves out, instead of a count.
  - All 565 manifest entries use the helpers: 31 in
    `codebase/libs/CMakeLists.txt`, 534 in the 22
    `codebase/apps/<category>/src/CMakeLists.txt` files, and the
    `scripts` category in `codebase/apps/CMakeLists.txt`. App names are
    unique across categories.
  - Tagged `REQUIRES QT`: qtplot, HawkEye, HawkEdit, IpsEye, Sprite.
    `REQUIRES X11`: cidd, rapplot, Rview, TimeHist, shapefile2Mapfile,
    mdvWindRose, wrfFreezingLevel, wrfLtgPotential, ASCII2Sounding.
    `REQUIRES QT X11`: Lucid, because it linked `rapplot`; now
    `REQUIRES QT` (see "Lucid no longer needs X11").
  - `codebase/CMakeLists.txt` looks for X11 only if `LROSE_ENABLE_X11`
    is ON, and for Qt and pkg-config only if `LROSE_ENABLE_QT` is ON.
    pkg-config is no longer required unless Qt is used. The
    accidental non-fatal `FATAL_ERROR,` is gone.
  - `CMakePresets.json` (version 3, needs CMake 3.21) with `default`,
    `samurai` and `mamba-macos`. Each preset builds into
    `_build/<preset>`; `-B` overrides that.
  - No `Makefile.legacy` changes: the legacy build has no equivalent.
  - Tested on macOS (Apple M4, Homebrew, CMake 4.5): `samurai` builds
    and installs exactly its checklist (`tdrp_gen`, `TdrpTest`, 9
    libraries); `default` adds all 31 libraries and 535 apps (534 plus
    `scripts`), and the full build succeeds, giving 534 executables and
    31 libraries; with Qt and X11 off, the 15 tagged targets are left out
    with reasons.

- **CMake review fixes** (2026-12-07; details in
  [cmake_enhancements.md](./cmake_enhancements.md)). In
  `codebase/CMakeLists.txt`: plain `set()` calls no longer hide `-D`
  values (`CMAKE_PREFIX_PATH`, `CMAKE_EXE_LINKER_FLAGS`,
  `CMAKE_VERBOSE_MAKEFILE`, `CMAKE_IGNORE_PREFIX_PATH`);
  `find_package(netCDF)` instead of `NETCDF`, which only matched on
  macOS; `cmake_minimum_required(VERSION 3.16)` here and in the root
  file; TDRP functions use `$<TARGET_FILE:tdrp_gen>`; dead settings
  removed. In the 6 Qt files: `CMAKE_DISABLE_FIND_PACKAGE_OpenGL`
  spelling, and the unreachable `message(FATAL_ERROR, ...)` removed.
  In `LroseSelect.cmake`: configure fails if a built target links an
  LROSE library that is not in the build, instead of linking an old
  installed copy. No `Makefile.legacy` changes. Tested on macOS (Apple
  M4): all three presets configure; `samurai` and `default` build.
  Tested on Linux (2026-12-10) through the source release tarball,
  whose CMake files match this commit: `default` and `samurai` build,
  install and pass their checklists (see the source release test under
  lrose-bootstrap below).
- **C++17 everywhere** (2026-12-13). `codebase/CMakeLists.txt` sets
  `CMAKE_CXX_STANDARD 17`, `CMAKE_CXX_STANDARD_REQUIRED ON` and
  `CMAKE_CXX_EXTENSIONS OFF`, instead of `-std=c++11` (with Qt5) or
  `-std=c++17` in `CMAKE_CXX_FLAGS`. Qt5 builds were C++11 only in
  CMake: the legacy build already used `-std=c++17` with Qt5, so no
  `Makefile.legacy` change. `Ncxx/NcxxPort.hh` includes
  `<sys/types.h>` unconditionally, replacing the `__fujitsu__` define
  (see "Deferred: CMake work", item 2). Tested on Linux (RHEL 9
  compatible, GCC 11.5), full `default` build: with Qt 6.10, all 31
  libraries and 534 executables build; with Qt 5.15
  (`-DCMAKE_DISABLE_FIND_PACKAGE_Qt6=ON`), the same. Qt 5 first failed
  in Lucid, unrelated to C++17: `TimePlotWidget.cc` called the Qt 6
  only `QMouseEvent::position()` (since 129d693d1, 2026-11-10). Fixed
  with a `QT_VERSION` check, as in the other Lucid views.

lrose-bootstrap:

- **Restore step** (6ed6d3b). `lrose_checkout_and_build_cmake.py` and
  `create_core_src_release.py` run `restoreLegacyMakefiles.py --restore`
  right after checkout, before the tree is trimmed. The step is skipped
  when lrose-core has no restore script, as on master today. Its output
  goes to the `restore-legacy-makefiles` log.
- **Bootstrap build of lrose-core passes**, both on master and with
  `--tag cmake-legacy-makefiles`, on macOS (Apple M4, Homebrew), after
  a Rosetta problem was fixed (see Gotchas).
- **Branch `cmake-legacy-makefiles`, new layout only** (step 2 of
  "Sequence"):
  - `scripts/lrose_checkout_and_build_cmake.py`: `--package` chooses the
    preset (`lrose-core` -> `default`, `samurai` -> `samurai`; other
    packages removed). After the clone it removes `deprecated/`, then
    runs `cmake -S . -B _build/<preset> --preset <preset>`,
    `cmake --build` and `cmake --install --strip`. No restore, package
    makefiles, trimming or generator. It stops with a message if
    lrose-core has no `CMakePresets.json`, pointing to bootstrap's
    `pre-cmake-only` tag. Removed options: `--static`, `--withJasper`,
    `--iscray`, `--isfujitsu`, `--cmake3` (and the CentOS 7 check).
    The old `createCMakeLists()` had an undefined name (`corebaseDir`),
    so the `samurai` package failed on main at that step.
  - `scripts/do_build_all_cmake.py`: same package list and option
    removals. fractl, vortrac and samurai are configured with
    `-DCMAKE_POLICY_VERSION_MINIMUM=3.5`, for CMake 4. Removed
    (2026-12-14): all three require CMake 3.20 on their default
    branches, which is what the script clones.
  - `scripts/checkApps.py`, `checkLibs.py`, `installOriginLibFiles.py`,
    `installOriginLroseLibs.py` and `checklists/` (lrose-core and
    samurai lists only) copied from lrose-core; the build script calls
    these copies.
  - `scripts/create_core_src_release.py`: the tarball is `git archive`
    of the lrose-core checkout, plus `ReleaseInfo.txt`, `share/`
    color scales and the netCDF scripts. No restore, package makefiles,
    trimming, generator, Qt moc files or helper scripts. Only the
    `lrose-core` package; `--static` removed. The Homebrew formula it
    writes builds into `_build`, not the tracked `build/` directory.
  - lrose-core `.gitattributes` marks `/deprecated` and
    `Makefile.legacy` `export-ignore`.
  - Tested on macOS (Apple M4) with `--tag cmake-legacy-makefiles`:
    the `lrose-core` and `samurai` packages build, install and pass
    both their checklists.
    Also tested on Linux (2026-12-07; RHEL 9 compatible, kernel
    5.14.0-741, GCC 11.5, CMake 3.31.8, Qt 6.10, X11): `lrose-core`
    configures 31 libraries and 535 apps with none left out, installs
    589 programs and 31 libraries, and passes both checklists;
    `samurai` builds its 9 libraries and 2 apps and passes both
    checklists. `deprecated/` is removed after the clone. This run
    predates the CMake review fixes (72e1a0334).
    The source release, on macOS, builds a tarball that configures all
    31 libraries and 535 apps with plain cmake, and builds the `samurai`
    preset. That tarball still held `deprecated/`, because the
    `.gitattributes` change was not yet on GitHub; a local
    `git archive` with it leaves out `deprecated/` and every
    `Makefile.legacy`.
    Source release on Linux (2026-12-10, same host,
    `--tag cmake-legacy-makefiles`, branch at 6f3662d53, which includes
    the CMake review fixes): `create_core_src_release.py` writes
    `lrose-core-20261210.src.tgz` (152 MB, 15,753 entries) and the
    Homebrew formula, which builds with `cmake -S . -B _build`. The
    tarball has `CMakePresets.json`, `cmake/LroseSelect.cmake` and
    `ReleaseInfo.txt`, and no top-level `deprecated/`, `Makefile.legacy`
    or `Makefile` (`codebase/libs/Radx/src/deprecated/` is part of Radx
    and stays). Built from the unpacked tarball with plain cmake:
    `--preset default` configures 31 libraries and 535 apps with none
    left out, and installs 589 programs and 31 libraries; `--preset
    samurai` installs 9 libraries and 2 apps. Both pass bootstrap's
    `checkLibs.py` and `checkApps.py`.
  - `samurai` preset in a minimal container (2026-12-13, this host):
    new bootstrap script `docker/run_samurai_minimal_test` starts from
    a bare OS image. Stage 1 installs only the compiler, make, cmake,
    git and the netCDF, HDF5, zlib and bzip2 dev packages (python3 for
    the checklists), then removes pkg-config, which those packages pull
    in. Stage 2 adds what samurai's own CMake requires, pkg-config and
    FFTW (OpenMP comes with gcc). `rockylinux:9` (gcc 11.5, cmake
    3.31), lrose-core at d5be1d0a: no Qt or X11 packages installed;
    `--preset samurai` builds and installs 9 libraries and 2 apps
    without pkg-config and passes `checkLibs.py` and `checkApps.py`
    for the samurai package; samurai (5ba120e) then builds and
    installs, and `ldd` resolves all its libraries.
    `opensuse/leap:15.6` (closest to Derecho's SLES 15; gcc 12.3 from
    `gcc12-c++` via CC/CXX, as a module would provide; cmake 3.28,
    netCDF 4.7.4, HDF5 1.10.8, Python 3.6), lrose-core at 93ddcc87: the
    same results, without pkg-config, Qt or X11. Next: Derecho.
  - Release packaging (2026-12-14, this host), all 13 OSs, from
    lrose-core 0ff003bc9: the release chain, with the bootstrap
    scripts unchanged except two lines of each Dockerfile, edited in a
    copy: check out bootstrap's `cmake-legacy-makefiles` instead of
    `git pull` on main, and `--tag cmake-legacy-makefiles` instead of
    `--releaseDate`. For each OS: `docker build` of the build image,
    `make_package.<family>`, `install_pkg_and_test.<family>` (install
    into a fresh docker.io image, `RadxPrint -h`), then a second
    install in a fresh image and `ldd` on every installed program and
    library, with no `LD_LIBRARY_PATH`. All 13 passed every step:
    AlmaLinux 10/9, Rocky 10/9, Oracle 10/9, Fedora 45/44/43 (rpm,
    37-38 MB), Debian 13/12, Ubuntu 26.04/24.04 (deb, 36-38 MB);
    567-568 ELF files each, none with a missing library; 13-18 min
    per OS. The 567 builds have no `vortrac`: the `rhel9`, `rocky10`
    and `oracle` Dockerfiles do not pass `--vortrac` (unchanged from
    main). The run used `HOME` set to a scratch directory, so
    `~/releases/lrose-core` was not touched. After go-live the release
    Dockerfiles work unchanged, since they pull bootstrap main; the
    packaging scripts need no change.
  - Qt and X11 off (2026-12-14, this host, Rocky 9, gcc 11.5), from
    lrose-core f130e39d1: `-DLROSE_ENABLE_QT=OFF
    -DLROSE_ENABLE_X11=OFF` configures 28 libraries and 523 apps and
    leaves out exactly the 15 tagged targets, with reasons (9 needing
    X11: cidd, rapplot, Rview, TimeHist, mdvWindRose,
    wrfFreezingLevel, wrfLtgPotential, ASCII2Sounding,
    shapefile2Mapfile; 6 needing Qt: qtplot, HawkEye, HawkEdit,
    IpsEye, Lucid, Sprite). Build and install succeed: 28 libraries
    and 577 programs and scripts (589 less the 12 apps); `ldd` on the
    550 installed ELF files finds no libX11 or Qt library and none
    missing. This host has the Qt and X11 headers, so the source of
    every untagged library and app was also searched: none includes
    an X11, Motif or Qt header.
  - Lucid no longer needs X11 (2026-12-14). Removed from Lucid's
    `CMakeLists.txt`: `link_libraries (rapplot)`, the `rapplot`
    include directory, and the X11 include and link directories; from
    `Makefile.legacy`: `-lrapplot`; from `qmake.pro`: `-lrapplot`,
    `-lXext`, `-lX11`. Manifest entry now `lrose_add_app(Lucid
    REQUIRES QT)`, and a stale `#define None` comment removed from
    `GuiManager.cc`. With Qt on and X11 off, configure selects 29
    libraries and 528 apps, leaving out the 9 X11 targets; Lucid
    builds, needs no lrose X11 library and has no undefined X11
    symbols (libX11 is loaded only by the system's libQt6Gui), and
    runs (`-h`, `-print_params`, offscreen). `Lucid/old/` was then
    moved to `deprecated/apps/radar/src/Lucid_old` (not `Lucid`: an
    unrelated `deprecated/apps/radar/src/LUCID` exists, and the two
    names collide on a case-insensitive file system, e.g. macOS).
    `guide/` and the CIDD scripts in `scripts/` are left as they are.
  - lrose-bootstrap: the 68 installed programs missing from
    `checklists/apps_check_list.lrose-core` added (57 programs, 6
    scripts, 5 X11-tagged apps), so the checklist lists all 589
    programs and scripts of a full `default` install. Run against the
    Qt- and X11-off install, `checkApps.py` reports exactly the 12
    left-out apps missing. lrose-core's own copy in
    `build/checklists/` (for the legacy comparison build) is
    unchanged.
  - Go-live steps 1 and 2 (2026-12-14, this host), branch at
    4e50c9ad4, bootstrap branch at 6c42b64:
    - Step 1: master has no commits the branch lacks (tip 0d06326ca,
      2026-12-06), so nothing to merge and no new library or app.
      `renameLegacyMakefiles.py --dryRun` finds no tracked Makefile.
      In a scratch worktree, `--restore` and `createCMakeLists.py
      --silent` change exactly the 55 expected files (see "Makefiles
      and CMakeLists.txt files brought into sync"), and the
      generator's `add_subdirectory()` entries match the
      `lrose_add_lib()` / `lrose_add_app()` entries in all 23
      manifests. Worktree discarded.
    - Step 2, all with `--tag cmake-legacy-makefiles` and scratch
      prefix, build and log directories: `do_build_all_cmake.py
      --package lrose-core --fractl --vortrac --samurai` builds and
      installs 31 libraries and 589 programs and scripts, passes
      both checklists (the apps list now has all 589), then builds
      fractl, vortrac and samurai without
      `CMAKE_POLICY_VERSION_MINIMUM` (10 min);
      `lrose_checkout_and_build_cmake.py --package samurai` installs
      9 libraries and 2 apps and passes both checklists (1 min);
      `create_core_src_release.py` writes `lrose-core-20261214.src.tgz`
      (152 MB, 15,628 entries, no `deprecated/`, `Makefile.legacy` or
      `Makefile`), and the unpacked tarball builds with `--preset
      default` (31 libraries, 535 apps, 589 installed) and `--preset
      samurai` (9 libraries, 2 apps), each passing bootstrap's
      `checkLibs.py` and `checkApps.py`.
  - Legacy comparison build (2026-12-14, this host), from lrose-core
    3399fcd9e, in a separate worktree: `restoreLegacyMakefiles.py
    --restore` (1686 Makefiles), then `build_lrose_manual.py`. No
    `make` errors; 31 static libraries; the same 534 executables and
    589 programs and scripts as the CMake `default` build, plus
    `lrose-config`; `checkLibs.py` and `checkApps.py` (lrose-core's
    copies) pass; `RadxPrint -h` runs. Two notes:
    - `build_lrose_manual.py` stopped after the install, in
      `createPkgConfig.py` (writes `lrose-config` flags): `-lSolo` was
      not in its library order list, and the warning it then printed
      used Python 2 `print >>` syntax, which raised a TypeError. The
      checks were run by hand. Fixed: `Solo` and `FiltAlgVirtVol`
      added to `build/templates/lrose_libs_order.txt` (the other 29
      libraries were listed), and the 10 live `print >>` lines
      converted. Rerun on the legacy install, the script exits 0 and
      writes `lrose-config`, `lrose-config.flags` and `lrose.pc`.
      `lrose.pc` also fixed: `prefix=<dir>` (was `prefix=${<dir>}`),
      and `Libs:` (was empty) now lists the installed LROSE libraries
      and the system libraries they use (not Qt). Three old errors in
      the order file corrected, checked against each library's
      `target_link_libraries`: `cidd` was after the libraries it
      calls, `physics` before `rapformats`, and `png` missing.
      RadxPrint, RadxPid, MdvConvert and Tracks2Ascii link against
      the static legacy libraries with only `pkg-config --cflags
      --libs lrose`, and run.
    - The legacy build rewrites 101 tracked `Params.cc` /
      `HeaderParams.cc` files (older tdrp_gen output in git; see
      "TDRP: tracked Params files" in `cmake_enhancements.md`).
  - Docker (2026-12-13, this host): new script
    `docker/run_branch_build_test` runs a branch build in a named
    container (`docker run`, not `docker build`): it checks out the
    bootstrap branch inside a `custom/<os>:<version>` image, runs the
    same steps as the release Dockerfiles with `--tag`, mounts the log
    directory from the host, and keeps the container running if the
    build fails. See bootstrap `docs/README_DOCKER_DEBUGGING.md`.
    `custom/rockylinux:9` (Rocky 9.9, Qt 6.10 from EPEL),
    `do_build_all_cmake.py --package lrose-core --fractl --samurai`,
    lrose-core at 7b04161de: configures 31 libraries and 535 apps with
    none left out, installs 589 programs, passes `checkLibs.py` and
    `checkApps.py`; fractl and samurai build and install against it.
    About 12 minutes.
    All 13 images (2026-12-13), same setup, fractl, samurai, and vortrac
    where the release Dockerfile builds it: AlmaLinux 9 and 10, Rocky
    Linux 9 and 10, Oracle Linux 9 and 10, Fedora 43, 44 and 45 pass,
    each in 11-13 minutes (Qt 6.10 to 6.12). Debian 12 and 13 and Ubuntu
    24.04 and 26.04 failed: MdvCreateConstantFile did not link, because
    its `CMakeLists.txt` listed `physics` before `rapformats`, and
    Debian and Ubuntu link with `--as-needed` (see "Makefiles and
    CMakeLists.txt files brought into sync"). It was the only failure
    (a `make -k` build in the Debian 13 container). With the order
    fixed, Debian 13 builds, installs 589 programs and passes both
    checklists. Rerun from the pushed fix (43045a2d0): lrose-core and
    fractl pass on all four, but vortrac did not link: `libRadx.so`
    calls tdrp (the TDRP-generated `Fm301RadxFileParams`, built into
    Radx since 5fd1f8a16, 2026-10-18, also on master) without recording
    `libtdrp` as a dependency, and vortrac and samurai list `tdrp`
    before `Radx`, so `--as-needed` drops it. First fix: Radx links
    `tdrp`. Then generalised to every library (see "Libraries record
    their dependencies" below). Rerun from 6c2ab7fcd (2026-12-13):
    Debian 12 and 13 and Ubuntu 24.04 and 26.04 pass, 10-11 minutes
    each, with lrose-core passing both checklists and fractl, vortrac
    and samurai built and installed. All 13 images now pass.
  - Libraries record their dependencies (2026-12-13). No library
    recorded the libraries it calls, so a program outside lrose-core
    had to list them all in an order that `--as-needed` accepts. Each
    library's `CMakeLists.txt` now has `target_link_libraries (<lib>
    PRIVATE ...)` naming exactly the lrose and external libraries it
    calls, found from the undefined symbols of each installed `.so`.
    24 of the 31 libraries call other lrose libraries, and Ncxx calls
    only external ones; the graph has no cycles.
    External: Ncxx (netcdf, hdf5), Mdv (netcdf), Radx (netcdf, hdf5, z,
    bz2), toolsa (z, bz2), radar (fftw3), grib2 (png), cidd (X11, png),
    rapplot (X11), qtplot (Qt Core, Gui). `libs/CMakeLists.txt` sets,
    for all libraries, the external link directories (as the apps do)
    and INSTALL_RPATH `$ORIGIN`, so each installed library finds its
    lrose dependencies beside it. PRIVATE: app link lines are
    unchanged. `Makefile.legacy` needs no change: the legacy build
    makes no shared libraries. Debian 12 container: lrose-core
    rebuilds and installs; `ldd -r` on each of the 31 installed
    libraries, with no `LD_LIBRARY_PATH`, resolves every symbol;
    vortrac and samurai link; `checkLibs.py` and `checkApps.py` pass.

Master, after go-live:

- **`run_cmake_build`** (2026-12-15, b4a204625): a top-level script
  that configures into `build/`, builds with one job per CPU and
  installs into `$HOME/lrose`. Listed in `README.md` and in the quick
  build section of `docs/build/LROSE_cmake_build.manual.md`. Checked:
  run from outside the repository, it built and installed everything.
- **Legacy build fixes** (2026-12-15): `build_lrose_legacy.py` puts
  `<prefix>/bin` first on `PATH` (4965ee784), so the Makefiles find the
  `tdrp_gen` it just installed; before, a user without an earlier
  install on `PATH` got `tdrp_gen: command not found`. The TDRP make
  rules generate `Params.hh` before any object of an app that builds
  `Params.o` (943e1cce5). `ltgSpdb2GenPt`: trailing space in
  `TARGET_FILE` removed (a repeat install deleted the binary).
  `RadxSim`, `MdvSim`, `SpdbSim`: missing `;` in the `paramdef`.

- **TDRP generated files regenerated; kept checked in** (2026-12-15).
  Many checked-in `Params.cc`/`Params.hh` files came from an older
  `tdrp_gen`, so a build reran `tdrp_gen` and rewrote them in the
  user's checkout. All 489 `Params` pairs and the 21 other-named
  classes with a Makefile rule (`HeaderParams`, `FiltAlgParams`,
  library classes, whose headers are in `include/<lib>/`) were
  regenerated with the current `tdrp_gen` (451 files changed). The
  differences were generator changes only (copy constructor without
  `sync()`, `virtual` destructor, `isArgValidN()`, usage text,
  copyright header); no parameter definitions changed, and nothing had
  been edited by hand. Not regenerated: the 6 `Lucid` `C*_P` classes,
  whose rules are commented out.
  - `MdvSim`, `SpdbSim`: missing `;` after `p_text` in the `paramdef`
    (as RadxSim earlier); their descriptions were empty.
  - `Hrrr15minNcf2Mdv`, `GenPolyStats2Ascii`: `makeTdrpParams()` added
    to `CMakeLists.txt`, `-add_ncar_copyright` to their legacy rule.
  - Removing the generated files instead was tested first: both builds
    work without them, after the `PATH` fix in
    `tools/build_lrose_legacy.py` (4965ee784) and a make rule that
    generates `Params.hh` before any object (943e1cce5). Kept checked
    in so they can be read without building.
  - Checked, in worktrees with the regenerated files: full CMake build
    (532 apps) and full legacy build (no lrose directory on `PATH`),
    all installed, and neither build modified any tracked file.

- **Three old TDRP apps deprecated** (2026-12-15): `tdrp_test`,
  `bearing2latlon` and `verify_grid` moved from `codebase/apps/` to
  `deprecated/apps/`. `tdrp_test` and `verify_grid` used C TDRP
  (`*_tdrp.c`, checked in, not regenerated by either build);
  `bearing2latlon` already used `Params.cc`, with unused
  `bearing2latlon_tdrp.c` left over. Removed from the CMake manifests
  (now 532 apps), the `Makefile.legacy` lists, the checklists
  (lrose-core, titan, apar here; lrose-core in lrose-bootstrap) and
  `.gitignore`.

- **Top-level `build/` removed (plan step 2)** (2026-12-15). The
  layout is now: `cmake/` (CMake modules, unchanged), `tools/`
  (maintenance tools), `docs/cmake/` (transition documents) and
  `deprecated/build/` (the legacy build and archived files). All
  moves are `git mv`, so history follows.
  - `build/cmake/*.md` -> `docs/cmake/`.
  - `build/scripts/build_lrose_legacy.py` -> `tools/`, so the one
    script users run is easy to find.
  - Rest of the legacy build -> `deprecated/build/`: `scripts/` gets
    `restoreLegacyMakefiles.py`, `checkApps.py`, `checkLibs.py`, `createPkgConfig.py`; plus
    `checklists/`, `templates/`, `set_build_env/`. The checklists stay
    beside `checkApps.py`/`checkLibs.py`, which find them relative to
    themselves.
  - Archived in `deprecated/build/cmake/`: `createCMakeLists.py` (header
    marks it archived), `rm_CMakeLists.py`, `renameLegacyMakefiles.py`
    and the three older `.txt` notes.
  - Later the same day (20afc5258), `restoreLegacyMakefiles.py` moved
    on from `deprecated/build/scripts/` to `tools/`, beside
    `build_lrose_legacy.py`, which calls it. Its top directory is now
    `..` from its own location. References updated in `CLAUDE.md`,
    `.gitignore`, `tools/README.md`, `deprecated/build/README.md`,
    `docs/build/LROSE_manual_*.md`, the release notes, these documents,
    and the messages printed by `build_lrose_legacy.py` and the
    archived `createCMakeLists.py` and `renameLegacyMakefiles.py`.
  - `build/scripts/deprecate/` -> `tools/deprecate/`, listed in
    `tools/README.md`.
  - `build/README.md` deleted; the `README.md` repository table lists
    `cmake/`, `tools/`, `docs/` and `deprecated/`.
    `deprecated/build/README.md` describes the legacy build and what is
    kept for reference only.
  - Path fixes: each moved script finds the top directory from its own
    location (`../../..` from `deprecated/build/scripts`, `..` from
    `tools`, `../..` from `tools/deprecate`); `build_lrose_legacy.py`
    calls the scripts in `deprecated/build/scripts` and reads `deprecated/build/templates`;
    `createDeprecatedMoveScript.py` writes a `repo_root` relative to
    the output file. References updated in `CLAUDE.md`, `README.md`,
    `codebase/CMakeLists.txt` (comment), `.gitattributes`,
    `.gitignore` (now also ignores `/build/`, so it can be a build
    directory) and `docs/build/`.
  - Checked, in a scratch git worktree with these changes: CMake
    configures. With `LROSE_CORE_DIR` unset, `build_lrose_legacy.py`
    run from outside the repository restored the Makefiles, built and
    installed (32 files in `lib`, `lrose-config`, `lrose.pc`), and
    `checkLibs.py`/`checkApps.py` found their checklists. All relative
    links in the moved documents resolve.
  - NCAR/lrose-docs: no links to `lrose-core/build/`; all 23 links
    into lrose-core resolve. `lrose-core/lrose-parameters.md` and
    `tdrp/TDRP.md` now describe the legacy build as a fall-back
    (lrose-docs ca741f8).
  - Bug found and fixed: `ltgSpdb2GenPt/Makefile.legacy` had a trailing
    space in `TARGET_FILE`, so `install_bin` ran
    `rm -f .../bin/ltgSpdb2GenPt .bak` and deleted the installed binary
    whenever it was already present (a repeat install into the same
    prefix). The test above reused a prefix and reported it missing.
    No other `Makefile.legacy` has a trailing space there.

- **Legacy build kept as an option; `make_include` moved**
  (2026-12-14). Some users may still want the legacy build, so it
  stays for a while. `build/make_include/` moved to
  `deprecated/build/make_include/`. Every `Makefile.legacy` (1,591
  files: `codebase/` and `deprecated/`) now includes it by a path
  relative to its own directory (e.g.
  `../../../deprecated/build/make_include/lrose_make_macros` from
  `codebase/apps/titan`), not `$(LROSE_CORE_DIR)/build/make_include`.
  The 128 `_makefiles/makefile.<pkg>` files use a path relative to the
  parent of `_makefiles/`, where `installPackageMakefiles.py` copies
  them. Inside the include files, which are included from Makefiles at
  any depth, `LROSE_MAKE_INC_DIR` is set from `$(MAKEFILE_LIST)` to the
  include file's own directory and used for the includes between them.
  `createPkgConfig.py` reads the new location. Not changed: the
  deprecated autoconf `Makefile.top` and `LUCID_shiva/myTestMakefile`.
  Checked: all 3,026 relative includes resolve; with `LROSE_CORE_DIR`
  unset, the legacy build ran `install_include` recursively from
  `codebase/libs`, built tdrp, dataport and toolsa, and built and
  installed the six tdrp apps recursively. The legacy library build is
  not safe with `make -j` (`ar` race in toolsa); it never was.
- **Legacy build simplified to the full build only** (2026-12-15).
  Package (partial) builds of the legacy make system are no longer
  supported; use the CMake presets for those.
  - `build/scripts/build_lrose_manual.py` renamed
    `build_lrose_legacy.py`. `--package` removed, with the CIDD
    `HOST_OS` case and the `installPackageMakefiles.py` call; the
    checks run for `lrose-core`. It now stops if any lowercase
    `makefile` exists under `codebase/` (Linux only; on macOS
    `makefile` and `Makefile` are the same file), because one left by
    an old package build would override `Makefile` and silently
    restrict the build.
  - `installPackageMakefiles.py` moved to `deprecated/build/scripts/`,
    with a header saying it is archived and no longer works as is.
  - All 33 `_makefiles/` directories under `codebase/` (91 files)
    moved to `deprecated/build/package_makefiles/`, under their paths
    below `codebase/`. The full build never used them: for
    `lrose-core`, `installPackageMakefiles.py` only replaced
    `codebase/{apps,libs}/Makefile` with `makefile.lrose-core` files
    that match the `Makefile.legacy` files (whitespace only); the
    other 31 directories had no `lrose-core` makefile.
  - Docs updated: `LROSE_manual_build.{linux,osx}.md` (no package
    step, new script name), `LROSE_manual_make_system.md` (package
    makefiles section replaced by a short note),
    `deprecated/build/README.md`; comments in
    `restoreLegacyMakefiles.py` and `renameLegacyMakefiles.py`.
  - Not changed: `build/scripts/deprecate/createDeprecatedMoveScript.py`
    reads package profiles from `_makefiles/`; it now falls back to each
    directory's `Makefile`, so every profile is the full set.
  - Checked, in a scratch git worktree with these changes, with
    `LROSE_CORE_DIR` unset: `restoreLegacyMakefiles.py --restore`,
    then a full `build_lrose_legacy.py` build. No make errors;
    `checkLibs.py` and `checkApps.py` report all lrose-core libraries
    and apps installed (32 files in `lib`, 592 in `bin`). A stray
    `codebase/apps/makefile` stops the script with an error naming it.
- **lrose-bootstrap cleanup (plan step 3)** (2026-12-14). Made on
  bootstrap branch `bootstrap-cleanup` (47aaad2), tested, and merged
  into main (b724601). 536f16d then removed `scripts/__pycache__`,
  committed by mistake in 47aaad2, and added Python bytecode to
  `.gitignore`.
  - CIDD deleted: `scripts/build_cidd.py`, `docker/cidd/`, the CIDD
    Dockerfiles and `rpm.spec.body.cidd` (redhat, suse), the DockerHub
    doc, the `cidd` branches in `do_lrose_build.*`, `build_rpm.*` and
    `perform_install.*`, the CIDD sections in the custom Dockerfiles
    (including a live 32-bit `RUN` in `Dockerfile.almalinux8.custom`),
    and `install_linux_packages.py --cidd32` (9 blocks).
  - Old platforms and tools deleted: CentOS 6/7/8 Dockerfiles and their
    branches in the redhat scripts; `installPackagesCentos6/7` and
    CentOS detection in `install_linux_packages.py` (CentOS now reports
    an unsupported OS); `os-release.*` for CentOS 7/8, Fedora 29-31 and
    Ubuntu 16.04/18.04 (unreferenced copies); `docker/soloii`;
    `scripts/build_into_usr_local_lrose`,
    `run_lrose_checkout_and_build_cmake`,
    `deprecated/lrose_checkout_and_build_auto.py`; and
    `docker/{redhat,oracle}/test_lrose_build.*`, which ran that
    autoconf script (`docker/run_branch_build_test` replaces them).
    The redhat scripts default to `rockylinux` 9, not `centos` 7.
  - Conda: miniforge is the route. `conda-forge/conda_packaging` keeps
    only `README` and `Notes`, marked historical.
  - `docker run --rm` in `make_package.*` and `install_pkg_and_test.*`.
  - Left: the `qmake` symlinks in the Debian and Oracle custom
    Dockerfiles (the legacy build still uses them), `docker/solo3`
    (CentOS 7 image), `singularity/custom.centos.8.def`,
    `os-release.debian9/10` and `docs/README_LINUX_SETUP.md` (CentOS
    workstation notes).
  - Branches deleted (2026-12-14), locally and on GitHub, after
    checking each was fully merged: `cmake-legacy-makefiles` in both
    repositories, and `bootstrap-cleanup`. The `pre-cmake-only` tags
    remain.
  - Tested on the branch before the merge:
    - Branch build (`docker/run_branch_build_test -b
      bootstrap-cleanup`), Rocky Linux 9 and Debian 13: lrose-core
      master, fractl and samurai built and installed; `checkLibs.py`
      and `checkApps.py` report all lrose-core libraries and apps
      installed. Vortrac was not part of this run.
    - Packaging, Rocky Linux 9 and Debian 13: `make_package.*` built
      the RPM (`rpm.spec.body.rh9` chosen) and the DEB from the
      existing build images; `install_pkg_and_test.*` installed each
      in a clean stock image and ran `RadxPrint -h`. No stopped
      containers were left (`--rm`).
    - `install_linux_packages.py` in clean stock images: Rocky 9,
      Alma 10, Fedora 45, Oracle 9, Debian 13 and Ubuntu 24.04 pass. A
      CentOS 7 `os-release` is rejected as unsupported, with nothing
      installed (exit 0, as before for any unsupported OS). openSUSE
      Leap 15.6 failed once on mirror download errors, in a
      `zypper install` this change did not touch; rerun alone, the
      same command succeeds. openSUSE packaging is disabled.
    - `make_custom_image.*` clones bootstrap main, so a custom image
      gets these changes only now that they are merged.

## Scripts

| Script | Purpose |
|---|---|
| `tools/build_lrose_legacy.py` | Full legacy build: restores the Makefiles, builds, installs and checks |
| `tools/restoreLegacyMakefiles.py --restore` | Copy each `Makefile.legacy` to `Makefile`, for a legacy build |
| `tools/restoreLegacyMakefiles.py --clean` | Delete each `Makefile` identical to its `.legacy` copy. Lists any that differ, and leaves them. |
| `tools/restoreLegacyMakefiles.py --status` | Report restored, missing and differing Makefiles |
| `deprecated/build/cmake/renameLegacyMakefiles.py` | One-time rename, already run (archived). |
| `deprecated/build/cmake/createCMakeLists.py` | Archived legacy generator. Do not run it: it overwrites hand edits to `CMakeLists.txt`. |

## How to build

Quick build, into `build/`, installing in `$HOME/lrose`:

```
./run_cmake_build
```

CMake by hand, always out of source:

```
cmake -S . -B _build -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX=$HOME/lrose
cmake --build _build -j 8
cmake --install _build
```

Use one build directory per build type, e.g. `_build/debug` with
`-DCMAKE_BUILD_TYPE=Debug`. Keep debug builds out of `/tmp`: on macOS the
debug info stays in the object files, and `/tmp` is cleaned periodically.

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
| Build into `_build/` or `build/` | Until 2026-12-15 `build/` was a tracked directory of build tooling, so builds went to `_build/`. It is gone, and both are ignored by git. `run_cmake_build` (top level) uses `build/`. |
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

## Plan: test on the branch, merge late

All lrose-core work stays on `cmake-legacy-makefiles`, and master keeps
the legacy layout until go-live. Testing uses bootstrap's `--tag
cmake-legacy-makefiles` (bootstrap passes it to `git clone --branch`, so
a branch name works). Merging master into the branch regularly keeps it
current.

lrose-bootstrap work goes on a branch of the same name,
`cmake-legacy-makefiles`, written for the new layout only: plain cmake
with a preset (see "Target interface"), no restore, trim or generator.
Bootstrap's main stays as it is, so builds from master keep working
until go-live. Test by running the scripts from a bootstrap checkout on
that branch, with `--tag cmake-legacy-makefiles`.

The release Docker builds (`do_lrose_build.*`) `git pull` bootstrap's
main inside the image, so they are not run from the branch. Branch
builds in the same images are tested with bootstrap's
`docker/run_branch_build_test` instead (see "Done"). Packaging
(`make_packages`, `install_and_test_packages`) was tested from the
branch with edited copies of the Dockerfiles, and passes on all 13
OSs (see "Done"). The
bootstrap script that the user docs point to,
`install_linux_packages.py`, installs OS packages and does not depend on
the lrose-core layout.

### Status of the branch

1. **Done (lrose-bootstrap 6ed6d3b, on main): bootstrap main restores
   the Makefiles.** On bootstrap main, `lrose_checkout_and_build_cmake.py`
   and `create_core_src_release.py` trim the source tree using
   `SUB_DIRS` in each `Makefile`. With no `Makefile` present,
   `trimToMakefiles()` would delete every subdirectory of
   `codebase/libs` and `codebase/apps`, so both scripts run the restore
   right after checkout. `do_build_all_cmake.py` calls
   `lrose_checkout_and_build_cmake.py` and does no trimming of its own,
   so it is covered. The bootstrap branch no longer trims: it removes
   `deprecated/` instead, and source releases use `git archive` (see
   "Source trimming").
2. **Tested through bootstrap** with `--tag cmake-legacy-makefiles`:
   `lrose-core` and `samurai` pass, on master and on the branch (macOS,
   Apple M4), and on the branch on Linux (RHEL 9 compatible).
3. **lrose-core scripts that fail without a restore step:**
   - `build/scripts/build_lrose_cmake.py` and
     `build/release/build_src_release.py`: deleted (step 3).
   - `build/scripts/build_lrose_manual.py` (legacy build): run the
     restore first. Kept until legacy retirement.

### Go-live

Kept short, because everything has been tested from the branch:

1. Done (2026-12-14, see "Done"). Merge master into the branch. Rerun `renameLegacyMakefiles.py` to
   catch new Makefiles, then `--restore` and `createCMakeLists.py
   --silent`. Expected changes: the 55 files listed under "Makefiles
   and CMakeLists.txt files brought into sync" in "Done" (the
   manifests, which the generator reverts to `add_subdirectory()`, the
   25 libraries with `target_link_libraries`, and the 5 Qt apps). Any
   other change to a per-library or per-app `CMakeLists.txt` is real
   drift: review it.
   Check that every new library or app from master has a
   `CMakeLists.txt` and an `lrose_add_lib()` or `lrose_add_app()`
   entry in its manifest. Then discard the generator's output
   (`git checkout -- .`; never commit it) and run `--clean`.
2. Done (2026-12-14, see "Done"). Rerun the bootstrap builds from the
   bootstrap branch, with `--tag cmake-legacy-makefiles`.
3. Done (2026-12-14). Tag `pre-cmake-only` on lrose-core master and
   lrose-bootstrap main: annotated tags on 0d06326ca and 6ed6d3b,
   pushed.
4. Done (2026-12-14). Merge lrose-core into master with `--no-ff`, so
   the rename commit stays separate from content changes (merge commit
   9e523961d; its tree is identical to the branch at 110a30967). Merge
   the bootstrap branch into main at the same time (d83c4e9, tree
   identical to the branch at 6c42b64). Neither master nor main had
   commits the branches lacked. Checked after the push:
   `run_samurai_minimal_test` with its new defaults (Rocky 9) cloned
   lrose-core master at 9e523961d and bootstrap main from GitHub;
   `--preset samurai` built 9 libraries and 2 apps without
   pkg-config, Qt or X11, passed both checklists, and samurai
   (5ba120e) built against it.
5. Tell contributors: edit `CMakeLists.txt` directly, don't run the
   generator, build out of source into `_build/`.
6. Done (2026-12-14, bootstrap 9ac450b). In bootstrap main, change
   the defaults of the two test scripts,
   `docker/run_branch_build_test` and `docker/run_samurai_minimal_test`:
   `bootstrap_branch=main`, and `core_tag` defaulting to `master`
   instead of the bootstrap branch name. These are the only places
   bootstrap names `cmake-legacy-makefiles`. The build and release
   scripts need no change: without `--tag` they clone lrose-core
   master (or a dated release tag with `--releaseDate`).

After go-live: remove the CIDD and old-platform files from bootstrap,
and retire the legacy build (see "Retiring the legacy build"). The
release Docker builds should now work unchanged: they pull bootstrap
main, which has the new layout (tested from the branch with edited
Dockerfiles; see "Done", release packaging). The
`cmake-legacy-makefiles` branches were deleted in both repositories on
2026-12-14; the `pre-cmake-only` tags remain.

## Repository responsibilities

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

### Before this work (bootstrap main, until go-live)

- Bootstrap's main path is Docker → `scripts/do_build_all_cmake.py` →
  `scripts/lrose_checkout_and_build_cmake.py`. That script calls back
  into `lrose-core/build`: `installPackageMakefiles.py`,
  `createCMakeLists.py`, `installOriginLibFiles.py`,
  `installOriginLroseLibs.py`, `checkLibs.py`, `checkApps.py` (which reads
  `build/checklists`), and `SUB_DIRS` trimming.
- `scripts/create_core_src_release.py` copies lrose-core's
  `build/release/build_src_release.py` and `create_bin_release.py` into
  each source tarball.
- lrose-core had older copies of five bootstrap scripts (deleted in
  step 3).

The bootstrap branch `cmake-legacy-makefiles` no longer does any of
this (see "Done").

### Stays in lrose-core

- The CMake tree. CMake modules are in the top-level `cmake/`
  (`LroseSelect.cmake`), and `run_cmake_build` for a quick build.
- Build selection: the `lrose_add_lib()` and `lrose_add_app()` helpers,
  the `LROSE_ENABLE_*`, `LROSE_LIBS`, `LROSE_APPS` and
  `LROSE_EXCLUDE_APPS` options, and `CMakePresets.json`. These name source directories, so they stay with
  the source. See "Build selection".
- The legacy build, until it is retired: `tools/build_lrose_legacy.py`
  and `deprecated/build/`.
- Code-maintenance tools that are not build tools, in `tools/`
  (`deprecate/`, `linecount.py`), and the legacy build's two
  entry points, `build_lrose_legacy.py` and `restoreLegacyMakefiles.py`.
- One CMake build guide in `docs/build/`, and user-facing install docs.
- `.gitattributes` `export-ignore` entries, so `git archive` leaves
  `deprecated/` and `Makefile.legacy` files out of source tarballs.

### Move to lrose-bootstrap

Done, on the bootstrap branch.

| From lrose-core | Why | Status |
|---|---|---|
| `build/scripts/checkApps.py`, `checkLibs.py`, `build/checklists/` | Post-build install checks. Only bootstrap calls them. | Copied. lrose-core copies kept until legacy retirement, for the legacy build (now in `deprecated/build/`). |
| `build/scripts/installOriginLibFiles.py`, `installOriginLroseLibs.py` | Bundle runtime libraries for packages. Only bootstrap calls them. | Copied; deleted from lrose-core. |
| `docs/releases/README_CREATE_RELEASE.md` | Describes the release process. | Rewritten as bootstrap `docs/README_CREATE_RELEASE.md`; deleted from lrose-core. |

### Delete from lrose-core

Done (steps 3 and 4), except the legacy-retirement files in the last
bullet.

- Older copies of bootstrap scripts: `build/release/create_src_release.py`,
  `create_fractl_src_release.py`, `create_samurai_src_release.py`,
  `create_vortrac_src_release.py`; `build/scripts/install_linux_packages.py`,
  `build_cidd.py`.
- Source-tarball build wrappers: `build/release/build_src_release.py`,
  `build/scripts/build_lrose_cmake.py`. A tarball builds with plain cmake.
- Binary tarballs (no longer produced): `build/release/create_bin_release.py`,
  `create_core_bin_release.py`, `create_cidd_bin_release.py`,
  `install_bin_release.py`, `install_cidd_bin_release.py`; and the docs
  `docs/download/download_binary_and_install.linux.md`,
  `CIDD_binary_download_and_install.linux.md`.
- Autoconf leftovers (they reference `build/autoconf/`, which no longer
  exists): `build/scripts/build_lrose_automake.py`, `create_src_tar.py`,
  `docs/build/LROSE_autoconf_build.linux.md`.
- Unused: `build/scripts/perl5/`, `build/scripts/refactor/` (2022 one-offs),
  `build/scripts/print_lrose_usage.py`, `build/cmake/lrose-config.cmake`,
  `build/cmake/run_cmake_debug`, `run_cmake_optimized`.
- `build/formulas/` (2019-2022 templates; homebrew-lrose holds the
  formulas).
- `docs/tests/centos_source/` (tests `build_src_release.py` on CentOS).
- CIDD docs: `docs/build/CIDD_build.linux.md`.
- At legacy retirement: the files listed in "Retiring the legacy
  build", step 2.

The rest of `build/` was moved on 2026-12-15 and `build/` removed; see
step 2 of [cmake_transition_plan.md](./cmake_transition_plan.md).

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

The CIDD display was moved to `deprecated/`. `codebase/apps/cidd/src`
still holds ten utility apps that are kept: CiddParams2JazzXml,
MapCircles, MapGrid, OverlayCreate, Shape2Map, ShapeAscii2Map,
ShapeGridPt2Mdv, fix_map, shapefile2Mapfile, toneDownColorscale. Only
shapefile2Mapfile links `libcidd` and X11. Four apps elsewhere also link
`libcidd`: mdvWindRose, wrfFreezingLevel, wrfLtgPotential,
ASCII2Sounding. Check whether they use it before removing `libs/cidd`.
Consider renaming the `cidd` app category (e.g. to `maps`) later.

### Source trimming

Bootstrap main only, until go-live; the bootstrap branch has dropped
trimming (see "Status of the branch"). This records why that was safe.

`trimToMakefiles()` in bootstrap's `lrose_checkout_and_build_cmake.py`
and `create_core_src_release.py` walks `codebase/libs` and
`codebase/apps` and deletes every subdirectory not named in its
parent's `SUB_DIRS` (keeping `perl5`, `scripts`, `include`, `images`,
`resources`). It was written before `deprecated/` existed, to keep
unused code out of builds and releases. It does two different jobs:

- **`lrose-core` package.** Checked against the `Makefile.legacy` files:
  it removed about 150 directories. Nearly all are docs, test data and
  example configs (`doc/`, `test/`, `testing/`, `_makefiles/`). The rest
  is code with no `CMakeLists.txt` that CMake never reaches:
  `libs/forayRal`, `libs/rdi`, `libs/trmm_rsl`, `libs/python`,
  `libs/grib/src/fortran`, `apps/titan/java`,
  `apps/radar/src/RadarModelQc`, `apps/radar/src/TerrainHtServer`,
  `apps/hydro/src/Shape2Map`, `apps/spdb_utils/src/{SpdbMultSim,Taf2Spdb}`,
  and a few small directories inside libraries. None of it affects the
  CMake build, so the branch replaced trimming with removing
  `deprecated/` (in builds) and `export-ignore` in `.gitattributes`
  (in `git archive` source tarballs). Optionally, move the unbuilt
  code directories above into `deprecated/` so tarballs drop them
  too.
- **`samurai` package.** On bootstrap main, together with
  `installPackageMakefiles.py` and `createCMakeLists.py`, trimming is
  the partial build: it deletes every library and app samurai does not
  need, then regenerates `CMakeLists.txt` from the trimmed tree. This
  needs the restored Makefiles. The branch uses the `samurai` preset
  instead (see "Build selection").

### Clean up inside lrose-bootstrap

All items are done (the last four on 2026-12-14, after go-live; see
"lrose-bootstrap cleanup (plan step 3)" under "Done").

- Done: `scripts/lrose_checkout_and_build_cmake.py`: drop
  `installPackageMakefiles`, `trimToMakefiles` and `createCMakeLists`;
  pass a preset (bootstrap's `--package` chooses it: `lrose-core` or
  `samurai`; drop lrose-radx, apar and lrose-cidd); use `cmake --build` and `cmake --install`
  instead of `make -j 8`; call bootstrap's own copies of the check and
  runtime-lib scripts.
- Done: `scripts/create_core_src_release.py`: build the tarball with
  `git archive` of a tag plus `ReleaseInfo.txt`; stop copying lrose-core
  helper scripts into it.
- Done: Delete CIDD: `scripts/build_cidd.py`, `docker/cidd/`,
  `docker/redhat/Dockerfile.redhat.build.cidd`,
  `docker/suse/Dockerfile.suse.build.cidd`, `rpm.spec.body.cidd`
  (redhat and suse), `docker/docs/create_cidd_image_and_push_to_dockerhub.md`.
- Done: Delete old platforms and tools: CentOS 6/7/8 Dockerfiles, `os-release.*`
  for Fedora 29-31 and Ubuntu 16/18, `docker/soloii` (CentOS 5),
  `scripts/build_into_usr_local_lrose`, `run_lrose_checkout_and_build_cmake`,
  `deprecated/lrose_checkout_and_build_auto.py`.
- Done: chose miniforge (`miniforge/meta.yaml`); `conda-forge/conda_packaging`
  keeps only its historical README and Notes.

### Sequence

Before go-live (lrose-core and lrose-bootstrap each on a
`cmake-legacy-makefiles` branch; see "Plan: test on the branch, merge
late"):

1. Done: add build selection to lrose-core (see "Build selection",
   step A). Check each preset's targets against the matching
   `build/checklists` entry, then keep the checklists per preset in
   bootstrap.
2. Switch bootstrap to the new layout, on its branch: preset chosen by
   `--package`, no trimming, `deprecated/` removed, its own copies of
   the check and runtime-lib scripts and checklists, `git archive`
   source releases. Test outside Docker with `--tag
   cmake-legacy-makefiles`. Done on macOS and Linux (see "Done").
3. Done: delete the moved and obsolete files from lrose-core, on the
   branch. 38 files under `build/`:
   - `build/release/` (all 10 scripts), `build/formulas/`,
     `build/scripts/perl5/`, `build/scripts/refactor/`.
   - `build/scripts/`: `build_cidd.py`, `install_linux_packages.py`,
     `build_lrose_cmake.py`, `build_lrose_automake.py`,
     `create_src_tar.py`, `print_lrose_usage.py`,
     `installOriginLibFiles.py`, `installOriginLroseLibs.py`.
   - `build/cmake/`: `lrose-config.cmake`, `run_cmake_debug`,
     `run_cmake_optimized`.

   Kept until legacy retirement: `checkApps.py`, `checkLibs.py` and
   `build/checklists/`, because `build_lrose_manual.py` (the legacy
   comparison build) calls them. bootstrap has its own copies. Also
   kept: the `.legacy` files, the restore script, `make_include/`,
   `set_build_env/`, `templates/` and the other legacy tools.

   Left for step 4, so that links are fixed at the same time: the files
   under `docs/` on the delete list
   (`docs/download/download_binary_and_install.linux.md`,
   `CIDD_binary_download_and_install.linux.md`, linked from
   `README.md`; `docs/build/LROSE_autoconf_build.linux.md` and
   `CIDD_build.linux.md`, linked from `LROSE_build_overview.md`;
   `docs/tests/centos_source/`, linked from
   `docs/tests/system_tests_with_docker.md`), and
   `docs/releases/README_CREATE_RELEASE.md`, which refers to the deleted
   release scripts.
4. Done: update the docs (see "Appendix: documentation changes (step 4)").
5. Go-live.

After go-live:

6. Switch the release Docker builds to the new layout; test one
   package per platform.
7. Done (2026-12-14): remove CIDD and old platforms from bootstrap.
8. Retire the legacy build (below).
9. Ask the users who build on Derecho to test the `samurai` preset
   with their compilers, now that `--iscray` and `--isfujitsu` are gone
   (see "Deferred: CMake work", item 2).

Older releases: after go-live, build pre-change release tags with
bootstrap at its `pre-cmake-only` tag.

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

From `codebase/{libs,apps}/_makefiles/makefile.samurai` and
`build/checklists/*_check_list.samurai`:

- Libraries (9): Ncxx, Radx, dataport, euclid, kd, physics, rapmath,
  tdrp, toolsa.
- Apps: the `tdrp` category (the checklist expects `tdrp_gen` and
  `TdrpTest`).
- External headers used by those libraries: netCDF and HDF5 (Ncxx,
  Radx), zlib and bzip2 (Radx, toolsa). No Qt, X11 or fftw.
  `Ncxx/Udunits2.hh` includes `udunits2.h`, but `Udunits2.cc` is not in
  the Ncxx sources.
- `toolsa` includes `didss` headers. That works because the whole source
  tree is present; check that the samurai build compiles and that samurai
  links against the result.

### What configure required before step A

Why selection has to happen at configure time. A partial build must
configure with only the dependencies it needs. Before step A,
`codebase/CMakeLists.txt` had:

- `find_package(PkgConfig REQUIRED)`: configure failed if `pkg-config`
  was not installed, even though samurai's libraries do not need it.
- `find_package(HDF5 REQUIRED ...)`: fine for samurai, which needs HDF5.
- X11 and NETCDF: looked for, not required.
- Qt: `message(FATAL_ERROR, "Qt not found.")` was **not** fatal. The
  comma made `FATAL_ERROR,` part of the message text, so configure
  printed "FATAL_ERROR,Qt not found." and continued.
- `libs/qtplot` and six Qt apps call `find_package(Qt5 ... REQUIRED)`
  themselves, so any configure that reaches them needs Qt. Every library
  and app was reached, because the manifests added all of them.

So building only some targets with `cmake --build --target` was not
enough: configure still visited the Qt targets. Step A fixed all of
this: pkg-config and Qt are looked for only when `LROSE_ENABLE_QT` is
ON, X11 only when `LROSE_ENABLE_X11` is ON, and the `FATAL_ERROR,` line
is gone (see "Done").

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

The original sketch below shows the selection order. The implementation
differs in detail: libraries and apps share one internal function,
`_lrose_add()`; a group is tested with `LROSE_USE_<group>`, not
`LROSE_ENABLE_<group>` (see Controls); the skip reason includes
`LROSE_<group>_REASON`; and there is no `OPTIONAL` yet.

```cmake
function(lrose_add_app name)
  cmake_parse_arguments(T "OPTIONAL" "" "REQUIRES" ${ARGN})
  if(LROSE_APPS AND NOT name IN_LIST LROSE_APPS)
    lrose_skip(${name} "not in LROSE_APPS") ; return()
  endif()
  if(name IN_LIST LROSE_EXCLUDE_APPS)
    lrose_skip(${name} "excluded") ; return()
  endif()
  if(T_OPTIONAL AND NOT name IN_LIST LROSE_INCLUDE_APPS)
    lrose_skip(${name} "optional, not requested") ; return()
  endif()
  foreach(req IN LISTS T_REQUIRES)
    if(NOT LROSE_ENABLE_${req})
      lrose_skip(${name} "needs ${req}") ; return()
    endif()
  endforeach()
  add_subdirectory(${name})
endfunction()
# lrose_add_lib() is the same, using LROSE_LIBS.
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

Bootstrap's `--package` chooses the preset (`lrose-core` → `default`,
`samurai` → `samurai`). Remove the lrose-radx, apar and lrose-cidd
package options.

### X11 today

From the checked-in CMakeLists.txt files:

- Seven apps link X11: Rview, TimeHist (titan), shapefile2Mapfile (cidd),
  mdvWindRose, wrfFreezingLevel, wrfLtgPotential (mdv_utils),
  ASCII2Sounding (spdb_utils).
- Libraries using X11: `cidd` and `rapplot` (tagged `REQUIRES X11`).
  `qtplot` and `grib2` only add the X11 include path when it is defined,
  so they are not tagged X11 (`qtplot` is tagged `REQUIRES QT`).
  `qtplot`'s `X11ColorMap.cc` holds X11 color names, not X11 calls.
- Lucid linked `rapplot`, unused, and was tagged `REQUIRES QT X11`.
  Since 2026-12-14 it is `REQUIRES QT` and builds with X11 off (see
  "Done"). Its old CIDD code, which includes `rapplot` and X11
  headers, is now `deprecated/apps/radar/src/Lucid_old`.

### Lucid X11 cleanup

Done (2026-12-14). Lucid's direct X11
dependencies are removed, so that it builds without X11 (for example
in `mamba-macos`):

1. Remove `rapplot` from Lucid's link libraries, in `CMakeLists.txt`
   (`link_libraries (rapplot)`) and `Makefile.legacy` (`-lrapplot`),
   and the `rapplot` and X11 include and link directories from its
   `CMakeLists.txt`.
2. Change its manifest entry in `apps/radar/src/CMakeLists.txt` to
   `lrose_add_app(Lucid REQUIRES QT)`.
3. Check that Lucid builds and links with `-DLROSE_ENABLE_X11=OFF`, and
   still runs.
4. Decide what to do with `Lucid/old/` (CIDD code kept for reference,
   with the `rapplot` and X11 includes). Done: moved to
   `deprecated/apps/radar/src/Lucid_old`.
5. Check the remaining X11 references in the built sources, e.g. the
   `#define None` comment in `GuiManager.cc`, and the X11 color names
   used as defaults in `VertView.cc` and `WorldPlot.cc` (those are
   only names, not X11 calls). Done: the `GuiManager.cc` comment was
   stale (`GlobalData.hh` includes no X11 header) and is removed; the
   color-name comments stay.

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

### Steps

A. Short term:
   - Done: `LroseSelect.cmake`, the options, the Qt and X11 tags,
     conditional discovery and `CMakePresets.json` (see "Done").
   - Done: the `default` install (bootstrap `lrose-core` package, macOS)
     has all 521 apps in `apps_check_list.lrose-core` and all its
     libraries. It also installs 68 programs, executables and scripts,
     that the checklist does not list: newer apps (e.g. HcrTs2Moments, Mpd2Radx, RadxSim) and
     scripts (e.g. ProcmapListCheck.py). Done (2026-12-14): added to
     bootstrap's `checklists/apps_check_list.lrose-core` (see "Done").
   - Done (samurai c1fb394, 2025-08-11; checked 2026-12-14): samurai's
     `CMakeLists.txt` and `src/CMakeLists.txt` require CMake 3.20, so
     CMake 4 accepts them (it rejects minimums below 3.5). Keep the
     minimum below 3.27: from 3.27, policy CMP0146 removes the FindCUDA
     module, so `find_package(CUDA QUIET)` would find nothing and GPU
     builds would quietly fall back from cuFFTW to FFTW. Raising it to
     3.27 or later needs `find_package(CUDAToolkit)` and `CUDA::cufftw`
     first. (`find_package(OpenACC)` needs 3.10.) Build samurai against
     a `samurai` preset install with
     `env LROSE_INSTALL_DIR=<prefix> cmake -S . -B _build ...`.
   - Test `samurai` in a container with only a compiler, netCDF, HDF5,
     zlib and bzip2 installed (no pkg-config, Qt or X11), then build
     samurai against the install.
   - Done (2026-12-07): `mamba-macos` builds on macOS (Apple M4), with
     Miniforge (arm64) installed in `~/miniforge3` and the packages from
     bootstrap's `miniforge/install_mamba_packages.osx`.
B. Later, as needed: `OPTIONAL` apps and `LROSE_INCLUDE_APPS`;
   `FindXMLRPC.cmake` with install hints and TerrainHtServer;
   `FeatureSummary`; more presets.

## Deferred: CMake work

In rough order. See `cmake_cleanup.txt` for detail.

1. **Build selection, step B.** Step A is done. See "Build selection",
   "Steps". None of the `_makefiles` package lists need to be preserved;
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
   sets `CMAKE_CXX_STANDARD 17` (see "Done"), so CMake chooses the
   right flag for each compiler, including the classic Cray compiler,
   and `--iscray` is not needed. After go-live, the Derecho users test
   a `samurai` build with their compilers (see "Sequence", after
   go-live).
3. **TDRP.** The generated files stay checked in (see Decisions), and
   were all regenerated on 2026-12-15. `makeTdrpParams()` runs
   `$<TARGET_FILE:tdrp_gen>` and writes into the source directory when
   a `paramdef` is newer; the output then matches the checked-in file.
   Still open: pass an explicit target name instead of
   `${PROJECT_NAME}`, and make a `TDRP_ERROR` from `tdrp_gen` fail the
   build (today it prints the error and writes incomplete files).
4. Remove nested `project()` calls (after TDRP), central dependency
   discovery with imported targets, per-library usage requirements, and a
   thin executable helper, per `cmake_cleanup.txt`.

## Retiring the legacy build

When the CMake build is final and bootstrap no longer needs Makefiles:

1. Tag the last revision with a working legacy build, and record the
   tag in the build docs. (`pre-cmake-only` marks the layout before
   go-live; the legacy build kept since then is newer.)
2. Delete (the one list of files kept only for the legacy build):
   - All `Makefile.legacy` files, `deprecated/build/package_makefiles/`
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
  only as a check, and discard its output (see "Go-live", step 1).

## Appendix: documentation changes (step 4)

Done. lrose-core and lrose-bootstrap on their `cmake-legacy-makefiles`
branches; lrose-docs on master (its TDRP CMake text is also correct for
lrose-core master, which has the same `makeTdrpParams()`).

lrose-core:

- `docs/build/LROSE_cmake_build.manual.md`: rewritten. Presets, plain
  `cmake -S . -B _build`, `cmake --build`, `cmake --install`, the
  `LROSE_*` options, and notes for developers (`lrose_add_lib()`,
  `lrose_add_app()`, `REQUIRES`).
- `LROSE_cmake_build.auto.md`: new bootstrap options and packages; it
  no longer claims `do_build_all_cmake.py` runs `install_linux_packages.py`.
- `LROSE_build_overview.md`, `LROSE_build_main_page.md`: cmake for all
  builds; the make system listed as legacy; packages are lrose-core and
  samurai; c++17; fixed the homebrew link.
- `LROSE_build_src_release.md`: build a source release with cmake.
- `LROSE_manual_build.linux.md`, `.osx.md`, `LROSE_manual_make_system.md`:
  legacy notice, restore step, links to `Makefile.legacy`.
- `docs/build/miniforge/cmake_mamba_build.md` (and the bootstrap copy):
  `-DMAMBA_BUILD=1` or `--preset mamba-macos`; corrected the package
  script path. `chatgpt_condaforge_build.md` (both copies): `-B _build`.
- `LROSE_build_for_eol_servers.md`: bootstrap `do_build_all_cmake.py`;
  CIDD steps removed. `docs/FAQ.md`: packages instead of a 2018 binary
  tarball.
- `docs/tdrp/*.html`: CMake sections (`makeTdrpParams()`, and the
  `find_program` pattern outside lrose-core); identical to lrose-docs.
- Deleted: `LROSE_cmake_build.scripted.md` (documented the deleted
  `build_lrose_cmake.py`), `LROSE_autoconf_build.linux.md`,
  `CIDD_build.linux.md`, `lrose_package_dependencies.cidd.md`,
  `docs/download/download_binary_and_install.linux.md`,
  `CIDD_binary_download_and_install.linux.md`,
  `docs/tests/centos_source/`, `docs/releases/README_CREATE_RELEASE.md`
  (rewritten in bootstrap). Links to them removed from `README.md`,
  `lrose_package_dependencies*.md` and `system_tests_with_docker.md`.
- `build/README.md` (step 3), the three planning `.txt` files (note
  pointing here), `build/scripts/deprecate/prompt_for_deprecated_task.txt`
  (the CMakeLists.txt files control the build).

lrose-bootstrap:

- `README.md`: `do_build_all_cmake.py`, packages, presets, `--tag`,
  `pre-cmake-only`; link to the release doc.
- New `docs/README_CREATE_RELEASE.md`: tag, `create_core_src_release.py`
  (git archive), GitHub upload, Homebrew, packages.
- `miniforge/README.md`: package script name. `miniforge/cmake_mamba_build.md`,
  `chatgpt_condaforge_build.md`: as lrose-core.
- `conda-forge/conda_packaging/Notes`, `README`, `miniforge/cmake_notes.txt`:
  marked historical.

lrose-docs (master):

- `lrose-core/lrose-parameters.md`: CMake section first (`makeTdrpParams()`
  inside lrose-core, `find_program` outside); Makefile section labelled
  for make-based projects and legacy lrose-core Makefiles.
- `tdrp/TDRP.md`, `tdrp/Makefiles.html`, `example_c++.html`,
  `example_c.html`, `index.html`, `mult_classes.html`,
  `mult_modules.html`: CMake usage added. No other build instructions
  in lrose-docs needed changes.

Not changed, found on the way:

- lrose-bootstrap `singularity/lrose_build.def` was already broken: it
  runs the build script from `lrose-bootstrap/build` (it is in
  `scripts/`) and passes `--fractl --samurai --vortrac`, which only
  `do_build_all_cmake.py` accepts.
- `docs/tests/system_tests_with_docker.md` links to `ubuntu_source.md`,
  which does not exist (before this work too).
- `docs/build/build_fractl.md` and `build_vortrac.md` use `mkdir build`
  inside the fractl and vortrac repositories, which is fine there.
