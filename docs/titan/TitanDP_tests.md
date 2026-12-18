# TitanDP tests

This page describes the tests for the TitanDP NetCDF code and how to
run them. The design is in
[TitanDP_netcdf_io_design.md](TitanDP_netcdf_io_design.md); the
milestones the tests belong to are in
[TitanDP_implementation_plan.md](TitanDP_implementation_plan.md).

There are four kinds of test, and a measurement tool:

| Tool | Location | What it checks |
|---|---|---|
| `TitanDPTest` | `codebase/apps/titan/src/TitanDPTest/` | unit tests of the TitanDP library code in `libs/titan` (model, field tables, file IO, locking, pair reading) |
| `check_includes.sh` | `codebase/libs/titan/src/TitanDP/` | that the TitanDP code stays separate from the v5 Titan code (also run as test T7) |
| `run_v5_baseline.sh` | `codebase/apps/titan/src/TitanDP/parity/` | runs v5 Titan on a test case and saves the outputs TitanDP is compared against |
| `PrintTitanDP` checks | `codebase/apps/titan/src/PrintTitanDP/` | prints TitanDP files, and compares with `PrintTitanFiles` |
| `TitanDPTest -synthetic` | `codebase/apps/titan/src/TitanDPTest/Measure.cc` | not a test: timing and size measurements on a synthetic day (plan M5) |

---

## 1. Before running anything

### Build

Build out of source, in `build/debug` (see the top-level `CLAUDE.md`
and `docs/build/`):

```
cd lrose-core
cmake --preset debug          # once; creates build/debug
cd build/debug
make -j16 titan TitanDPTest PrintTitanDP PrintTitanFiles Titan Tstorms2NetCDF
```

When a new app has been added to a manifest, the first `make` reruns
CMake and then stops with "No rule to make target"; run `make` again.
After any reconfigure, run `git status` and check that no tracked
`Params.hh` files were deleted; if they were, restore them with
`git ls-files -d -z | xargs -0 git checkout --`.

### Libraries: `LD_LIBRARY_PATH`

If `LD_LIBRARY_PATH` holds an installed lrose (for example
`~/lrose/lib`), it takes precedence over the RUNPATH of the apps in the
build tree, and they silently load the installed `libtitan.so`, not the
one just built. Put the build tree's library directories first:

```
cd lrose-core/build/debug
export LD_LIBRARY_PATH=$(find $PWD/codebase/libs -name 'lib*.so' -printf '%h\n' \
    | sort -u | paste -sd:):$LD_LIBRARY_PATH
```

Check with `ldd <app> | grep titan`: it must point into `build/debug`.
`run_v5_baseline.sh` does this itself.

### Test data

The real-data checks use one hour of KFTG data, 2015-06-26
00:00-01:00 UTC (11 volumes), under `$TITANDP_PARITY_DATA`
(default `~/data/TitanDP`):

```
~/data/TitanDP/
  mdv/radarCart/kftg/        input volumes (MDV), read by Titan.parity
  titan/v5/                  written by run_v5_baseline.sh (section 4)
    storms/                  v5 .sh5/.th5 files
    netcdf/titan_20150626.nc Tstorms2NetCDF conversion of those files
    print/                   PrintTitanFiles dumps
```

The unit tests T0-T8 need no data: they build a synthetic day in
memory. Only R1 and the `PrintTitanDP` checks need the files above.

---

## 2. `TitanDPTest`

A small test driver (no TDRP params) for the TitanDP library code.

### Running it

```
TitanDPTest [-h] [-v] [-keep] [-dir <dir>] [-src <checkout>]
            [-titan_nc <file>] [test ...]
```

| Option | Meaning |
|---|---|
| `-h` | usage, with the list of tests |
| `-v` | verbose: extra detail from some tests (field coverage per row type, the lock wait times in T6 and T8, the script output in T7); failed checks are always printed |
| `-keep` | keep the work directory after a clean run (it is always kept after a failure) |
| `-dir <dir>` | work directory to use (default: a new `TitanDPTest.XXXXXX` under `$TMPDIR` or `/tmp`) |
| `-src <checkout>` | the lrose-core checkout, for T7 (default: the one the program was built from) |
| `-titan_nc <file>` | a TitanData-layout NetCDF file, as written by `Tstorms2NetCDF`, for R1; R1 is skipped without it |
| `test ...` | names of the tests to run (default: all) |

Each test writes its files in a subdirectory of the work directory
named after it (for example `<dir>/R1/20150626.storms.nc`).

Typical runs, from `build/debug` with `LD_LIBRARY_PATH` set as above:

```
# all tests, including the real-data test
codebase/apps/titan/src/TitanDPTest/TitanDPTest \
    -titan_nc ~/data/TitanDP/titan/v5/netcdf/titan_20150626.nc

# one or two tests, verbose
codebase/apps/titan/src/TitanDPTest/TitanDPTest -v T1 T5

# keep the files R1 writes, e.g. to look at them with PrintTitanDP
codebase/apps/titan/src/TitanDPTest/TitanDPTest -keep -dir /tmp/r1 \
    -titan_nc ~/data/TitanDP/titan/v5/netcdf/titan_20150626.nc R1
```

The output is one line per test, with the number of checks, and a
summary:

```
TitanDPTest: 10 tests run, 0 failed, 265 checks, 0 failed checks
```

The exit status is 0 if every check passed, 1 if any failed, and 2 for
a usage error. A full run takes about 10 s, most of it the lock waits
in T6.

### The synthetic day

Most tests use the same synthetic day (`buildSynthetic()` in
`TestSupport.cc`), made to cover the awkward cases:

- 6 scans, starting 2015-06-26 00:00 UTC
- simple tracks 0-5, with a split and a merge as in the design's §5.1
  example, complex tracks 0 and 5
- extension columns `zdr_mean` and `kdp_max`, starting at scan 3
- a storm with no runs (scan 4, storm 0) and a scan with no storms
  (scan 5)
- every field of every row set to a distinct value, so a swapped or
  missed column shows up in a comparison

Rows are filled and compared through the field tables, so a field added
to a table is covered without changing the tests.

### The tests

| Test | Title | What it checks |
|---|---|---|
| T0 | in-memory model | `Dataset` and `TrackSet` without files: the detail-table window, navigation, truncation to a scan, `addScan()` and `setScanDetails()`, parent/child links (`addLink()`, `setLinks()` symmetry), merges, and entry order. |
| T1 | round trip, restart | The synthetic day written one append per scan, keeping a 2-scan detail window, as the app does in real time, then read back and compared exactly. Also: an append with nothing new, the tracks file rewritten over itself and with a tag, reading details scan by scan, a restart from the window, the commit scalars and the file names, and errors returned rather than thrown. |
| T2 | tolerant reader | A variable renamed in a written file (with the netCDF API): the old name reads as missing values, the new name is read as an extension column, and it survives a read-modify-write. |
| T3 | field coverage | For every row type: `static_assert` sizes; every byte of the row covered by exactly one field-table entry (no gaps, nothing claimed twice, only tail padding); unique variable names; units on embedded fields. Also compiles the v5 headers in the same file, to catch name clashes. |
| T4 | interrupted write | The file left by a crash in the middle of an append (`write_in_progress` set, rows past the committed counts): readers see only the committed scans, and a restarted writer appends over the stale rows. |
| T5 | non-compact files | Files whose rows are not packed: a scan's gprops, one storm's layers and runs, a track's parents and a complex track's simple-track list moved past gaps, and stale rows past the counts. The readers return the right rows; a bad offset is reported as an error. |
| T6 | file locking | HDF5 file locking with two processes. A reader holding the storms file makes two appends fail and keep their scan details, and the next append writes both scans. A writer holding the file makes a reader with a short wait fail, and one with a long wait succeed. |
| T7 | include check | Runs `check_includes.sh` (section 3) from the source checkout. |
| T8 | storms/tracks pair reader | `PairReader`, which reads a storms file and a tracks file consistently: a tracks file behind the storms file (the storms data is cut to the tracks file's scans); a consistent pair; a restart in progress, of both kinds (storms truncated below what the tracks were built from, and re-appended to the same count with a new `modify_code`), which fails after the retries and reads again once the tracks file is rewritten, also when another process rewrites it during the retries; a tracks file with no storms commit state (a TitanFile file), which is not checked; and missing files. |
| R1 | real data | Needs `-titan_nc`. Reads a Tstorms2NetCDF file, writes it as TitanDP files one scan at a time as in real time, reads them back and compares exactly, and checks the derived entry links against the file's v5 offsets. |

Two behaviours found by these tests are worth knowing when changing
the IO code:

- **netCDF 4.8.1:** after a write into the middle of an unlimited
  dimension, the library reports the dimension as ending at the write
  until the file is closed (the file on disk is unchanged). A later
  read past that point in the same open fails with "Index exceeds
  dimension bound". Don't read after writing in one open; reopen
  instead. T5 does each of its edits in its own open for this reason.
- **HDF5 locking** works both ways: a reader holding a file blocks the
  writer, and the writer blocks readers. Both sides retry with backoff,
  for 30 s by default; see T6 and the design's §4.3.

### Checking that a test can fail

A test that cannot fail proves nothing. Two checks were made by
breaking the code on purpose:

- removing one gprops field (`hail_mehs`) from its field table makes
  T3 fail, while T1 still passes (T1 cannot see a field that no table
  lists, which is why T3 exists)
- disabling the `modify_code` comparison in `PairReader` makes 3 of
  T8's checks fail

Do the same when adding a test.

---

## 3. `check_includes.sh`

`codebase/libs/titan/src/TitanDP/check_includes.sh` checks the rules
that keep the TitanDP code apart from the v5 code in the same library
(design §3.0):

1. no v5 titan header is included: every `#include <titan/...>` is
   `<titan/dp/...>`
2. no macro is defined except include guards and macros prefixed
   `TITANDP_`
3. no identifier is used that a v5 titan header defines as a macro
   (for example `N_POLY_SIDES`), since a v5 macro would silently
   rewrite it in a file that includes both

Run it with no arguments to check the library's TitanDP sources, the
`titan/dp` headers and the TitanDP app, or give directories to check.
Directories after `--app` get rules 1 and 3 only: rule 2 is for
library code, whose headers other code includes.

```
codebase/libs/titan/src/TitanDP/check_includes.sh
codebase/libs/titan/src/TitanDP/check_includes.sh dir1 --app dir2
```

It prints `check_includes: OK` and exits 0, or lists the offending
lines and exits 1. T7 runs it.

---

## 4. v5 parity baseline: `run_v5_baseline.sh`

`codebase/apps/titan/src/TitanDP/parity/run_v5_baseline.sh` runs the
v5 `Titan` on the test case and saves what TitanDP is compared
against:

```
$TITANDP_PARITY_OUT/
  storms/    v5 storm and track files (.sh5/.sd5/.th5/.td5)
  netcdf/    Tstorms2NetCDF conversion (titan_YYYYMMDD.nc)
  print/     PrintTitanFiles -full dumps:
             YYYYMMDD.storms.txt, YYYYMMDD.tracks.txt   (v5 files)
             titan_YYYYMMDD.nc.txt                      (NetCDF, -both)
  titan.log, tonc.log
```

```
run_v5_baseline.sh [bin_dir]
```

With no argument it uses the apps in the build tree (`TITANDP_BUILD`,
default `build/debug` of the checkout) and sets `LD_LIBRARY_PATH` for
them. With `bin_dir` it uses the `Titan`, `PrintTitanFiles` and
`Tstorms2NetCDF` found there.

| Variable | Default | Meaning |
|---|---|---|
| `TITANDP_PARITY_DATA` | `~/data/TitanDP` | input data root |
| `TITANDP_PARITY_OUT` | `$TITANDP_PARITY_DATA/titan/v5` | output root |
| `PARITY_START`, `PARITY_END` | `2015 06 26 00 00 00`, `2015 06 26 01 00 00` | time range |
| `TITANDP_BUILD` | `build/debug` | build tree |

The params are `Titan.parity` and `Tstorms2NetCDF.parity`, next to the
script. The script deletes and recreates the output directory, but
only if it made it (it holds the marker file `.titandp_parity_baseline`);
it refuses to touch any other non-empty directory.

To check a change to the v5 code (or to `TitanFile`) without touching
the saved baseline, write a new one into a scratch directory and diff:

```
TITANDP_PARITY_OUT=/tmp/base ./run_v5_baseline.sh
for f in ~/data/TitanDP/titan/v5/print/*; do
  diff $f /tmp/base/print/$(basename $f)
done
```

The only differences should be the lines with the time the files were
written.

---

## 5. `PrintTitanDP` checks

`PrintTitanDP` prints TitanDP files (see `PrintTitanDP -h`). It has
two formats: `-fields` (the default), generated from the field tables,
and `-v5`, which prints as `PrintTitanFiles` does for a TitanFile
NetCDF file, for parity checks. It reads a storms/tracks pair with
`PairReader`; a single Tstorms2NetCDF file is read as both.

### Fields format

```
NC=~/data/TitanDP/titan/v5/netcdf/titan_20150626.nc
PrintTitanDP -f $NC -full > tstorms.txt
TitanDPTest -keep -dir /tmp/r1 -titan_nc $NC R1
PrintTitanDP -f /tmp/r1/R1/20150626.storms.nc -full > titandp.txt
diff tstorms.txt titandp.txt
```

Expected: only the `path` lines and `modify_code` differ (TitanFile
files have no commit counter; the TitanDP storms and tracks files show
11 and 1 for this case). Also run `-summary` and the normal level.

### v5 format against `PrintTitanFiles`

```
PrintTitanFiles -f $NC -both -full > ptf.txt
PrintTitanDP    -f $NC -v5   -full > v5.txt
diff ptf.txt v5.txt
```

The data are the same, so every difference must be
on the list of expected differences in the plan (M4); anything else
is a printing bug. For the KFTG case the differences are:

- the storm header file time (not held by TitanDP)
- `max_complex_track_num` (23 vs 22: v5 stores the last complex track
  created, TitanDP the highest one present)

(Before 2026-12-17, `PrintTitanFiles` printed the track scan index of
a NetCDF file as zeros, and printed only the storms of a `.nc` file
unless given `-both`. Both are fixed.)

The baseline dump `print/titan_20150626.nc.txt` can be used in place
of `ptf.txt`.

---

## 6. Measurements: `TitanDPTest -synthetic`

With `-synthetic`, `TitanDPTest` runs no tests. It writes a synthetic
day of storms and tracks files the way TitanDP will in real time, and
measures it (plan M5, design §4.8):

```
TitanDPTest -titan_nc <file> -synthetic <scans> <storms>
            [-interval <secs>] [-lifetime <secs>] [-runs_frac <f>]
            [-tracks_every <n>] [-dir <dir>] [-keep]
```

| Option | Default | Meaning |
|---|---|---|
| `-synthetic <scans> <storms>` | | the size of the day: scans, and storms per scan |
| `-titan_nc <file>` | (required) | a Tstorms2NetCDF file whose rows are used as templates |
| `-interval <secs>` | 300 | scan interval |
| `-lifetime <secs>` | 2400 | mean simple-track lifetime |
| `-runs_frac <f>` | 1 | keep this fraction of each template storm's runs (for coarser grids) |
| `-tracks_every <n>` | scans/24 | rewrite the tracks file every n scans, and at the last scan |

How the day is made (`Measure.cc`):

- The rows (scan header, gprops, layers, histograms, runs, entries,
  simple and complex tracks) are copied from the template file, in
  turn. Floats get a relative noise of 1e-3, and each storm's runs are
  shifted by a random offset, so deflate can't make use of the repeats.
  This keeps the detail counts (about 1570 runs per storm for KFTG)
  and the compression realistic: at the template's own size (11 scans
  of 6 storms) the synthetic storms file is 0.53 of its data, and the
  real one 0.56.
- Four extension columns stand for the dual-pol properties to come.
- Tracks: a fixed number of storm slots per scan. A track ends with
  probability interval/lifetime and is replaced by a new track: a
  split from a neighbour (15%), a merge with another track that ended
  in the same scan, merging their complex tracks (10%), or a new
  complex track.
- Each scan is appended to the storms file (timed), and every
  `tracks_every` scans the tracks file is rewritten (timed).

It prints a line per tracks rewrite (scan, storms so far, mean and
maximum append time, tracks rewrite time, file and data sizes,
resident memory), then a summary with the times as a percentage of
the scan interval (the switch criterion for the tracks writer is 10%,
design §4.4). The files are removed afterwards unless `-keep` or
`-dir` is given; a mosaic-size day writes several GB.

The runs used for the design (§4.8):

```
# single radar
TitanDPTest -titan_nc $NC -synthetic 288 200 -interval 300
# large mosaic, about 1 km grid, and the worst case with KFTG-size storms
TitanDPTest -titan_nc $NC -synthetic 720 3000 -interval 120 -runs_frac 0.25
TitanDPTest -titan_nc $NC -synthetic 720 3000 -interval 120 -runs_frac 1
```

Timings depend on the machine and on the page cache (the writers sync
to the OS, not to disk); run on an otherwise idle machine.

---

## 7. Still to come

- **M6-M8:** TitanDP app output against the v5 baseline
  (`compare_titan_titandp.py`, and `PrintTitanDP -v5` against the
  NetCDF baseline dump).
- Day-boundary and restart tests on live NEXRAD ingest.
