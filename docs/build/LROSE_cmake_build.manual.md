# Build LROSE manually using cmake - LINUX and MAC

1. [overview](#overview)
2. [prepare](#prepare)
3. [build](#build)
4. [choosing what to build](#select)
5. [verify](#verify)
6. [notes for developers](#developers)

<a name="overview"/>

## 1. Overview

This documents the manual build of lrose-core, using cmake.

This is the most hands-on cmake method. It allows you to see all of the
actions as they are carried out.

The checked-in `CMakeLists.txt` files are the build. There is no step
to generate them.

You need cmake 3.21 or later to use the presets described below. With
an older cmake, use the plain `cmake -S . -B build/default` form.

The default install prefix is `~/lrose`. The default directories for
installation are:

```
  ~/lrose/include
  ~/lrose/lib
  ~/lrose/bin
```

This can be changed with `-DCMAKE_INSTALL_PREFIX`.

<a name="prepare"/>

## 2. Prepare

### Create a working directory for cloning:

```
  mkdir -p ~/git
  cd ~/git
```

### Install required packages

See:

* [lrose-core package dependencies](./lrose_package_dependencies.md)

<a name="build"/>

## 3. Build

### Clone lrose-core

```
  cd ~/git
  git clone https://github.com/ncar/lrose-core
  cd lrose-core
```

### Quick build

To build everything with the defaults and install in `~/lrose`, run
the script at the top of lrose-core:

```
  ./run_cmake_build
```

It configures into `build/default`, builds with one job per CPU, and
installs. Run it again after changes: only what changed is rebuilt.
For other choices (install location, presets, debug builds), use the
steps below.

### Configure

Always build out of source, in a separate build directory, such as
a subdirectory of `build` (ignored by git). cmake refuses to
configure in the source directory itself.

To build everything whose dependencies are found, installing in
`~/lrose`:

```
  cmake --preset default
```

This configures into `build/default`. To install somewhere else:

```
  cmake --preset default -DCMAKE_INSTALL_PREFIX=/my/install/dir
```

Without presets (any cmake 3.7 or later):

```
  cmake -S . -B build/default -DCMAKE_INSTALL_PREFIX=/my/install/dir
```

The build type defaults to `Release`. For a debug build, use the
`debug` preset, or a separate build directory (see "Developing and
debugging" below):

```
  cmake --preset debug
  cmake -S . -B build/debug -DCMAKE_BUILD_TYPE=Debug
```

On macOS, keep debug build directories out of `/tmp`: the debug
information stays in the object files, and `/tmp` is cleaned
periodically.

At the end of configure, cmake prints a summary of what will be built,
and of anything left out, with the reason:

```
  -- LROSE build selection: 31 libraries, 535 apps, 0 left out
```

### Build and install

Use the build directory from the configure step, e.g. `build/default`
for the preset:

```
  cmake --build build/default -j 8
  cmake --install build/default
```

`tdrp_gen` is built before the apps that need it, so a single build
command is enough.

<a name="select"/>

## 4. Choosing what to build

### Presets

| Preset | Builds |
|---|---|
| `default` | Every library and app whose dependencies are found. |
| `debug` | The same, as a Debug build (`-g -O0`), for development and gdb. Also writes `compile_commands.json` for editors. Its install directory is `~/lrose-debug`, so it cannot overwrite a Release install. |
| `release` | The same as `default`, fully optimized (`-O3 -DNDEBUG`), with no debug symbols. Named for the build type, to sit beside `debug` and `debug_release`. |
| `debug_release` | The same, optimized with debug symbols (`RelWithDebInfo`: `-O2 -g -DNDEBUG`). Runs almost as fast as Release, and gdb and profilers can still show function names and source lines, though variables may be optimized away. Also writes `compile_commands.json`. Its install directory is `~/lrose-debug-release`. |
| `samurai` | Only the libraries samurai links, plus `tdrp_gen` and `TdrpTest`. Needs only netCDF, HDF5, zlib and bzip2. |
| `mamba-macos` | A build against a miniforge (mamba) environment on macOS, without X11. |

Each preset builds into `build/<preset>`. Use `-B` to choose another
directory.

### Options

These can be set with `-D` on the configure command, with or without a
preset.

| Option | Effect |
|---|---|
| `LROSE_ENABLE_QT` | Build the libraries and apps that need Qt (HawkEye, HawkEdit, Lucid, ...). Default ON: they are built if Qt is found. |
| `LROSE_ENABLE_X11` | Build the libraries and apps that need X11 (Rview, TimeHist, ...). Default ON, except for `MAMBA_BUILD` on macOS. |
| `LROSE_LIBS` | Build only these libraries (semicolon-separated). Empty: all. |
| `LROSE_APPS` | Build only these apps (semicolon-separated). Empty: all. |
| `LROSE_EXCLUDE_APPS` | Leave out these apps. |
| `LROSE_SELECTION_VERBOSE` | List every target an allowlist leaves out, instead of a count. |
| `MAMBA_BUILD` | Build against a miniforge environment (see `MINIFORGE_DIR`). |

For example, to build everything except the Qt displays:

```
  cmake --preset default -DLROSE_ENABLE_QT=OFF
```

or to leave out two apps:

```
  cmake --preset default -DLROSE_EXCLUDE_APPS="HawkEdit;Sprite"
```

`LROSE_LIBS` must name every library the selected apps link: library
dependencies are not worked out automatically. A name in `LROSE_LIBS`
or `LROSE_APPS` that does not match a library or app stops configure.

<a name="verify"/>

## 5. Verify

Try the commands:
```
  ~/lrose/bin/RadxPrint -h
  ~/lrose/bin/RadxConvert -h
  ~/lrose/bin/Radx2Grid -h
  ~/lrose/bin/HawkEye
```

<a name="developers"/>

## 6. Notes for developers

* Edit the `CMakeLists.txt` files directly.
* To add a library or app, add it to its manifest with
  `lrose_add_lib()` (in `codebase/libs/CMakeLists.txt`) or
  `lrose_add_app()` (in `codebase/apps/<category>/src/CMakeLists.txt`).
  Add `REQUIRES QT` and/or `REQUIRES X11` if it, or a library it links,
  needs them. See `cmake/LroseSelect.cmake`.
* To build a single app and the libraries it needs:

  ```
    cmake --build build/default --target RadxConvert
  ```

* The legacy Makefiles are kept as `Makefile.legacy`, for the legacy
  make build, a fall-back for a while. See
  [the legacy make system](./LROSE_manual_make_system.md).

### Developing and debugging

The build happens in the build directory, which mirrors the source
tree: the source of `codebase/apps/Radx/src/RadxConvert/` is built
into `build/debug/codebase/apps/Radx/src/RadxConvert/RadxConvert`.
Edit in the source tree as usual.

Set up a debug build once:

```
  cmake --preset debug
  cmake --build build/debug -j 8
```

Then, after each change, rebuild the app you are working on. This also
rebuilds any library it uses that has changed:

```
  cmake --build build/debug --target RadxConvert -j 8
```

or, as with the old Makefiles, run `make` in its build directory:

```
  cd build/debug/codebase/apps/Radx/src/RadxConvert
  make -j 8
```

Run and debug the program from the build directory. There is no need
to install it: programs in a build directory load the libraries built
in that directory, not those in an install directory. gdb can run from
any directory, because the debug information holds the full source
paths. For example, from the source directory, where test parameter
files often live:

```
  cd codebase/apps/Radx/src/RadxConvert
  gdb --args ../../../../../build/debug/codebase/apps/Radx/src/RadxConvert/RadxConvert -params Params.test
```

Use one build directory per build type, e.g. `build/default` (Release)
and `build/debug`, and rebuild each with `cmake --build`. To check
which libraries a program loads, run `ldd` on it (`otool -L` on macOS).

Do not set `LD_LIBRARY_PATH` to the install directory (e.g. `setenv
LD_LIBRARY_PATH ~/lrose/lib` in `.cshrc`). It overrides the library
paths built into each program, so programs in a build directory would
load the installed libraries instead of the ones just built. Installed
programs do not need it: they find their libraries in `../lib`.

When you edit a `paramdef` file, the build regenerates `Params.hh` and
`Params.cc` in the source directory. Commit them with the `paramdef`.
A syntax error in the `paramdef` stops the build, with the line
number.

For step-by-step instructions, a gdb quick reference, core dumps,
valgrind and AddressSanitizer, see
[docs/debug/debug_steps.md](../debug/debug_steps.md).
