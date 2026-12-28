## How to perform an lrose-core cmake build using a miniforge3 installation

Normally lrose-core is built using the system libraries installed with the OS.

This procedure allows you to perform the build using only
the packages installed via mamba-forge,
which is a derivative of anaconda and conda-forge.

### 1. Install miniforge3

The miniforge distribution is available in GitHub at:

* [https://github.com/conda-forge/miniforge](https://github.com/conda-forge/miniforge)

Go to the latest release, for example:

* [https://github.com/conda-forge/miniforge/releases/tag/24.9.2-0](https://github.com/conda-forge/miniforge/releases/tag/24.9.2-0)

and download the .sh file for your OS. For example, for LINUX x86_64, I downloaded:

```
  Miniforge3-24.9.2-0-Linux-x86_64.sh
```

Make it executable:

```
  chmod +x Miniforge3-24.9.2-0-Linux-x86_64.sh
```

and then run it:

```
  ./Miniforge3-24.9.2-0-Linux-x86_64.sh
```

Install in the default location which is:

```
  $HOME/miniforge3
```

### 2. Install required packages in ```miniforge3```

Check out ```lrose-bootstrap```:

```
  git clone https://github.com/ncar/lrose-bootstrap
```

Run the script to install the packages required by ```lrose-core```:

```
  cd lrose-bootstrap/miniforge
  ./install_mamba_packages.linux     # or install_mamba_packages.osx
```

### 3. Check out lrose-core and build

Check out ```lrose-core```:

```
  git clone https://github.com/ncar/lrose-core
```

Perform the build using cmake, with ```MAMBA_BUILD``` set so that the
build uses only the miniforge packages:

```
  cd lrose-core
  cmake -S . -B build/mamba-macos -DMAMBA_BUILD=1 -DCMAKE_INSTALL_PREFIX=/tmp/lrose_mamba_build
  cmake --build build/mamba-macos -j 8
  cmake --install build/mamba-macos
```

If miniforge is not installed in ```$HOME/miniforge3```, add
```-DMINIFORGE_DIR=/path/to/miniforge3```.

On MAC OSX, the apps and libraries that need X11 are left out of a
mamba build, and the summary at the end of configure lists them. With
cmake 3.21 or later, the preset does the same:

```
  cd lrose-core
  cmake --preset mamba-macos -DCMAKE_INSTALL_PREFIX=/tmp/lrose_mamba_build
  cmake --build build/mamba-macos -j 8
  cmake --install build/mamba-macos
```

The resulting libraries and apps should be installed in:

```
  /tmp/lrose_mamba_build
```

