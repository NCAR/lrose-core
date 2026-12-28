# QUICK LROSE CMake build

## Run cmake

Run cmake to specify where the build will be performed, and where to install.

This is run at the top level, i.e. in the lrose-devel directory.

```
  cmake -S . -B ./build -DCMAKE_INSTALL_PREFIX=$HOME/lrose -DCMAKE_BUILD_TYPE=Release
```

You can edit the details for your purpose.

* -S: the source location
* -B: the build location
* CMAKE_INSTALL_PREFIX: the installation location
* CMAKE_BUILD_TYPE: Release, Debug, RelWithDebInfo

## Perform the build

```
  cd build
  make -j 8
  make install
```

## Installing the required packages

Run the package install script, as root or use sudo.

```
  ./tools/install_linux_packages.py
```

See also:

* [Required packages](./docs/build/lrose_package_dependencies.md)

## For more complete docs, see:

* [Manual CMake build](./docs/build/LROSE_cmake_build.manual.md)

