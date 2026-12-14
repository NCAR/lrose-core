### Build utilities

The CMake build is driven by the checked-in `CMakeLists.txt` files,
`CMakePresets.json` and `cmake/` at the top of lrose-core. Checkout,
build, packaging and release scripts are in
[lrose-bootstrap](https://github.com/NCAR/lrose-bootstrap).

| Directory     | Description   |
| ------------- |:-------------:|
| checklists | lists of targets for the legacy build check (bootstrap has its own copies) |
| cmake | CMake transition status, notes and scripts |
| make_include | include files for the legacy makefiles |
| scripts | legacy build and code-maintenance scripts |
| set_build_env | environment setup for the legacy build |
| templates | templates for the legacy build |

The legacy items are kept only until the legacy build is retired. See
[cmake/cmake_transition_status.md](cmake/cmake_transition_status.md).
