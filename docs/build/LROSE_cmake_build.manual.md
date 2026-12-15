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
an older cmake, use the plain `cmake -S . -B _build` form.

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

It configures into `build/`, builds with one job per CPU, and
installs. Run it again after changes: only what changed is rebuilt.
For other choices (install location, presets, debug builds), use the
steps below.

### Configure

Always build out of source, in a separate build directory, such as
`_build` or `build` (both are ignored by git). cmake refuses to
configure in the source directory itself.

To build everything whose dependencies are found, installing in
`~/lrose`:

```
  cmake --preset default
```

This configures into `_build/default`. To install somewhere else:

```
  cmake --preset default -DCMAKE_INSTALL_PREFIX=/my/install/dir
```

Without presets (any cmake 3.7 or later):

```
  cmake -S . -B _build -DCMAKE_INSTALL_PREFIX=/my/install/dir
```

The build type defaults to `Release`. For a debug build, use a separate
build directory, for example:

```
  cmake -S . -B _build/debug -DCMAKE_BUILD_TYPE=Debug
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

Use the build directory from the configure step, e.g. `_build/default`
for the preset, or `_build`:

```
  cmake --build _build/default -j 8
  cmake --install _build/default
```

`tdrp_gen` is built before the apps that need it, so a single build
command is enough.

<a name="select"/>

## 4. Choosing what to build

### Presets

| Preset | Builds |
|---|---|
| `default` | Every library and app whose dependencies are found. |
| `samurai` | Only the libraries samurai links, plus `tdrp_gen` and `TdrpTest`. Needs only netCDF, HDF5, zlib and bzip2. |
| `mamba-macos` | A build against a miniforge (mamba) environment on macOS, without X11. |

Each preset builds into `_build/<preset>`. Use `-B` to choose another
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
    cmake --build _build/default --target RadxConvert
  ```

* The legacy Makefiles are kept as `Makefile.legacy`, only for
  comparison builds during the move to cmake. See
  [the legacy make system](./LROSE_manual_make_system.md).
