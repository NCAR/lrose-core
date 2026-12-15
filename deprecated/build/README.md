# Deprecated content

The deprecated content has been moved to:

  https://github.com/ncar/lrose-bootstrap


## make_include

`make_include/` holds the include files for the legacy make build
(`Makefile.legacy`), which is kept as an option during the move to
CMake. Each `Makefile.legacy` includes these files with a path
relative to its own directory, so they must stay here. See
[docs/build/LROSE_manual_make_system.md](../../docs/build/LROSE_manual_make_system.md).

## package_makefiles and scripts

`package_makefiles/` holds the `_makefiles/` directories moved out of
`codebase/` on 2026-12-15, under their original paths below
`codebase/` (e.g. `package_makefiles/libs/toolsa/src/_makefiles`).
They held the per-package makefiles (e.g. `makefile.samurai`,
`makefile.lrose-cidd`) and older project variants, used by the legacy
package (partial) builds. `scripts/installPackageMakefiles.py` copied
them into place. Package builds are no longer supported, so both are
kept for reference only and do not work as they are. The legacy build
(`build/scripts/build_lrose_legacy.py`) builds the full set; for
partial builds, use the CMake presets.
