# Serving TitanDP files to Rview and TimeHist through the v5 API

Design, 2026-12-20. Status: accepted 2026-12-20; steps 1 to 3 (§9)
done; step 4 done in archive mode (real time not yet checked); step 5
done. Built in `libs/titan/src/tserver` (`TitanDPToV5`, `TitanDPDay`,
`TitanServer`), merged into master with stage 1 (PR #155,
2026-12-21). Status checked 2026-12-30: no change since, apart from
the file rename of 2026-12-28 (`c4a6b4a0f`) and `dp_ltg_count` (§4).

Purpose (user, 2026-12-20): Rview and TimeHist serve as a visual check
of v5 parity. Displays of the TitanDP data itself, including the
dual-pol properties, will be added to Lucid instead, with Rview and
TimeHist type capabilities. (2026-12-30: the Lucid TITAN display is
stage 3 of [TitanDP_plan.md](TitanDP_plan.md), L1 to L6 done; it reads
the files with `titan_dp::PairReader`, not through `TitanServer`.)

Related: [TitanDP_implementation_plan.md](TitanDP_implementation_plan.md)
(Later: "Serving TitanDP files as v5"),
[TitanDP_netcdf_io_design.md](TitanDP_netcdf_io_design.md) (§3.0 code
layout, §4.5 reader consistency, §7 consumers).

## 1. Goal

View TitanDP storms and tracks in Rview and TimeHist, unchanged, while
TitanDP runs in real time or on archive data. The displays and every
other `DsTitan` client should not need to know which format they are
reading.

## 2. How Rview and TimeHist get tracks today

```
 Rview  <-- shared memory (time_hist_shmem: time, track number, -->  TimeHist
   |         titan_server_url, track set, partial-track times)          |
   |                                                                    |
   +--> DsTitan::read(url) <--------------------------------------------+
            |
            |  local URL (no host)            remote URL (titanp::host::dir)
            v                                        v
   TitanServer::read(dir)              DsTitanServer (forks per request)
            |                                        |
            |                           TitanServer::read(dir)
            |                                        |
            |                           DsTitanMsg (legacy C structs)
            v                                        v
   TitanStormFile / TitanTrackFile: YYYYMMDD.sh5/.sd5, .th5/.td5
```

- **Shared memory** carries only times, track numbers, the server URL
  and display choices, nothing about the file format. Each app reads
  the tracks itself (`get_titan_data.cc` in each).
- **`DsTitan`** (`libs/titan/src/DsTitan`) is a `TitanServer`. For a
  local URL it calls `TitanServer::read(dir)` in the app's own
  process. For a remote one it sends the request to `DsTitanServer`,
  which calls the same `TitanServer::read(dir)` and returns the
  results in a `DsTitanMsg`.
- **`TitanServer::read(dir)`** (`libs/titan/src/tserver`) is therefore
  the only place the files are read. It:
  1. finds the scan for the request (latest, closest, first before,
     next, previous, interval) from the scan times of the day files
     around the request time, so it can cross into the previous day
     (`_findScan`, `_loadScanList`, `_findLatestScan`, `_findLastDay`);
  2. chooses the complex tracks (all at the time, all in the file, or
     one track; `_compileTrackSet`), using each track's start and end
     times;
  3. builds `TitanComplexTrack` → `TitanSimpleTrack` →
     `TitanTrackEntry` objects holding legacy C structs
     (`complex_track_params_t`, `simple_track_params_t`,
     `track_file_entry_t`, `storm_file_scan_header_t`,
     `storm_file_global_props_t`), with layers, dBZ histograms, runs
     and projected runs if asked for. Or, for "current entries",
     only the entries of the chosen scan;
  4. keeps `storm_file_params_t` and `track_file_params_t`, and the
     data start and end times.
- **What the displays use** includes the scan grid, the gprops
  (centroids, ellipses, polygons, areas, volumes, speed, direction,
  hail metrics), the layers and histograms (TimeHist), the runs (Rview
  storm shapes), the track entry and its forecast props, the simple
  track parents and children (TimeHist track families), the complex
  track times, and from the storm params the polygon geometry and the
  dBZ threshold. `TitanPartialTrack` works on `TitanServer`'s results,
  so partial tracks need nothing new.

Other `DsTitan` clients get the same results: `TitanSelect`,
`Tstorms2Xml`, `Storms2Xml`, `Storms2Xml2`, `PrintTitanServer`, the
`StormInit*` apps and `GenPoly2Mdv`.

## 3. Proposal: a TitanDP reader inside `TitanServer::read()`

Give `TitanServer` a second way of reading a day: from the TitanDP
pair `YYYYMMDD.titandp.storms.nc` and `YYYYMMDD.titandp.tracks.nc`, converted to the
same legacy structs. Rview, TimeHist, `DsTitan`, `DsTitanServer`,
`DsTitanMsg` and the shared memory do not change. To view TitanDP
output, point `titan_server_url` (Rview params, passed to TimeHist in
shared memory) at TitanDP's `storm_data_dir`, locally or through
`DsTitanServer`.

Three parts, all on the v5 side of `libs/titan` (§3.4):

### 3.1 `TitanDPToV5`: row conversion

Converts TitanDP rows to `TitanData` classes: storm and tracking
params, storm header, scan header, gprops, layers, histogram, runs,
track header, simple and complex params, and the track entry. The
conversions already exist in `PrintTitanDP`'s `V5Printer`
(`_scanHeader`, `_gprops`, `_lprops`, `_hist`, `_runs`, `_simple`,
`_complex`, `_entry`, the `_convert` overloads). They were checked
against v5 value by value in M4 and M8: `PrintTitanDP -v5` against
`PrintTitanFiles` is part of the parity tests.

They move to the library, and `V5Printer` keeps only the printing.
This is a library move with a second real user, `TitanServer`, so it
meets the rule we set in M9. Both then use the same code, and the
parity print diff goes on testing what the server serves.

The `TitanData` classes already convert to the legacy C structs
(`convertToLegacy()`), the way `TitanFile` writes legacy files, so the
server uses those for the last step. Going through `TitanData` costs
one extra copy per struct. That is small next to reading the file,
and it avoids a second, untested mapping straight to the C structs.

### 3.2 `TitanDPDay`: one day's files, as `TitanServer` needs them

A small class in `tserver` that reads one day's pair with
`titan_dp::PairReader`, which handles the commit state of the two
files (§5). It reads the scans and storms without details, and loads
a scan's layers, histograms and runs on demand
(`StormsFileReader::readScanDetails`). It gives:

- the scan times (for the scan list) and the number of scans;
- the legacy storm and track file params;
- the complex track numbers, each with its start and end times (the
  v5 `track_utime` that `_compileTrackSet` uses);
- for one complex track: its params, its simple tracks' params, and
  each simple track's entries with the scan header and gprops, and
  layers, histograms, runs and projected runs if asked for;
- for one scan: its entries, for "current entries".

The track numbers and scan numbers are the ones in the files, as in
v5, so a track number from Rview's shared memory means the same track
in TimeHist.

### 3.3 Changes to `TitanServer`

- **Format, from the files:** a day is TitanDP if `YYYYMMDD.titandp.storms.nc`
  exists in the directory, v5 if `YYYYMMDD.sh5` does (§8, decision 1).
  Mixing the formats in one directory is a mistake, never intended
  (user, 2026-12-20), so it is an error, not something to choose
  between: a day with both, or days of both formats among those a
  request reads, fail the read with a message naming the files.
- **Scan list:** `_loadScanList` takes a TitanDP day's scan times
  from its storms file. The rest of `_findScan` (the time rules and
  the read margin) is unchanged. The overlap scans at the start of a
  day are skipped as now, by keeping only times later than the
  previous day's last.
- **Latest scan:** for TitanDP, the last scan of the day named by
  `_latest_data_info` in the directory (TitanDP writes it, with file
  extension `nc`). If there is none, the last day with a storms file.
  (The v5 code constructs its `LdataInfo` without the directory, so
  it looks like it always falls back to the last day. That is left
  unchanged.)
- **Read:** `read()` opens the day with `TitanDPDay` and fills the
  same `TitanComplexTrack`/`TitanSimpleTrack`/`TitanTrackEntry`
  objects through new `_readTracksDP` and `_readCurrentEntriesDP`,
  next to the v5 `_readTracks` and `_readCurrentEntries`. The v5
  functions are not changed, so v5 serving cannot regress.
  `TitanServer` is already a friend of the three track classes.

### 3.4 Where the code goes

- `libs/titan/src/tserver/`: `TitanDPToV5.cc`, `TitanDPDay.cc`, and
  the `TitanServer` changes; headers in `include/titan/`.
- This is v5-side code that uses both v5 and TitanDP headers, like the
  TitanDP app. `check_includes.sh` only forbids the other direction
  (TitanDP code including v5 headers), and its rule 3 keeps v5 macros
  from rewriting TitanDP names here.
- `libtitan` already holds the TitanDP classes and links NetCDF, so
  no new link dependencies. `PrintTitanDP` drops its copy of the
  conversions. `CMakeLists.txt` and `Makefile.legacy` change together.
  (2026-12-30: the legacy build has not been maintained since
  2026-12-22, and the `Makefile.legacy` files are in
  `deprecated/build/legacy_makefiles`; only `CMakeLists.txt` is kept.)

## 4. Mapping

| v5 item from `TitanServer` | TitanDP source |
|---|---|
| `storm_file_params_t` | storms file `StormParams` |
| `track_file_params_t` | tracks file `TrackingParams` |
| `storm_file_scan_header_t` (grid, time, scan number, `nstorms`) | `ScanRow` and the file's grid |
| `storm_file_global_props_t` | `GpropsRow` (lightning count from the compiled `dp_ltg_count` if set, else from an `ltg_count` extension column if there is one; updated 2026-12-30) |
| layers, dBZ histogram, runs, projected runs | `LayerRow`, `HistRow`, `RunRow` of the storm, per scan on demand |
| `track_file_entry_t` | `EntryRow` of the storm |
| `simple_track_params_t` with parents and children | `SimpleTrackRow` and the ragged parent and child lists |
| `complex_track_params_t` | `ComplexTrackRow` |
| track start and end times (`track_utime`) | complex track start and end times |
| data start and end times | first and last scan times of the day |

## 5. Consistency, locking and real time

- TitanDP appends each scan to the storms file, then rewrites the
  tracks file. `PairReader` reads both, uses only the scans that both
  files cover, and if the tracks file describes storms that are not
  there (during a restart) it waits and reads again, then fails with
  an error (design doc §4.5). For the server, the lock wait and the
  retries should be short (about 5 s in all), since Rview waits on
  the read. A failed read leaves the display without tracks for that
  redraw, as a failed v5 read does now.
- v5 locks the header files while reading. TitanDP files use their own
  lock and commit scheme, through `PairReader`.
- TitanDP's daily restart has the same overlap as v5 (the new day
  starts with the last hour of the previous one), so crossing days
  in the scan list works as it does for v5.

## 6. Performance

- Reading the 26th, the busier test day (30 MB storms file, 326
  scans, 967 storms), without details: 0.05 s and 53 MB (debug
  build, `PrintTitanDP -summary`). That is the cost of a request
  that does not need details.
- Measured in step 2, `PrintTitanServer`, debug build, at the busiest
  time of the test days (25th, 21:00, 8 tracks):

  | Request | v5 | TitanDP |
  |---|---|---|
  | all at time, no details | 0.02 s | 0.07 s |
  | all at time, runs (Rview) | 0.05 s | 0.19 s |
  | all at time, layers and histograms (TimeHist) | 0.03 s | 0.15 s |
  | all in file, runs | 0.09 s | 0.27 s |
  | current entries, runs | 0.01 s | 0.09 s |

  The details of all the scans a request crosses are read with one
  open of the file; one open per scan took 1.0 s for Rview's
  request. Fast enough for the displays; no cache for now.
- The scan list reads the scan times of up to four days for each
  request. To be measured; a light read of the scan times only can be
  added if needed.
- Caching: Rview and TimeHist keep their `DsTitan` object, so a
  `TitanDPDay` cache in the `TitanServer`, checked against the files'
  commit state, would save the re-read on each redraw. `DsTitanServer`
  forks per request, so it cannot cache this way. Add the cache only
  if the measurements call for it.

## 7. What clients see differently from v5

The same expected differences as in the parity tests (plan M4):

- file offsets in the entries and scan index are TitanDP's row
  indexes; `TitanServer` users get the tracks already linked, so they
  do not use them;
- values TitanDP does not hold are zero: the storm header file time,
  the track verification block, `n_samples_for_forecast_stats`, and
  `ltg_count` unless the file has it (`dp_ltg_count` or an `ltg_count`
  column);
- the enhanced storm properties (the `dp_` columns other than
  `dp_ltg_count`, the extension columns and `dp_params`) are not
  served: the v5 structs have no place for them;
- `max_complex_track_num` is the highest track number present;
- at most 8 parents and children per simple track (the v5 arrays).
  TitanDP has the same limit in tracking (`max_parents`/`max_children`
  = 8), so nothing is lost today.

## 8. Decisions for you

1. **Format choice:** detect it from the files present.
   **Decided** 2026-12-20: detect it; mixed formats in a directory are
   an error (§3.3).
2. **Retracked tracks files** (`YYYYMMDD.titandp.tracks.<tag>.nc`): serve
   only the untagged file for now (proposed), or let the URL name a
   tag, so Rview can compare retracks. **Decided** 2026-12-20: the
   untagged file only, for now.
3. **Moving the `V5Printer` conversions into `libs/titan`** (§3.1):
   needed for the server, and `PrintTitanDP` then uses the library
   copy. **Accepted** 2026-12-20 (go-ahead for step 1).
4. **TitanData single-file NetCDF** (`Tstorms2NetCDF` output):
   `PairReader` already reads it (the same path twice), so the server
   could serve it too for little extra work. **Decided** 2026-12-20:
   later, not in this work.

## 9. Work plan

1. Move the conversions to `TitanDPToV5` in `libs/titan`; `PrintTitanDP
   -v5` uses them. Check: the parity print diff is unchanged.
   **Done** 2026-12-20: `include/titan/TitanDPToV5.hh`,
   `tserver/TitanDPToV5.cc`; `V5Printer` keeps the printing and calls
   it. The `PrintTitanDP -v5` dumps of both test days are byte for
   byte the same as before the move, and the parity comparisons pass.
2. `TitanDPDay` and the `TitanServer` changes. Measure the read times
   of §6 on the 26th.
   **Done** 2026-12-20, as in §3, with these findings:
   - `TitanData` has no `nbytes_char` for the scan header and its
     grid, so `convertToLegacy()` leaves them zero; the server sets
     them to 96, as v5 files have them (`TitanData` itself unchanged).
   - Loading the details one scan at a time opened the storms file
     once per scan, which dominated (1.0 s for Rview's request).
     `StormsFileReader::readScanDetails` gained a form that takes a
     list of scans and opens the file once; the server collects the
     scans of a request first. Times in §6.
   - Checks, `PrintTitanServer` on the v5 baseline and on the TitanDP
     parity run of the two test days: latest, latest time, closest
     (across the day boundary), first before, next, previous,
     interval, and in the data gap; all at time, all in file, single
     track and current entries; with layers, histograms, runs and
     projected runs. Each output differs from v5 only in the paths
     and the entry offsets (§7). Mixed formats fail with a message
     naming the files. v5 serving is byte for byte unchanged against
     the build from before the change.
   - `TitanServer`'s layout changed, so installed apps that use
     `libtitan.so` must be rebuilt with it: an old binary with the
     new library crashes.
3. Server parity test (new script in `TitanDP/parity/`): run
   `PrintTitanServer` with `-lprops -hist -runs -proj_runs` on the v5
   baseline directory and on the TitanDP directory, for scans across
   both test days. Run it with each read mode and each track set,
   including the times around the day boundary and the data gap, and
   diff the outputs, allowing for the differences in §7. Then the
   same through `DsTitanServer`, to cover the message path.
   **Done** 2026-12-20: `parity/compare_tserver.sh` (tests doc
   section 10). All 17 requests agree, locally and through
   `DsTitanServer`; mixed formats fail as they should; v5 serving
   unchanged. Found: v5 serving crashed on a single-track request
   for a track that does not exist (TitanDP serving reported an
   error; fixed 2026-12-20, `11b70dd81`, v5 now reports an error too);
   `DsTitanMsg` returns an empty `dirInUse` for a latest-time
   request, for both formats.
4. Your visual check in Rview and TimeHist, on the test days: storm
   shapes, tracks and forecasts in Rview; the time-height, histogram
   and track-family plots in TimeHist, following a track picked in
   Rview. Archive mode first, then real time with TitanDP running
   (`MdvSim` replay).
   **Archive mode done** 2026-12-20 (user): Titan and TitanDP run on
   the test days from the `lrose-titan` project
   (`projects/TitanDP`), and viewed side by side in Rview and
   TimeHist; the displays agree. Real time not yet checked (still
   open 2026-12-30).
5. Docs: this page's status, the tests page (a new section), and the
   plan. **Done**: this page, tests doc section 10, and
   [TitanDP_plan.md](TitanDP_plan.md) §2.

## 10. Not covered

- Apps that open v5 files directly, not through `TitanServer`:
  `Tstorms2Spdb`, `Tstorms2Shapefile`, `PrintTitanFiles`, `Titan`.
  They need their own change, or a converted file; to be handled
  later (user, 2026-12-20).
- New displays of the dual-pol properties. The v5 structs have no
  place for them; they go into Lucid (Phase 3, design doc §6 and §7;
  now stage 3 of [TitanDP_plan.md](TitanDP_plan.md), §4).
