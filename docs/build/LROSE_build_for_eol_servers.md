# Building LROSE for deployment on EOL servers

The LROSE binaries are installed in the ```/opt/local/lrose/bin``` crossmount on the EOL servers.

The is an ```/opt/local``` for each version of the OS.

You need to perform the build on a machine with the correct OS version.

1. [prepare](#prepare)
2. [download](#download)
3. [build core](#build-core)
4. [install into /opt/local](#install)
5. [make symbolic link](#make-link)

<a name="prepare"/>

## 1. Prepare the OS

Install the required packages. See:

* [LROSE package dependencies](./lrose_package_dependencies.md)

<a name="download"/>

## 2. Download from GitHub

Create a working directory, clone lrose-bootstrap

```
  mkdir -p ~/git
  cd ~/git
  git clone https://github.com/ncar/lrose-bootstrap
```

<a name="build-core"/>

## 3. Build LROSE core plus CSU apps.

Temporary install in ```/tmp/lrose-core```.

```
  cd ~/git/lrose-bootstrap/scripts
  ./do_build_all_cmake.py --prefix /tmp/lrose-core --fractl --vortrac --samurai --installAllRuntimeLibs
```

This needs cmake 3.21 or later. See [LROSE_cmake_build.auto.md](./LROSE_cmake_build.auto.md).

<a name="install"/>

## 4. Install into /opt/local

We make a directory for today's date, and copy the binaries etc in there.

```
  cd /opt/local
  mkdir lrose-20201017 # or whatever the date is
  cd /tmp/lrose-core
  rsync -av * /opt/local/lrose-20201017
```

<a name="make-link"/>

## 5. Make link to latest

```
  cd /opt/local
  rm lrose (this is the link to the current version)
  ln -s lrose-20201017 lrose
```
