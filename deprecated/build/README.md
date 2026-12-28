# deprecated/build

lrose-core builds with CMake (see
[docs/build](../../docs/build/LROSE_build_main_page.md)). This directory
holds the legacy make build, kept as a fall-back, and older build files
kept for reference only.

## The legacy make build

It worked when last built (2026-12-15). Since 2026-12-22 it is no
longer maintained: changes are made to the `CMakeLists.txt` files
only, so it may drift from the CMake build.

It builds the full lrose-core set of libraries and apps. Package
(partial) builds are no longer supported; use the CMake presets for
those. See
[docs/build/LROSE_manual_build.linux.md](../../docs/build/LROSE_manual_build.linux.md)
and
[docs/build/LROSE_manual_make_system.md](../../docs/build/LROSE_manual_make_system.md).

To run it, from the lrose-core top directory:

```
  tools/build_lrose_legacy.py --prefix ~/lrose
  tools/restoreLegacyMakefiles.py --clean   # when done
```

| Path | Purpose |
|---|---|
| [`tools/build_lrose_legacy.py`](../../tools/build_lrose_legacy.py) | Runs the full legacy build: restores the Makefiles, builds, installs, checks the install. It is in `tools/`, outside this directory, so it is easy to find; it uses the files below. |
| [`tools/restoreLegacyMakefiles.py`](../../tools/restoreLegacyMakefiles.py) | In `tools/`, beside `build_lrose_legacy.py`. Copies each `Makefile.legacy` from `legacy_makefiles/` to `Makefile` in its source dir (`--restore`), removes them again (`--clean`), or reports (`--status`). |
| `scripts/checkLibs.py`, `scripts/checkApps.py` | Check that every library and app in the checklist was installed. |
| `checklists/` | The lists those checks read. The build uses the `lrose-core` lists; the others are from the old package builds. |
| `scripts/createPkgConfig.py`, `templates/` | Write `lrose-config` and `lrose.pc` into the install. |
| `legacy_makefiles/` | The `Makefile.legacy` files for `codebase/`, under their source paths (e.g. `legacy_makefiles/codebase/libs/toolsa/src/Makefile.legacy`), moved here 2026-12-22. |
| `make_include/` | Include files for the Makefiles. Each Makefile includes these by a path relative to its source directory, once restored there, so they must stay here. |
| `set_build_env/` | Example environment settings for the legacy build. |

The scripts find the lrose-core top directory from their own location,
so they can be run from any directory.

## Kept for reference only (does not work as is)

| Path | What it was |
|---|---|
| `package_makefiles/` | The `_makefiles/` directories, moved out of `codebase/` on 2026-12-15, under their original paths below `codebase/` (e.g. `package_makefiles/libs/toolsa/src/_makefiles`). They held the per-package makefiles (e.g. `makefile.samurai`) for the old package builds. |
| `scripts/installPackageMakefiles.py` | Copied those package makefiles into place. |
| `cmake/createCMakeLists.py`, `cmake/rm_CMakeLists.py` | The generator that wrote the first `CMakeLists.txt` files from the Makefiles. The checked-in `CMakeLists.txt` files are now edited by hand: do not run it, it overwrites them. |
| `cmake/renameLegacyMakefiles.py` | One-time rename of every `Makefile` to `Makefile.legacy`. |
| `cmake/*.txt` | Early notes on the move to CMake, superseded by [docs/cmake](../../docs/cmake/cmake_transition_status.md). |
| `autoconf/`, `docker/`, `singularity/`, `build_cidd.py`, `checkout_and_build_*.py` | Older build and release files. Current checkout, build and release scripts are in [lrose-bootstrap](https://github.com/ncar/lrose-bootstrap). |
