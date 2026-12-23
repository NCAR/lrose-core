# tools

Code-maintenance tools for lrose-core. These are not part of the build.

| Tool | Purpose |
|---|---|
| [build_lrose_legacy.py](./build_lrose_legacy.py) | The legacy make build (fall-back to CMake): builds and installs the full lrose-core set, then checks the install. Usage: `tools/build_lrose_legacy.py --prefix ~/lrose`. Uses the files in [deprecated/build](../deprecated/build/README.md). |
| [restoreLegacyMakefiles.py](./restoreLegacyMakefiles.py) | Copy each `Makefile.legacy` from `deprecated/build/legacy_makefiles/` to `Makefile` in its source dir for the legacy build (`--restore`), delete the copies again (`--clean`), or report (`--status`). `build_lrose_legacy.py` runs `--restore` itself; run `--clean` when done. |
| [deprecate/](./deprecate) | Find code no longer selected by any build (`createDeprecatedMoveScript.py`, `deprecate_apps.py`) and generate a script that moves it to `deprecated/`. Review the generated script before running it. |
| [linecount.py](./linecount.py) | Count source lines by tree and language, from tracked files. TDRP-generated parameter classes are counted separately. Used for [docs/linecount.md](../docs/linecount.md). |
| [findUnusedParams.py](./findUnusedParams.py) | List the TDRP parameters that no code in their app reads, as candidates to check. See [docs/maintenance/unused_params_plan.md](../docs/maintenance/unused_params_plan.md). Usage: `tools/findUnusedParams.py --group radar --md out.md --tsv out.tsv`, or `--appDir <dir>` for one app. |
