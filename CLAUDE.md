# lrose-core

## Build system

lrose-core is moving from the legacy make system to CMake only. For the
current status, decisions and remaining work, read
[build/cmake/cmake_transition_status.md](build/cmake/cmake_transition_status.md)
before changing anything under `build/`, any `CMakeLists.txt`, or any
`Makefile.legacy`. Update that file when transition work lands.

Rules:

- The checked-in `CMakeLists.txt` files are the build. Edit them directly.
- Do not run `build/cmake/createCMakeLists.py`. It overwrites hand edits
  to `CMakeLists.txt`.
- The legacy Makefiles are stored as `Makefile.legacy`, for comparison
  builds only. Restore them with
  `build/cmake/restoreLegacyMakefiles.py --restore`, and remove them with
  `--clean`. Restored `Makefile`s are ignored by git; never commit them.
- Build out of source, into `_build/`:
  `cmake -S . -B _build`. In-source builds are blocked, because they
  write a `Makefile` into every source directory.
- `build/` is a tracked directory of build tooling, not a build output
  directory. Never delete it or build into it.
- To add a library or app, list it in its manifest with
  `lrose_add_lib()` or `lrose_add_app()` (see `cmake/LroseSelect.cmake`),
  not `add_subdirectory()`. Tag it `REQUIRES QT` and/or `REQUIRES X11`
  if it, or a library it links, needs them.
- When changing link libraries or sources for a target, change its
  `CMakeLists.txt`. During the transition, make the matching change in
  its `Makefile.legacy` too, so the legacy comparison build still
  matches.

## Code comments

- When adding or changing a non-obvious block of code, include concise,
  higher-level comments that explain its intent and the reason for the
  design. In particular, document important ownership and lifetime
  rules, concurrency behavior, invariants, error or retry policy, and
  significant constraints or tradeoffs.
- Do not add comments that merely restate operations that are obvious
  from the code. Keep comments close to the code they explain and
  follow the existing comment style of the project.

## Layout

- `codebase/libs/<lib>/src/` - libraries; one `CMakeLists.txt` per library
- `codebase/apps/<category>/src/<app>/` - applications; one `CMakeLists.txt` each
- `deprecated/` - code no longer built; not reached from the root `CMakeLists.txt`.
  Exception: `deprecated/build/make_include/` holds the include files for
  the legacy build, which every `Makefile.legacy` includes by relative path.
- `build/` - build, release and packaging scripts
- `tools/` - code-maintenance tools, not part of the build
- `docs/` - documentation, including `docs/build/` build instructions

Related repositories: NCAR/lrose-bootstrap (checkout, build and release
scripts) and NCAR/lrose-docs (user documentation).
