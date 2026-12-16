# lrose-core

## Build system

lrose-core builds with CMake. The legacy make system is kept as a
fall-back, in `deprecated/build/`. For the current status, decisions and
remaining work, read
[docs/cmake/cmake_transition_status.md](docs/cmake/cmake_transition_status.md)
before changing anything under `cmake/`, any `CMakeLists.txt`, or
anything for the legacy build (`Makefile.legacy`, `deprecated/build/`).
Update that file when transition work lands, and record finished work,
dated, in `docs/cmake/cmake_transition_history.md`.

Rules:

- The checked-in `CMakeLists.txt` files are the build. Edit them directly.
- Do not run `deprecated/build/cmake/createCMakeLists.py` (archived).
  It overwrites hand edits to `CMakeLists.txt`.
- The legacy Makefiles are stored as `Makefile.legacy`, for the legacy
  fall-back build (`tools/build_lrose_legacy.py`).
  Restore them with
  `tools/restoreLegacyMakefiles.py --restore`, and
  remove them with `--clean`. Restored `Makefile`s are ignored by git;
  never commit them.
- Build out of source, in a subdirectory of `build/` (ignored by git):
  `cmake --preset <name>` uses `build/<name>`; by hand, e.g.
  `cmake -S . -B build/debug`. In-source builds are blocked, because
  they write a `Makefile` into every source directory.
- To add a library or app, list it in its manifest with
  `lrose_add_lib()` or `lrose_add_app()` (see `cmake/LroseSelect.cmake`),
  not `add_subdirectory()`. Tag it `REQUIRES QT` and/or `REQUIRES X11`
  if it, or a library it links, needs them.
- When changing link libraries or sources for a target, change its
  `CMakeLists.txt`. While the legacy build is kept, make the matching
  change in its `Makefile.legacy` too, so the legacy build still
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
- `cmake/` - CMake modules (`LroseSelect.cmake`)
- `deprecated/` - code no longer built; not reached from the root `CMakeLists.txt`.
  Exception: `deprecated/build/` holds the legacy make build (its
  `make_include/`, scripts and checklists), which every
  `Makefile.legacy` uses by relative path.
- `tools/` - code-maintenance tools, not part of the build
- `docs/` - documentation, including `docs/build/` build instructions
  and `docs/cmake/` (the CMake transition status, plan and notes)

Related repositories: NCAR/lrose-bootstrap (checkout, build and release
scripts) and NCAR/lrose-docs (user documentation).
