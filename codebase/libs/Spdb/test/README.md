# SPDB library tests

Tests for `libs/Spdb` and `DsSpdbServer`, added with the phase 0 fixes
on `spdb-devel` (see `docs/spdb/`).

| Test | What it covers | How it runs |
|---|---|---|
| `SpdbTestLocal` | put/get/erase, bad put times, `getLatest` look-back, add-unique puts, 8 threads reading and writing one dir, locking (new dir, read-only dir, missing dir), `DsSpdbMsg` compression-header and chunk-bounds checks | `SpdbTestLocal work_dir` |
| `SpdbTestServer` | put/get through a server with compressed transfer (interval, refs-only, first-after, time list, latest), unsafe param specs rejected with a reply, `-secure` refusing an absolute dir, `no_threads` forwarding | `run_server_tests.sh [bin_dir] [test_exe] [base_port]` |

## Building and running

The tests are not built by default. Configure with
`-DLROSE_BUILD_TESTS=ON`, build, then run ctest. `enable_testing()`
is in `codebase/CMakeLists.txt`, so point ctest at the `codebase`
dir of the build tree:

```
cd build/relwithdebinfo
cmake -DLROSE_BUILD_TESTS=ON .
make -j8 SpdbTestLocal SpdbTestServer DsSpdbServer
ctest --test-dir codebase -R Spdb --output-on-failure
```

`run_server_tests.sh` starts three `DsSpdbServer`s on localhost ports
15551-15553 (override with `base_port`), each with an explicit port and
instance so a running `DsServerMgr` is not involved. It sets `DATA_DIR`
to a temporary dir, and stops the servers and removes the dir on exit.

Both programs exit 0 when all tests pass and print `FAIL line N: ...`
for each failed check.

## Corpus regression

`spdb_regress.py` runs the same `SpdbQuery` requests (header, interval,
closest, valid, latest, first-before/after, time lists, midnight
crossings, type filters) against every set in a read-only corpus of
real archive data, using two installs, and compares stdout, stderr and
exit codes. The corpus is listed in `corpus_MANIFEST.tsv` (a copy of
the corpus's own `MANIFEST`); see `docs/spdb/SpdbUpgradePlan.md` §8.

```
export SPDB_TEST_CORPUS=/data/dixon/spdb_test_corpus
./spdb_regress.py --ref ~/lrose/bin --new ~/lrose-spdb/bin --jobs 8 /tmp/spdb_regress
```

Output goes to `out/ref`, `out/new` and `out/results.json`; the summary
lists every case that differs. `spdb_inventory.py DIR...` walks SPDB
dirs and writes a TSV of product ids, labels, data types, chunk counts
and time ranges, for choosing new corpus sets.
