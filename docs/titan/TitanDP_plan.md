# TitanDP: plan

Plan, 2026-12-21; revised 2026-12-26 for the stage 2 decisions, and
2026-12-28, when the Lucid TITAN display plan (formerly
`codebase/apps/displays/src/Lucid/docs/titan_display_plan.md`, 2026-12-27)
was merged in as §4, so that there is one plan; status brought up to
date 2026-12-30.

Status (2026-12-30):

- **Stage 1** (merge into master): done 2026-12-21, pull request #155
  (§2).
- **Stage 2** (storm properties): S1 to S6 done on `titandp-devel`,
  S7 to S9 deferred (user, 2026-12-27) until the properties built so
  far are fully tested and their results displayed. Added 2026-12-30,
  for the display: the dominant PID class and group per layer. The
  step status is kept only in the storm properties plan, §9 (§3).
- **Stage 3** (Lucid TITAN display): L1 to L6 done 2026-12-27; the
  basic display works. L7, extensive testing on TitanDP data, **in
  progress** since 2026-12-29, with the user's changes recorded in
  §4.8.2 (among them, 2026-12-29, the Titan menu of four windows in
  place of the tabbed dialog). **Next:** L8, refine and polish,
  before the display goes to users for testing (§4.8).
- **Sync with master:** after L8 (§2.1).
- **Stage 4** (day boundary): after stages 2 and 3 (§5).

Phase 1 (plan M0 to M10) is done: TitanDP gives the same storms and
tracks as Titan v5 on the test days, and Rview and TimeHist show them
through `TitanServer`. This page covers what comes next, in the order
the user set (2026-12-21):

1. Merge the TitanDP work into master, and into the next release
   (§2).
2. Dual-polarization and other enhanced storm properties in TitanDP
   (§3): Phase 2 of the design.
3. Display of the storms, tracks and new properties in Lucid (§4):
   the start of Phase 3.
4. Then the day boundary: replacing the v5 overlap restart (§5),
   designed in
   [TitanDP_day_boundary_design.md](TitanDP_day_boundary_design.md).

All the work, Lucid included, goes on `titandp-devel` (user,
2026-12-27: `lucid-devel` dropped).

The design documents number their decisions separately, so this page
names the set with the number: "properties D7" is in the storm
properties plan, "day boundary D6" in the day boundary design, and
"display D4" in §4.9 of this page.

Related: [TitanDP_storm_properties_plan.md](TitanDP_storm_properties_plan.md)
(stage 2), [TitanDP_storm_props_impl.md](TitanDP_storm_props_impl.md),
[TitanDP_props_list.md](TitanDP_props_list.md),
[TitanDP_netcdf_io_design.md](TitanDP_netcdf_io_design.md)
(§6 phases, §3.3 extension columns),
[TitanDP_implementation_plan.md](TitanDP_implementation_plan.md),
[TitanDP_class_map.md](TitanDP_class_map.md) (the classes, and how
storms are held in memory),
[TitanDP_tests.md](TitanDP_tests.md),
[TitanDP_test_log.md](TitanDP_test_log.md),
`codebase/apps/displays/src/Lucid/docs/review_2026-12-21.md` (the general
Lucid review).

## 1. Why this order

- **The DP work is what TitanDP is for.** The day boundary is a
  cleaner way of doing something v5 already does acceptably, so it can
  wait.
- **The two changes barely touch each other.** The new properties add
  columns to the storms file (compiled `dp_` columns and extension
  columns). The day boundary changes the tracks file (links), the
  tracking state at midnight and the run loop. Neither changes the
  other's tables.
- **The parity tests stay valid through stage 2.** No stage 2 change
  alters a v5 column (properties D14), every new property group is
  off by default, and reflectivity-only identification stays. So
  `run_titandp_parity.sh` and `compare_tserver.sh` can be run after
  every change, as now, and catch any regression in the v5 part.
  Stage 4 then changes the reference (a continuous v5 run), once.
- **Merging early was low risk to legacy code.** Almost all of the
  work is new code (`libs/titan/src/TitanDP`, `include/titan/dp`, the
  new apps). The changes to shared code are few, listed in §2, and the
  v5 paths through them were checked byte for byte.

What deferring the day boundary costs:

- Files written before stage 4 have the overlap scans, so every reader
  built in stages 2 and 3, Lucid included, has to handle them, and
  keep handling them for those files. `TitanServer` does, and so does
  Lucid: `TitanSnapshot` (`TitanSnapshot.cc`, the scan list) drops a
  day file's overlap scans when the previous day is loaded, and keeps
  them when it is not (display D9).
- Lucid shows a track that crosses midnight as two tracks until
  stage 4. All of Lucid's day-file handling is in `TitanSnapshot`, so
  that is the one place stage 4 changes there (§5).

## 2. Stage 1: merge into master (done)

At the time, `titandp-devel` was 46 commits ahead of master, and master
1 ahead (a docs link). Shared code the branch changed, outside the new
TitanDP directories:

| Code | Change | Checked |
|---|---|---|
| `libs/titan` `TitanServer` | serves TitanDP files; class layout changed, so apps using `libtitan.so` must be rebuilt with it | v5 serving byte for byte against the 2026-12-16 build (`compare_tserver.sh` check 4) |
| `libs/titan` `TitanTrackFile` | range check in `ReadComplexParams` | single-track fix, 2026-12-21 |
| `libs/titan` `TitanFile` (v5 NetCDF) | NetCDF groups nested as in the TITAN data model (`87b8dbeeb`): **the layout of the v5 NetCDF files changes**, for any other reader of them | parity runs; accepted with a release note (§6). Readers in lrose-core go through `TitanFile`, so they follow the change; outside readers (scripts) are warned by the release note |
| `libs/titan` `storm.h`, `track.h` | no longer include the unused v6 headers | clean CMake build, step 2 |
| `apps/titan` `Titan` | `Sounding.cc` debug level; `paramdef.Titan` text | user's log diff, 2026-12-20 |
| `apps/titan` `Tstorms2NetCDF` | file handling fix (`5237ef5ef`) | parity runs |
| `apps/titan` `PrintTitanFiles` | for `.nc` input: prints storms and tracks by default, fills the track scan index | parity runs |
| `apps/mdv_utils` `MdvSim` | NetCDF copy path and archive-time replay | the M7 restart tests |

Steps, as done:

1. Merge master into `titandp-devel`.
2. A clean CMake build of everything (new build dir), to catch any
   code that relied on the v6 headers coming in through `storm.h` or
   `track.h`, and any target missing the new sources.
3. The legacy build (`tools/build_lrose_legacy.py`) of `libs/titan`,
   the TitanDP apps, and the changed apps. Since 2026-12-22 the
   legacy build is no longer maintained (`CLAUDE.md`,
   `docs/cmake/cmake_transition_status.md`), so later merges skip
   this step.
4. The tests: `TitanDPTest`, `check_includes.sh`, the parity run,
   `compare_tserver.sh`, the retrack test. Record in the test log.
5. A pull request into master, for review; merge by the user.

**Done** 2026-12-21: steps 1 to 4 passed at `54013edde` (test log);
pull request #155 merged into master as `2964f913d`.

TitanDP went into the release with this merge (user, 2026-12-21),
marked as under development in its docs, help text and the release
notes, since the file format will still gain columns (stages 2 and
4). Readers key on which variables are present (`Constants.hh`), so
files written now stay readable. The release notes
(`release_notes/ReleaseNotes_next.md`, "Titan" and "MdvSim") cover
TitanDP, `TitanServer`'s new reader, the v5 NetCDF layout change and
the fixes.

### 2.1 Syncing with master

`titandp-devel` stays the working branch, synced with master at
intervals (master merged in, and the branch merged into master). Each
sync to master: a clean CMake build, the tests of step 4, and a test
log entry.

**Next sync** (user, 2026-12-28): after the Lucid TITAN display has
been tested and refined (L7 and L8, §4.8). On 2026-12-28 the branch
was 55 commits ahead of master (68 on 2026-12-30, with the L7
changes and the dominant PID), with master merged in (`e5209ec21`):
the stage 2 properties (S2b to S6d), the file rename to
`YYYYMMDD.titandp.storms.nc` and `YYYYMMDD.titandp.tracks.nc`
(`c4a6b4a0f`), and the Lucid TITAN display (L1 to L6). The release
notes were brought up to date with the branch on 2026-12-28; check
them again before the pull request.

## 3. Stage 2: enhanced storm properties

The detailed plan, and the **only place the step status is kept**, is
[TitanDP_storm_properties_plan.md](TitanDP_storm_properties_plan.md)
(§9; decisions D1 to D14 in §10), from the user's notes of 2026-12-23
(`TitanDP_prompt.txt`). It widens Phase 2 of the design beyond the
dual-pol fields to model, terrain, convectivity (ECCO) and lightning
data, and to the three data paths: (a) `RadxCartDP -> TitanDP`, (b)
through `MdvMergeDP`, and (c) external sources such as MRMS. This
section keeps only the outline.

How the design's Phase 2 items came out:

1. **Read a field only if it is used.** Done in S2: an
   `ancillary_input_fields` registry by role replaces the reserved
   field-name params, and `DpFields` reads only the fields the enabled
   property groups need.
2. **Compiled and extension columns** (properties D1, D2). Properties
   with a fixed definition are compiled, in `DpProps` embedded in the
   gprops row, written with the prefix `dp_`. Those driven by params
   (generic field statistics, PID class and echo type fractions,
   fixed-bin histograms) are extension columns, 2-D where they have a
   class or bin dimension, with their labels and settings in a
   `dp_params` group.
3. **Per-layer and histogram statistics**: layer extension columns
   and fixed-bin histograms, as options (S6).
4. **Promotion** of useful extension columns to compiled fields, after
   a review with the user on the test days (S10).
5. **DP-based identification** (e.g. PID masks): not in stage 2;
   reflectivity-only identification stays.
6. **Model winds with the storm**, so retracking needs no model data
   (design §3.6): stored with the storms (S3b, properties D7).

Where stage 2 stands (2026-12-30): S1 to S6 are done (the temperature,
precip flux, terrain and data quality, model wind, PID, echo type,
ZDR/KDP column, layer, histogram and field statistics properties).
On 2026-12-30, for the time-height display, the layers gained the
dominant PID class and group (`pid_dominant`, `pid_dominant_frac`,
`pid_dominant_group`, with the group table `pid_group_code` /
`pid_group_label` in `dp_params`; storm properties plan §5.9). S7
(lightning), S8 (rotation) and S9 (path (c)) are deferred until the
properties built so far are fully tested and their results displayed
(user, 2026-12-27). The Lucid work of §4 is how they are displayed,
so the S10 review with the user follows L7 and L8, on Lucid.

Testing (storm properties plan §8):

- **v5 parity** after every step, with all options off and with all
  on (`TitanDP.dp_all_on`, v5 columns only): the v5 part must not
  change (properties D14).
- **Independent check** (`dpcheck/`): a Python script that recomputes
  each property for some storms from the input volumes and the storm
  runs.
- **Run time** (user, 2026-12-28): **logged, not pass/fail.** The run
  time, options off against on, per property group where practical,
  is recorded in the test log from the test runs, so that it can be
  followed. Optimizing for speed waits until the system is more mature.
  (The earlier target of about 1.3 times v5 with every group on is
  dropped as a test criterion; with S2b, all groups on is about 7.7
  times, from decoding the extra fields, storm properties plan §9.2.)
- **DP regression check** (S11): once the properties are judged solid,
  a frozen TitanDP baseline for the `dp_` and extension columns,
  beside the v5 parity check, not in its place.
- `PrintTitanDP` prints the new columns. `TitanServer` leaves them out
  (v5 has no place for them), except `dp_ltg_count`, which
  `TitanDPToV5` serves as v5's `ltg_count`.

Data: the KFTG test volumes from `RadxCartDP`, regenerated with the
fixed ECCO heights (properties D8; the two-day parity was rerun on
them, `1c42b148c`, and the v5 baseline was unchanged), hold the DP,
rate, ECCO, model, terrain and coverage fields. Still needed, for the
deferred steps: an `AzShear` field in RadxCartDP and a case with
rotation (S8, properties D6), lightning for the test days (S7,
properties D10), an MRMS case (S9).

## 4. Stage 3: the Lucid TITAN display

Rview- and TimeHist-type displays in Lucid, reading TitanDP files,
showing the storms, the tracks and the new storm properties. Rview and
TimeHist stay as they are, as the v5 reference (user, 2026-12-20).
Lucid is the Qt replacement for CIDD, with its own docs
(`codebase/apps/displays/src/Lucid/docs`).

History: the general review of Lucid was done 2026-12-21
(`review_2026-12-21.md`: bugs, cleanup, signals and slots, RGBA image
fields, which went in with pull request #157). The plan for the TITAN
display followed on 2026-12-27, from reviews of Rview, TimeHist, Lucid
and the `titan_dp` reader library (summarised in §4.2), with the
user's decisions display D1 to D11 (§4.9). L1 to L6 were done the same
day (§4.8).

### 4.1 The user's design points (2026-12-27)

1. **A TITAN dialog** controls the track selection and the display.
   Things Rview does with double clicks and left/middle/right buttons
   (complex, simple or partial track; off/limited/all) become explicit
   controls.
2. **Time from the Lucid time controller**, with one TITAN scan at a
   time.
3. **Tracks and storms in the horizontal view**, if selected in the
   dialog.
4. **Time histories in a separate window**, if selected in the dialog:
   one window with several panels, not TimeHist's separate pop-ups,
   with menus to control what is plotted and how.

### 4.2 What the reviews found (2026-12-27)

#### 4.2.1 Rview (plan view)

- Reads through `DsTitan` with "all tracks at time": every complex
  track alive at the scan, with all its entries, past and future. No
  cache; everything is read again on each trigger.
- Draws, per complex track, relative to the current scan: past and
  future storm shapes, the current shape, forecast shapes (centroid
  moved by `dval_dt` x lead time, scaled by sqrt of the forecast area
  ratio, steps of `forecast_interval`), vectors between successive
  centroids and from parents to children (splits and mergers),
  forecast vectors, and annotations (speed, max dBZ, VIL, tops, track
  numbers, hail metrics). Shapes: ellipses, polygons, runs, or a node
  icon; optional fill.
- Colours encode only past / current / future / forecast, and selected
  versus dimmed; never a storm property.
- **Rview never decides which track was picked.** A double click
  exports the position and the type (left simple, middle partial,
  right complex) through shared memory; TimeHist picks the entry with
  the nearest centroid, over every entry of every track, at any time,
  with no distance limit.
- "Partial" track (`TitanPartialTrack`): the part of the complex
  family connected to the clicked simple track within a window around
  the current time (past 20 min, future 60 min by default).
- Time steps are fixed clock steps (`scan_delta_t`), then snapped to
  the first scan before; irregular scans can be repeated or skipped.

#### 4.2.2 TimeHist (time histories)

- Five top-level X windows: a time scale (past / current / future /
  forecast bars), a time series of up to five properties (volume,
  area, precip flux, mass, VIL) on stacked log-decade axes with
  forecasts, a time-height image (max dBZ, mean dBZ, % mass or
  vorticity per layer, with top, base, height of max dBZ and centroid
  traces), a dBZ distribution (stacked % volume or area per histogram
  bin per scan), and a "union" plot (hail metrics or float add-ons).
- **No branches:** for a complex or partial track every entry at a
  scan is summed (or maxed) into one value; parallel storms become one
  series, and VIL is summed across storms.
- Current time is a short tick on the x axis; a double click jumps
  both apps to that scan.
- Worth keeping: the property set, forecasts from `dval_dt`, the
  time-height image, the dBZ distribution, double click to jump.
  Not worth keeping: the separate windows, mouse-button semantics,
  shared memory, log-decade stacking, the research fits, case tracks,
  PostScript copy.

#### 4.2.3 The `titan_dp` library

- `PairReader::read(storms, tracks, Dataset&, TrackSet&)` reads a day
  pair, truncated to the scans committed in both. Scans, gprops,
  gprops extension columns and the whole tracks file are read whole
  (about 0.05 s for a 30 MB storms file); layers, histograms and runs
  per scan on demand (`readScanDetails`). A display must use
  `Dataset(largeN)`: the default keeps details for only 2 scans.
- Storm to track: the entry row index equals the gprops row index.
  `stormsForSimple`, `simplesForComplex`, `parentsOf`, `childrenOf`.
- Columns: compiled through `forEachField<GpropsRow>`, extension
  through `gpropsExt().findColumn()`, layer extension through
  `layersExtSchema()` / `layerExtValue()`; 2-D columns are labelled
  only by sharing a dimension name with a `dp_params` array
  (`pid_class_label`, `echo_type_label`, `<p>_hist_bin_lower`).
- Real time: no incremental read; `readCommitInfo()` (modify code,
  scans committed) is the cheap change check. Readers must open, read
  and close. Not thread safe: read into a private Dataset in a worker,
  hand it over whole.
- Day boundary: until stage 4, each day file begins with an overlap
  hour (scans before the file's day) whose tracks restart; a track
  crossing midnight is two unrelated tracks.
- **Missing for a display:** time-to-scan lookup, one column catalog by
  name, geometry (ellipse, polygon and run outlines, forecast shapes,
  storm grid to lat/lon), multi-day handling, family traversal.

#### 4.2.4 Lucid, before L1

- `GuiManager` (QMainWindow) owns the menus, `HorizView`, `VertManager`
  (a second QMainWindow), `TimeControl` (non-modal QDialog), the click
  report dialog, `MovieManager`. Notifications are signals; workers
  never touch GUI objects; views take state pushed in (no
  `GuiManager*`); new code should not add to `GlobalData`.
- Products: a params-driven Products menu; `ProductMgr` reads SPDB in
  `QThread`s (one in flight per product, generation check, snapshot
  swap, retry timer) and emits `productsChanged` -- the template for a
  TITAN loader. Rendering into a cached layer `QImage` in `WorldPlot`,
  composited in `HorizView::paintEvent`; points go lat/lon ->
  `MdvxProj::latlon2xy` -> `WorldPlot::getPixelPointF`.
- Time: `TimeControl` builds an explicit list of frames
  (`TimelineFrame {start, mid, end}`), regular then; fields are read at
  the frame mid. `<` / `>` and the arrow keys call `goBack1()` /
  `goFwd1()`. There was no API to select an arbitrary time.
- Mouse: left drag zooms, left click reports values
  (`clickReportAvailable`, with world x/y and lat/lon), middle pans,
  right draws vertical-section routes. No free button.
- Movies and automatic images wait for `pendingDependencies()`; a new
  layer must report readiness there, and must be drawn for the frame
  of the data shown (`_renderFrame`), not the newest selected time.
- No plotting library: no Qt Charts, no QCustomPlot. `TimePlotWidget`
  is the time controller's canvas, not a data plotter.
- `libtitan` was not linked; TITAN appeared only as Symprod products
  from Tstorms2Symprod.

### 4.3 Architecture

New code in the Lucid app (no library moves without a second user,
display D7).

```
  TitanReadThread (QThread)        reads day pairs into a TitanSnapshot
        |
  TitanManager (QObject, owned by GuiManager)
        holds:  shared_ptr<const TitanSnapshot>, TitanSelection,
                TitanOptions, current scan
        emits:  dataChanged, selectionChanged, optionsChanged,
                currentScanChanged
        |                     |                         |
  TitanDialog (QDialog)   HorizView TITAN layer    TitanHistWindow
  settings and summary     TitanRenderer           (QMainWindow)
  windows, one per page                             panels x N
```

- **`TitanSnapshot`** (immutable once built): the `Dataset` and
  `TrackSet` of the days loaded, plus what the library lacks:
  - the scan list across days, with the overlap scans of each day
    dropped in favour of the previous day's file (as `TitanServer`
    does), and time-to-scan lookup by binary search;
  - per scan, its storms and their track numbers;
  - the **column catalog**: every storm column by name -- compiled
    (`forEachField`), extension (1-D and 2-D), layer, histogram --
    with units (`resolveUnits`), long name, width, and, for a 2-D
    column, its labels from `dp_params` by dimension name; so a new
    column needs no display change;
  - family helpers: the simple tracks of a complex track alive at a
    scan; the partial track (§4.5.3).
- **`TitanReadThread`**, like `SymprodReadThread`: reads the day pairs
  covering the time controller's range in a worker, with the
  library's bounded lock waits, and hands the snapshot to the GUI
  thread. Details (layers, histograms, runs) are read for every scan
  at load (L2).
- **Real time:** a `TitanManager` timer (`titan_check_interval_secs`)
  starts a check in a `TitanReadThread`, which calls `readCommitInfo()`
  on each loaded day's pair and re-reads when a day file appears or a
  modify code or committed scan count changes (`_latest_data_info` is
  not used). No incremental read; a whole day reads in well under a
  second.
- **Geometry:** storm grid -> lat/lon through `MdvxProj` (from
  `TitanDPToV5::convert(Grid)`), then the display projection; ellipse
  and polygon outlines; run rectangles; forecast shapes from `dval_dt`
  (shift by the smoothed centroid velocity x lead time, scale by
  sqrt(forecast area / area), as Rview).
- **Build:** `libtitan` linked in Lucid's `CMakeLists.txt`; the
  `titan_*` and `titan_hist_*` params in `paramdef.Lucid`.

### 4.4 The Titan menu and windows

The **Titan** menu on the main menu bar (present only when the param
`titan_active` is set, default off) opens four windows, in this order
(user, 2026-12-29; until then a single TITAN dialog with tabs, opened
by a TITAN action on the menu bar, moved out of the Products menu
after L3):

1. **Plan view settings**
2. **Track selection settings**
3. **Time history** (§4.7)
4. **Data summary**

Each window is separate, a Qt child of the main window (`GuiManager`),
so each is shown and raised on its own; each is created on first use
and placed then beside the main window, staggered in the menu's order.
The three settings and summary windows are one class, `TitanDialog`,
built with one page (`TitanDialog::Page`); they take state from
`TitanManager` and report through signals. The time history window is
`TitanHistWindow`.

- **Data summary:** the directory (`titan_data_dir`), with Apply and
  Reload; status (days loaded, scans, latest scan time, errors --
  Lucid has no status bar); the timeline; the days and the track
  counts; the catalog of the columns in the files.
- **Track selection settings:**
  - track type: complex / simple / partial (radio buttons); partial
    past and future periods;
  - "Select by clicking in the plan view" (§4.5.2);
  - all tracks with the others dimmed, or the selected track only;
  - a table of the tracks at the current scan (complex and simple
    numbers, age, volume, max dBZ, ...), sortable, so a track can be
    chosen without clicking;
  - the selection shown (complex/simple number, start, duration), and
    Clear.
- **Plan view settings:** show TITAN on/off; shape (ellipse / polygon /
  outline / node; outline is the edge of the storm's grid cells, from
  its runs, param value `TITAN_SHAPE_RUNS`); fill; current, past and
  future (off / limited, with the period / all); forecast (off /
  limited / all, steps and interval); track vectors; forecast
  vectors; annotation (display D11), from a list headed by the
  `titan_annotation_choices` entries (§4.8.2); later, colour (Rview's past/current/future scheme, or, in L8,
  the current storms coloured by any column, display D10).
- **Time:** no window; the time controller holds the scan-frame switch
  (§4.6).

Settings are saved in the params file (the `titan_*` params), so a
session starts as it was left.

### 4.5 Plan view

#### 4.5.1 Drawing

A TITAN layer, a `QImage` like the products layer, composited in
`HorizView::paintEvent` after the products. `TitanRenderer` draws it
from plain inputs (snapshot, options, selection, current scan,
`WorldPlot` transform, km across screen) -- no `GlobalData`. It is
redrawn on `dataChanged`, `selectionChanged`, `optionsChanged`, a new
frame, and zoom or resize. It is drawn for the frame of the data
shown (`_renderFrame`), and reports readiness to
`pendingDependencies()`, so movie frames and automatic images wait for
it.

What is drawn, as in Rview (§4.2.1), relative to the current scan:
past, current and future shapes; forecast shapes and vectors; track
vectors, including parent-to-child links; annotations. New: any
column as the annotation, DP columns (for example
`convective_vol_frac`, `zdr_col_ht`) included; colouring by a
property (L8).

#### 4.5.2 Picking a track

- When "Select by clicking" is on in the Track selection settings
  window, a left click in the plan view picks a storm at the
  **current scan**: the storm whose shape contains the point, else
  the storm whose projected-area centroid (`proj_area_centroid_x/y`)
  is nearest, within 12 pixels; nothing if none (display D4). The
  click report still works as before.
- The type (complex, simple, partial) comes from the Track selection
  settings window, not the mouse button.
- Hovering to show the storm under the cursor (track numbers and a
  few properties), as product picking does: L8.

#### 4.5.3 Track types

- **Complex:** every simple track of the complex track.
- **Simple:** the one simple track.
- **Partial:** as `TitanPartialTrack`: the simple tracks of the
  family within [scan - past, scan + future], connected to the picked
  one through parent/child links in that window. Reimplemented on
  `TrackSet` (the library class works on `DsTitan` data).
- The selection is kept as the user moves in time; it is cleared if
  the track is not in the loaded days.

### 4.6 Time

Lucid's time controller stays the clock. The **current TITAN scan** is
the scan matched to the frame shown: the scan nearest the frame mid,
within the frame; none if no scan falls in the frame.

For one scan at a time, two options were considered; the user chose
(a) (display D2):

- **(a) Frames from scans (chosen, done in L4).** The "TITAN scans?"
  option in the time controller (`titan_frames_from_scans`) builds the
  frame list from the scan times in the movie range, instead of a
  regular interval: each frame is centred on a scan, its edges halfway
  to the neighbours. The step buttons, the arrow keys, the slider and
  the movie loop all go scan by scan, and the field is read at exactly
  the scan time, so the radar volume shown is the one TITAN used.
- **(b) Step hook** (not chosen). `goBack1()` / `goFwd1()` consult a
  hook and move to the frame containing the next or previous scan.
  Simpler, but with regular frames two scans can share a frame, or a
  frame can have none.

A double click in a time-history panel's data area selects the
frame closest to the time clicked (`TimeControl::selectTime(t)`: the
frame whose scan time, with scan frames, or else start time is
nearest); if the time is outside the timeline, the timeline moves to
centre on it first.

### 4.7 Time-history window

`TitanHistWindow`, a `QMainWindow` like `VertManager`, opened from the
Titan menu (Time history), with key presses forwarded so that the
arrow keys still step time. It shows the selected track:

- **One window, a vertical stack of panels** sharing the time axis
  (track start to end, plus the forecast), with a full-height line at
  the current scan across all panels, moving with the time controller.
  Double click selects the frame closest to the time clicked.
- **Menus:** Panels (add by type; per panel, also on a right click:
  columns, traces for a time-height, log scale for a time series, y or
  colour scale range, move up/down, remove), View (forecast, legend,
  and the Simple tracks and Family combined toggles), File (save
  image, close). The panel set is saved in the params
  (`titan_hist_panels`, with `columns`, `log_scale`, `traces`,
  `scale_min`, `scale_max`).
- **Panel types:**
  1. **Time series:** one or more 1-D columns from the catalog (2-D
     elements as `name[k]`), linear or log, own y axis, a legend;
     forecast extensions from `dval_dt`, dashed, where the column has
     a rate (volume, area, mass, precip flux, top, max dBZ).
  2. **Time-height:** any layer column, compiled or DP extension (max
     dBZ, mean dBZ, % mass, vorticity; temperature, ZDR and KDP means,
     PID and echo type fractions), as a colour image on one height
     grid, with a colour scale, and storm-column traces: top, base,
     height of max dBZ, centroids, the freezing level
     (`dp_freezing_level_ht`). The category columns `pid_dominant` and
     `pid_dominant_group` (2026-12-30) get a colour per class or group
     and a legend instead of a colour scale. PID and, optionally, dBZ
     panels take the colours of the main window's fields
     (`titan_hist_pid_color_field`, `titan_hist_dbz_color_field`,
     §4.8.2).
  3. **Stacked distribution:** a 2-D column over time, the fraction of
     the family's volume per bin or class at each scan, labelled from
     `dp_params`: the dBZ histogram (`dbz_hist`, from the `hist`
     table), `pid_vol_frac` by class, `echo_type_vol_frac`, the `<field>_hist_vol` bins. Ordered
     bins on a colour ramp, classes in the palette, the legend listing
     those that occur.
  4. **Profile** (later): a 2-D column against height at the current
     scan, for example the model wind profile.
- **Defaults** reproduce TimeHist's useful plots: four time series
  (volume, area, precip flux, mass), on a log scale since 2026-12-29;
  a max dBZ time-height with the top, base, height of max dBZ and
  freezing level traces; the `dbz_hist` distribution.
- **Branches** (display D5): for a complex or partial track, the time
  series show one trace per simple track (distinct colours, mergers
  and splits visible), with the family combined (each switched on or
  off by the View menu toggles Simple tracks and Family combined, at
  least one on; `titan_hist_branches` sets them at the start); the time-height and
  stacked panels show the family combined per scan. Combining follows
  a rule per column (`TitanHistory`): extensive quantities (volume,
  area, mass, flux, counts) summed; maxima (max dBZ, top, hail
  metrics, `*_max`) maxed; minima (base, `*_min`) minned; fractions
  and means volume-weighted (per layer, weighted by layer area);
  `pid_dominant`, `pid_dominant_group` and `pid_dominant_frac` the
  value of the storm with the most area in the layer (2026-12-30).
  The rule comes from a small table by column name pattern,
  volume-weighted mean by default.
- **Drawing:** on `WorldPlot` (display D6): one `WorldPlot` per panel,
  for the world-to-pixel transform, axes and legends, with a time axis
  (from HawkEye) and a log10 axis added; no new Qt module.
- **One canvas** (user, 2026-12-27): all panels are drawn on a single
  widget. Each panel's `WorldPlot` gets its own area of that canvas,
  through `setWindowGeom(width, height, xOffset, yOffset)`, as Sprite
  lays out its A-scopes (`SpriteWidget::resizeEvent`). The layout is
  recomputed on resize and when panels are added, removed or moved.
  Saving an image grabs the one canvas, so the image holds every panel,
  and the shared time axis and current-scan line line up across panels
  by construction.

### 4.8 Steps

Each step is reviewed before it is committed, as for the storm
properties. Checks are interactive (Lucid has no GUI tests), on the
KFTG test window; for the v5 properties, by eye against Rview on the
same files (Rview reads TitanDP days through `TitanServer`).

| Step | Content |
|---|---|
| L1 | Done 2026-12-27. `libtitan` linked; `TitanSnapshot`, `TitanReadThread`, `TitanManager`; the dialog's Data tab; a debug dump of scans and the column catalog. Also a shared NetCDF/HDF5 lock (`NetcdfLock`), taken by `MdvReader` and the TITAN reader, since neither library is thread-safe |
| L2 | Done 2026-12-27. Plan view: the TITAN layer (`TitanRenderer`) for all tracks alive at the frame's scan: current, past, future and forecast shapes (ellipse, polygon, runs, node; optional fill), track and forecast vectors, annotation of the current storms (Rview's choices or any storm column); the dialog's Plan view tab and the `titan_*` params; readiness for movies and images (`readFinished`). Details are read for every scan at load (0.1 to 0.6 s on the test data) |
| L3 | Done 2026-12-27. Selection (`TitanSelection`): complex, simple or partial track (Rview's rule, on `TrackSet`); click picking in the plan view (shape as drawn, else nearest centroid within 12 px); the dialog's Selection tab with a sortable track table at the current scan; the selected track drawn on top, wider, the others dimmed (unselected tracks at 60% opacity, annotation not dimmed) or hidden. Also the param `titan_active` (default off), and the TITAN action moved to the main menu bar |
| L4 | Done 2026-12-27. Time: frames from the TITAN scans (§4.6); `TimeControl::selectTime(t)`. The main menu's "Movie" renamed "Time" |
| L5 | Done 2026-12-27. Time-history window, time-series panels, menus, `titan_hist_*` params; `WorldPlot` time and log10 axes (§4.7) |
| L6 | Done 2026-12-27. Time-height and stacked-distribution panels; add panel by type; Traces and range settings per panel; TimeHist's default panels (§4.7) |
| L7 | **In progress** (from 2026-12-29). Extensive testing on TitanDP data (§4.8.1); findings and the user's changes into §4.8.2 |
| L8 | Refinement and polish: the fixes and changes from L7, then colour by property (display D10), the hover readout (§4.5.2), real-time refresh checked live, and docs (Lucid's user docs and help text). Then the sync with master (§2.1), and the display goes to users for testing |

#### 4.8.1 L7: the tests

On TitanDP output for the KFTG test days, with every property group
on (the `TitanDP.dp_all_on` params) so that every column type is
present, and with every group off (older or v5-only files). Results go
in the test log.

- **Data and days:** the two test days, and a window across midnight:
  overlap scans dropped when the previous day is loaded, kept when not
  (display D9); a track crossing midnight shown as two tracks. A
  missing directory, an empty day, a day with no storms, files being
  written.
- **Column catalog:** every column a file holds is listed (compiled,
  1-D and 2-D extension, layer, histogram), with its units and long
  name; 2-D columns labelled from `dp_params`; files without the DP
  columns still load.
- **Plan view, v5 properties against Rview** on the same files: shapes
  (ellipse, polygon, runs, node), past/future/forecast, track and
  forecast vectors, parent-to-child links, annotation.
- **Plan view, DP properties:** annotation by DP columns, format per
  column.
- **Selection:** complex, simple and partial (against Rview's partial
  track); picking near close or overlapping storms; the track table
  and its sort; the selection kept through time, cleared when the
  track leaves the loaded days.
- **Time:** scan frames on and off, stepping, slider, movie loop,
  double click in the history window, arrow keys in the history
  window, irregular scan intervals.
- **Time-history window:** each panel type with each kind of column,
  DP ones included; branches and the family combination rules
  (summed, maxed, volume-weighted) checked against `PrintTitanDP` for
  a few scans; forecasts; log and linear; panel add, remove, move;
  save image; the panel set saved and restored.
- **Params:** the `titan_*` and `titan_hist_*` settings saved and
  restored.
- **Movies and automatic images** wait for the TITAN layer.
- **Real time:** TitanDP running on an `MdvSim` replay (as in the M7
  restart tests), with Lucid re-reading on each commit.
- **Load time and memory**, logged, not pass/fail (as for TitanDP's
  run time, §3).

#### 4.8.2 L7 findings

To be filled in during L7: each finding, and whether it is fixed in L8,
deferred, or dropped (user's call).

- **2026-12-29, user:** the main menu's "TITAN" becomes a **Titan**
  menu of four separate windows (Plan view settings, Track selection
  settings, Time history, Data summary), in place of the tabbed
  dialog and its Time history menu bar action (§4.4). Done.
- **2026-12-29, user:** the Track selection settings and Data summary
  windows open at the width of their tables. Done.
- **2026-12-29, user:** the time-history volume, area, precip flux and
  mass panels start on a log scale. Done.
- **2026-12-29, user:** the annotation choices at the top of the Plan
  view settings list come from a new param, `titan_annotation_choices`
  (name and label; the name as `titan_annotation` spells it, with
  `[k]` for an element of a 2-D column); the default is Rview's five.
  Done.
- **2026-12-29, user:** a toggle for the simple-track traces in the
  time histories: the View menu's Branches submenu (Simple tracks /
  Family combined / Both) becomes two toggles, Simple tracks and
  Family combined. Done.
- **2026-12-29, user:** a double click in a time-history panel's data
  area selects the frame closest to the time clicked; it used to
  select the frame holding the track's scan nearest the click. Done.
- **2026-12-30, user:** a dominant PID type per layer, for time-height
  plots of storm stage. TitanDP writes the layer columns
  `pid_dominant`, `pid_dominant_frac` and `pid_dominant_group`
  (`TitanDP_storm_properties_plan.md` §5.9). In Lucid, a time-height
  panel of `pid_dominant` or `pid_dominant_group` draws a fixed colour
  per class or group, with a legend of those present, in place of the
  colour scale; a family's storms are combined by taking, in each
  layer, the value of the storm with the most area there (and the
  same for `pid_dominant_frac`). Done; checked on a synthetic volume
  and on the KFTG days (a track of 35 simple tracks), not yet on a
  track with mergers in particular.
- **2026-12-30, user:** the PID panels in the colours of the PID field
  in the main window, and optionally the dBZ panels in those of the
  DBZ field. New params `titan_hist_pid_color_field` (default `auto`:
  the first field with "pid" in its name or colour map) and
  `titan_hist_dbz_color_field` (default `none`: the ramp over the
  data's range, which the user likes for dbz_max and dbz_mean). The
  PID classes take the map's colour at their codes, in the
  `pid_dominant` time-heights and the `pid_vol_frac` distributions;
  the PID groups the colour of a representative class. A dBZ map
  colours the dBZ layer columns and `dbz_hist`, with the map's
  colour scale and range. Done; checked on the KFTG days.
- **2026-12-30, user:** the main window's colour scales show the labels
  in the colour scale file (text after `!`, as in `pid.colors`),
  centred in each swatch, as CIDD did; the qtplot `ColorMap` reader
  had dropped them. The time-history PID legends name the classes by
  the same labels ("gr/sm-hail"), which fit the margin. Done.

### 4.9 Decisions (user, 2026-12-27)

- **Display D1. Data:** TitanDP files only, from a local directory; no
  support for v5 files (Rview stays the v5 display). No remote server
  for now.
- **Display D2. One scan at a time:** the time controller's frames
  become scan-based: (a) frames from scans (§4.6).
- **Display D3. Click selection:** a plain left click when "Select by
  clicking" is on in the dialog (the click report still works), for
  now.
- **Display D4. Pick rule:** inside a current-scan shape, else the
  nearest projected-area centroid (`proj_area_centroid_x/y`, the best
  of the centroids for a plan view) within a pixel tolerance; never a
  past or future position.
- **Display D5. Branches in the time histories:** per-simple-track
  traces in the time series, the family combined in the image and
  stacked panels (§4.7); to be tried and judged by how it looks (in
  L7).
- **Display D6. Plotting:** on `WorldPlot`, which keeps the details
  under our control; no Qt Charts or other new dependency.
- **Display D7. Code:** in the Lucid app; the reader helpers (time
  lookup, column catalog, geometry, families) stay there until a
  second user needs them.
- **Display D8. Partial tracks:** as Rview: the connected part of the
  family within past/future periods around the current scan.
- **Display D9. Days:** load the days the time controller covers;
  drop the overlap scans in favour of the previous day; tracks still
  restart at midnight. To be cleaned up with the day-change overlap
  (stage 4).
- **Display D10. Colour by property:** in L8, after the plan view has
  been checked against Rview (L7): the current-scan storms coloured by
  a chosen column from a colour scale (filled or outlined), past,
  future and forecast shapes keeping Rview's colours, with a second
  colour bar. **Open:** where each column's scale comes from (a scale
  file per column, or fitted to the values shown), and where the
  colour bar goes.
- **Display D11. Annotation:** text annotation of track properties
  helps the user understand the important storm properties, so it is
  chosen from a menu in the dialog, not clicked through as in Rview.
  The menu offers Rview's choices (track numbers, speed, max dBZ, VIL,
  tops, the hail metrics) and any other column from the catalog, DP
  columns included, with a format per column. Done in L2.

### 4.10 Not in stage 3

- v5 storm files (Rview stays the v5 display).
- Remote access to TitanDP files.
- Following tracks across midnight (stage 4).
- TITAN in the vertical section.
- Forecast verification overlays, case tracks.

## 5. Stage 4: the day boundary

As designed in
[TitanDP_day_boundary_design.md](TitanDP_day_boundary_design.md): its
decisions (day boundary D1 to D6) first, then its steps 1 to 6. Notes
for doing it after stages 2 and 3:

- The storms file changes only by losing the overlap scans, so the DP
  columns are unaffected. The tracks file gains the link columns.
- If S8 (deferred) is done before stage 4: its supercell motion
  properties are track entry properties (storm properties plan §5.8),
  so a track that crosses midnight starts them again until the links
  are in.
- RETRACK across the boundary (day boundary §5.4) can use the model
  winds stored with the storms (properties D7) instead of reading
  model data.
- Lucid: `TitanSnapshot` changes to follow the links across days, and
  display D9 and the "two tracks at midnight" limit go (§1, §4.10).
- The parity reference becomes a continuous v5 run (day boundary D6).
  The DP columns have no v5 counterpart; the parity comparison
  already skips columns v5 lacks. The S11 DP baseline, if made by
  then, is remade on the continuous run, as a logged rebaseline.
- Files written before stage 4 still have the overlap scans; readers,
  Lucid included, keep handling them (day boundary design §4.5).

## 6. Decisions (user)

2026-12-21:

- **v5 NetCDF layout change:** accepted, with a release note (§2).
- **Branches:** keep `titandp-devel` as the working branch, synced
  with master at intervals, starting with stage 1.
- **Release:** TitanDP goes into the release with the stage 1 merge.
- **Stage 2:** the user starts that discussion after stage 1. Started
  2026-12-23; its decisions are in the storm properties plan, §10.
- **Lucid:** soon, partly in parallel with stage 2.

2026-12-27:

- **Branches:** `lucid-devel` dropped; all the work, the Lucid TITAN
  display included, goes on `titandp-devel`.
- **Stage 2:** S7, S8 and S9 deferred until the properties built so
  far are fully tested and their results displayed.
- **Lucid TITAN display:** display D1 to D11 (§4.9).

2026-12-28:

- **One plan:** the Lucid TITAN display plan merged into this page,
  renamed `TitanDP_plan.md` from `TitanDP_next_stage_plan.md`.
- **Next work:** test the Lucid TITAN display extensively on TitanDP
  data (L7), then refine and polish it (L8), before users test it.
- **Run time:** tracked and logged from testing, not a pass/fail
  criterion; speed optimization later, once the system is more mature
  (§3).
- **Sync with master:** after L8 (§2.1).

2026-12-29 and 2026-12-30:

- **Lucid TITAN display, during L7:** the Titan menu of four windows,
  log scales, `titan_annotation_choices`, the branch toggles, the
  double click, the dominant PID panels and the PID and dBZ colour
  maps; each recorded in §4.8.2.
