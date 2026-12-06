# CMake transition: status and plan

Start here. This file records where the move from the legacy make system
to CMake-only builds stands, what has been decided and why, and what is
left to do. Update it as work lands.

Background and longer-term design notes:

- [cmake_transition_plan.txt](./cmake_transition_plan.txt) - original cutover plan
- [prepare_for_cmake.txt](./prepare_for_cmake.txt) - bootstrap migration notes and Makefile inventory
- [cmake_cleanup.txt](./cmake_cleanup.txt) - target-based CMake modernization ideas

Those files predate the work below. Where they disagree with this file,
this file is current.

## Goal

The checked-in `CMakeLists.txt` files are the build. The legacy
Makefiles are kept, renamed to `Makefile.legacy`, only so that the legacy
build can be compared with the CMake build during the transition. Once
CMake is finalized, the legacy files are deleted.

## Done

Branch `cmake-legacy-makefiles`:

- **Makefiles and CMakeLists.txt files brought into sync.**
  Running `createCMakeLists.py` reproduced every checked-in
  `CMakeLists.txt`. Two link-order fixes had been made only in
  `CMakeLists.txt` (MdvCreateConstantFile, 5b2ce3765; ShapeAscii2Map,
  e049d6b95) and were copied back into the Makefiles.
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

## Scripts

| Script | Purpose |
|---|---|
| `build/cmake/restoreLegacyMakefiles.py --restore` | Copy each `Makefile.legacy` to `Makefile`, for a legacy build |
| `build/cmake/restoreLegacyMakefiles.py --clean` | Delete each `Makefile` identical to its `.legacy` copy. Lists any that differ, and leaves them. |
| `build/cmake/restoreLegacyMakefiles.py --status` | Report restored, missing and differing Makefiles |
| `build/cmake/renameLegacyMakefiles.py` | One-time rename, already run. Safe to rerun: it renames any `Makefile` added to git since. |
| `build/cmake/createCMakeLists.py` | Legacy generator. Do not run it: it overwrites hand edits to `CMakeLists.txt`. It refuses to run until the Makefiles are restored. |

## How to build

CMake, always out of source:

```
cmake -S . -B _build -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX=$HOME/lrose
cmake --build _build -j 8
cmake --install _build
```

Use one build directory per build type, e.g. `_build/debug` with
`-DCMAKE_BUILD_TYPE=Debug`. Keep debug builds out of `/tmp`: on macOS the
debug info stays in the object files, and `/tmp` is cleaned periodically.

Legacy make, for comparison:

```
build/cmake/restoreLegacyMakefiles.py --restore
# ... legacy build as before ...
build/cmake/restoreLegacyMakefiles.py --clean
```

Run `--clean` before switching to a branch where `Makefile`s are still
tracked, such as master before this branch is merged.

## Decisions

| Decision | Reason |
|---|---|
| Rename the Makefiles themselves to `Makefile.legacy`, and delete the templates | The templates did not cover every Makefile. Renaming keeps each Makefile's git history. |
| Visible `.legacy` names, not hidden dot files | The files are kept for reference. Dot files are hidden from `ls`, editors, ripgrep and fd. |
| Keep the `.legacy` files only during the transition | When CMake is final, tag the last revision with the legacy build (e.g. `pre-cmake-only`) and delete them. `git show pre-cmake-only:<path>/Makefile` reads any of them. |
| Build into `_build/`, not `build/` | `build/` is a tracked directory of build tooling. `rm -rf build` would delete it. |
| Rename the tracked `build/` directory later, at legacy retirement | Every legacy Makefile includes `$(LROSE_CORE_DIR)/build/make_include/...`. Proposed split: CMake modules to `cmake/`, scripts and release tools to `tools/`, `make_include` and the generator deleted. |
| Retire the Makefiles before modernizing CMake | The checked-in CMakeLists.txt files already build everything. TDRP, imported targets and the other `cmake_cleanup.txt` items do not block retirement. |

## Before merging to master

1. **lrose-bootstrap must restore the Makefiles.**
   `lrose_checkout_and_build_cmake.py` and `create_core_src_release.py`
   trim the source tree using `SUB_DIRS` in each `Makefile`. With no
   `Makefile` present, `trimToMakefiles()` deletes every subdirectory of
   `codebase/libs` and `codebase/apps`. Bootstrap clones master by
   default. Add this right after checkout, in both scripts. It is a no-op
   on master, so it can go into bootstrap's main first:

   ```python
   restoreScript = os.path.join(coreDir, "build/cmake/restoreLegacyMakefiles.py")
   if os.path.exists(restoreScript):
       shellCmd(restoreScript + " --restore")
   ```

   Also check `do_build_all_cmake.py`.
2. **lrose-core scripts that now fail without a restore step:**
   - `build/scripts/build_lrose_cmake.py`. Source releases call it via
     `build/release/build_src_release.py`. It runs
     `installPackageMakefiles.py` and `createCMakeLists.py`. Separately,
     and before this change, its non-cmake3 path configures into
     `lrose-core/build` but builds in `codebase/build/libs`.
   - `build/scripts/build_lrose_manual.py` (legacy build).
3. **Test through bootstrap** with `--tag cmake-legacy-makefiles`, for
   `lrose-core` and at least one other package (e.g. `lrose-radx`).
4. **Bring master in and recheck:** `git merge master`, rerun
   `renameLegacyMakefiles.py` to catch new Makefiles, then
   `--restore`, `createCMakeLists.py --silent`, confirm `git status` is
   clean, and `--clean`.
5. **Merge with `--no-ff`**, so the rename commit stays separate from
   content changes.
6. **Tell contributors:** edit `CMakeLists.txt` directly, don't run the
   generator, build out of source into `_build/`.

## Deferred: documentation

Nothing below has been edited yet.

lrose-core, must change (instructions that now fail):

- `docs/build/LROSE_cmake_build.manual.md`: remove the
  `installPackageMakefiles.py` and `createCMakeLists.py` steps, and the
  `codebase/build` three-stage make. Use `cmake -S . -B _build`,
  `cmake --build`, `cmake --install`. Apps already depend on `tdrp_gen`.
- `docs/build/miniforge/cmake_mamba_build.md`: `createCMakeLists.py
  --mambaBuild` no longer exists. Use `-DMAMBA_BUILD=1`, as
  lrose-bootstrap's `miniforge/meta.yaml` does, and `-B _build`.
- `docs/build/LROSE_manual_build.linux.md`, `LROSE_manual_build.osx.md`:
  add the restore step first, and mark as legacy.
- `docs/build/LROSE_manual_make_system.md`: no longer "checked in
  permanently in git". Explain `.legacy` and the restore script.
- `docs/build/LROSE_build_overview.md`: recommend CMake to developers, not
  the manual make system.

lrose-core, should change:

- `docs/build/LROSE_build_main_page.md`: label the make-system link as legacy.
- `build/README.md`: mark `make_include` as legacy, mention the restore script.
- `cmake_transition_plan.txt`, `prepare_for_cmake.txt`,
  `cmake_cleanup.txt`: note what this file records as done.
- `build/scripts/deprecate/prompt_for_deprecated_task.txt`: the
  CMakeLists.txt files, not the Makefiles, control the build.
- `docs/build/CIDD_build.linux.md`: mark legacy, add the restore step.
- `docs/tdrp/Makefiles.html` and the Makefile parts of
  `example_c++.html`, `mult_classes.html`, `index.html`: keep the generic
  Makefile examples and add a CMake section (`makeTdrpParams()`).
- `docs/build/LROSE_build_src_release.md` section 5: debug a failed
  build in the build tree, or with `cmake --build _build --target <app>`.

lrose-bootstrap:

- `miniforge/cmake_mamba_build.md`: same fix as the lrose-core copy.
- `miniforge/chatgpt_condaforge_build.md` (also copied in lrose-core
  `docs/build/miniforge/`): `mkdir build; cd build; cmake ..` collides
  with the tracked `build/` directory. Use `-B _build`.
- `README.md`: names `checkout_and_build_cmake.py`. The scripts are
  `do_build_all_cmake.py` and `lrose_checkout_and_build_cmake.py`.
- `conda-forge/conda_packaging/Notes`, `README`, `miniforge/cmake_notes.txt`:
  historical notes. Leave them, or mark them historical.

lrose-docs:

- `lrose-core/lrose-parameters.md`: the "cmake support" snippet uses
  `${CMAKE_INSTALL_PREFIX}/bin/tdrp_gen`. The current helper in
  `codebase/CMakeLists.txt` runs the `tdrp_gen` built in the build tree,
  and each app calls `makeTdrpParams()`. Mark "Makefile support" legacy.
- `tdrp/TDRP.md` and `tdrp/*.html`: add CMake usage. `tdrp/*.html`
  duplicates `lrose-core/docs/tdrp`; consider keeping one copy.

No change needed: `release_notes/*`, `docs/FAQ.md` (its `cmake .` is in
samurai), `build_samurai`/`build_fractl`/`build_vortrac`,
`lrose_package_dependencies.*`, lrose-docs `lrose-overview.md` and
`TitanRunning.md`. The homebrew `lrose-core.rb` formula builds out of
source (`cmake -S . -B build` in the release tarball), so the guard does
not affect it.

## Deferred: CMake work

In rough order. See `cmake_cleanup.txt` for detail.

1. **Package selection.** Replace the `_makefiles` package lists with an
   `LROSE_PACKAGE` cache variable in `codebase/apps/CMakeLists.txt` and
   `codebase/libs/CMakeLists.txt`. Only the top-level lists in
   `codebase/{apps,libs}/_makefiles/makefile.<pkg>` matter: 11 lib and
   12 app lists, each a list of category directories. The ~30 deeper
   `_makefiles` directories are old project variants (jaws, wp, juneau,
   cip, ConvWx) and can be deleted. `makefile.titan` lists `filedist`,
   which is now in `deprecated/`. Then move bootstrap from
   `installPackageMakefiles.py` and `SUB_DIRS` trimming to
   `-DLROSE_PACKAGE=<pkg>`.
2. **Generator options with no CMake equivalent.** `--static`,
   `--withJasper`, `--iscray`, `--isfujitsu` changed generated output.
   The checked-in files are the defaults (shared, no Jasper). Add cache
   options or toolchain files for any that are still needed. `--m32` was
   only for CIDD, which is out of scope.
3. **TDRP.** Generate `Params.cc`/`Params.hh` in the build tree using
   `$<TARGET_FILE:tdrp_gen>`, with an explicit target argument instead of
   `${PROJECT_NAME}`. Until then, the legacy and CMake builds both write
   `Params.*` into the source tree, so compare them in separate checkouts.
   `CMAKE_RUNTIME_OUTPUT_DIRECTORY` also breaks the current hard-coded
   `tdrp_gen` path.
4. Remove nested `project()` calls (after TDRP), central dependency
   discovery with imported targets, per-library usage requirements, and a
   thin executable helper, per `cmake_cleanup.txt`.

## Retiring the legacy build

When the CMake build is final and bootstrap no longer needs Makefiles:

1. Tag the last revision with a working legacy build, e.g.
   `pre-cmake-only`, and record the tag in the build docs.
2. Delete: all `Makefile.legacy` files, `build/make_include/`, all
   `_makefiles/` directories, `createCMakeLists.py`, `rm_CMakeLists.py`,
   `renameLegacyMakefiles.py`, `restoreLegacyMakefiles.py`,
   `installPackageMakefiles.py`, and the scripts and docs that only serve
   the make build.
3. Remove the `Makefile` entries from `.gitignore`.
4. Rename the tracked `build/` directory (see Decisions), then restore
   `/build/` to `.gitignore`.
5. `deprecated/` has 736 `Makefile.legacy` files and 35 `CMakeLists.txt`
   files, none of them built. Decide whether to keep them as an archive
   or delete them.

## Gotchas

- On macOS, the `Testing/` rule in `.gitignore` also matches the
  `testing/` directories that hold Makefiles, because the file system
  ignores case. `renameLegacyMakefiles.py` uses `git add -f` for this.
- On macOS, `installPackageMakefiles.py` writes a lowercase `makefile`,
  which can't coexist with `Makefile`. `restoreLegacyMakefiles.py`
  reports these directories and leaves them alone.
- `run_cmake_debug` and `run_cmake_optimized` in this directory build
  into `/tmp/lrose-build`, which macOS cleans periodically.
