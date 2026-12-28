# lrose-core

<img align="left" width="175" height="175" src="./docs/images/LROSE_logo.small.png">
<img align="right" width="175" height="175" src="./docs/images/spol_dynamo.jpg">

--------------------------------------------

## **LROSE** - The Lidar Radar Open Software Environment

LROSE is a co-operative project between:

  * [Dept. of Atmospheric Science at Colorado State University (CSU)](http://www.atmos.colostate.edu/) and the
  * [The Earth Observing Lab at the National Center for Atmospheric Research (NCAR)](https://www.eol.ucar.edu/content/lidar-radar-open-software-environment).

LROSE is funded by the [National Science Foundation](https://www.nsf.gov).

### LROSE CORE REPOSITORY

This GitHub distribution contains the core software for LROSE.

To download this repository from GitHub, run:

```
  git clone https://github.com/NCAR/lrose-core
```

### RELEASES

The latest release can be found at:

* [NCAR/lrose-core/releases](https://github.com/NCAR/lrose-core/releases)

| Release | Notes  |
| ------- |:------:|
| [Cyclone](https://github.com/nsf-lrose/lrose-cyclone) | LROSE year 2, final |
| [Elle](https://github.com/nsf-lrose/lrose-elle) | LROSE year 3, final |
| [Topaz](https://github.com/nsf-lrose/lrose-topaz) | LROSE year 4 |
| [Jade](https://github.com/NCAR/lrose-core/releases/tag/lrose-core-20230814) | LROSE final Jade release |
| [Colette final](https://github.com/NCAR/lrose-core/releases/tag/lrose-core-20250105) | LROSE Colette final spring 2025 release |
| [Laguna initial](https://github.com/NCAR/lrose-core/releases/tag/lrose-core-20250811) | LROSE Laguna Fall 2025 release |
| [Laguna interim](https://github.com/NCAR/lrose-core/releases/tag/lrose-core-20260425) | LROSE Laguna Spring 2026 release |
| [Laguna interim](https://github.com/NCAR/lrose-core/releases/tag/lrose-core-20261006) | LROSE Laguna Fall 2026 release |

### INSTALLING FROM DOWNLOADS

| Target | Description   |
| ------------- |:-------------:|
| [LINUX - RHEL, Fedora, Alma, Rocky, Orcacle](./docs/download/download_package_and_install.redhat.md) | Install from .rpm package file |
| [LINUX - Debian, Ubuntu](./docs/download/download_package_and_install.debian.md) | Install from .deb package file |
| [MAC lrose-core](./docs/download/install_using_homebrew.mac_osx.md) | Build and install using homebrew |

### BUILDS

For details on builds and the code development environment, see:

| Location      | Description   |
| ------------- |:-------------:|
| [Prepare for build](./docs/build/prepare_for_build.md) | Prepare your OS for building LROSE |
| [Build overview](./docs/build/LROSE_build_main_page.md) | Building and code development |
| [run_cmake_build](./run_cmake_build) | Quick build: configure, build and install in `~/lrose` |

### REPOSITORY ORGANIZATION

| Location      | Description   |
| ------------- |:-------------:|
| [cmake](./cmake) | CMake modules for the build |
| [tools](./tools/README.md) | code-maintenance tools |
| [docs](./docs) | documentation; [docs/build](./docs/build/LROSE_build_main_page.md) has the build instructions |
| [deprecated](./deprecated) | code no longer built, and the legacy make build ([deprecated/build](./deprecated/build/README.md)) |
| [codebase/libs](./docs/libs/lrose-libs-summary.pdf) | list of libraries |
| [codebase/apps](./docs/apps/lrose_app_table.md) | table of primary applications |
| [codebase/apps](./docs/apps/lrose-apps-summary.pdf) | directory list of app code |
| [github.com/ncar/lrose-bootstrap](https://github.com/NCAR/lrose-bootstrap) | Bootstrap scripts and configurations for releases and builds |

### DOCUMENTATION LINKS

| Name           | Description   |
| -------------- |:-------------:|
| [LROSE_DOCS_OVERVIEW.md](./docs/LROSE_DOCS_OVERVIEW.md) | Documentation index |
| [RadxDualPolApps.md](./docs/apps/radx/dualpol/RadxDualpolApps.md) | Dual-polarization apps |
| [Wiki](https://github.com/NCAR/lrose-docs/wiki) | LROSE wiki |
| [Quickstart guide](https://github.com/NCAR/lrose-docs/wiki/Lrose_quickstart) | LROSE Quickstart Guide |

### DOIs

The DOI for lrose-core is:

* [https://doi.org/10.5065/60hz-ry38](https://doi.org/10.5065/60hz-ry38)

The DOI entry information is stored at:

* [https://search.datacite.org/works/10.5065/60hz-ry38](https://search.datacite.org/works/10.5065/60hz-ry38)

### This page is published at:

[https://ncar.github.io/lrose-core](https://ncar.github.io/lrose-core)

### How to contribute, and flag issues:

[CONTRIBUTING.md](https://github.com/NCAR/lrose-docs/blob/master/CONTRIBUTING.md)

