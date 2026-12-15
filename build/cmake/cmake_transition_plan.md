# CMake transition: plan after go-live

The CMake-only build went live on 2026-12-14: branch
`cmake-legacy-makefiles` is merged into lrose-core master (9e523961d)
and lrose-bootstrap main (d83c4e9). Both repositories are tagged
`pre-cmake-only` at their last commit before the merge, which is
where the legacy build and the old bootstrap scripts remain usable.

This file is the ordered plan for the work left after go-live. All of
it is done on master (lrose-core) and main (lrose-bootstrap). For what
was done and why, see
[cmake_transition_status.md](./cmake_transition_status.md); for the
CMake review, see [cmake_enhancements.md](./cmake_enhancements.md).
The original cutover plan, now complete, is
[cmake_transition_plan.txt](./cmake_transition_plan.txt).

The steps are in dependency order. Step 3 is independent of the
others. Step 4 is easier after steps 1 and 2, because the generator and
legacy files no longer need to be kept in step.

## Change: keep the legacy build for a while

Some users may still want the legacy build, so step 1 is deferred and
the legacy build stays available on master for a while. Done
(2026-12-14): `build/make_include/` moved to
`deprecated/build/make_include/`, and every `Makefile.legacy` and
`_makefiles/makefile.<pkg>` includes it by a path relative to its own
directory instead of `$(LROSE_CORE_DIR)/build/make_include`. Details
are under "Master, after go-live" in the status file.

This removes the main reason step 2 needed step 1. What still ties
`build/` to the legacy build are the tools that use it:
`build/cmake/restoreLegacyMakefiles.py`,
`build/scripts/installPackageMakefiles.py`,
`build/scripts/build_lrose_manual.py`, `build/set_build_env/` and
`build/templates/`. To do step 2 before step 1, move those to
`deprecated/build/` as well, and update the docs that name them.

## Decisions needed before step 1

1. **`deprecated/`**: does step 1 touch it at all? Nothing in it is
   built (apart from `deprecated/build/make_include/`, used by the
   legacy build until step 1). It holds 736 of the 1,686
   `Makefile.legacy` files, 25 of the 58 `_makefiles/` directories
   (112 of 203 files), 7 of the 15 `.pro` files, 251 of the 741
   tracked `Params.cc` files, and 34 `CMakeLists.txt` files. Either
   clean all of these out of `deprecated/` too, or leave `deprecated/`
   untouched as an archive; cleaning only some of them leaves it
   half-cleaned. Recommended: clean them all; nothing builds
   `deprecated/`, and `pre-cmake-only` keeps them.
2. **qmake project files**: 15 tracked `.pro` files, 8 under
   `codebase/` (e.g. `Lucid/qmake.pro`) and 7 under `deprecated/`. The
   legacy build used them to generate Qt moc files; CMake uses
   `AUTOMOC`. Delete them, or keep them for people who build a Qt app
   with qmake by hand? Recommended: delete. Nothing in bootstrap uses
   them.
3. **Where the CMake documents go in step 2**: `docs/cmake/` (with the
   user build docs) or `tools/cmake/` (with the maintenance tools).
   Recommended: `docs/cmake/`.

## Step 1: retire the legacy build (lrose-core; deferred)

One commit, almost all deletions.

Delete:

- All `Makefile.legacy` files: 950 under `codebase/` (and 736 under
  `deprecated/`, per decision 1).
- All `_makefiles/` directories (the per-package lists, e.g.
  `codebase/apps/_makefiles/makefile.samurai`): 33 directories and 91
  files under `codebase/` (and 25 directories and 112 files under
  `deprecated/`, per decision 1).
- `deprecated/build/make_include/` (49 files), `build/set_build_env/` (5),
  `build/templates/` (3, including `lrose-config.template` and
  `lrose_libs_order.txt`), `build/checklists/` (20; bootstrap has its
  own copies of the two it uses).
- `build/cmake/`: `createCMakeLists.py`, `rm_CMakeLists.py`,
  `renameLegacyMakefiles.py`, `restoreLegacyMakefiles.py`.
- `build/scripts/`: `build_lrose_manual.py`,
  `installPackageMakefiles.py`, `createPkgConfig.py`, `checkApps.py`,
  `checkLibs.py`.
- `lrose-config` and `lrose.pc` go with `createPkgConfig.py`. Nothing
  uses them: fractl, vortrac and samurai each have their own
  `cmake/modules/lrose-config.cmake`, which reads
  `LROSE_INSTALL_DIR`. The replacement is an installed CMake package
  (step 4).
- Docs: `docs/build/LROSE_manual_build.linux.md`,
  `LROSE_manual_build.osx.md`, `LROSE_manual_make_system.md`.
- The `.pro` files, per decision 2 (8 under `codebase/`, 7 under
  `deprecated/`).
- The other makefile-like files under `codebase/` (47), or record that
  they are left on purpose: `Makefile.wsddm`, `Makefile.dsadmin`,
  `Makefile.ThorRemote`, `_makefile.metvault`, `_makefile.nojasperlib`,
  `Makefile.dmg`, `Makefile_mac_dmg`, `makefile.vc`, `Makefile.orig`,
  `Makefiles.html` and others. None of them includes `make_include`, so
  they are already dead, but `RadxPrint/Makefile.dmg` and
  `HawkEdit/Makefile_mac_dmg` still refer to qmake.

Edit:

- `.gitignore`: remove the restored-Makefile entries
  (`/codebase/**/Makefile`, `/deprecated/**/Makefile`) and the old
  `makefile` / `makefile.am` / per-directory `makefile` entries that
  only applied to the legacy and automake builds. Check each before
  removing it. With the `.pro` files, also remove the 7
  `Makefile.qmake` entries.
- `.gitattributes`: remove the `Makefile.legacy export-ignore` line.
- `CLAUDE.md`: remove the rules about `Makefile.legacy`, the restore
  script, the generator, and making matching changes in
  `Makefile.legacy`.
- `docs/build/LROSE_build_main_page.md` (three links),
  `LROSE_build_overview.md` and `LROSE_cmake_build.manual.md`: remove
  the links to the deleted docs; say the legacy build is available at
  the `pre-cmake-only` tag.
- `build/README.md`: drop the legacy rows.

Check: `--preset default` and `--preset samurai` configure, build and
install on Linux and macOS; bootstrap's `do_build_all_cmake.py` and
`create_core_src_release.py` (from main, without `--tag`) pass; the
source tarball builds. Then grep the tree, outside `deprecated/` and
`release_notes/`, for `make_include`, `Makefile.legacy`,
`restoreLegacyMakefiles`, `installPackageMakefiles` and
`build_lrose_manual`; nothing should remain.

Announce it: a short note in the release notes and the build docs
that the legacy build is gone from master and is available at the
`pre-cmake-only` tag.

## Step 2: rename `build/` (lrose-core)

After step 1 (or after moving the legacy tools to `deprecated/build/`),
`build/` holds only `README.md`, the documents in
`build/cmake/` (`cmake_transition_status.md`, `cmake_enhancements.md`,
this file, and the older `cmake_transition_plan.txt`,
`prepare_for_cmake.txt`, `cmake_cleanup.txt`), and the deprecation
tools in `build/scripts/deprecate/` (5 files).

- Move `build/scripts/deprecate/` to `tools/deprecate/`, with a short
  `tools/README.md`.
- Move the documents to `docs/cmake/` (decision 3). Consider deleting
  the three older `.txt` files, which this work superseded, or moving
  them to a `history/` subdirectory.
- Delete `build/`, then restore `/build/` to `.gitignore`, so
  `cmake -B build` is safe. `_build/` keeps working.
- Update the references: `README.md` line 65 (the `build` row),
  `codebase/CMakeLists.txt` line 181 (comment pointing to
  `cmake_enhancements.md`), `CLAUDE.md` (the links, and the rule that
  `build/` is tracked and must not be deleted), and the links between
  the moved documents.

lrose-bootstrap uses nothing in lrose-core's `build/` (the only
mentions are historical, in `conda-forge/conda_packaging/Notes`), so it
needs no change. Check NCAR/lrose-docs for links to
`lrose-core/.../build/` and to the deleted manual-build docs, and fix
them. Mention the move in the release notes.

## Step 3: clean up lrose-bootstrap (main)

Independent of steps 1 and 2. From "Clean up inside lrose-bootstrap"
in the status file.

**Done** (2026-12-14), merged into bootstrap main (b724601): CIDD,
old platforms and tools, the conda choice (miniforge kept) and `--rm`;
tested on the branch first. Details in the status file. Still open:
the `qmake` symlinks (after step 1) and the first real release from
main. The `cmake-legacy-makefiles` branches (both repositories) and
`bootstrap-cleanup` were deleted, locally and on GitHub, on
2026-12-14; the `pre-cmake-only` tags remain.

- Delete CIDD: `scripts/build_cidd.py`, `docker/cidd/`,
  `docker/redhat/Dockerfile.redhat.build.cidd`,
  `docker/suse/Dockerfile.suse.build.cidd`, `rpm.spec.body.cidd`
  (redhat and suse),
  `docker/docs/create_cidd_image_and_push_to_dockerhub.md`.
- Delete old platforms and tools: CentOS 6/7/8 Dockerfiles,
  `os-release.*` for Fedora 29-31 and Ubuntu 16/18, `docker/soloii`
  (CentOS 5), `scripts/build_into_usr_local_lrose`,
  `run_lrose_checkout_and_build_cmake`,
  `deprecated/lrose_checkout_and_build_auto.py`.
- Choose one conda route: `miniforge/meta.yaml` (2025) or
  `conda-forge/conda_packaging` (2024). Keep the other only as notes.
- Remove the `qmake` / `qmake-qt5` symlinks created in
  `docker/debian/Dockerfile.debian.custom`,
  `docker/debian/Dockerfile.debian12Plus.custom` and
  `docker/oracle/Dockerfile.oracle.custom`. Only the legacy build
  needed them, so do this after step 1 if the Docker images are still
  meant to support the legacy build.
- Add `--rm` to the `docker run` calls in `make_package.*` and
  `install_pkg_and_test.*`. Without it, every packaging run leaves two
  stopped containers per OS (26 for a full run).
- Check the first real release from main (the Docker builds pull
  bootstrap main, which now has the new layout).
- Done (2026-12-14): delete the `cmake-legacy-makefiles` branches in
  both repositories.

## Step 4: modernize the CMake configuration (lrose-core)

From section 3 of `cmake_enhancements.md` and "Deferred: CMake work" in
the status file, in rough order of payoff:

1. **Library usage requirements.** Make the per-library
   `target_link_libraries` PUBLIC (they are PRIVATE now) and add
   `target_include_directories(<lib> PUBLIC include)`. Apps then link
   only the libraries they call directly, and the 31
   `include_directories` lines in every app go away. Also remove
   `include_directories(${CMAKE_INSTALL_PREFIX}/include)` from every
   app: headers from an earlier install can shadow the source tree.
2. **Installed CMake package.** `install(EXPORT ...)` and
   `LROSEConfig.cmake`, so fractl, vortrac and samurai use
   `find_package(LROSE)` and `LROSE::Radx`, with a deterministic link
   order (also for the static libraries on macOS). Replaces the
   hand-written `LROSE_LIBRARIES` lists in their
   `lrose-config.cmake`. Change those three repositories once it is
   released.
3. **TDRP in the build tree.** Generate `Params.cc` / `Params.hh` into
   the build tree with `DEPENDS tdrp_gen` (they are generated into the
   source directory now), and remove the tracked generated files under
   `codebase/`: 490 `Params.cc` / `Params.hh` pairs, many written by an
   older `tdrp_gen`, plus 21 TDRP classes with other names (e.g.
   `HeaderParams.cc`, `GridsParams.cc`). The 251 `Params.cc` files in
   `deprecated/` are not built; see decision 1.
4. **Central dependency discovery.** Imported targets (`HDF5::HDF5`,
   `netCDF::netcdf`, `ZLIB::ZLIB`, `BZip2::BZip2`, FFTW, `X11::X11`) in
   one `cmake/LroseDeps.cmake`, replacing the ~50-line block copied
   into about 565 files. Qt imported targets (`Qt6::Widgets`) instead of
   `pkg_search_module`, which also drops pkg-config for Qt builds.
5. **A thin `lrose_add_executable()` helper** for TDRP generation,
   RPATH and install, so most app `CMakeLists.txt` files shrink to
   about 10 lines. Then remove the nested `project()` calls.
6. **Smaller items**: `CMAKE_POSITION_INDEPENDENT_CODE` instead of
   `-fPIC`; `install(DIRECTORY ... FILES_MATCHING)`; smoke tests or no
   `enable_testing()`; `buildPresets` and
   `CMAKE_EXPORT_COMPILE_COMMANDS`; `QUIET` on `find_package(netCDF)`.
7. **Build selection, step B**, and cache options or toolchain files
   for any generator option still needed (`--static`, `--withJasper`).
   See the status file.

Items 1 and 2 go together, and item 1 is a large mechanical change to
every app. Do them in a separate commit series, checking the full
build and the bootstrap packages after each.

## Also

- Derecho: the users there test a `samurai` build with their compilers.
- Once steps 1 and 2 are done, trim `cmake_transition_status.md` to a
  short record, since most of it describes the transition itself.
