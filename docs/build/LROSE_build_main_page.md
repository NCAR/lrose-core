# BUILDING LROSE

## CMAKE builds for scientific users

cmake works well on both LINUX and MAC OSX.

These are the recommended builds, if you just want working apps and cannot get the normal installs to work. The manual cmake build is also the build for code development. For debugging, see [debug_steps.md](../debug/debug_steps.md).

| Target | Notes  |
| ---------- |:------:|
| [lrose-core](./LROSE_cmake_build.auto.md) | Build lrose-core automatically using cmake |
| [lrose-core](./LROSE_cmake_build.manual.md) | Build lrose-core manually using cmake |
| [fractl](./build_fractl.md) | Build fractl using cmake |
| [vortrac](./build_vortrac.md) | Build vortrac using cmake |
| [samurai](./build_samurai.md) | Build samurai using cmake |

## Conda-forge builds

See:

* [github.com/NCAR/lrose-bootstrap/miniforge](https://github.com/NCAR/lrose-bootstrap/tree/main/miniforge)

## Building from a source release

See: [LROSE_build_src_release.md](./LROSE_build_src_release.md)

## Windows

| Topic | Description |
| ------ |:------------:|
| [Manual build - Windows](https://github.com/NCAR/lrose-core/files/6736210/LROSE.Windows.Installation.Help.pdf) | Manual build for LROSE, for Windows, using WSL |

## Legacy make system

The legacy make system is kept only for comparison builds while the move to cmake is completed. It will be removed.

| Topic | Description |
| ------ |:------------:|
| [LROSE make system](./LROSE_manual_make_system.md) | Details of the legacy make system |
| [Legacy build - LINUX](./LROSE_manual_build.linux.md) | Legacy make build for LROSE, for LINUX |
| [Legacy build - MAC OSX](./LROSE_manual_build.osx.md) | Legacy make build for LROSE, for MAC OSX |

## Creating .rpm and .deb package files

See: [Building package files](https://github.com/NCAR/lrose-bootstrap/blob/main/docker/README.md)

## Package dependencies

| Target | Operating System | Description |
| ------ |:------------:|:------------:|
| [lrose-core](./lrose_package_dependencies.linux.md) | LINUX | Full core |
| [lrose-core](./lrose_package_dependencies.osx.md) | MAC OSX | Full core |

