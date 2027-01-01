# TitanDP - NetCDF output: implementation plan

Draft, 2026-12-16. Status (2026-12-30): Phase 1, M0 to M10, done by
2026-12-20, and merged into master on 2026-12-21 (pull request #155).
This page is kept as the record of Phase 1; the work after it is
planned in [TitanDP_plan.md](TitanDP_plan.md). This plan implements
[TitanDP_netcdf_io_design.md](./TitanDP_netcdf_io_design.md) (the
"design", draft of 2026-12-07/08). Section numbers written §N refer to
the design; sections of this plan are written "Part N".

Starting point, checked on 2026-12-16 at commit `b330c82a9`
(branch `titandp-devel`):

- `codebase/apps/titan/src/TitanDP` is a copy of the Titan app
  (about 16k lines of `.cc`), with the parameter changes from
  `b330c82a9` (single `dbz_field_name`, new `zdr/kdp/pid/qpe_field_name`,
  column-max dBZ and the in-place convection finder removed,
  `use_dual_threshold` now defaults to TRUE).
- It builds in `build/debug` (`cmake --build build/debug --target TitanDP`).
- It writes v5 storm and track files through `TitanStormFile` and
  `TitanTrackFile`, in part through `friend class` access
  (`TitanStormFile.hh:297-303`, `TitanTrackFile.hh:330-334`). Those
  friends name global classes (`StormTrack`, `TrTrack`, `Area`, `Props`,
  ...) that the copied app classes happen to share.
- No TitanDP code exists yet in `libs/titan`.
- The CMake build is live (since 2026-12-14). There are no unit tests
  in the CMake build: `codebase/CMakeLists.txt` calls
  `enable_testing()`, but no target calls `add_test()`.

This block records the state when the plan was written. Since then
M0-M3 have added the TitanDP library code in `libs/titan` and the
`TitanDPTest` app; the status note under each milestone (Part 4) gives
the current state.

---

## Part 1. Review of the design

The design is sound. The main choices hold up against the code:

- **Tables in memory, columnar NetCDF IO, field tables.** These fix the
  real problems found in `TitanFile` (§2.1, §2.2). I checked them:
  `TitanFile::writeStormAux()` does call `putVal` once per run per
  variable (`TitanFile.cc:3134-3143`), and gprops offsets are created
  as `nc_INT` (`TitanFile.cc:966-994`).
- **Splitting the storms file (append in place) from the tracks file
  (rewrite whole).** This fits how Titan changes its data (§4.1), and
  it keeps the large data append-only.
- **The tracks file is derived, and restart works by retracking.**
  This removes the state file and the "reload tracks" code path, and
  it is what makes retracking (TitanDP's RETRACK mode) cheap.
- **Ncxx already provides what the serializer needs:**
  `putVal/getVal(start, count, ptr)`, `setChunking`, `setCompression`,
  `setFill`, `nc_INT64`, groups and `NcxxFile::sync()`. No library work
  is needed.

The following points need a change or a decision before coding.
R1 blocks compilation; the others change the design or its scope.

### R1. Namespace `TitanDP` clashes with the app's class `TitanDP` (blocking)

`apps/titan/src/TitanDP/TitanDP.hh:48` declares a global
`class TitanDP`, the app's driver class. A `namespace TitanDP` in the
library (§3.0) is a different entity with the same name in the same
scope, so any app source that includes both `TitanDP.hh` and a
`<titan/dp/...>` header fails to compile.

**Recommendation:** name the namespace `titan_dp` (lower case). Lower
case can never collide with LROSE class names, which are CamelCase and
often named after the app (`TitanDP`, `PrintTitanDP`,
`TitanDPRetrack`, ...). The other fix, renaming the app class, works
too, but leaves the trap open for the next app.
The design's `TitanDP::Dataset` becomes `titan_dp::Dataset`.

### R2. Build text in §3.0 is out of date

§3.0 says the standard build is the legacy Makefiles and that apps are
registered "once `cmake-legacy-makefiles` is merged". That merge is
done (2026-12-14). What to do now, following `CLAUDE.md`:

- Add the new library sources to the explicit `SRCS` list in
  `codebase/libs/titan/src/CMakeLists.txt`, **and** to
  `codebase/libs/titan/src/Makefile.legacy`. Note that changing the
  `SRCS` list is technically an edit to an existing file, which §3.0
  allows ("apart from adding the new directories to the library build").
- Register new apps with `lrose_add_app()` in
  `codebase/apps/titan/src/CMakeLists.txt` and in that directory's
  `Makefile.legacy` `SUB_DIRS`.
- **Existing gap:** `TitanDP` is listed in the CMake manifest but not in
  `codebase/apps/titan/src/Makefile.legacy`, so the legacy build skips
  it. Fix in M0.
- C++17 is the CMake standard for all targets; no per-target setting is
  needed.

Note, 2026-12-22: the legacy build is no longer maintained, and the
`Makefile.legacy` files were moved to `deprecated/build/legacy_makefiles`
(`dd56e2555`). Only the `CMakeLists.txt` files are changed now; the
legacy-build steps and checks in this page are a record of Phase 1.

### R3. The entry linked-list offsets are described three ways

- §4.1 says TitanDP drops the v5 "next" pointers.
- §4.4 (in-place table) says to patch `next_entry_offset`.
- §5 says the track entry variables "stay as documented" in
  TitanData.pdf, which includes `prev/this/next/next_scan_entry_offset`.

**Recommendation:** these four values are **not held in the in-memory
model**. Tracks keep a `std::vector<int64_t>` of their entry rows. The
serializer derives the offsets at write time, so the file still matches
TitanData.pdf, and the tolerant reader ignores them and rebuilds the
lists from `simple_track_num` and scan order. This keeps §5's promise
of an unchanged structure and gives the algorithm code no linked lists
to maintain. Update §4.1 to say "not stored in memory; written as
derived values".

### R4. HDF5 file locking can also block the *writer*

§2.5 covers readers that fail while the writer has the file open. The
reverse case also matters. With HDF5 ≥ 1.10, a reader that keeps the
storms file open holds a lock, and TitanDP's next open for writing
fails. Python is the common case: xarray caches open file handles, so
a notebook that has opened today's storms file can stall real-time
TitanDP indefinitely.

**Plan:** a spike in Phase 1a (M3, test T6) before the storms writer is
final:

1. Confirm the behaviour with the HDF5 and netCDF versions used on the
   target systems.
2. Writer policy: retry the open with backoff for a bounded time (for
   example 25% of the scan interval). If that fails, log an error and
   carry on. Unwritten scans stay in memory and are appended at the
   next successful open, because the commit counts make a late append
   safe.
3. Document for readers: open, read, close. Don't hold the live file
   open. Python helpers should set `cache=False` or use
   `netCDF4.Dataset` in a `with` block.
4. If the spike shows this can't be made reliable, the fallback is to
   write the storms data as one small file per scan (temp + rename) and
   have `TitanDPFinalize` build the day file. This is a fallback only;
   the in-memory model and serializer API don't change.

### R5. Don't keep a whole day of detail tables in memory

§3.1 describes all tables as in-memory vectors. For gprops, scans and
tracks that is fine. For `runs`, `proj_runs`, `layers` and `hist` on a
large-mosaic day (§4.4 estimates about 2.2M storms/day), that could
mean several GB.

What tracking actually needs, checked in the copied code:

- `TrForecast::_regression_forecast` reads `layers` and `hist` only for
  storms in the **current** scan (`TrForecast.cc:682-713`).
- `TrStorm` reads `proj_runs` for overlaps, for the **current and
  previous** scans (`TrStorm.cc:158`).
- Everything else uses gprops, scan headers and the track state.

**Recommendation:** the `Dataset` keeps whole-day `scans` and `gprops`
plus the track tables. It keeps the detail tables only for a window of
recent scans, by default the current one and the previous one. Detail rows
leave memory once they are committed to the storms file and are no
longer in the window. The navigation API (`layers(stormIndex)`,
`runs(stormIndex)`) stays the same, and it asserts if a caller reaches
outside the window. Retracking and `PrintTitanDP` load the
detail tables per scan from the file through the same API.

### R6. Retracking must see exactly what real-time tracking saw

§4.4 requires retracking to reproduce the real-time tracks file
exactly. In v5 this was automatic, because tracking always re-read
storm properties from the file. In TitanDP real-time tracking reads
from memory, so two rules are needed:

- Row structs use **the same types as the file** (`float` where the
  file has `float`). No `double` members that are rounded only on
  write.
- Real-time tracking reads the rows that the serializer writes, after
  any value conversion. Any computed quantity that tracking uses must
  be a stored column. The model winds for early motion (§3.6) are an
  exception for now: tracking reads them from the input or model data,
  so retracking is exact only while that data is unchanged. Storing
  them per storm removes the exception (done 2026-12-26 in stage 2,
  storm properties S3b: `dp_model_u_mean`, `dp_model_v_mean`).

The retrack test (M9) checks this: it compares the files and must find
them identical, not just equal within a tolerance.

### R7. A stronger check for missing field-table rows

§3.2 proposes comparing `sizeof(Row)` with the sum of the field sizes,
"allowing for any padding". With padding allowed, a missing 4-byte
field can hide inside the padding. Recommendation:

- Order row members so that structs have no padding
  (`int64_t`/`double` first, then 4-byte types, then arrays), and
  `static_assert(sizeof(Row) == expected)` in the test, so adding a
  member forces an edit next to the field table.
- In addition, a byte-coverage test: fill a row with `0xAB` bytes, set
  every field to zero through the field table, and fail if any byte is
  still `0xAB`. With padding-free structs this is exact.

### R8. Unit tests need a home

There is no CTest setup, and adding one is a build-system change. To
avoid it, the tests are a small program, `TitanDPTest`, registered like
any app and run by hand or from a script. It returns non-zero on
failure. Adding CTest later is a separate decision, recorded in
`docs/cmake/` if taken.

### R9. Restart and real-time notification touch more code than §4.4 lists

Replacing restart by retracking also removes or ports:

- `StormTrack::_saveCurrentState`, `_readPrevState`,
  `_removeCurrentStateFile` and the state file itself.
- `StormIdent`'s truncation on restart (`TruncateHeaderFile`,
  `TruncateDataFile`). These become "set committed counts back" (§4.3).
- `DataTimes.cc`, which opens the storm file header to find the restart
  time.
- `StormIdent.cc:971` writes `_latest_data_info` (LdataInfo) after each
  scan. Downstream real-time tools trigger on it. Keep it, and write it
  only after **both** files are committed, so a triggered reader always
  finds a consistent pair.

### R10. Feature list: partly decided already

`b330c82a9` already drops column-max dBZ, the in-place convection
finder and field numbers from the params. The remaining open items in
§6.1 still need decisions (Part 2). The field-tracker override was
replaced on 2026-12-18 by an override from model winds (§3.6, and
"Model data" in Part 4), which is kept.

### R11. Smaller points

- **Grid and projection.** The storms file needs the grid (projection,
  origin, dx/dy/dz, nx/ny/nz) to resolve `UNITS_HORIZ` and to interpret
  runs. Define a plain `titan_dp::Grid` struct in the model, set from
  the input `Mdvx` projection by the app. Don't use `titan_grid_t`
  (in `rapformats`), so the model stays free of C layout structs.
- **`int64_t` with Ncxx.** On LP64 (Linux, macOS) `int64_t` is `long`.
  Ncxx has `long` overloads, but define the variables explicitly as
  `nc_INT64` and convert through `long long` in one helper, so the type
  in the file never depends on the platform.
- **Commit-title mismatch.** The design's latest commit (`f0a9c7121`)
  is titled "favor in-place file updates", while the text makes
  rewrite-whole the first tracks writer and in-place an option. This
  plan follows the text.

---

## Part 2. Decisions needed (Phase 0)

Each item gives a recommended default, so work can start if the
default is accepted.

| # | Decision | Recommended default | Needed by |
|---|---|---|---|
| D1 | Namespace name (R1) | `titan_dp` (**confirmed** 2026-12-16 as `titandp`; changed to `titan_dp` 2026-12-17) | M1 |
| D2 | Entry offsets (R3) | derived on write, not stored in memory (**confirmed** 2026-12-16) | M1 |
| D3 | Detail-table window (R5) | current + previous scan in memory (**confirmed** 2026-12-16) | M1 |
| D4 | Remaining keep/drop list (§6.1) | **Keep** for Phase 1: realtime/archive/restart modes, velocity props, Z remap, tops threshold, convectivity threshold, dual threshold, range/second-trip checks, precip modes and Z-R, freezing level and hail metrics from model temperature (replaced `Sounding`, 2026-12-18; off for parity), store runs, forecast types, smoothing, speed-change limits, model-wind early-motion override (replaced the field-tracker override, 2026-12-18; off for parity). **Drop:** lightning-count fields (not computed by Titan). **Later:** verification files, MDV output, `create_dual_threshold_files` (debug output) | M6 |
| D5 | Parity tolerances (§6.2) | float props: relative 1e-5 or absolute 1e-3 in the property's units, whichever is larger; integer props and counts: exact; storm count per scan: exact | M8 |
| D6 | Test days | 4 or 5 days with the cases listed in §6 Phase 1b item 3, at least one with a mid-day restart. Pick from existing Titan test data (**decided** 2026-12-19: case 1 plus the full KFTG days 2015-06-25 and 2015-06-26, with the daily restart; more days, e.g. a mid-day restart and range-limited storms, can be added later) | M0 |
| D7 | Writer lock policy (R4) | bounded retry, then carry over to the next scan (**done** in M2, 2026-12-17, after T6: readers retry too) | M2 (after T6) |
| D8 | File names | `YYYYMMDD.titandp.storms.nc`, `YYYYMMDD.titandp.tracks.nc`, `YYYYMMDD.titandp.tracks.<tag>.nc` from retracking (TitanDP RETRACK mode, `-tag`), under `storm_data_dir`. The `titandp` was added on 2026-12-28 (user), to make the format plain; files written before then are `YYYYMMDD.storms.nc` and `YYYYMMDD.tracks.nc` | M2 |

The open decisions in §7 (single vs split final files, raising the
parent/child limit, steering wind, checkpointing, consumers) are not
needed for Phase 1.

Note, 2026-12-30, on D4: lightning comes back in stage 2 as compiled
`dp_ltg_*` columns (storm properties S1); computing them (S7) is
deferred. `TitanServer` serves `dp_ltg_count` as v5's `ltg_count`.

---

## Part 3. Code layout

Library (new, inside `libs/titan`):

```
codebase/libs/titan/src/TitanDP/
  model/     Constants.cc, Grid.cc, Rows.cc, Dataset.cc, TrackSet.cc
  schema/    Fields.cc (field tables), ExtColumns.cc
  io/        NcSchemaIo.cc (generic define/write/read by field table),
             StormsFileWriter.cc, StormsFileReader.cc,
             TracksFileWriter.cc, TracksFileReader.cc, CommitInfo.cc,
             PairReader.cc (M4)
  check_includes.sh
codebase/libs/titan/src/include/titan/dp/
  Constants.hh  Span.hh  Grid.hh  Rows.hh  Fields.hh  ExtColumns.hh
  Dataset.hh  TrackSet.hh  StormsFile.hh  TracksFile.hh  CommitInfo.hh
  PairReader.hh (M4)
```

As built (2026-12-30): `model/` holds `Dataset.cc`, `ExtColumns.cc`,
`TrackSet.cc` and `DpParams.cc` (the `dp_params` group, stage 2), and
`schema/` only `Fields.cc` (M1 status); `check_includes.sh` is in
`src/TitanDP/`; `DpParams.hh` was added to the headers.

Apps:

```
codebase/apps/titan/src/TitanDP/          existing; ported in M6-M7
codebase/apps/titan/src/PrintTitanDP/     M4
codebase/apps/titan/src/TitanDPTest/      M3, unit tests (R8)
codebase/apps/titan/src/TitanDPFinalize/  later (§4.7)
```

App style (user's direction, 2026-12-17). New apps that are not small
test apps (`PrintTitanDP`, `TitanDPFinalize`) follow
the pattern of the existing LROSE apps, e.g. `apps/Radx/src/RadxCartDP`:

- `Main.cc` only creates the principal class
  (`new PrintTitanDP(argc, argv)`), checks `OK`, sets the signal
  handlers (`SIGINT`, `SIGHUP`, `SIGTERM` to `tidy_and_exit`, `SIGPIPE`
  ignored) and `set_new_handler(out_of_store)`, calls `Run()` and exits
  via `tidy_and_exit()`.
- The principal class (`PrintTitanDP.hh/.cc`) has a public `bool OK`
  and `int Run()`. Its constructor sets `_progName`, calls
  `ucopyright()`, then `_args.parse(argc, argv, _progName)`, then
  `_params.loadFromArgs(argc, argv, _args.override.list, &_paramsPath)`,
  then checks the params, setting `OK = false` on any error.
- `Args.hh/.cc`: an `Args` class with `parse()`, `_usage()`, a
  `tdrp_override_t override` and `tdrpDebug`. Command-line options
  (`-d`/`-debug`, `-v`/`-verbose`, `-f`, `-start`/`-end`, ...) mostly
  become TDRP overrides via `TDRP_add_override()`.
- TDRP params from `paramdef.<App>` (`Params.hh/.cc` generated).

`TitanDPTest` is exempt: it is a small test driver with its own
option handling and no params file.

Scripts (for parity, M8), with the baseline tooling:

```
codebase/apps/titan/src/TitanDP/parity/compare_titan_titandp.py
codebase/apps/titan/src/TitanDP/parity/run_titandp_parity.sh
```

and for retracking (M9):

```
codebase/apps/titan/src/TitanDP/retrack/compare_tracks_files.py
codebase/apps/titan/src/TitanDP/retrack/measure_retrack.sh
```

Contents of the main headers:

- `Constants.hh`: `kNPolySides = 72`, `kMaxParentsDefault = 8`,
  `kMaxChildrenDefault = 8`, `kMaxForecastWeights = 10`,
  `kMissingFloat`, `kDataModelVersion`. No macros.
- `Rows.hh`: plain row structs `ScanRow`, `GpropsRow`, `LayerRow`,
  `HistRow`, `RunRow`, `EntryRow`, `SimpleTrackRow`, `ComplexTrackRow`,
  `FcastProps`. Members and names copied from `TitanData` (which uses
  the v5 names), so the ported algorithm code changes as little as
  possible. Hail metrics are plain members, not a union. Ordered for no
  padding (R7).
- `Fields.hh`: one `inline const std::vector<Field<Row>>` per row type
  (§3.2), plus the generic `visitFields()` helpers.
- `Dataset.hh`: the day's storms data (scans, gprops, windowed details,
  extension columns), the grid, the identification params, and the
  navigation API from §3.1.
- `TrackSet.hh`: entries, simple and complex tracks, ragged
  parents/children with `addLink()` (§5.1), `complexTrackNums()`,
  `simplesForComplex()`, `stormsForSimple()`, and the tracking params
  used.
- `StormsFile.hh` / `TracksFile.hh`: writer and reader classes. Writers
  take a `Dataset` / `TrackSet`; readers fill them. Each file has one
  writer and one reader class.

---

## Part 4. Milestones

Each milestone ends with a build, its tests passing, and a commit. M1
to M5 change no app code, so Titan and TitanDP keep working throughout.

### M0. Preparation (small)

1. Confirm D1-D3 (already written into the design doc with the
   recommended defaults, Part 6; confirmed 2026-12-16) and settle D6.
2. Add `TitanDP` to `codebase/apps/titan/src/Makefile.legacy`
   (R2 gap).
3. Pick the test days (D6). Run v5 Titan on them, with the feature
   settings TitanDP will support (column-max dBZ, convection finder and
   field-tracker override off). Keep the PrintTitanFiles dumps and the
   Tstorms2NetCDF output as the parity baseline.

**Status, 2026-12-16:**

- Item 2 done. `TitanDP/Makefile.legacy` was also fixed: it still had
  `TARGET_FILE = Titan` (a legacy build would have installed a second
  `Titan` over the real one) and listed the deleted `ConvectionFinder`
  sources. Checked with `make -n`.
- Item 3 done for the first test case. The baseline tooling is in
  `codebase/apps/titan/src/TitanDP/parity/`:
  - `Titan.parity`: partial v5 Titan params, which set explicitly every
    param that TitanDP drops or defaults differently
    (`use_dual_threshold = TRUE`).
  - `Tstorms2NetCDF.parity`: the converter params.
  - `run_v5_baseline.sh`: runs Titan, PrintTitanFiles (`-full`) and
    Tstorms2NetCDF. It writes to `$TITANDP_PARITY_OUT` (default
    `~/data/TitanDP/titan/v5`), and deletes only a directory it made.
- **Case 1: KFTG, 2015-06-26 00:03-00:58 UTC**, input
  `~/data/TitanDP/mdv/radarCart/kftg`. 11 scans, 62 storms, 27 simple
  tracks, 10 complex tracks, 4 splits and 6 merges. Runs in about 15 s. Two runs give
  identical dumps apart from the file creation time. Not enough on its
  own for D6: it is one hour, with no restart and no range-limited
  storms.
- **Model U/V added, 2026-12-16.** The 00:03-00:52 volumes were
  regenerated with RadxCartDP (`lrose-titan/projects/TitanDP`,
  `params/RadxCartDP.kftg`, `model_fields` UVEL/VVEL/WVEL set to
  `do_write = TRUE`), from the RUC files in `mdv/ruc`. They now have
  `UVEL`, `VVEL` and `WVEL` (m/s) on the full grid, with no missing
  values. The v5 baseline was regenerated from them and is identical to
  the first one apart from file creation times, as expected, since DBZ
  is unchanged. The 00:58 volume, left over from an older processing
  run, was at first excluded. After a further RadxCartDP rerun with a
  later end time it matches the other volumes, and the baseline now
  runs to 01:00 and includes it. The first 10 scans are unchanged by
  that rerun.
- Findings that affect later milestones:
  - The default `qpe_field_name = "QPE"` matches no field; the volumes
    have `QPE_HYBRID` and `QPE_ZR`.
- D1-D3 confirmed 2026-12-16 (namespace `titan_dp`; entry offsets
  derived on write; detail tables for the current and previous scans).
- D6 decided 2026-12-19: case 1 plus the full KFTG days 25 and 26 Jun
  2015 (see M8). Case 1 has model U/V, and was used to check the
  model-wind early motion (2026-12-18, §3.6).

### M1. Model and schema

1. `Constants`, `Span`, `Grid`, row structs, field tables (with units
   tokens such as `UNITS_HORIZ`), extension columns (§3.3).
2. `Dataset` with the windowed detail tables (R5), navigation API, and
   `beginScan()` / `addStorm()` / `endScan()` for identification to
   fill a scan.
3. `TrackSet` with `addLink()`, entry lists per simple track (R3), and
   complex-track bookkeeping (`complex_track_nums`,
   `simples_per_complex`), as sparse `n_simple`-sized arrays to match
   TitanData.
4. Library build: add the sources to `libs/titan/src/CMakeLists.txt`
   and `Makefile.legacy`.
5. `check_includes.sh` (§3.0 guardrail), run by `TitanDPTest`: fails
   if any file under `src/TitanDP/` or `include/titan/dp/` includes a
   `<titan/...>` header outside `<titan/dp/...>`, or defines an
   unprefixed macro.

Done when: the library builds in `build/debug` and in the legacy build,
and `nm` shows no new global symbols outside `titan_dp::`.

**Status, 2026-12-16: done.**

- Headers in `libs/titan/src/include/titan/dp/`: `Constants.hh`,
  `Span.hh`, `Grid.hh`, `Rows.hh`, `Fields.hh`, `ExtColumns.hh`,
  `Dataset.hh`, `TrackSet.hh`. Sources in `libs/titan/src/TitanDP/`:
  `model/Dataset.cc`, `model/ExtColumns.cc`, `model/TrackSet.cc`,
  `schema/Fields.cc`, and `check_includes.sh`. Added to the `SRCS` of
  `libs/titan/src/CMakeLists.txt`, and to the legacy build as the
  `TitanDP/model` and `TitanDP/schema` subdirectories, each with its
  own `Makefile.legacy`.
- Checked: builds in `build/debug` with no warnings; the legacy rules
  build and archive the new objects (in a scratch copy, `-O2 -Wall`, no
  warnings), and the top-level legacy recursion reaches both
  directories; all strong symbols of the new objects are in
  `titan_dp::`; Titan, TitanDP, PrintTitanFiles and Tstorms2NetCDF
  still build, and the v5 baseline is unchanged. (Correction,
  2026-12-17: that baseline run loaded the installed `~/lrose/lib`
  libraries, because `LD_LIBRARY_PATH` overrides the apps' RUNPATH. No
  v5 code changed in M1, so the baseline stands; `run_v5_baseline.sh`
  now loads the build tree's libraries.) A throwaway smoke test
  (not checked in; M3 turns it into `TitanDPTest`) compiled the
  field-walking templates, checked byte coverage of every row type,
  the detail window, the §5.1 link example and complex-track merges,
  with v5 headers included in the same file.
- Changes from the plan as written:
  - Field tables are functions (`gpropsFields()`), not `inline`
    variables; small embedded structs (`Grid`, `FcastProps`,
    `Contingency`) have their own tables, included with a name prefix
    (design doc §3.2).
  - Rows may have tail padding (less than their alignment), not none:
    some have an odd number of 4-byte members. No row has padding
    between members, which is what the coverage check needs.
  - v5 `track.h` defines `FORECAST_BY_TREND` etc. as macros, which
    broke the TitanDP enum of the same names when both headers were
    included. The enumerators are now `kForecastByTrend` etc. (and
    `kPrecipFromColumnMax` etc.), and `check_includes.sh` now also
    fails on any TitanDP identifier that a v5 header defines as a
    macro.
  - `Grid` is not set from `Mdvx::coord_t` in the library; the app
    does that in M6, so the model does not depend on Mdv.
  - Left out until needed: tracks-file-level verification results
    (verification is deferred, D4), lightning fields (dropped), and
    model U/V gprops columns (later, §3.6). Extension columns exist for gprops
    only; layers get them with the per-field layer work (Phase 2).
- Sizes: a track entry is 112 bytes (the design estimated about 150),
  a gprops row 568 bytes.

### M2. Serializer and the two writers

1. `NcSchemaIo`: from a field table, define variables (type, dims,
   `units`, `long_name`, `_FillValue`, chunking, deflate), write a whole
   column with one `putVal(start, count, ptr)`, read a column, and print
   a row. Explicit NetCDF types per field (R11).
2. Tolerant reader (§3.4): missing variable means missing value; an
   unknown variable is loaded as an extension column.
3. **Storms file writer** (§4.3): create on the first scan of the day,
   with unlimited row dims and explicit chunk sizes; append one scan per
   call; commit protocol (`write_in_progress`, `n_scans_committed`,
   `modify_code`, `sum_*` counts); restart = set the counts back. Global
   attributes: `titan_data_model_version`, `file_state = live`, `day`,
   `start_time`, the identification params, the grid. CF
   `sample_dimension` on count variables.
4. **Tracks file writer** (§4.4): write the whole `TrackSet` to
   `name.tmp`, then `rename()`. Ragged arrays written compact; entry
   offsets derived (R3); the storms file's `n_scans_committed` and
   `modify_code` recorded (§4.5); tracking params recorded as
   attributes.
5. Readers for both files, honouring committed counts, and using stored
   offsets and counts rather than assuming compact arrays.
6. Writer lock policy (D7), after the T6 spike.

**Status, 2026-12-17: done, tested on the one-hour KFTG case.** Day
boundaries and restarts on real data wait for the NEXRAD ingest (D6).

- Public headers in `include/titan/dp/`: `CommitInfo.hh`
  (`CommitInfo`, `readCommitInfo()`, `dayString()`), `StormsFile.hh`
  (`stormsFilePath()`, `StormsFileWriter`, `StormsFileReader`) and
  `TracksFile.hh` (`tracksFilePath()`, `TracksFileWriter`,
  `TracksFileReader`). Sources in `src/TitanDP/io/`: `NcSchemaIo.cc`,
  `CommitInfo.cc`, the two writers and the two readers, plus two
  private headers: `NcSchemaIo.hh` (the generic field-table IO) and
  `FileLayout.hh` (group, dimension and scalar names, chunk sizes, file
  attributes). Built by CMake `SRCS` and by `TitanDP/io/Makefile.legacy`.
- Model additions: `Dataset::addScan()` adds a scan read from a file
  (counts kept, offsets set compact, details loaded later with
  `setScanDetails()`); `TrackSet::setLinks()` loads all parent and
  child lists at once, checking that the two sides agree, so the
  reader keeps their order exactly.
- File layout, as TitanData.pdf (groups nested: `storms/gprops`,
  `tracks/simple`, ...), plus:
  - storms file root: `n_scans_committed`, `write_in_progress`,
    `modify_code` (a counter, +1 per commit), `file_time`,
    `start_time`, `end_time`, `n_scans`, `sum_*` (all int64);
  - tracks file root: the same commit scalars, `file_time`,
    `storms_n_scans_committed`, `storms_modify_code`; `tracks` group
    scalars `n_simple_tracks`, `n_complex_tracks`, `n_entries`,
    `last_scan_num`;
  - global attributes `Conventions`, `titan_data_model_version`,
    `file_type` (`storms` or `tracks`), `file_state = live`, `day`,
    `source`, and `tag` for retracked tracks files;
  - ragged `parents`/`children` (§5.1) and `simples_per_complex`, with
    `sample_dimension`; derived int64 entry links and
    `first_entry_offset`, -1 for none;
  - row dimensions unlimited, chunked (scans 256, storms 1024,
    layers/hist 8192, runs 64k, tracks 1024, entries 4096 rows),
    deflate 4, shuffle for runs.
- Lock spike (T6), HDF5 1.12.1 and netCDF 4.8.1 (file locking
  "best-effort"): while a reader holds the file open, the writer's
  `nc_open(NC_WRITE)` fails with `NC_EHDFERR`, and while the writer
  holds it, a reader's open fails the same way. Other readers are not
  blocked. `HDF5_USE_FILE_LOCKING=FALSE` removes the lock, but is not
  used. Policy (D7): both writer and reader retry the open with
  backoff (50 ms doubling to 2 s) for a bounded time (default 30 s,
  `Options::lockWaitSecs`). If the writer gives up, `append()` returns
  -1 with `lastFailureWasLock()`; the scans stay uncommitted in the
  `Dataset`, keeping their details, and the next `append()` writes
  them all.
- Test (scratch program, not checked in; M3 makes it part of
  `TitanDPTest`):
  1. Read the Tstorms2NetCDF file of the v5 baseline (TitanData
     layout) into a `Dataset` and `TrackSet`: 11 scans, 62 storms,
     97227 runs, 27 simple and 10 complex tracks, 19 links.
  2. Replay it scan by scan, as identification will, appending each
     scan to a storms file with a 2-scan detail window; add a `zdr_mean`
     extension column; write the tracks file (twice, to test the
     rename over an existing file).
  3. Read both back and compare every field of every row, all detail
     rows, extension columns, links and complex lists: no differences.
  4. Restart: read with the window, truncate to 8 scans, append scan 8
     (a reader then sees 9 scans), then 9 and 10: identical again;
     `modify_code` 13.
  5. Locks: a child process holding the file makes `append()` fail
     after 0.5 s and keep the details; it succeeds once released. A
     reader waits out a writer holding the file.
  6. The derived `prev`/`next`/`next_scan_entry_offset` and
     `first_entry_offset` give the same links as the v5 byte offsets in
     the Tstorms2NetCDF file.
- Sizes for the hour: storms file 0.96 MB (the TitanFile file, storms
  and tracks together, is 1.1 MB). The tracks file is 0.32 MB, nearly
  all fixed HDF5 overhead per variable and chunk; M5 measures it at
  full-day sizes.
- Changes from the plan as written:
  - The netCDF C API is used directly instead of Ncxx: typed
    start/count calls for every model type, per-variable chunking and
    deflate, and plain status codes, so a locked file can be told
    apart and retried. Errors inside the serializer are exceptions;
    the public classes return 0/-1 with `errStr()`.
  - Identification and tracking params are scalars in the `storms`
    and `tracks` groups, as in TitanData, not global attributes.
  - "Print a row" is left to `PrintTitanDP` (M4), using
    `visitFields()`.
  - `TitanFile` writes every group at the root, although TitanData.pdf
    (and `TitanFile::_setUpGroups()`) nest them: `TitanFile::_getGroup()`
    ignores its `parent` argument. TitanDP files nest the groups as the
    PDF does; the readers also accept the flat layout. Fixed in
    `TitanFile` on 2026-12-17: new files nest the groups, and existing
    flat files still read (a group missing from its parent is taken
    from the root). PrintTitanFiles output is the same for both, and
    a v5 baseline run with the fix is unchanged.
  - The readers read a TitanData-layout file (int32 offsets, fixed
    `parent[8]`/`child[8]`, no commit scalars). Its `ltg_count` gprops
    variable, which TitanDP dropped (§6.1), loads as an extension
    column, as the tolerant reader should.
  - Left for later milestones: T4 (interrupted write) and T5
    (non-compact file) as unit tests (done in M3), and a helper for the
    §4.5 reader pairing (use scans up to the smaller
    `n_scans_committed` of the two files), moved to M4.

### M3. `TitanDPTest`

| Test | What it checks |
|---|---|
| T1 round trip | synthetic `Dataset` + `TrackSet` (a few scans, a split and a merge as in the §5.1 example), written and read back equal, including extension columns |
| T2 tolerant reader | delete one variable and add one unknown variable to a written file (with the netCDF API); read gives missing values and an extension column; a read-modify-write keeps the unknown column |
| T3 field coverage | `static_assert` sizes and the `0xAB` byte-coverage test for every row type (R7) |
| T4 interrupted write | abort the storms writer between its steps 1-3 (§4.3), then reopen: the reader sees exactly the last committed scan; the next append overwrites the stale rows |
| T5 non-compact arrays | hand-build a file whose dims are longer than the committed data and whose ragged lists have gaps; readers return the right rows |
| T6 lock spike (R4) | a reader process holding the storms file open while the writer appends; record the behaviour, set the policy (D7) |
| T7 include check | runs `check_includes.sh` |

**Status, 2026-12-17: done.**

- `codebase/apps/titan/src/TitanDPTest/`: `Main.cc` (options, test
  runner, T7), `TestModel.cc` (T0, T3), `TestIo.cc` (T1, T2, T4-T6,
  R1), `TestSupport.cc/.hh` (checks, row filling and comparison through
  the field tables, the synthetic day, netCDF editing helpers),
  `Tests.hh`. Listed in `apps/titan/src/CMakeLists.txt` with
  `lrose_add_app()`, and in the legacy `SUB_DIRS`. No TDRP params.
- Run: `TitanDPTest [-v] [-keep] [-dir d] [-src checkout]
  [-titan_nc file] [T0 ... R1]`. It works in a fresh directory under
  `$TMPDIR` (removed after a clean run, kept after a failure), and exits
  non-zero if any check fails. All tests take about 8 s, most of it the
  waits in T6. As for the parity script, run it with the build tree's
  libraries first in `LD_LIBRARY_PATH`, if that holds an installed
  lrose.
- Tests, as planned plus two:
  - **T0** (new) in-memory model: the M1 smoke test (detail window,
    navigation, truncation, links, merges, entry order), plus
    `Dataset::addScan()`/`setScanDetails()` and `TrackSet::setLinks()`.
  - **T1** a synthetic day (6 scans: the §5.1 split and merge, a new
    complex track, a storm with no runs, a scan with no storms, an
    extension column starting mid-day; every field of every row set
    to a distinct value) written one append per scan with a 2-scan
    window, read back exact. Also: a no-op append, the tracks file
    rewritten over itself and with a tag, reading details scan by
    scan, restart from the window, commit scalars and file names, and
    errors returned rather than thrown.
  - **T2** a renamed variable: the old name reads as missing, the new
    one becomes an extension column, and survives a read-modify-write.
  - **T3** `static_assert` sizes, byte coverage (gaps, bytes claimed
    twice, tail padding), unique variable names, embedded-field units,
    and the v5 headers in the same file. Checked by removing one gprops
    field from its table: T3 fails, while T1 still passes, as expected.
  - **T4** the file after a crash in step 2 of an append
    (`write_in_progress` set, rows past the committed counts): readers
    see the committed scans; a restarted writer appends over the stale
    rows.
  - **T5** rows moved past gaps (a scan's gprops, one storm's layers and
    runs, track 4's parents, complex track 5's simple-track list) and
    stale rows past the counts: read back exact. A bad offset is
    reported as an error.
  - **T6** the lock test, now automatic: a reader process holding the
    file makes two appends fail and keep their details, and the next
    append writes both; a writer process holding it makes a reader with
    a short wait fail, and one with a long wait succeed.
  - **T7** runs `check_includes.sh` from the checkout the program was
    built from (or `-src`).
  - **R1** (new, optional) real data: with `-titan_nc`, a Tstorms2NetCDF
    file is read, written as in real time, read back exact, and the
    derived entry links checked against its v5 offsets. Passes on the
    KFTG case.
- Added later, in stage 2: **T9** (extension columns and DP
  settings) and **T10** (DP settings in the storms file).
- Fixed while testing: `TracksFileReader` read only the first `n_simple`
  values of `simples_per_complex`; it now reads the whole variable, so
  a list relocated past them (as an in-place writer would do) is found.
- netCDF 4.8.1 behaviour found in T5: after a write into the middle of
  an unlimited dimension (`start + count` short of its length), the
  library reports the dimension as ending at the write until the file
  is closed. The length on disk is unchanged, and a later read past
  that point in the same open fails with "Index exceeds dimension
  bound". The current writers are not affected (they never read after
  writing in one open; a restart rewrites mid-table, and T1 and T4
  cover that). An in-place tracks writer (§4.4) must not read after
  writing in one open, or must reopen.

### M4. `PrintTitanDP`

An app (Part 3 style: `Main`, `Args`, TDRP params) that prints a
storms file, a tracks file, or both. Two output formats, because one
code path cannot both follow the field tables and reproduce
PrintTitanFiles' hand-written labels:

1. **Fields format (default).** Generated entirely from the field
   tables with `visitFields()`, so it needs no change when a column is
   added. Each row is printed as `name = value units`, with the units
   tokens resolved for the scan's grid and times also printed as UTC
   date-times. The detail tables (layers, hist, runs, proj_runs) are
   printed as one line per row under a header of field names.
   Extension columns are printed after the compiled gprops fields.
   This is the format for TitanDP's own use and for Phase 2.
2. **v5 format.** Reproduces the output of `PrintTitanFiles` for a
   TitanFile NetCDF file, for the parity checks (M6, M8). It converts
   each TitanDP row to the matching `TitanData` class and calls that
   class's own `print()`, in the order `PrintTitanFiles` uses
   (`_printStormsNc()`, `_printTracksNc()`), so the labels and number
   formats match by construction. Covers what PrintTitanFiles prints
   with and without `-full`, and with `-summary`. Expected differences:
   - file offsets (entry `prev/this/next_entry_offset`, the scan index
     `first_entry_offset`, `simples_per_complex_offsets`) are TitanDP's
     derived row indexes, not TitanFile's values
   - values TitanDP does not hold print as zero: the storm header
     `file_time`, the gprops `ltg_count` (unless the file has it, as
     an extension column), the track header
     verification block and `n_samples_for_forecast_stats`
   - `max_simple_track_num` and `max_complex_track_num` are derived:
     the highest track number present. v5 stores the number of the
     last complex track created, which can be higher when that track
     was later merged into a lower-numbered one (KFTG case: 23 vs 22)
   - `gprops_union_type` is not held (hail metrics are plain
     members); the v5 format prints it as `HAIL`, which is what Titan
     writes
   - simple tracks with more than 8 parents or children print only the
     first 8, and `nparents`/`nchildren` at most 8
     (`TitanData::SimpleTrackParams` has fixed arrays)
   - `nweights_forecast` above 10 (only in a bad file) prints as 10

   This mode is the only TitanDP code that includes a TitanData
   header. It is meant for parity only. Kept after M10 (user's
   decision), since the parity tests use it.

Selection options, for both formats: storms, tracks or both; summary,
normal or full detail; a scan range; one storm (by number, within the
scan range); one complex track (as `PrintTitanFiles -tn`, which in full
mode also prints each entry's storm).

Library addition: `titan/dp/PairReader.hh`, the §4.5 reader pairing.
It reads the tracks file, then the storms file, and keeps only the
scans up to the smaller `n_scans_committed` of the two. If the tracks
file was built from storms data that has since been truncated or
rewritten (a restart in progress: the tracks file's
`storms_n_scans_committed` is larger than the storms file's, or equal
with a different `modify_code`), it waits briefly and reads again,
and gives up with an error after a few tries. A single TitanFile
(Tstorms2NetCDF) file, which holds both groups, is read as both files.

Memory: the storms file is read without details, and each scan's
details are loaded with `readScanDetails()` as it is printed, so a
large day is never held in memory at once (R5).

Checks, once the test data is on the build machine:

- Fields format: print the KFTG case (the Tstorms2NetCDF file, and the
  TitanDP files written by `TitanDPTest -keep`, test R1) and read it
  through.
- v5 format: `PrintTitanDP` on the Tstorms2NetCDF file against
  `PrintTitanFiles` on the same file, `-full`, storms and tracks. The
  data are identical, so every difference must be on the expected
  list above; anything else is a printing bug. This tests the v5
  format before M6 has any TitanDP output to compare.
- `run_v5_baseline.sh` currently prints the legacy `.sh5`/`.th5`
  files, which use the older `RfPrint*` functions and may differ in
  format from the NetCDF path. Add PrintTitanFiles dumps of the
  Tstorms2NetCDF file to the baseline, for the v5-format comparisons
  in M4, M6 and M8.

**Status, 2026-12-17: done; checked on the KFTG case.**

- `codebase/apps/titan/src/PrintTitanDP/`: `Main.cc`, `Args.cc/.hh`,
  `paramdef.PrintTitanDP` (`Params.cc/.hh` generated),
  `PrintTitanDP.cc/.hh` (reading, selection, fields format),
  `FieldsPrint.hh` (generic block and table printing from the field
  tables), `V5Printer.cc/.hh` (v5 format). Registered with
  `lrose_add_app()` and in the legacy `SUB_DIRS`. Options: `-f`,
  `-tf`, `-storms|-tracks|-both`, `-summary|-full`, `-fields|-v5`,
  `-no_runs`, `-scans first last`, `-storm n`, `-tn n`, `-lock_wait`.
- `PairReader` added to the library (CMake `SRCS` and
  `TitanDP/io/Makefile.legacy`).
- Checked: builds in `build/debug`, no warnings with `-Wall -Wextra`;
  the legacy rules compile it (`make -n`); `TitanDPTest` still passes.
  A smoke run on the synthetic day written by `TitanDPTest -keep T1`
  runs every mode to completion.
- Found by the smoke run: T1 leaves its files as a restart in
  progress (it truncates and re-appends the storms file after writing
  the tracks file), and `PairReader` rejects that pair, as it should.
  The smoke run used a copy with the tracks file's
  `storms_modify_code` set to match.
- Found by the smoke run: `TitanData`'s print functions index fixed
  arrays by stored counts (`nweights_forecast`, `nparents`,
  `nchildren`); the v5 conversion clamps these, so a bad file can't
  crash the printer.
- `PairReader` unit test: **T8** in `TitanDPTest` (`TestIo.cc`): a
  tracks file behind the storms file (storms cut to its scans); a
  consistent pair; a restart in progress of both kinds (storms
  truncated below what the tracks were built from, and re-appended to
  the same count with a new `modify_code`), which fails after the
  retries and reads again once the tracks file is rewritten, also by
  another process while the reader retries; a tracks file with zero
  storms commit state (the TitanFile case), which is not checked; and
  missing files. 43 checks; disabling the `modify_code` comparison in
  `PairReader` makes 3 of them fail. A real TitanFile file (one path
  for both) is left to the data checks.
- Data checks, 2026-12-17, on the KFTG hour (all with the build-tree
  libraries):
  - Fields format, `-summary`, normal and `-full`, on the
    Tstorms2NetCDF file (one path for both, through `PairReader`):
    runs through; 11 scans, 62 storms, 27 simple and 10 complex
    tracks, no nan/inf. The same output for the TitanDP files written
    by `TitanDPTest -keep R1` from that file differs only in
    `modify_code` (0 for TitanFile; 11 and 1 for the TitanDP storms
    and tracks files), as expected.
  - v5 format against `PrintTitanFiles -both` on the same file: at
    every level, the only differences are on the expected list (file
    time, union type, `max_complex_track_num`, and the scan index that
    PrintTitanFiles prints as zeros). Full: 28 diff lines out of
    117191. No entry, offset or property line differs.
  - PrintTitanFiles prints only the storms for a `.nc` file unless
    given `-both`, although its usage says `-both` is the default.
- Baseline: `run_v5_baseline.sh` now also writes
  `print/<name>.nc.txt`, `PrintTitanFiles -full -both` of each
  Tstorms2NetCDF file. Run into a scratch directory: the existing
  dumps are unchanged apart from their time lines, and the new dump
  against `PrintTitanDP -v5 -full` shows the same expected
  differences. The baseline in `~/data/TitanDP` has not been rerun.
- Follow-up, 2026-12-17 (user's decision):
  - PrintTitanFiles fixed: `_printTracksNc()` now calls
    `readTrackScanIndex()` for `-full`, so the scan index prints its
    real values (they equal PrintTitanDP's); and a `.nc` file prints
    storms and tracks by default, as its usage says. The `.sh5`/`.th5`
    dumps are unchanged.
  - The v5 conversion sets `gprops_union_type = UNION_HAIL`.
  - Now `PrintTitanDP -v5` against PrintTitanFiles differs only in the
    file time and `max_complex_track_num`, at every level.
  - The saved baseline in `~/data/TitanDP` should be rerun, to add the
    NetCDF dump.

### M5. Measurements (§4.8)

A small generator in `TitanDPTest` (`-synthetic`) writes a synthetic
day at single-radar (288 scans × 200 storms) and large-mosaic
(720 × 3000) sizes. Record:

- per-scan storms append time
- per-scan tracks rewrite time near the end of the day, against the
  10% criterion (§4.4)
- live storms-file size against data size
- in-memory size of `Dataset` + `TrackSet` (checks R5)

Write the results into the design (§4.8). Build the in-place tracks
writer only if the criterion fails.

**Status, 2026-12-17: done. The 10% criterion is met; the in-place
tracks writer is not built.**

- `TitanDPTest -synthetic <scans> <storms>` (`Measure.cc`), with
  `-interval`, `-lifetime`, `-runs_frac` and `-tracks_every`; usage in
  `TitanDP_tests.md` §6. Instead of a generator with made-up values,
  it copies the rows of a real file (`-titan_nc`, the KFTG case) with
  a little noise, so detail counts and compression are realistic:
  at the template's own size the synthetic storms file is 0.53 of its
  data, the real one 0.56. The track structure (lifetimes, splits,
  merges of complex tracks) is generated.
- Results, in the design §4.8:
  - single radar (288 x 200, 5 min): append 0.1 s, tracks rewrite at
    the end of the day 0.13 s (0.04% of the interval), storms file
    297 MB, memory 161 MB
  - large mosaic (720 x 3000, 2 min): append 0.32 s (1 km grid) to
    0.87 s (KFTG-size storms); tracks rewrite at the end of the day
    4.2 s, 3.5% of the interval; storms file 4.3-10.2 GB; memory
    2.3 GB resident, 3.4 GB peak, mostly the day's gprops (1.2 GB)
- Not measured: the time to retrack a full day (needs the tracking
  code; M9).
- Also in this change, from the M4 follow-up: PrintTitanFiles fixes
  and `UNION_HAIL` in the v5 conversion (see M4).

### Model data: early-motion winds and temperature (2026-12-18, outside the milestones)

Done in the copied app, before the port, at the user's request
(`78091834b` params, `3253ba7d7` logic, `41076656d` param docs; then
the temperature and the removal of `Sounding`). Details in design
§3.6.

- The field-tracker override is replaced by
  `override_early_storm_motion_using_model_winds`: the mean model U/V
  over a layer (default 4-6 km MSL) at the grid point closest to the
  storm centroid.
- `Sounding` and its 19 params are removed. With
  `use_model_temperature`, the scan freezing level comes from the
  domain-mean model temperature, and the hail metrics use the freezing
  level and -20 C height in the model column at each storm. Otherwise,
  or if the temperature is missing, the ICAO standard atmosphere (v5's
  default) is used, so parity is unaffected.
- One model data source for both: the input volume, or
  `model_data_url` (`use_model_data_from_input_volume`,
  `model_data_*`, `model_u/v/temp_field_name`).
- New class `ModelProfile`, owned by `StormIdent`, used by `Identify`,
  `Props` and `StormTrack`. `StormIdent` lends it the input volume for
  the scan being processed; restart and retrack scans read U/V from
  `input_url`.
- A young storm gets the forecast check when matched only if its
  motion came from the model winds, so a run with no winds found
  equals a run with the override off.
- Checked on case 1: with both off, storms and tracks match the v5
  baseline; input volume and RUC winds agree within 1-2 km/h; input
  and RUC temperature give the same hail metrics; retrack reproduces
  the tracks; missing fields and a missing URL fall back cleanly.
- Next steps, not scheduled: store the per-storm wind with the storm
  properties (optional), so retracking needs only the storms file;
  retire `ht_of_freezing` in the scan header. (2026-12-30: the winds
  are stored since stage 2, S3b; `ht_of_freezing` is still in the
  scan header.)

### M6. Port the app: identification and properties (tracking off)

**Status, 2026-12-18: done as a dual write (user's decision).** The
app writes the TitanDP storms file alongside the v5 storm file, and
tracking still runs on the v5 files. Items 2, 3 and 5 below move to
M7, where the v5 storm writes go.

- New class `NcStormsOutput`, owned by `Identify`. After each
  `WriteProps` it converts the storm's v5 records (gprops, layers,
  histogram, runs, projected runs) to titan_dp rows; after
  `WriteScan` and the header write it adds the scan to a
  `titan_dp::Dataset` and appends it with `StormsFileWriter`. The grid
  comes from the input `Mdvx::coord_t`, so all projection params are
  kept. The hail metrics follow `gprops_union_type`.
- Days and restarts: one file per UTC day. On the first scan of a day
  the day's existing file is read (`kWindow`), and only its scans
  earlier than the new scan are kept; later scans are overwritten.
  This covers a new file, a realtime restart (whose overlap scans
  rewrite the end of the previous day's file), and archive reruns. If
  an existing file cannot be read, NetCDF output is off for that day,
  so the file is not overwritten.
- Failures never stop the v5 output. A failed append (e.g. the file
  held locked by a reader) leaves the scan uncommitted, and the next
  append writes it.
- Checked on case 1 (KFTG, override and model temperature off):
  - `PrintTitanDP -v5 -storms -full` of `20150626.titandp.storms.nc` equals
    `PrintTitanFiles -storms -full` of the Tstorms2NetCDF conversion of
    the same run's `.th5`, apart from the file time.
  - `PrintTitanDP -full` (fields) equals that of the conversion
    written by `TitanDPTest R1`, apart from paths and `modify_code`;
    the conversion also has the `ltg_count` extension column, which
    Tstorms2NetCDF writes and the app does not.
  - The v5 storms and tracks still match the baseline.
  - Rerunning the hour over the existing file gives the same file.
    Rerunning from 00:30 keeps the 5 earlier scans and rewrites the
    rest; the result equals the full run. (The v5 file of that rerun
    holds only the 6 rerun scans.)
- Not tested: a UTC day boundary (no data crosses one in case 1), and a
  realtime restart.

Tracking is switched off (`perform_tracking = FALSE`) during this
milestone, so storm properties can be checked on their own.

1. `StormIdent`, `Identify`, `Props`, `Area`: replace `TitanStormFile`
   with `titan_dp::Dataset` and `StormsFileWriter`. `Props` and `Area`
   fill rows in the current scan (`Dataset::addStorm()`) instead of
   `_sfile._gprops`, `_sfile._lprops`, `_sfile._runs`; `Identify`
   commits the scan once (`endScan()` + one append) instead of
   `WriteProps` per storm + `WriteScan`.
2. Remove the friend-access uses (`_sfile._header`, `_sfile._scan`, ...).
3. Restart truncation becomes "set the counts back" (R9). Port
   `DataTimes` to read `n_scans_committed` and the last scan time.
4. Model data (§3.6): `ModelProfile` is already in the app, owned by
   `StormIdent`, and `Identify` and `Props` use it for the freezing
   level and the hail metrics (see "Model data" above). Keep it through
   the port. Storing the per-storm wind as `model_u_mean` /
   `model_v_mean` gprops columns is a later improvement, not part of
   M6 or parity (done in stage 2, S3b, as `dp_model_u_mean` /
   `dp_model_v_mean`).
5. `_latest_data_info` written after the storms file is committed.

Parity check: PrintTitanDP (v5 format) vs PrintTitanFiles storm dumps
of the Tstorms2NetCDF baseline file, and the M8 script, scan by scan
on the test days. Storm order within a scan is
unchanged, so differences should only be float noise.

### M7. Port the app: tracking

**Status, 2026-12-18: done.** The app writes only the TitanDP storms
and tracks files. Tracking runs on `titan_dp::Dataset` and
`titan_dp::TrackSet`. The v5 storm and track files, `NcStormsOutput`,
the friend access, the v5 restart truncation and the tracking state
file are gone. No app source includes a v5 titan header, and
`check_includes.sh` now covers the app directory (rules 1 and 3; rule
2, on macro names, is for library headers only).

- **Identification:** `Props` and `Area` fill `StormRows` (gprops,
  layers, hist, runs, proj runs). `Identify` adds the scan to the
  `Dataset` (`beginScan`, `addStorm`, `endScan`) and appends it with
  `StormsFileWriter`; a failed append is a warning, and the next
  append writes the scan.
- **Tracking:** the new `TrScan` (app) gives the tracking code one
  scan of the `Dataset`, with a `titan_grid_t` built from the
  `Dataset` grid, so the float arithmetic matches Titan's. The
  overlap code reads the proj runs from the scan details; scans whose
  details are outside the `Dataset` window are read again from the
  storms file (`StormsFileReader::readScanDetails`). `TrConsolidate`
  moves simples between complex tracks with `addSimpleToComplex`,
  `sortSimplesForComplex` (new) and `removeComplex`. Parent and child
  links go through `addLink()`, and `TrMatch` uses
  `TrackingParams::max_parents` / `max_children` (8). Two v5 quirks
  stayed for parity until M10, which fixed them: consolidation did not
  update the end scan, and computed the duration with `* 86400`.
- **Restart by retracking:** a realtime restart reads the day's
  storms file, keeps the scans whose times match the input data
  (`truncateToScans`), tracks them again (`StormTrack::TrackAll`),
  then carries on. If the file is missing, cannot be read, or has
  different storm params, new files are started, as in v5.
- **Day boundary, like v5 (user's decision):** the files are named by
  the day the run starts (the `Dataset` file time, new
  `Dataset::setFileTime`). After a restart, the overlap scans from
  before midnight are the first scans of the new day's files. The
  previous day's files are not rewritten. The storms writer checks
  that all scans are in one day only when no file time is set, and
  the reader sets the file time from the file's `day` attribute.
- **RETRACK mode** (`-mode RETRACK`) walks the days from the start
  to the end time, reads each day's storms file and tracks it again.
  `DsInputPath` was dropped here, as it skips the date-only file
  names. Note: `-start` and `-end` set `mode = ARCHIVE`, so
  `-mode RETRACK` must come after them on the command line.
- `DataTimes`: the dead storm-file code was removed
  (`_setTimeLimitsRealtime`, `_setStartTimeFromStormFile`,
  `getStormFileDate`). `_latest_data_info` is written after each
  commit, with extension `nc`, the storms file as the relative path
  and the last scan time.
- Checked on case 1 (KFTG):
  - Archive run: `PrintTitanDP -v5 -both -full` equals
    `PrintTitanFiles -both -full` of the v5 baseline, apart from the
    file time and `max_complex_track_num` (23 vs 22; v5 stores the
    last complex track created, here merged into a lower one, see M4).
  - Model winds (from input and from URL) and model temperature: the
    tracks equal those of the M6-era v5 outputs with the same params.
    The storms differ only in the velocity fields, since those outputs
    predate `vel_available`. The NEXRAD HDA hail fields equal the v5
    output.
  - RETRACK of the day (tracks file removed first): storms file
    unchanged, tracks equal apart from `modify_code`.
  - Realtime restart: 6 volumes, stop, then the other 5. The restart
    keeps scans 0-5, tracks them again, and processes the rest. The
    result equals the archive run, apart from paths and
    `modify_code`. A restart with fewer input volumes than stored scans
    (11 stored, 8 input) truncates to 8 and then continues to the same
    result.
  - `TitanDPTest` passes; `-Wall -Wextra` gives no new warnings.
- Not tested: a restart across midnight (no data for it in case 1),
  and FORECAST mode (no forecast input; mode dropped in M10).

Also the M6 items deferred by the dual write: `Props` and `Area` fill
the rows directly, the v5 storm writes and `NcStormsOutput` go, the
friend-access uses go, restart truncation sets the counts back, and
`DataTimes` and `_latest_data_info` follow the storms file (M6 items
1, 2, 3 and 5).

1. `TrStorm`, `TrMatch`, `TrOverlaps`, `TrUpdate`, `TrTrack`,
   `TrConsolidate`, `TrForecast`, `StormTrack`: replace
   `TitanTrackFile` and the storm-file reads with `TrackSet` and
   `Dataset`. Read, modify and rewrite of simple/complex params becomes
   assignment. `RewindSimple` / `ReadEntry` / `RewriteEntry` loops in
   `TrConsolidate` become loops over `stormsForSimple()`.
   `ReuseComplexSlot` becomes clearing a row.
2. Parent/child updates in `TrUpdate` go through `addLink()` (§5.1).
   `max_parents` / `max_children` become tracking params, default 8,
   used in `TrMatch.cc:680-715` instead of the macros.
3. Keep the model-wind early motion (`ModelProfile`, §3.6) through the
   port. `TrForecast` gets the scan time and storm centroids from
   `Dataset` instead of `TitanStormFile`. The per-storm flag
   `motion_from_model_winds` stays in the track status, since the
   next scan's match check uses it.
4. `StormTrack` writes the tracks file once per scan, after the storms
   file is committed, then `_latest_data_info` (R9).
5. **Restart by retracking:** on startup with an existing storms file,
   read the committed scans and run tracking over them to rebuild the
   `TrackSet`, then continue. Delete the state-file code (R9). With
   the model-wind override on, this reads U and V for every scan
   retracked (from the input volumes or the model data), until the
   per-storm winds are stored (§3.6).
6. After this milestone, no app source includes a v5 header; extend
   `check_includes.sh` to cover the app directory.

Porting map (from a count of the calls in the copied app):

| v5 call or member | TitanDP replacement |
|---|---|
| `OpenFiles`, `CloseFiles`, `FlushFiles`, `Lock/UnlockHeaderFile` | writer open/append/commit; no locking calls in the app |
| `ReadHeader`, `WriteHeader`, `_header` | `Dataset` day info and params; commit counts |
| `ReadScan`, `scan()`, `_scan` | `Dataset::scan(i)`, `storms(i)` |
| `ReadProps`, `gprops()`, `lprops()`, `hist()` | `storms(i)`, `layers(idx)`, `hist(idx)` |
| `ReadProjRuns`, `proj_runs()`, `_runs` | `projRuns(idx)`, `runs(idx)` |
| `AllocGprops/Layers/Hist/Runs/ProjRuns` | not needed (vectors) |
| `WriteProps` + `WriteScan` | `endScan()` + `StormsFileWriter::append()` |
| `TruncateHeaderFile`, `TruncateDataFile`, `SeekStart/EndData` | `StormsFileWriter::truncateToScan()` |
| `ReadSimpleParams` / `WriteSimpleParams` | `TrackSet::simple(n)` by reference |
| `ReadComplexParams` / `WriteComplexParams`, `ReuseComplexSlot` | `TrackSet::complex(n)`, `clearComplex(n)` |
| `ReadEntry`, `RewriteEntry`, `RewindSimple`, `WriteEntry` | `stormsForSimple(n)`, `EntryRow&`, `addEntry()` |
| `_complex_track_nums`, `_simples_per_complex`, `_n_simples_per_complex` | `complexTrackNums()`, `simplesForComplex(n)` |
| `_scan_index`, `AllocScanIndex` | not needed (index arithmetic) |
| `_saveCurrentState`, `_readPrevState` | restart by retracking |

### M8. Parity testing (§6.2)

1. Print diffs: PrintTitanFiles on the Tstorms2NetCDF baseline file vs
   PrintTitanDP (v5 format) on the TitanDP files, on each test day;
   `numdiff` with the D5 tolerances.
2. `compare_titan_titandp.py`: Tstorms2NetCDF output vs TitanDP files.
   Matches storms per scan by time and centroid; compares every
   carried-over gprops/layer/hist value; follows tracks through storm
   links, not track numbers; reports the first divergent scan.
3. Expected, explained differences are listed in the script's output
   (64-bit offsets, the absence of the 8-link limit if raised, float
   order), so a run with only those differences counts as a pass.
4. The script then becomes the regression suite for the refactoring
   after parity (§6 Phase 1b item 4) and for Phase 2.

**Status, 2026-12-19: done.** Details and how to run it are in the
tests doc, section 8.

- `parity/compare_titan_titandp.py` (in `parity/`, with the baseline
  tooling, not `scripts/`) does item 2: scans by time, storms by
  position or nearest centroid, every shared value with the D5
  tolerances, tracks matched through their storms, links as links,
  the first divergent scan. It also counts differences within the
  tolerance. Item 3: the expected differences are not compared and are
  listed in its output. Checked that it fails on single changes to
  copies of the files.
- `parity/run_titandp_parity.sh` runs TitanDP with the new
  `TitanDP.parity` and does items 1 and 2 on each day. No `numdiff`:
  since the values agree exactly, a plain diff with the expected lines
  left out is enough.
- `run_v5_baseline.sh` and the runner take `PARITY_AUTO_RESTART=1`,
  for the daily restart at 00 UTC with a 1 h overlap.
- Results: case 1, and both full KFTG days (25 and 26 Jun) with the
  daily restart: 554 scans, 1562 storms, 508 simple and 230 complex
  tracks, 4.4 M values, all equal exactly, with the same track
  numbers. D6 (decided 2026-12-19): the 25th and 26th are the
  standard test days, with case 1; they have the restart overlap, a 3-hour data gap and
  the day boundary in active convection. The two-day v5 baseline is saved in
  `~/data/TitanDP/titan/v5_days` (run `run_titandp_parity.sh` with
  `TITANDP_PARITY_OUT` set to it).
- Found: `Tstorms2NetCDF` wrote every file after the first of a
  multi-file run wrongly, since a reused `TitanFile` keeps the previous
  file's counts. Fixed by a new `TitanFile` per file.
- TitanDP was about 2.3 times slower than v5 on the two days (1297 s
  vs 569 s, debug builds). Fixed in M10: 591 s.

### M9. Retracking

Originally: factor the tracking classes from M7 into code shared by
TitanDP and a separate `TitanDPRetrack` app. Acceptance: retracking
each test day with the same params gives a tracks file identical to
the real-time one, apart from the creation time attribute (R6). Also
measure the time to retrack a full busy day, at single-radar and
mosaic sizes (design §4.8; left over from M5). With the model-wind
override on, retracking also needs the input volumes or model data,
until the per-storm winds are stored (§3.6).

**Decision, 2026-12-19: no separate app; TitanDP's RETRACK mode
instead.** A first version moved the tracking classes and
`ModelProfile` into `libs/titan` and added `TitanDPRetrack`. It
worked, but was dropped at review: it split about 6000 lines of
app-specific code, ported from v5, between the library and the app;
it needed config structs in place of the app's params and a copy of
the tracking params in a second paramdef, to be kept in step; and
libtitan had to link `radar`, for every user of the library. No
other program needs the tracking code. TitanDP already had a RETRACK
mode, and retracking with the real-time params file is simplest in
the same program. The tracking code stays in the app; it can move to
the library later if a second user appears, after the M10 clean-up.

**Status, 2026-12-19: done.** Tests and results in the tests doc,
section 9.

- RETRACK mode extended: `retrack_tag` (`-tag`) names the files
  `YYYYMMDD.titandp.tracks.<tag>.nc` (empty, the default: replace
  `YYYYMMDD.titandp.tracks.nc`); `retrack_output_dir` (`-tracks_dir`, default
  next to the storms file); `-f` gives storms files instead of
  `-start`/`-end`. It now returns an error if a day fails, including a
  failed tracks write (`StormTrack::writeFailed()`; real-time tracking
  deliberately ignores one, since the next scan writes again). With
  `-d` it prints a summary per day with the time taken.
- R6: the two identification thresholds tracking used from the params
  (`low_dbz_threshold`, `base_threshold`, in the motion smoothing
  weights) are now read from the storms file's stored params.
- Fixed: `-start` and `-end` each set `mode = ARCHIVE` (as in v5
  Titan), so `-mode RETRACK -start ... -end ...` ran ARCHIVE mode and
  reprocessed the days, rewriting their storms files; it worked only
  with `-mode` last. Now `-start`/`-end` imply ARCHIVE only if neither
  `-mode` nor `-gen` is given. Also `Args::genTime` is now
  initialised (both removed with FORECAST mode in M10).
- Acceptance met: retracking both KFTG days of the parity run gives
  tracks files identical to the real-time ones (`compare_tracks_files.py`:
  everything but `file_time`, `modify_code` and the tag). Also with
  the model-wind early motion on (case 1, winds from the input
  volumes). The two-day parity (M8) still passes.
- Retrack time (debug build): a KFTG day, 4 s. Mosaic sizes, by
  tiling the KFTG day (`TitanDPTest -tile`, `retrack/measure_retrack.sh`):
  190 storms per scan 24 s, 760 per scan 856 s; about n^2.7, mostly in
  the v5 bipartite matching over all storm pairs of a scan. At 3000
  storms per scan, about 100 s per scan: too slow for real-time
  tracking of a large mosaic at a 2-minute interval, as well as for
  retracking. Not an issue for single radars.
- Follow-up: matching cost for mosaics: split each scan pair into
  groups of storms that can match (feasible edges), and match each
  group alone. Results could change through the integer cost scaling,
  which depends on the whole scan, so check with the parity tests;
  measure a release build first.

### M10. Clean up after parity

Refactor the copied code using M8 as the regression suite. Update the
design doc and record what changed.

Status (2026-12-19), first pass, behaviour unchanged (two-day parity
exact after each step):

- **Speed:** profiling (gdb sampling, case 1) put most of the time in
  reading the input volume: decompressing, converting and range
  checking every field read. TitanDP read ZDR, KDP, PID and QPE as
  well as DBZ and VEL, and nothing uses them yet. It now reads the
  same fields as v5. The two days take 591 s (v5 569 s, was 1297 s).
  The four field-name params stay, marked as reserved for Phase 2,
  which reads each field only when a property needs it. (Replaced
  2026-12-23, in stage 2 S2, by the `ancillary_input_fields` registry;
  `DpFields` reads only the fields the enabled property groups need.)
- **Unused param removed:** `vel_to_m_per_sec_scale` (never applied).
- **`InputMdv`:** `read()` no longer repeats `_setFieldPointers()`.
  `_setFieldPointers()` clears the volume pointers first, so a field
  missing from one volume no longer leaves a pointer into the previous
  volume's freed data. With `vel_available` set and no velocity field,
  the read fails with an error (it crashed before).
- **Removed `Titan.test`:** a stale copy of v5 Titan's params, unused.

Second pass (2026-12-19), the user's decisions:

- **v5 quirks fixed:** `TrConsolidate` now sets the end scan of the
  merged complex track, and computes its duration in seconds without
  the `* 86400`. The stored results do not change (two-day parity
  still exact, 87 consolidations): consolidation runs just before the
  current scan's update, which sets both values again for the merged
  track. The fix makes the values right between the two steps, and
  in any future use of them there.
- **FORECAST mode dropped** (§6.1 of the design doc): `-gen`,
  `Args::genTime`, `StormIdent::runForecast`, `TitanDP::_runForecast`
  and the `FORECAST` value of `mode`.
- Also: `runArchive` registered with procmap as "Processing forecast
  data", and the RETRACK help in the params still named the v5 files.
- **Unknown command-line arguments are errors** (user's request).
  They were ignored, so a mistyped or dropped option (e.g. `-gen`)
  ran with the params file alone, possibly in REALTIME mode. TDRP's
  own options are accepted through `Params::isArgValidN()`. Also
  `-mode`, `-instance`, `-tag`, `-tracks_dir` and `-odir` now step
  past their value; before, the value was seen as an argument and
  ignored.
- **Later:** group-wise matching (M9 follow-up).
- **Kept:** `PrintTitanDP -v5`, which the parity tests use.

### Later (not in Phase 1)

- `TitanDPFinalize` (§4.7): exact dims, compaction, `file_state = final`,
  optional merge into one day file (§7).
- In-place tracks writer, only if M5 or real use exceeds the 10%
  criterion.
- **Tracks across day files** (added 2026-12-19). Investigate letting
  a track continue from one day's files into the next, so the restart
  at 00 UTC no longer needs the overlap period (today's v5 behaviour,
  kept for parity: the new day reprocesses the last hour of the
  previous one, and those scans are stored in both days). Points to
  settle:
  - How the new day starts: TitanDP would load the last scan(s) of the
    previous day's storms and tracks files as the tracking state, as
    a restart already does within a day.
  - Track numbers: continue the previous day's numbers, or renumber
    per day with a link (previous day, track number) on the first
    entry.
  - A track that spans midnight has rows in two tracks files; its
    complex track's parents and children can be in either. Readers
    that want whole tracks then read two days.
  - Retracking a day then depends on the previous day's tracks, so a
    retrack with new params would have to run from the first day of a
    sequence, or accept a break at the day boundary.
  - Keep the overlap mode as an option, for parity with v5 and for
    days with no previous day.
- **Serving TitanDP files as v5** (added 2026-12-19). Nothing does
  this yet. The existing readers all go through v5 files:
  `TitanServer` (`libs/titan/src/tserver`) opens them with
  `TitanStormFile`/`TitanTrackFile`, and `DsTitanServer` serves its
  results to `DsTitan` clients (Rview, TimeHist, TitanSelect,
  `Tstorms2Xml`, `Storms2Xml`, `PrintTitanServer`, the `StormInit*`
  apps). Others open v5 files directly with `TitanStormFile`
  (`Tstorms2Spdb`, `Tstorms2Shapefile`, `PrintTitanFiles`) and would
  need their own change or a converted file. The only DP-to-v5 mapping
  is `PrintTitanDP`'s `V5Printer`, which fills `TitanData` structs
  from the DP rows, for printing only. Proposed:
  - A library class (e.g. `titan_dp::V5View`) that reads a TitanDP
    storms/tracks pair with `PairReader` and gives v5 structs (scan
    header, gprops, layers, hist, runs, simple/complex track params,
    entries), built from the `V5Printer` mapping, which M8 checked
    against v5 value by value.
  - `TitanServer` uses it when the storm data directory holds TitanDP
    files, so `DsTitanServer` and the `DsTitan` clients get TitanDP
    output with no change on their side. v5 limits apply on the way
    out (8 parents/children, 32-bit offsets).
  - This is part of Phase 3 (consumers, design §7); it lets the
    existing displays be used while TitanDP runs in real time.
  - Designed 2026-12-20, for Rview and TimeHist first:
    [TitanDP_v5_server_design.md](TitanDP_v5_server_design.md). The
    adapter goes on the v5 side of the library (`tserver`), not in
    `titan_dp`, since TitanDP code may not include v5 headers.
  - Status 2026-12-20: steps 1 to 3 done (`TitanDPToV5`,
    `TitanServer` serving, `parity/compare_tserver.sh`); the user's
    Rview/TimeHist check passed in archive mode; real time not yet
    checked. Results in [TitanDP_test_log.md](TitanDP_test_log.md).
- Phase 2 (DP properties as extension columns, per-field histograms and
  layers, per-storm model U/V stored with the storm properties) and
  Phase 3 (consumers), as in §6.
- **Next stage** (2026-12-21): merge into master, then DP properties,
  then Lucid displays, then the day boundary (which replaces the
  "Tracks across day files" item above):
  [TitanDP_plan.md](TitanDP_plan.md). Status 2026-12-30: the merge
  done 2026-12-21; the stage 2 properties S1 to S6 done, S7 to S9
  deferred; the Lucid TITAN display L1 to L6 done, L7 (testing) in
  progress; the day boundary not started.
- **Enhanced storm properties** (stage 2, planned 2026-12-23): the
  Phase 2 item above, widened to model, terrain, ECCO, PID and
  lightning properties:
  [TitanDP_storm_properties_plan.md](TitanDP_storm_properties_plan.md)
  (step status in its §9).

---

## Part 5. Risks

| Risk | Effect | Mitigation |
|---|---|---|
| HDF5 locking between live readers and the writer (R4) | real-time scans not written | T6 spike early; bounded retry and carry-over; reader guidance; per-scan-file fallback |
| HDF5 metadata damage on a crash mid-write (§4.6) | storms file unreadable | commit protocol; rerun the day from input; checkpoint copies if it is seen in practice |
| Tracking cascades make parity hard to read (§6.2) | slow M8 | compare storms first (M6, tracking off), then find the first divergent scan for tracks |
| Memory for large mosaics | real-time process too large | detail-table window (R5); measured in M5 |
| Porting the tracking code (about 7k lines with heavy file-cursor use) | longest milestone | porting map above; keep algorithms unchanged until parity |
| v5 and DP headers in one app during M6 | macro clashes | M6 keeps the v5 includes only in tracking sources until M7; DP headers define no unprefixed macros |

---

## Part 6. Changes to the design doc

Done 2026-12-16, using the recommended defaults for D1-D3 (Part 2).
Items 1-7 are in the design; item 8 waits for M5. R11 (grid struct,
`int64` helper) and R8 (`TitanDPTest`) were also added, in §3.1, §2.6
and §3.0.

1. §3.0: namespace `titan_dp` (R1); current CMake build instructions
   (R2).
2. §4.1, §4.4, §5: entry offsets derived on write, not stored in memory
   (R3).
3. §2.5 / §4.3: the writer side of file locking and the reader guidance
   (R4).
4. §3.1: the detail-table window (R5).
5. §4.4: types in memory match the file, so retracking is exact (R6).
6. §3.2: padding-free structs and the byte-coverage test (R7).
7. §6.1: record the drops already made in `b330c82a9` (R10).
8. §4.8: fill in after M5 (done 2026-12-17).
9. §3.6, §4.4, §6, §6.1, §7: the model-wind early motion (done
   2026-12-18).
