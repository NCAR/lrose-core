# Download LROSE release and build from source - LINUX and MAC

1. [prepare](#prepare)
2. [download](#download)
3. [build](#build)
4. [verify](#verify)
5. [handling errors](#handling_errors)
6. [update](#update)

<a name="prepare"/>

## 1. Prepare

Most good, up-to date LINUX distributions should work.

Recommended distributions are:

  * Debian
  * Ubuntu (based on Debian)
  * RedHat (and AlmaLinux, Rocky, Oracle)
  * Fedora (based on RedHat)

You need cmake 3.21 or later to use the presets below. With an older
cmake, use the plain `cmake -S . -B build/default` form.

First, you will need to install the required packages.

See: [LROSE package dependencies](../build//lrose_package_dependencies.md)

<a name="download"/>

## 2. Download

### Create a working directory for building the distribution:

```
  mkdir ~/lrose_build
  cd ~/lrose_build
```

### Download the source release for Linux

Download the source tar file from:

```
  https://github.com/NCAR/lrose-core/releases 
```

A typical source release would be:

```
  lrose-core-20260101.src.tgz
```

### Untar

```
  tar xvfz lrose-core-20260101.src.tgz
```

The distribution will be unpacked into a subdirectory:

```
  cd ~/lrosebuild/lrose-core-20260101.src
```

<a name="build"/>

## 3. Build

The release builds with cmake, out of source, into a subdirectory of `build`.

To build and install into the default directory: `~/lrose`

```
  cmake --preset default
  cmake --build build/default -j 8
  cmake --install build/default
```

Or set an install directory:

```
  cmake --preset default -DCMAKE_INSTALL_PREFIX=/my/install/dir
  cmake --build build/default -j 8
  cmake --install build/default
```

Without presets:

```
  cmake -S . -B build/default -DCMAKE_INSTALL_PREFIX=/my/install/dir
  cmake --build build/default -j 8
  cmake --install build/default
```

To install the color scales as well:

```
  rsync -av share /my/install/dir
```

For the other presets and options, such as building without Qt or X11,
see [LROSE_cmake_build.manual.md](./LROSE_cmake_build.manual.md).

<a name="verify"/>

## 4. Verify

Look in ~/lrose or /my/install/dir for

```
  include
  lib
  bin
```

Try the commands:
```
  ~/lrose/bin/RadxPrint -h
  ~/lrose/bin/RadxConvert -h
  ~/lrose/bin/Radx2Grid -h
  ~/lrose/bin/HawkEye
```

<a name="handling_errors"/>

## 5. Handling build errors

If the build does not complete successfully, you will need to
track down the errors.

The very first errors in the build are the most important.

To see them, run the build serially, saving the output:

```
  cmake --build build/default -j 1 > build.log 2>&1
```

and inspect build.log, searching for `error`.

To rebuild just the target that fails, with the full compile commands:

```
  cmake --build build/default --target RadxConvert --verbose
```

<a name="update"/>

## 6. Update

To update, just repeat the procedure in sections 2, 3 and 4 above.

The new version will be installed over the previous version.


