# Lucid: TITAN storm and track display (plan)

Plan, 2026-12-27; decisions D1 to D10 made by the user, 2026-12-27
(§9). Stage 3 of
[TitanDP_next_stage_plan.md](../../../../../../docs/titan/TitanDP_next_stage_plan.md)
(§4): Rview- and TimeHist-type displays in Lucid, reading TitanDP
files, showing the new storm properties. Rview and TimeHist stay as
they are, as the v5 reference. Work goes on `titandp-devel` (the user,
2026-12-27: `lucid-devel` dropped).

Based on reviews of Rview, TimeHist, Lucid and the `titan_dp` reader
library (2026-12-27), summarised in §2. The decisions are marked
**D1** etc. and listed in §9.

## 1. The user's design points (2026-12-27)

1. **A TITAN dialog**, opened from the Products menu, controls the
   track selection and the display. Things Rview does with double
   clicks and left/middle/right buttons (complex, simple or partial
   track; off/limited/all) become explicit controls.
2. **Time from the Lucid time controller**, perhaps with one TITAN scan
   at a time: when the dialog is open, single forward/back steps could
   go by scan instead of by frame.
3. **Tracks and storms in the horizontal view**, if selected in the
   dialog.
4. **Time histories in a separate window**, if selected in the dialog:
   one window with several panels, not TimeHist's separate pop-ups,
   with menus to control what is plotted and how.

## 2. What the reviews found

### 2.1 Rview (plan view)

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

### 2.2 TimeHist (time histories)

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

### 2.3 The `titan_dp` library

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

### 2.4 Lucid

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
  (`TimelineFrame {start, mid, end}`), regular now; fields are read at
  the frame mid. `<` / `>` and the arrow keys call `goBack1()` /
  `goFwd1()`. There is no API to select an arbitrary time.
- Mouse: left drag zooms, left click reports values
  (`clickReportAvailable`, with world x/y and lat/lon), middle pans,
  right draws vertical-section routes. No free button.
- Movies and automatic images wait for `pendingDependencies()`; a new
  layer must report readiness there, and must be drawn for the frame
  of the data shown (`_renderFrame`), not the newest selected time.
- No plotting library: no Qt Charts, no QCustomPlot. `TimePlotWidget`
  is the time controller's canvas, not a data plotter.
- `libtitan` is not linked yet; no TITAN code exists in Lucid. TITAN
  appears today only as Symprod products from Tstorms2Symprod.

## 3. Architecture

New code in the Lucid app (no library moves without a second user).
Names are provisional.

```
  TitanReadThread (QThread)        reads day pairs into a TitanSnapshot
        |
  TitanManager (QObject, owned by GuiManager)
        holds:  shared_ptr<const TitanSnapshot>, TitanSelection,
                TitanDisplayOptions, current scan
        emits:  dataChanged, selectionChanged, optionsChanged,
                currentScanChanged
        |                     |                         |
  TitanDialog (QDialog)   HorizView TITAN layer    TitanHistWindow
  controls                 TitanRenderer           (QMainWindow)
                                                    TitanPanel x N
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
    scan; the partial track (§5.3).
- **`TitanReadThread`**, like `SymprodReadThread`: reads the day pairs
  covering the time controller's range in a worker, with the
  library's bounded lock waits, and hands the snapshot to the GUI
  thread. Details (layers, histograms, runs) are read for the scans
  needed: all scans of the selected track for the time histories,
  the current scan (and its past/future window) for runs in the plan
  view.
- **Real time:** a `TitanManager` timer polls `readCommitInfo()` on
  the latest day pair (and `_latest_data_info`), and starts a re-read
  when the modify code or committed scans change. No incremental
  read; a whole day reads in well under a second.
- **Geometry** (`TitanGeom`): storm grid -> lat/lon through
  `MdvxProj` (from `TitanDPToV5::convert(Grid)`), then the display
  projection; ellipse and polygon outlines; run rectangles; forecast
  shapes from `dval_dt` (shift by the smoothed centroid velocity x
  lead time, scale by sqrt(forecast area / area), as Rview).
- **Build:** link `libtitan` in Lucid's `CMakeLists.txt`; new `.cc`
  files added to its sources; new params in `paramdef.Lucid`.

## 4. The TITAN dialog

The **TITAN** action on the main menu bar (present only when the
param `titan_active` is set, default off; moved out of the Products
menu after L3, user 2026-12-27) opens a non-modal `TitanDialog`,
parented to `GuiManager`, placed once beside the main window like
the click report. It takes state from `TitanManager` and reports
through signals. Tabs:

- **Data:** the directory (`titan_data_dir`), status (days loaded,
  scans, latest scan time, errors -- Lucid has no status bar), and
  "Show TITAN" on/off.
- **Selection:**
  - track type: complex / simple / partial (radio buttons); partial
    past and future periods;
  - "Select by clicking in the plan view" (§5.2);
  - a table of the tracks at the current scan (complex and simple
    numbers, age, volume, max dBZ, ...), sortable, so a track can be
    chosen without clicking;
  - the selection shown (complex/simple number, start, duration), and
    Clear.
- **Plan view:** which tracks (none / selected / all); shape (ellipse /
  polygon / runs / node); fill; past and future (off / limited, with
  the period / all); forecast (off / limited / all, steps and
  interval); track vectors; forecast vectors; annotation (D11);
  colour (Rview's past/current/future scheme, or the current storms
  coloured by any column, with a colour scale; D10); selected
  highlight (line width, dimming of the others).
- **Time:** step by scan (§6).
- **Time history:** open / close the window (§7).

Settings are saved in the params file (the `titan_*` params), so a
session starts as it was left.

## 5. Plan view

### 5.1 Drawing

A TITAN layer, a `QImage` like the products layer, composited in
`HorizView::paintEvent` after the products. `TitanRenderer` draws it
from plain inputs (snapshot, options, selection, current scan,
`WorldPlot` transform, km across screen) -- no `GlobalData`. It is
redrawn on `dataChanged`, `selectionChanged`, `optionsChanged`, a new
frame, and zoom or resize. It is drawn for the frame of the data
shown (`_renderFrame`), and reports readiness to
`pendingDependencies()`, so movie frames and automatic images wait for
it.

What is drawn, as in Rview (§2.1), relative to the current scan:
past, current and future shapes; forecast shapes and vectors; track
vectors, including parent-to-child links; annotations. New:
colouring by a property; any column as the annotation; DP columns
(for example `convective_vol_frac`, `zdr_col_ht`) as annotation or
colour.

### 5.2 Picking a track

- When "Select by clicking" is on in the dialog, a left click in the
  plan view picks a storm at the **current scan**: the storm whose
  shape contains the point, else the storm whose projected-area
  centroid (`proj_area_centroid_x/y`) is nearest, within a pixel
  tolerance; nothing if none (D4). The click report still works as
  now.
- The type comes from the dialog, not the mouse button.
- Hovering could show the storm under the cursor (track numbers and a
  few properties), as product picking does now; later.

### 5.3 Track types

- **Complex:** every simple track of the complex track.
- **Simple:** the one simple track.
- **Partial:** as `TitanPartialTrack`: the simple tracks of the
  family within [scan - past, scan + future], connected to the picked
  one through parent/child links in that window. Reimplemented on
  `TrackSet` (the library class works on `DsTitan` data).
- The selection is kept as the user moves in time; it is cleared if
  the track is not in the loaded days.

## 6. Time

Lucid's time controller stays the clock. The **current TITAN scan** is
the scan matched to the frame shown: the scan nearest the frame mid,
within the frame (the field shown is also read closest to the frame
centre); none if no scan falls in the frame.

For one scan at a time, two options were considered; the user chose
(a) (D2):

- **(a) Frames from scans (chosen).** A "Frames from TITAN scans"
  option makes `TimeControl` build its frame list from the scan times
  in the movie range, instead of a regular interval: each frame is
  centred on a scan, its edges halfway to the neighbours. Then the
  step buttons, the arrow keys, the slider and the movie loop all go
  scan by scan, and the field is read at exactly the scan time, so
  the radar volume shown is the one TITAN used. Needs a `TimeControl`
  method to take an external list of frame times, and its setting
  shown in the time controller.
- **(b) Step hook.** `goBack1()` / `goFwd1()` consult a hook while the
  dialog is open, and move to the frame containing the next or
  previous scan. Simpler, but with regular frames two scans can share
  a frame, or a frame can have none, so steps do not always change
  the scan.

Either way, a double click in a time-history panel selects that scan
(a `TimeControl` method to select a time).

## 7. Time-history window

`TitanHistWindow`, a `QMainWindow` like `VertManager`, opened from the
dialog; key presses forwarded so the arrow keys still step time. It
shows the selected track:

- **One window, a vertical stack of panels** sharing the time axis
  (track start to end, plus the forecast), with a full-height line at
  the current scan across all panels, moving with the time controller.
  Double click selects that scan.
- **Menus:** Panels (add, remove, move up/down, choose the panel's
  content), View (log/linear, forecast on/off, legend), File (save
  image). The panel set is saved in the params.
- **Panel types:**
  1. **Time series:** one or more 1-D columns from the catalog,
     linear or log, own y axis, a legend; forecast extensions from
     `dval_dt` where the column has a rate (volume, area, mass, precip
     flux, top, max dBZ).
  2. **Time-height:** any layer column as a colour image (max dBZ,
     mean dBZ, % mass, vorticity, and the DP layer columns: temperature,
     ZDR and KDP means, PID and echo type fractions), with a colour
     scale, and traces: top, base, height of max dBZ, centroids, and
     the freezing level (`dp_freezing_level_ht`).
  3. **Stacked distribution:** a 2-D column over time as stacked
     columns per scan, labelled from `dp_params`: the dBZ histogram
     (`hist` table), `pid_vol_frac` by class, `echo_type_vol_frac`,
     the `<field>_hist_vol` bins.
  4. **Profile** (later): a 2-D column against height at the current
     scan, for example the model wind profile.
- **Defaults** reproduce TimeHist's useful plots: a time series of
  volume, area, precip flux and mass; a max dBZ time-height; a dBZ
  distribution.
- **Branches** (D5): for a complex or partial track, the time series
  show one trace per simple track (distinct colours, mergers and
  splits visible), with an optional family total; the time-height and
  stacked panels show the family combined per scan. Combining follows
  a rule per column: extensive quantities (volume, area, mass, flux)
  summed; maxima (max dBZ, top) maxed; fractions and means
  volume-weighted. The rule comes from a small table by column name
  pattern, volume-weighted mean by default.
- **Drawing:** on `WorldPlot` (D6): one `WorldPlot` per panel, for the
  world-to-pixel transform, axes and legends, with the time-axis
  drawing added back (removed from Lucid's copy on 2026-12-21; HawkEye
  keeps one); no new Qt module.
- **One canvas** (user, 2026-12-27): all panels are drawn on a single
  widget. Each panel's `WorldPlot` gets its own area of that canvas,
  through `setWindowGeom(width, height, xOffset, yOffset)`, as Sprite
  lays out its A-scopes, waterfalls and IQ plots
  (`SpriteWidget::resizeEvent`). The layout is recomputed on resize
  and when panels are added, removed or moved. Saving an image grabs
  the one canvas, so the image holds every panel
  (`SpriteWidget::getImage`), and the shared time axis and current-scan
  line line up across panels by construction.

## 8. Steps

Each step is reviewed before it is committed, as for the storm
properties. Checks are interactive (Lucid has no GUI tests), on the
KFTG test window; for the v5 properties, by eye against Rview on the
same files (Rview reads TitanDP days through `TitanServer`).

| Step | Content |
|---|---|
| L1 | Done 2026-12-27. `libtitan` linked; `TitanSnapshot`, `TitanReadThread`, `TitanManager`; the Products menu entry and the dialog's Data tab; a debug dump of scans and the column catalog. Also a shared NetCDF/HDF5 lock (`NetcdfLock`), taken by `MdvReader` and the TITAN reader, since neither library is thread-safe |
| L2 | Done 2026-12-27. Plan view: the TITAN layer (`TitanRenderer`) for all tracks alive at the frame's scan: current, past, future and forecast shapes (ellipse, polygon, runs, node; optional fill), track and forecast vectors, annotation of the current storms (Rview's choices or any storm column); the dialog's Plan view tab and the `titan_*` params; readiness for movies and images (`readFinished`). Details are now read for every scan at load (0.1 to 0.6 s on the test data) |
| L3 | Done 2026-12-27. Selection (`TitanSelection`): complex, simple or partial track (Rview's rule, on `TrackSet`); click picking in the plan view (shape as drawn, else nearest centroid within 12 px); the dialog's Selection tab with a sortable track table at the current scan; the selected track drawn on top, wider, the others dimmed or hidden. Also the param `titan_active` (default off), and the TITAN action moved to the main menu bar |
| L4 | Done 2026-12-27. Time: frames from the TITAN scans ("TITAN scans?" in the time controller, `titan_frames_from_scans`): the movie definition sets the span, the frames are the scans in it, centred on each scan, edges halfway, the span tiled; data read at the scan time; stepping, slider, time plot and movies go scan by scan. `TimeControl::selectTime(t)` for the time-history double click. No Time tab in the dialog: the time controller holds the switch |
| L5 | Done 2026-12-27. Time-history window (`TitanHistWindow`), opened from the Time history action on the TITAN dialog's menu bar: one canvas of stacked panels, a `WorldPlot` each, sharing the time axis, with the current-scan line; double click selects that scan. Time-series panels of any storm columns (2-D elements as `name[k]`), linear or log; one trace per simple track and the family combined (`TitanHistory`: summed, maxed, minned or volume-weighted by a rule per column); forecasts from `dval_dt`, dashed. Panels, View and File menus; the `titan_hist_*` params. `WorldPlot` gains a time axis (from HawkEye) and a log10 axis |
| L6 | Done 2026-12-27. Time-height panels: any layer column, compiled or DP extension (temperature, ZDR and KDP means, PID and echo-type fractions), as a colour image on one height grid, the family combined per layer (means weighted by layer area), with a colour scale and storm-column traces (top, base, height of max dBZ, freezing level, ...). Stacked-distribution panels: `dbz_hist` (the hist table) or any 2-D storm column (`pid_vol_frac`, `echo_type_vol_frac`, `<field>_hist_vol`), the fraction of the family's volume per bin or class at each scan, volume-weighted; ordered bins on a colour ramp, classes in the palette, the legend listing those that occur. Add panel by type; Traces and range settings per panel; `titan_hist_panels` gains `traces`, `scale_min`, `scale_max`. Default panels as TimeHist: four time series, a max dBZ time-height, a dBZ distribution |
| L7 | Colour by property, hover readout, real-time refresh, docs |

## 9. Decisions (user, 2026-12-27)

- **D1. Data:** TitanDP files only, from a local directory; no support
  for v5 files (Rview stays the v5 display). No remote server for now.
- **D2. One scan at a time:** the time controller's frames become
  scan-based: (a) frames from scans (§6).
- **D3. Click selection:** a plain left click when "Select by
  clicking" is on in the dialog (the click report still works), for
  now.
- **D4. Pick rule:** inside a current-scan shape, else the nearest
  projected-area centroid (`proj_area_centroid_x/y`, the best of the
  centroids for a plan view) within a pixel tolerance; never a past or
  future position.
- **D5. Branches in the time histories:** per-simple-track traces in
  the time series, the family combined in the image and stacked
  panels (§7); to be tried and judged by how it looks.
- **D6. Plotting:** on `WorldPlot`, which keeps the details under our
  control; no Qt Charts or other new dependency.
- **D7. Code:** in the Lucid app; the reader helpers (time lookup,
  column catalog, geometry, families) stay there until a second user
  needs them.
- **D8. Partial tracks:** as Rview: the connected part of the family
  within past/future periods around the current scan.
- **D9. Days:** load the days the time controller covers; drop the
  overlap scans in favour of the previous day; tracks still restart at
  midnight. To be cleaned up with the day-change overlap (stage 4).
- **D10. Colour by property:** in L7, after the plan view has been
  checked against Rview: the current-scan storms coloured by a chosen
  column from a colour scale (filled or outlined), past, future and
  forecast shapes keeping Rview's colours, with a second colour bar.
  Open then: where each column's scale comes from (a scale file per
  column, or fitted to the values shown), and where the colour bar
  goes.
- **D11. Annotation:** text annotation of track properties helps the
  user understand the important storm properties, so it is chosen
  from a menu in the dialog, not clicked through as in Rview. The menu
  offers Rview's choices (track numbers, speed, max dBZ, VIL, tops,
  the hail metrics) and any other column from the catalog, DP columns
  included, with a format per column. In L2.

## 10. Not in this plan

- v5 storm files (Rview stays the v5 display).
- Remote access to TitanDP files.
- Following tracks across midnight (stage 4, day boundary design).
- TITAN in the vertical section.
- Forecast verification overlays, case tracks.
