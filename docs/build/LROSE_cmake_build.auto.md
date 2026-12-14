# Build LROSE automatically using cmake - LINUX and MAC

1. [overview](#overview)
2. [prepare](#prepare)
3. [build](#build)
4. [verify](#verify)

<a name="overview"/>

## 1. Overview

Here we document the most autonomous way to perform the build.

We do this by checking out the build scripts from the bootstrap repository.

The lrose-core is checked out and built in /tmp.

Only the libraries and binaries are installed permanently.

The source code is in /tmp and is not permament.

The default install prefix is ```~/lrose```.

The default directories for installation are:

```
  ~/lrose/include
  ~/lrose/lib
  ~/lrose/bin
```

This can be changed using the ```--prefix``` argument on the scripts.

<a name="prepare"/>

## 2. Prepare

* [Prepare your OS for the build](./prepare_for_build.md)

### Create a working directory for cloning:

```
  mkdir -p ~/git
  cd ~/git
```

### Install required packages

See also:

* [lrose-core package dependencies](./lrose_package_dependencies.md)

<a name="build"/>

## 3. Build automatically using scripts in the bootstrap repository

### Clone the bootstrap for LROSE

```
  cd ~/git
  git clone https://github.com/ncar/lrose-bootstrap
```

The distribution will be in the lrose-bootstrap subdirectory:

```
  cd ~/git/lrose-bootstrap/scripts
```

The main scripts are:

```
  install_linux_packages.py
  do_build_all_cmake.py
  lrose_checkout_and_build_cmake.py
```

On LINUX, first run ```install_linux_packages.py``` (as root, or with sudo) to install the required packages. It determines the version of LINUX you are running and installs the appropriate dependency packages. On MAC OSX, install the packages with homebrew instead: see [lrose-core package dependencies](./lrose_package_dependencies.md).

```do_build_all_cmake.py``` calls ```lrose_checkout_and_build_cmake.py``` to check out, build and install lrose-core. That script runs cmake with the lrose-core preset for the package, then checks the install against the package checklist.

Finally, ```do_build_all_cmake.py``` will optionally check out, compile and install the wind applications ```fractl```, ```vortrac``` and ```samurai```.

### Run the ```do_build_all_cmake.py``` script:

To see the usage:

```
  cd ~/git/lrose-bootstrap/scripts
  ./do_build_all_cmake.py --help
```

```
Usage: do_build_all_cmake.py [options]

Options:
  -h, --help            show this help message and exit
  --clean               Cleanup tmp build dir
  --debug               Set debugging on
  --verbose             Set verbose debugging on
  --package=PACKAGE     Package name. Options are: lrose-core (default),
                        samurai
  --releaseDate=RELEASEDATE
                        Date from which to compute tag for git clone. Applies
                        if --tag is not used.
  --tag=TAG             Tag to check out lrose. Overrides --releaseDate
  --prefix=PREFIX       Install directory, default: ~/lrose
  --buildDir=BUILDDIR   Temporary build dir, default: /tmp/lrose-build
  --logDir=LOGDIR       Logging dir, default: /tmp/lrose-build/logs
  --installAllRuntimeLibs
                        Install dynamic runtime libraries for all binaries, in
                        a directory relative to the bin dir. System libraries
                        are included.
  --installLroseRuntimeLibs
                        Install dynamic runtime lrose libraries for all
                        binaries, in a directory relative to the bin dir.
                        System libraries are not included.
  --buildNetcdf         Build netcdf and hdf5 from source
  --netcdfPrefix=NETCDFPREFIX
                        Netcdf install directory, default: ~/lrose
  --fractl              Checkout and build fractl after core build is complete
  --vortrac             Checkout and build vortrac after core build is
                        complete
  --samurai             Checkout and build samurai after core build is
                        complete
  --verboseMake         Verbose output for make, default is summary
```

For most cases, the defaults work well.

`package` defaults to `lrose-core`. The packages are:

| Package | lrose-core preset | Builds |
|---|---|---|
| lrose-core | `default` | the full core |
| samurai | `samurai` | only the libraries samurai needs, plus `tdrp_gen`, for HPC systems |

We recommend building the full core, unless you have specific limitations.

These scripts need cmake 3.21 or later, and a version of lrose-core
that has `CMakePresets.json`. To build an older lrose-core release, use
lrose-bootstrap at tag `pre-cmake-only`.

To build and install the full lrose package into ```~/lrose```:

```
  ./do_build_all_cmake.py
```

To build the samurai package, and then samurai itself:

```
  ./do_build_all_cmake.py --package samurai --samurai
```

To set the install directory:

```
  ./do_build_all_cmake.py --prefix /my/install/dir
```

To cleanup between builds:

```
  ./do_build_all_cmake.py --clean
```

<a name="build-using-script"/>

<a name="verify"/>

## 4. Verify

As the build proceeds, the compile details will be saved to log files. The paths to these files are printed on in the terminal.

If the build fails, check the log files.

To see the build progress, use the ```--verbose``` option.

To see the full compile commands, use the ```--verbose``` and ```--verboseMake``` options.

To control what is built in more detail, build manually: see [LROSE_cmake_build.manual.md](./LROSE_cmake_build.manual.md).

If the build succeeds, test out some of the executables. Try the commands:

```
  ~/lrose/bin/RadxPrint -h
  ~/lrose/bin/RadxConvert -h
  ~/lrose/bin/Radx2Grid -h
  ~/lrose/bin/HawkEye
```

## 5. cmake and anaconda

* If anaconda is installed, cmake can get confused by the libraries under anaconda.
* In CMakeLists.txt, we have added CMAKE_IGNORE_PREFIX_PATH to ignore $HOME/anaconda2 and $HOME/anaconda3.
* So if you install anaconda in the standard locations, that should be OK.
* If you install anaconda in non-standard locations, you will need to modify codebase/CMakeLists.txt to add your anaconda location to CMAKE_IGNORE_PREFIX_PATH.

