# Building LROSE - Overview

## Available package builds

The lrose-bootstrap scripts build two packages:

| Package       | Comments      |
| ------------- |:-------------:|
| lrose-core    | full core package - the default |
| samurai       | package intended for samurai support on HPC |

`lrose-core` is the standard build, which includes all of the libraries and applications in lrose, including the **titan** applications.

`samurai` is a special package for **samurai** support. Some of the packages required by the full core are problematic on supercomputers. This is a cut-down build specifically to provide libraries against which samurai can be built and linked. It needs only netCDF, HDF5, zlib and bzip2.

Each package corresponds to a cmake preset in lrose-core (`default` and `samurai`). The cmake build also has options to leave out the apps that need Qt or X11, or to build a chosen list of libraries and apps. See [LROSE_cmake_build.manual.md](./LROSE_cmake_build.manual.md).

The older packages (lrose-blaze, lrose-cyclone, lrose-radx, lrose-cidd, apar) are no longer built. The CIDD display has been replaced by Lucid.

## Options for building LROSE

All builds use cmake. There are three ways to build LROSE:

1. Check out lrose-core from GitHub, and build it with cmake. This is recommended if you are developing the code, or want to control what is built. See:

* [LROSE_cmake_build.manual.md](./LROSE_cmake_build.manual.md)

2. Use the scripts in lrose-bootstrap to check out, build, install and check lrose-core automatically. See:

* [LROSE_cmake_build.auto.md](./LROSE_cmake_build.auto.md)

3. Download a source release, and build from that. See:

* [LROSE_build_src_release.md](./LROSE_build_src_release.md).

The legacy make system is kept only for comparison builds while the move
to cmake is completed. See [LROSE_manual_make_system.md](./LROSE_manual_make_system.md).

## Installing LROSE on MAC OSX using homebrew

See:

* [install_using_homebrew.mac_osx.md](../download/install_using_homebrew.mac_osx.md).

## Supported operating systems

LROSE was developed and tested extensively under LINUX.

Therefore LINUX is the preferred operating system.

LROSE can be compiled and run under Mac OSX.

Windows is supported using a Docker container, or the [Windows Subsystem For Linux](https://docs.microsoft.com/en-us/windows/wsl/install-win10)

## Required LINUX and gcc/g++ versions for LROSE build

Most good, up-to date LINUX distributions should work.

Recommended distributions are:

  * Debian
  * Ubuntu
  * RedHat (and AlmaLinux, Rocky, Oracle)
  * Fedora
  * Opensuse

## gcc/g++ versions for LROSE build

LROSE is compiled with the c++17 standard (c++11 when building against Qt5).

Use a gcc/g++ version that supports c++17, i.e. gcc 8 or later.

## Required LINUX packages for the LROSE build

See: [LROSE package dependencies](./lrose_package_dependencies.md)


