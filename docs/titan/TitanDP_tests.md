# TitanDP tests

This page describes the tests for the TitanDP NetCDF code and how to
run them. The design is in
[TitanDP_netcdf_io_design.md](TitanDP_netcdf_io_design.md); the
milestones the tests belong to are in
[TitanDP_implementation_plan.md](TitanDP_implementation_plan.md).
The dated record of the checks run during development, including
one-off checks that are not scripts, is
[TitanDP_test_log.md](TitanDP_test_log.md).

There are eight kinds of test, and a measurement tool:

| Tool | Location | What it checks |
|---|---|---|
| `TitanDPTest` | `codebase/apps/titan/src/TitanDPTest/` | unit tests of the TitanDP library code in `libs/titan` (model, field tables, file IO, locking, pair reading) |
| `check_includes.sh` | `codebase/libs/titan/src/TitanDP/` | that the TitanDP code stays separate from the v5 Titan code (also run as test T7) |
| `run_v5_baseline.sh` | `codebase/apps/titan/src/TitanDP/parity/` | runs v5 Titan on a test case and saves the outputs TitanDP is compared against |
| `PrintTitanDP` checks | `codebase/apps/titan/src/PrintTitanDP/` | prints TitanDP files, and compares with `PrintTitanFiles` |
| `TitanDPTest -synthetic` | `codebase/apps/titan/src/TitanDPTest/Measure.cc` | not a test: timing and size measurements on a synthetic day (plan M5) |
| restart tests | `codebase/apps/titan/src/TitanDP/restart/` | the TitanDP app's daily restart and realtime restarts, on two days of KFTG data (section 7) |
| v5 parity | `codebase/apps/titan/src/TitanDP/parity/` | the TitanDP app's files against v5 Titan's, value by value (plan M8, section 8) |
| server parity | `codebase/apps/titan/src/TitanDP/parity/compare_tserver.sh` | that `TitanServer` (Rview, TimeHist and the other `DsTitan` clients) serves TitanDP files as it serves the v5 files of the same days, locally and through `DsTitanServer` (section 10) |
| retracking | `codebase/apps/titan/src/TitanDP/retrack/` | that TitanDP's RETRACK mode gives the real-time tracks files again, and how long it takes on mosaic-size days (plan M9, section 9) |

---

## 1. Before running anything

### Build

Build out of source, in `build/debug` (see the top-level `CLAUDE.md`
and `docs/build/`):

```
cd lrose-core
cmake --preset debug          # once; creates build/debug
cd build/debug
make -j16 titan TitanDPTest TitanDP PrintTitanDP PrintTitanFiles Titan Tstorms2NetCDF \
    PrintTitanServer DsTitanServer
```

(`TitanDP` for the restart, parity and retracking tests, sections 7 to
9; `PrintTitanServer` and `DsTitanServer` for section 10.)

When a new app has been added to a manifest, the first `make` reruns
CMake and then stops with "No rule to make target"; run `make` again.
After any reconfigure, run `git status` and check that no tracked
`Params.hh` files were deleted; if they were, restore them with
`git ls-files -d -z | xargs -0 git checkout --`.

### Libraries: `LD_LIBRARY_PATH`

Normally leave `LD_LIBRARY_PATH` unset: the apps' RUNPATH finds the
build tree's libraries (2026-12-23, see the test log). If it holds an installed lrose (for example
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

The real-data checks use KFTG Cartesian volumes (RadxCartDP output)
for the two full test days, 2015-06-25 and 2015-06-26 (543 volumes,
regenerated 2026-12-28; section 7), under `$TITANDP_PARITY_DATA`
(default `~/data/TitanDP`). The parity scripts read a part of them by
default, the window 25 Jun 22:00 to 26 Jun 02:00 (section 8):

```
~/data/TitanDP/
  mdv/radarCart/kftg/        input volumes (MDV), YYYYMMDD/ per day,
                             read by Titan.parity and TitanDP.parity
  titan/v5_window/           written by run_v5_baseline.sh with its
                             defaults (section 4): 25 Jun 22:00 to
                             26 Jun 02:00, no restart (since 2026-12-26)
    storms/                  v5 .sh5/.th5 files
    netcdf/titan_20150625.nc Tstorms2NetCDF conversion of those files
    print/                   PrintTitanFiles dumps
  titan/v5_days/             the two test days, daily restart (section 8)
  titan/v5/                  the earlier default: 26 Jun 00-01, no
                             restart (case 1 of section 8); its
                             netcdf/titan_20150626.nc is used by R1
                             and section 5
  titandp/                   TitanDP runs of the scripts: parity/,
                             parity_dp_on/, parity_days/,
                             parity_days_dp_on/ (section 8), restart/
                             (section 7)
```

The unit tests T0-T10 need no data: they build a synthetic day in
memory. Only R1 and the `PrintTitanDP` checks need the files above.

**Project run.** Outside these scripts, the KFTG project in the
lrose-titan repo (`projects/TitanDP`) runs TitanDP with every
enhanced storm property group on, over both test days, for the
displays (Lucid, Rview, TimeHist):

```
cd ~/git/lrose-titan/projects/TitanDP/scripts
./run_TitanDP.kftg       # params/TitanDP.kftg, ARCHIVE, 25 Jun 00:00 to 27 Jun 00:00
```

It writes `~/data/TitanDP/titanDP/kftg/storms/YYYYMMDD.titandp.storms.nc`
and `.titandp.tracks.nc` (`storm_data_dir`), and takes about 40
minutes. `run_Titan.kftg` is the v5 counterpart (`params/Titan.kftg`,
to `~/data/TitanDP/titan/kftg/storms`). `params/Lucid.TitanDP` shows
the TitanDP output in Lucid.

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
named after it (for example `<dir>/R1/20150626.titandp.storms.nc`).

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
TitanDPTest: 11 tests run, 0 failed, 306 checks, 0 failed checks
```

(T0-T10 with R1 skipped, as last recorded in the test log, 2026-12-27.)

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
| T6 | file locking | HDF5 file locking with two processes. A reader holding the storms file makes two appends fail, as lock failures, and keep their scan details, and the next append writes both scans. A writer holding the file makes a reader with a short wait fail, and one with a long wait succeed. |
| T7 | include check | Runs `check_includes.sh` (section 3) from the source checkout. |
| T8 | storms/tracks pair reader | `PairReader`, which reads a storms file and a tracks file consistently: a tracks file behind the storms file (the storms data is cut to the tracks file's scans); a consistent pair; a restart in progress, of both kinds (storms truncated below what the tracks were built from, and re-appended to the same count with a new `modify_code`), which fails after the retries and reads again once the tracks file is rewritten, also when another process rewrites it during the retries; a tracks file with no storms commit state (a TitanFile file), which is not checked; and missing files. |
| T9 | extension columns and DP settings | In memory (storm properties plan §4.2): 2-D extension columns (shape, width checks, the dimension shared by name, index range); layer extension columns through the detail window (a column added part way through goes to the scans held; a reader's columns are put in the schema's order and added to it; rows that do not match the layers are refused; truncation and `clear()` keep the columns); `DpParams` (equality whatever the order, `firstDifference()`, dimension length conflicts, empty arrays and names refused); `DpProps` members start missing. |
| T10 | DP settings in the storms file | The settings stored in `storms/dp_params`, with `n_pid_classes` defined once in the storms group and used by the gprops and layers 2-D columns and the settings; the `dp_` columns present; an append with other settings refused (the error names the difference, `lastFailureWasSettings()` is set, nothing written, the scans stay uncommitted), then accepted with the settings put back; a rerun from the first scan with other settings makes the file again, with the modify code carried on; a file with no settings has no group and reads as empty settings. The synthetic day used by T1, T5 and T8 also carries a 2-D gprops column, 1-D and 2-D layer columns and DP settings, so those round trips cover them. |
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
| `TITANDP_PARITY_OUT` | `$TITANDP_PARITY_DATA/titan/v5_window` | output root |
| `PARITY_START`, `PARITY_END` | `2015 06 25 22 00 00`, `2015 06 26 02 00 00` | time range |
| `PARITY_AUTO_RESTART` | `0` | 1: daily restart at 00 UTC, 1 h overlap |
| `PARITY_V5_EXTRA` | none | a partial params file appended to `Titan.parity`, for a baseline with a v5 option, e.g. `hail_detection_mode = NEXRAD_HDA;` |
| `TITANDP_BUILD` | `build/debug` | build tree |

The params are `Titan.parity` and `Tstorms2NetCDF.parity`, next to the
script. The script deletes and recreates the output directory, but
only if it made it (it holds the marker file `.titandp_parity_baseline`);
it refuses to touch any other non-empty directory.

To check a change to the v5 code (or to `TitanFile`) without touching
the saved baseline, write a new one into a scratch directory and diff:

```
TITANDP_PARITY_OUT=/tmp/base ./run_v5_baseline.sh
for f in ~/data/TitanDP/titan/v5_window/print/*; do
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
PrintTitanDP -f /tmp/r1/R1/20150626.titandp.storms.nc -full > titandp.txt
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

## 7. Restart tests

These test how the TitanDP app starts, restarts and rolls over to a
new day, on two days of KFTG data. The tools are in
`codebase/apps/titan/src/TitanDP/restart/`.

### How TitanDP restarts

- One storms file and one tracks file per day, named by the day
  (`YYYYMMDD.titandp.storms.nc`, `YYYYMMDD.titandp.tracks.nc`).
- With `auto_restart`, each day's run starts `restart_overlap_period`
  (3600 s) before `restart_time` (00:00 UTC). The scans from that
  overlap are the first scans of the new day's files, so tracks at the
  start of a day have some history. The previous day's files are not
  rewritten.
- **ARCHIVE** mode runs one day after the other in this way. It always
  starts new files; it never resumes an existing file.
- **REALTIME** mode works out the day and the overlap start from the
  latest input data time, not the wall clock. If the day's storms file
  exists, with the same storm params, it keeps the stored scans whose
  times match the input data, tracks them again to rebuild the tracks,
  and continues from there. Otherwise it starts new files. When data
  past the next `restart_time` arrives, it starts the next day the
  same way.

Since all of this follows the data times, a realtime run can be fed
the archived volumes with their original times. Its files can then be
compared with an archive run over the same data.

### Test data

KFTG Cartesian volumes for 2015-06-25 and 2015-06-26 (543 volumes,
about 400 MB each), in `~/data/TitanDP/mdv/radarCart/kftg/YYYYMMDD/`.
They were regenerated with RadxCartDP on 2026-12-28; the results of
2026-12-19 below are on the earlier set of 542, which lacked the
26th's volume at 23:57:22 (no storms).

- 25 Jun: 228 volumes, with a gap from 14 to 17 UTC (one volume at 14
  and one at 16).
- 26 Jun: 315 volumes, at about 5 min intervals.
- 00 UTC is 18 MDT, so the day boundary falls in active convection.

With the storm params only (as here), TitanDP processes a volume in
about 2.5 s, so a run over both days takes about 25 minutes; with
every enhanced storm property group on, about 40 minutes (the project
run, section 1).

### Tools

| File | What it does |
|---|---|
| `TitanDP.restart` | params for all restart runs (partial TDRP file; input and output dirs from the environment) |
| `run_reference.sh` | the reference: an ARCHIVE run over both days with `auto_restart`, plus a RETRACK of it and the checks R0 below |
| `feed_volumes.sh` | the feeder for REALTIME runs: links the volumes for a time range into an input directory, one at a time, and writes `_latest_data_info` after each |
| `run_scenarios.sh` | the REALTIME scenarios S1-S9 below: feeds, stops and starts TitanDP, and checks its files against the reference |
| `check_overlap.py` | checks that the storms in the scans two days' files share are identical; with `--prefix` or `--within`, that one run's file is the start of another's, or a run of consecutive scans in it |
| `compare_runs.sh` | compares one day's files from two runs, through `PrintTitanDP -both -full` dumps |

The feeder links the original files, so it costs no disk space or copy
time, and keeps the original data times. It can feed at a fixed pace,
or in step with TitanDP (each volume once TitanDP has written the one
before), or as fast as it can, so a scenario can stop TitanDP at a
known scan. REALTIME runs need a large `max_realtime_valid_age`, since
the data are from 2015.

MdvSim (`codebase/apps/mdv_utils/src/MdvSim`) is the other way to feed
realtime data. With `-archive_times` (`output_time_mode =
ARCHIVE_TIMES`) it keeps the input data times and `replay_rate` sets
only the pace, and it copies NCF volumes and changes only the times in
the copy, in about 0.1 s for these files (2026-12-19; before, it
rewrote each volume, in about 47 s, and mapped the times to the wall
clock). It is the realistic writer: whole files renamed into place,
then `_latest_data_info`. It is used for the end-to-end check
(section "MdvSim run" below).

### Reference runs (R0)

```
run_reference.sh        # the runs and the checks
run_reference.sh -c     # the checks only, on the existing output
```

| Variable | Default | Meaning |
|---|---|---|
| `TITANDP_RESTART_DATA` | `~/data/TitanDP/mdv/radarCart/kftg` | input volumes |
| `TITANDP_RESTART_OUT` | `~/data/TitanDP/titandp/restart` | output root |
| `RESTART_START`, `RESTART_END` | `2015 06 25 00 00 00`, `2015 06 27 00 00 00` | time range |
| `TITANDP_BUILD` | `build/debug` | build tree |

With `auto_restart`, ARCHIVE mode starts at the start of the day
that holds `RESTART_START`, so the shortest run is a whole day. The
script deletes and recreates `reference/` only if it made it (marker
file `.titandp_restart_reference`). It writes:

```
$TITANDP_RESTART_OUT/reference/
  storms/   20150625 and 20150626 storms and tracks files
  retrack/  the same storms files, tracked again in RETRACK mode
  print/    PrintTitanDP -both -full dumps, per day
  archive.log, retrack.log, checks.log
```

Checks:

1. RETRACK of each day leaves the storms file unchanged, and gives
   the same tracks (`compare_runs.sh`).
2. The scans the two days share are the end of the 25th's file and
   the start of the 26th's, and hold the same storms in both
   (`check_overlap.py`): identification depends only on the volume.
   The scan number and row offsets are positions in each file, and
   are not compared.
3. The tracks alive at the first scan of the 26th have history from
   the overlap.

Result (2026-12-19): all checks pass.

- The archive run took 1287 s; the RETRACK of both days 8 s, so
  tracking the stored scans again on a restart costs little.
- 25 Jun: 228 scans. 26 Jun: 326 scans, the 314 of the day and 12
  overlap scans from 23:00.
- The 12 overlap scans hold 110 storms, identical in both files. All
  6 entries at the first scan of the 26th have history from the
  overlap.
- A short REALTIME check of the feeder in step: a cold start with the
  volumes from 25 Jun 23:00 to 26 Jun 00:05 present, then 6 volumes
  fed in step. The 19 scans have the same times and storm properties
  as the first 19 of the reference.

### Realtime scenarios

```
run_scenarios.sh S1 S3 ...     # or "all"; needs the reference
```

Each scenario runs TitanDP in REALTIME mode on its own input and output
directories, fed by `feed_volumes.sh`, in
`$TITANDP_RESTART_OUT/scenarios/<scenario>/`, with a log per TitanDP
run (`run<n>.log`, with `-debug`) and the checks in `result.log`. At
the end, each day's files are compared with the reference with
`compare_runs.sh`. They must be identical apart from the paths and
`modify_code`, unless the table says otherwise. Separate invocations
can run at the same time; each line of `scenarios/summary.log` gives a
scenario's result.

Stops are `SIGTERM` while TitanDP waits for data. S4 kills with
`SIGKILL` at set points inside the writes: gdb attaches to TitanDP with
a breakpoint at the point (a source line, found by its text) and kills
it there. Timed kills do not work for this: most of a scan's time is
spent before the write, and on quiet volumes the whole scan takes less
than the shortest delay, so in a first version all 12 timed kills
landed after the commit. After each start the script waits until TitanDP has caught
up with the input and is waiting for new data, so that a restart with
no new data is not stopped before it has read and tracked the file
again. S1 also covers S2.

| # | Scenario | Expected |
|---|---|---|
| S1 | Cold start mid-day (volumes to 25 Jun 10:00 present), then the rest fed one at a time, in step | both days equal the reference |
| S2 | Run through midnight with no stop | 25th file not changed after the first volume past 00:00; both days equal the reference |
| S3 | Several stops and restarts on one day, each after a few volumes | equals the reference |
| S4 | `SIGKILL` inside the storms and tracks file writes, then restart | the uncommitted rows are ignored and overwritten; equals the reference |
| S5 | Stop before midnight, restart with data to 26 Jun 02:00 present | 26th equals the reference; the 25th lacks the scans fed while stopped, as in v5 |
| S6 | Stop just after midnight, while the 26th file holds only overlap scans and one or two new ones | equals the reference |
| S7 | Restart in the 14-17 UTC gap on the 25th | equals the reference; tracks end at the gap |
| S8 | Feeder ahead of TitanDP (several volumes arrive while one is processed) | equals the reference |
| S9 | Restart with a changed storm param (e.g. `low_dbz_threshold`) | the day's files are started new |

Running all of them takes a few hours, or about an hour in four
parallel streams.

Result (2026-12-19): all pass.

| # | Runs | Result |
|---|---|---|
| S1, S2 | 1 | both days equal the reference; the 25th's files were not changed after its last volume |
| S3 | 6 | each restart kept all the scans in the file (to scans 44, 72, 103, 103, 121), including after 14 and 56 volumes arrived while stopped; the 25th equals the reference |
| S4 | 7 | 6 kill points, all reached: in the storms write after `write_in_progress` is set, in the rows, after the counts, after the commit but before the sync and close; in the tracks write before its commit, and after its close but before the rename. Every restart read the storms file, kept the scans committed before the kill and redid the killed one (a commit not yet synced is lost: the file stays readable at the previous commit). No temp tracks file was left. The 25th equals the reference |
| S5 | 2 | the restart started the 26th from the overlap; the 26th equals the reference, the 25th's 222 scans are its first 222 (`check_overlap.py --prefix`) |
| S6 | 3 | restarts with 13 and 14 scans in the 26th's file (12 overlap) resumed it; both days equal the reference |
| S7 | 3 | restarts at 14:00 and 16:36, in the gap, resumed the file; the 25th equals the reference |
| S8 | 1 | volumes fed every 0.5 s; the 26th equals the reference |
| S9 | 3 | the run with `low_dbz_threshold` 40 started a new file (18 scans, all from the new run); a further restart with the same params resumed it |

S4 found a gap, fixed in `StormIdent::runRealtime`: a run killed
after committing a scan but before writing `_latest_data_info`
left that scan unannounced. The restart resumed the file correctly,
but had nothing new to process and so wrote no `_latest_data_info`,
and downstream apps would not see the scan until the next one
arrived. A restart now always writes `_latest_data_info` for the last
scan in the file. (S1 and S5 ran on the build before the fix, which
changes only this.)

### MdvSim run

TitanDP in REALTIME mode, started first, on the output of

```
MdvSim -params MdvSim.params -start "2015 06 25 23 00 00" \
  -end "2015 06 26 01 00 00" -archive_times -rate 60 -outdir <input dir>
```

With archive times, its storms can be compared with the reference.
Result (2026-12-19): TitanDP started the 25th at the first volume
(23:00), rolled over to the 26th at midnight, and processed every
volume, with no errors. The 25th file's 12 scans equal the reference's
scans 216-227, and the 26th file's 23 scans (12 overlap scans and 11
more) equal its first 23, in times and storm properties. This is also
the first test of TitanDP's realtime arrival loop and midnight
rollover.

**Stops and restarts during the replay** (2026-12-19), same command
and range:

1. MdvSim stopped (`SIGTERM`) at 23:42 data time; then TitanDP stopped
   and restarted. It resumed the 25th (9 scans).
2. MdvSim restarted from 23:00, so it published the old times again.
   TitanDP ignored the 8 times before its last scan, with a warning,
   and went on from 23:47; it rolled over to the 26th at 00:03.
3. TitanDP stopped at 00:20 data time while still processing the
   26th's overlap scans (4 committed), and restarted at once while
   volumes went on arriving. It kept the 4 scans and processed the
   rest.

No errors, and no temp files left by MdvSim. The 25th's 12 scans
equal reference scans 216-227 (`check_overlap.py --within`) and the
26th's 23 scans equal its first 23.

**WALL_CLOCK replay** (2026-12-19): the same range with `-wall_clock
-rate 5`, and TitanDP with a realistic `max_realtime_valid_age` of
600 s. The data times start at the wall-clock time and are 5 times
closer together than the input's (about 61 s apart), so the run took
24 minutes and stayed in one day (20261219). MdvSim published all 23
volumes, in about 0.1 s each, and TitanDP processed them all, with no
errors or warnings, and no temp files left. The volume and top of all
172 storms equal those in the reference's matching scans
(identification depends only on the volume; the times and tracks
differ). This covers the WALL_CLOCK copy path and fresh data times,
but not data rejected by the age check, nor a rollover, which follows
the data times in the same way as with archive times.

Note: in the copy path, MdvSim prepares each volume before its
deadline, so its temp file (`tmp_*.mdv.cf.tmp`) sits in the output day
directory for up to one volume interval. TitanDP ignores it, since the
name is not a data time.

---

## 8. v5 parity (M8)

These check that the TitanDP app gives the same storms and tracks as
v5 Titan, run with the same settings on the same input. The tools are
in `codebase/apps/titan/src/TitanDP/parity/`:

| File | What it does |
|---|---|
| `Titan.parity` | v5 Titan params (section 4) |
| `TitanDP.parity` | the same settings for TitanDP, in its param names |
| `run_v5_baseline.sh` | the v5 run and its NetCDF conversion (section 4) |
| `run_titandp_parity.sh` | the TitanDP run over the same range, then both checks below on each day |
| `TitanDP.dp_all_on` | extra params: every group of enhanced storm properties on |
| `compare_titan_titandp.py` | compares a Tstorms2NetCDF file with a TitanDP storms/tracks pair, value by value |

```
run_v5_baseline.sh            # v5, into $TITANDP_PARITY_OUT
run_titandp_parity.sh         # TitanDP, into $TITANDP_PARITY_RUN, and the checks
run_titandp_parity.sh -c      # the checks only
compare_titan_titandp.py titan_YYYYMMDD.nc YYYYMMDD.titandp.storms.nc
```

Both run scripts take `PARITY_START`, `PARITY_END` and
`PARITY_AUTO_RESTART` (1: daily restart at 00 UTC with a 1 h overlap,
as in the restart tests); they must be the same for both. The default
(since 2026-12-26, to keep the runs short during stage 2) is the
window 25 Jun 22:00 to 26 Jun 02:00 with no restart: one run that
crosses midnight, writing one day file pair (`20150625`), about 2
minutes for TitanDP. It does not exercise the daily restart; the
restart tests (section 7) do, and the two-day run below does too.

With `PARITY_AUTO_RESTART=1`, Titan and TitanDP in ARCHIVE mode start
at the restart time on or before `PARITY_START` and run whole days
until they pass `PARITY_END` (`DataTimes::computeRestartTime`), so a
window shorter than a day gives whole days: use the two test days.

`run_titandp_parity.sh` also takes `TITANDP_PARITY_EXTRA`, a partial
params file appended to `TitanDP.parity`. `TitanDP.dp_all_on` turns on
every group of enhanced storm properties (storm properties plan §8):
the v5 values must stay the same. The new columns are only in the
TitanDP files, so they are not compared.

The new columns are checked by `dpcheck/dpcheck.py` (storm properties
plan §8), which recomputes them for every storm of a storms file from
the input volumes and the stored runs, and compares. It checks the
property groups that are on in the file (so far the temperature
properties, `compute_temp_props`; `dp_precip_flux`, when
`dp_params` records a `dp_precip_flux_source`; and the terrain and
data-quality properties, `compute_terrain_props`; and the stored
model winds, `store_model_winds`; the PID properties,
`compute_pid_props`; the echo type properties,
`compute_echo_type_props`; the ZDR and KDP columns,
`compute_zdr_kdp_columns`, with its own clumping; the per-layer
properties, `compute_layer_props`; the histograms,
`compute_histograms`; and the field statistics,
`compute_storm_stats`), and needs only numpy. It does not yet check
the layers' dominant PID columns (`pid_dominant`,
`pid_dominant_frac`, `pid_dominant_group`, added 2026-12-30); they
were checked on a synthetic volume (test log, 2026-12-30).

```
dpcheck/dpcheck.py [-scans first last] ~/data/TitanDP/mdv/radarCart/kftg \
  $TITANDP_PARITY_RUN/storms/20150625.titandp.storms.nc
```

In the histogram check, a value within 1e-5 of an inner bin edge
may land on either side in TitanDP, because Mdvx unpacks the packed
fields with slightly different rounding (seen with KDP at +-0.5 on the
two test days), so such a cell is allowed in either bin.

```
TITANDP_PARITY_EXTRA=$PWD/TitanDP.dp_all_on \
TITANDP_PARITY_RUN=<scratch dir> run_titandp_parity.sh
```

The checks on each day:

1. `compare_titan_titandp.py`:
   - It matches scans by time, and storms within a scan by position,
     or else by nearest volume centroid. The storm count per scan must
     be equal.
   - It compares every value both formats hold: scan rows, storm
     params, gprops, layers, histograms, runs, projected runs, tracking
     params, entries, simple and complex tracks.
   - Tracks are matched by the storms they hold, not by their numbers;
     parent and child links are compared as links between matched
     tracks.
   - Tolerances (plan D5): floats agree within 1e-5 relative or 1e-3
     absolute, whichever is larger; integers exactly.
   - Not compared, and listed in its output: file positions (row
     offsets, scan and storm indexes), values only one format has
     (lightning counts, verification, the union type, the commit
     counters), `max_complex_track_num` (see section 5), and the hail
     metric set v5 did not compute. v5 holds one set in a union, by
     its `gprops_union_type` (the Titan metrics by default, or the
     NEXRAD HDA), and its other set is zero; TitanDP stores both
     (2026-12-26). To check the HDA set, make a baseline with
     `PARITY_V5_EXTRA` holding `hail_detection_mode = NEXRAD_HDA;`
     (section 4) and compare a TitanDP run against it.
   - On a difference it gives the count per variable, the first
     divergent scan, and the first differences.
2. A print diff: `PrintTitanDP -v5 -both -full` against the
   `PrintTitanFiles` dump of the v5 conversion. The expected
   differences are left out: the file time, `max_complex_track_num`,
   and the scan index entry offset of a scan with no track entries
   (fill in the v5 conversion, -1 in TitanDP; case 1 has entries in
   every scan, so this first showed on the full days).

Checking that the script can fail (2026-12-19): copies of the case 1
TitanDP files, each with one change, were all reported, with the
right variable and scan: a volume 2e-5 larger (a change of 5e-6 passed,
as it should), one layer `dbz_max`, one run length, one entry
`history_in_secs`, one entry moved to another simple track (the track
identities and the links around it), and one parent link.

Results (2026-12-19), with the build of commit b5d35fedc plus the
Tstorms2NetCDF fix below:

| Case | Scans | Storms | Simple / complex tracks | Values compared | Result |
|---|---|---|---|---|---|
| 1: 26 Jun 00-01, no restart | 11 | 62 | 27 / 10 | 0.4 M | equal |
| window: 25 Jun 22:00 to 26 Jun 02:00, no restart (2026-12-26) | 45 | 315 | 98 / 36 | 1.4 M | equal |
| 25 Jun, daily restart | 228 | 595 | 167 / 99 | 1.3 M | equal |
| 26 Jun, daily restart (12 overlap scans) | 326 | 967 | 341 / 131 | 3.1 M | equal |

In all four, no value differs at all, not even within the tolerance
(the script counts those too), and every track has the same number as
in v5. The print diffs show only the
expected differences.

The two-day v5 baseline (25 and 26 Jun, daily restart) is saved in
`~/data/TitanDP/titan/v5_days`. To check against it:

```
TITANDP_PARITY_OUT=~/data/TitanDP/titan/v5_days \
PARITY_START="2015 06 25 00 00 00" PARITY_END="2015 06 27 00 00 00" \
PARITY_AUTO_RESTART=1 run_titandp_parity.sh
```

Rerun from scratch on 2026-12-28 (commit c4a6b4a0f, after the file
rename to `YYYYMMDD.titandp.storms.nc` and `.titandp.tracks.nc`): a new
v5 baseline, then the window case, plain and with `TitanDP.dp_all_on`.
Both were equal (1,431,512 values, none differing even within the
tolerance; print diffs only the expected differences),
`compare_tserver.sh` passed every request and the mixed-format checks,
and `dpcheck.py` passed on the dp_all_on storms file.

The two-day case was rerun from scratch on 2026-12-28 as well (same
commit), after all 543 volumes of the two days were regenerated with
RadxCartDP: a new two-day baseline in `v5_days`, then the parity run,
plain and with `TitanDP.dp_all_on`. Both were equal on both days, with
the counts in the table except that the 26th now has 327 scans (one
more volume, at 23:57:22, with no storms); 1,339,631 and 3,077,429
values, none differing even within the tolerance. `dpcheck.py` passed
on both days' dp_all_on storms files, after a fix for values on a
histogram bin edge (below). See the test log
for the details.

Found on the way:

- **Tstorms2NetCDF**, converting more than one file in one run (as
  `run_v5_baseline.sh` does), wrote the second file wrongly: its
  storms started at row 595 (the first file's count) and its first 595
  track entries were fill. A `TitanFile` keeps the counts and offsets
  of the file it last wrote, and does not reset them when it opens
  another. Fixed in `Tstorms2NetCDF` by using a new `TitanFile` for
  each file; the 26th then converts the same in one run as on its own.
  The saved case 1 baseline has one file, so it was not affected.
- **Run time**: TitanDP took 1297 s for the two days, v5 Titan 569 s,
  both debug builds on the same volumes. TitanDP is about 2.3 times
  slower; not yet looked into.

---

## 9. Retracking (M9)

In RETRACK mode TitanDP tracks the storms in existing storms files
again and writes new tracks files (design §4.4), with the tracking
params of its params file; the storms files are only read. Use the
real-time run's params file to reproduce its tracks.

```
# retrack days; writes YYYYMMDD.titandp.tracks.retrack.nc next to the storms files
TitanDP -params TitanDP.params -mode RETRACK -tag retrack \
        -start "2015 06 25 00 00 00" -end "2015 06 26 23 59 59"
# given storms files, into another directory
TitanDP -params TitanDP.params -mode RETRACK -tag test1 \
        -f 20150626.titandp.storms.nc -tracks_dir /tmp/tracks
# no tag: replace YYYYMMDD.titandp.tracks.nc (not while TitanDP writes the day)
TitanDP -params TitanDP.params -mode RETRACK -f 20150626.titandp.storms.nc
```

With `-d` it prints a line per day: scans, storms, tracks and the time
taken. It exits with an error if any day fails.

Tools (in `codebase/apps/titan/src/TitanDP/retrack/`, except `-tile`):

| Tool | What it does |
|---|---|
| `compare_tracks_files.py a.titandp.tracks.nc b.titandp.tracks.nc` | checks that two tracks files are the same: every group, dimension, variable and attribute, values bit for bit (NaN equal to NaN), except `file_time`, `modify_code` (counts the writes) and the `tag` attribute. Exits 0 if the same, 1 if not. |
| `TitanDPTest -tile <storms_file> <nx> <ny> -dir <dir>` | writes a day of nx x ny copies of each scan of a real storms file, side by side on a grid nx x ny times the size, for timing. The copies are far apart, so the storm count per scan grows as over a mosaic while each copy tracks like the real day. The 3D runs are left out (tracking does not read them). |
| `measure_retrack.sh params storms_file work_dir n ...` | tiles the day n x n for each n, retracks it, and prints the storms per scan, the retrack time and the peak memory |

Results (2026-12-19, debug build):

- **Same tracks files.** Retracking the two KFTG days of the parity
  run (25 and 26 Jun, with the daily restart) with that run's params
  file gives tracks files identical to the real-time ones (30 k and
  54 k values).
- **With the model-wind early motion.** Case 1 run with
  `override_early_storm_motion_using_model_winds` on, winds from the
  input volumes (UVEL, VVEL): the retrack, which reads the winds
  again from the volumes, gives the same tracks file. Retracked with
  the override off, the file differs (27 simple and 10 complex tracks,
  as v5, against 28 and 11), so the test does cover the winds.
- **Tiling.** A 1 x 1 tile of the 26th retracks to the real-time
  tracks file exactly; 2 x 2 gives 1360 simple tracks against
  4 x 341 = 1364 (the motion smoothing, 120 km, reaches across the
  tile edges).
- **Time.** The 26th tiled (326 scans):

| Tiles | Storms | Per scan | Retrack (s) | Peak memory (MB) |
|---|---|---|---|---|
| 1 x 1 | 967 | 3.0 | 4.4 | 59 |
| 2 x 2 | 3868 | 11.9 | 4.2 | 64 |
| 4 x 4 | 15472 | 47.5 | 5.3 | 84 |
| 8 x 8 | 61888 | 190 | 23.8 | 181 |
| 16 x 16 | 247552 | 759 | 856 | 710 |

  About 4 s is fixed (reading, writing). Above that, 4 times the
  storms per scan takes about 43 times as long (from 190 to 759 per
  scan), about n^2.7. Stack samples at 8 x 8 put about 70% of the
  time in `umax_wt_bip`, the weighted bipartite matching of all the
  storms of one scan against all of the next, as in v5, and most of
  the rest in the overlap search. Extrapolated to a large mosaic,
  3000 storms per scan, that is about 100 s per scan in this debug
  build: a busy 720-scan day would take about a day to retrack, and
  real-time tracking, which does the same matching each scan, would
  not keep up with a 2-minute interval. At single-radar sizes (up to
  a few hundred storms per scan) a day retracks in seconds to a
  minute. See the plan, M9.

## 10. Server parity: `compare_tserver.sh`

`TitanServer` reads TitanDP files as well as v5 files, and returns
TitanDP data as the same v5 structs
([TitanDP_v5_server_design.md](TitanDP_v5_server_design.md)). So
Rview, TimeHist and the other `DsTitan` clients show TitanDP output
with no change: point `titan_server_url` at TitanDP's
`storm_data_dir`, as a path or as `titanp:://host::dir` through
`DsTitanServer`. Rebuild the clients with the library: `TitanServer`'s
layout changed, and an old binary with the new `libtitan.so` crashes.

`compare_tserver.sh` checks this on a finished parity run over the
default window (section 8), with its v5 baseline (`v5_window`); its
requests were chosen for that window on 2026-12-26 (before, for the
two test days). It runs `PrintTitanServer` on both storms dirs for 18
requests: every read mode (latest, latest time, closest, first
before, next, previous, interval), every track set (all at time, all
in file, single track, current entries), with and without layers,
histograms, runs and projected runs, at the busiest scan, across
midnight inside the one day file, after the end of the data, and
three that must fail. Then:

1. **v5 against TitanDP:** the outputs must agree, apart from the
   paths and the entry offsets (TitanDP gives row indexes); a failing
   request must fail for both with an error, not a crash.
2. **Remote:** each TitanDP request again through a `DsTitanServer`
   the script starts on a local port (`TITANDP_TSERVER_PORT`, default
   15446) and stops; the output must be the same as the local read,
   compressed or not.
3. **Mixed formats:** a scratch dir with v5 files for one day and
   TitanDP files for the next (the window's TitanDP pair linked under
   the next day's name), then both for one day; each read must fail,
   naming the files.
4. **v5 unchanged** (optional): with `TITANDP_TSERVER_REF_BIN` (and
   `TITANDP_TSERVER_REF_LIB`, its libraries) set to an older
   `PrintTitanServer`, the v5 outputs must be byte for byte the same.
   The two single-track error requests are skipped: their output
   changed with the fix of 2026-12-21.

```
TITANDP_PARITY_RUN=<parity run dir> \
  codebase/apps/titan/src/TitanDP/parity/compare_tserver.sh     # -l: local only
```

It writes the outputs to `<parity run dir>/tserver` and takes about
10 s. Exits 0 if every check passes.

Results (2026-12-20, debug build): all 17 requests of that date (`fail_not_complex`
was added on 2026-12-21) agree, locally
and remotely; the mixed-format reads fail as they should; v5 serving
is unchanged against the build of 2026-12-16. Found on the way:

- v5 serving crashed (segmentation fault) when asked for a single
  track that does not exist; TitanDP serving reported an error.
  Fixed 2026-12-21: v5 serving now reports an error too (request
  `fail_bad_track`); a simple track number that is not a complex
  track also fails cleanly (`fail_not_complex`).
- Through `DsTitanServer`, a latest-time request returns an empty
  `dirInUse`, for v5 files too; the remote check leaves it out.
- Times for the display requests are in the design doc, §6.

## 11. Still to come

- Restart tests on live NEXRAD ingest.
- `dpcheck.py` checks of the layers' dominant PID columns (section 8).
