# Deprecated content

The deprecated content has been moved to:

  https://github.com/ncar/lrose-bootstrap


## make_include

`make_include/` holds the include files for the legacy make build
(`Makefile.legacy`), which is kept as an option during the move to
CMake. Each `Makefile.legacy` includes these files with a path
relative to its own directory, so they must stay here. See
[docs/build/LROSE_manual_make_system.md](../../docs/build/LROSE_manual_make_system.md).
