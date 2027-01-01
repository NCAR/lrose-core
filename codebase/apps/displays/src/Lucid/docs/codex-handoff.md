# Lucid Codex handoff

Snapshot: 2026-11-21. The realtime/archive/movie state refactor remains the
baseline. Subsequent parameter, help, formatting, and display cleanup is
committed, followed by the horizontal recent-field cache cleanup in
`65f56cb0c` and the matching vertical-section cache in `5c8d1a43c`. The
multi-chevron time-range shift workflow is committed in `5e4319f1a`. Before
this handoff update, the only worktree item was the unrelated untracked
`images/root.png`.

## Architecture

Lucid is the Qt replacement for the XView CIDD application. CIDD in
`apps/cidd/src/CIDD` remains the behavioral reference; `old/` contains other
legacy code retained for comparison. The application is intentionally still
transitional and retains some CIDD-style shared structures.

- `Lucid` initializes global state, field readers, projections, overlays,
  symbolic products, movie timing, and Qt application lifetime.
- `GuiManager` owns the main window and menus. Its timer coordinates MDV reads,
  rendering, Products, reload, vertical sections, and the manager callbacks
  which must touch live widgets.
- `GlobalData` retains the remaining shared CIDD-style display and data state.
  Much of the legacy timing, interaction, click-location, and unused layer
  state has been removed. `mread` contains one `MdvReader` per configured
  field.
- `MdvReader` performs asynchronous horizontal and vertical MDV/Radx reads.
  Horizontal workers receive immutable requests; the reader retains one
  latest-pending request while a blocking read is active. Exact request keys
  allow installed data to be reused, and completed generations are installed
  only on the GUI thread.
- `WorldPlot` owns transforms, axes, margins, cached images, grid rendering,
  filled and line contours, range rings, and symbolic-product composition.
- `HorizView` renders the plan view and handles zoom, live-preview pan, cursor
  values, click reports, vertical-section selection, Product hover picking,
  and immutable movie composites. It owns immutable snapshots of recently
  selected horizontal fields for cursor and click sampling.
- `VertManager` owns the vertical-section window and configuration menu;
  `VertView` renders Cartesian sections and native polar RHIs, cursor/click
  values, terrain and wind overlays, and the selected horizontal height or
  radar beam-height curve. `VertView` owns the corresponding recent-field
  snapshots for section sampling while rendering continues to use the live
  current `MdvReader`.
- `TimeControl` owns the mutually exclusive Archive, Realtime, movie-building,
  and movie-playing state; the accepted and pending timelines; immutable build
  snapshots; sequencing; and playback controls. `TimePlotWidget` renders the
  time axis, availability, build progress, and pending interval gestures.
- `MovieManager` owns per-frame readiness and exact request-generation gates,
  capture delivery, immutable-cache export, and the dependency timeout.
  `GuiManager` supplies narrow callbacks for requests and view capture.
- `ProductMgr` captures display state and starts independent SPDB workers. It
  uses request generations and request keys to reject stale completions and
  installs decoded Product snapshots on the GUI thread.
- `Product`, `SymprodRender`, and `SymprodRenderObj` own and render decoded
  symbolic-product graphics using `QPainter`.
- `AutomaticImageGenerator` builds the immutable field/height/zoom/vertical-
  route job matrix. `ImageGenerationManager` owns scheduling, readiness,
  timeout, publication, summaries, and lifecycle state, using callbacks for
  the few operations which must touch the live display.
- `Params` is generated from `paramdef.Lucid`. `LegacyParams` translates CIDD
  parameter files into a temporary Lucid TDRP file.

## Display functionality

- Horizontal grids support polygon and filled-contour rendering for
  rectangular and distorted grids, plus polar-radar polygons. Cells outside
  the current display domain are culled for non-polar rendering.
- Filled gridded overlays now preserve the base image. Render method `NONE`
  prepares the composition correctly for line-only overlays instead of
  clearing or retaining an unrelated prior field.
- Line contours can be overlaid on filled rendering or displayed alone with
  render method `NONE`. Render method, line contours, contour levels,
  column-max mode, and color-scale bounds can be changed from each field's
  context menu. Color-scale endpoints can be reset to their original values.
- Horizontal and vertical missing/out-of-scale data follow the same policy:
  values outside the color-scale bounds are not painted, leaving the missing
  data color visible.
- Column-max mode issues a separate horizontal MDV request using
  `setReadComposite()`. Vertical sections continue to use normal 3-D data.
- Reload invalidates and re-requests the horizontal field and an open vertical
  section.
- Map layers are cached independently from MDV grids. Global and per-map menu
  changes rebuild that cache immediately without issuing a field request. The
  global Maps toggle now controls painting as intended.
- Horizontal legends are painted after maps and symbolic products so those
  layers cannot overwrite them. Legends in both views use opaque backgrounds;
  multiline legend rows advance by their complete text/background height and
  therefore do not overlap.
- Vertical-section route legends use compact signed latitude/longitude text
  with hemisphere suffixes. Preserve the current formatting in `VertView.cc`;
  it includes a later manual adjustment after the initial implementation.
- The field menu remains in its established column to the right of HorizView
  and follows the decorated bottom edge of VertView. Geometry updates are
  deferred by one Qt event-loop pass because some window managers publish
  frame decorations after the move/resize notification.
- Realtime refreshes update an open VertView without showing, raising, or
  activating its window. VertView activation is reserved for explicit user
  actions, preventing the update cadence from stealing keyboard focus from
  other applications.
- Main-window status-bar creation and messages are currently commented out in
  `GuiManager.cc` and `TimeControl.cc`, with the old calls retained for now.
- Mouse input is normalized at the event boundary. Left drag zooms, middle or
  Option-left drag pans, and right click selects a vertical section.
- Shift-right-click opens context help in the plan view, vertical-section
  view, and time canvas. Help -> How To consolidates those gestures with the
  height selector, value/click display, keyboard shortcuts, and the Field menu
  right-click rendering controls.
- Vertical sections support single-segment and multi-segment selection. The
  vertical window refreshes immediately on field and render-configuration
  changes.
- Native measured RHIs returned by `DsMdvServer` are detected from
  `PROJ_RHI_RADAR` plus `VERT_TYPE_AZ`. Their range/elevation gates are
  transformed with `BeamHeight` and rendered as distance/height polygons.
  `NONE` is unfilled; `FILLED_CONTOURS` deliberately falls back to polygons.
- Polar RHI cursor and click lookup invert the same beam geometry. The title
  includes the returned azimuth and the displayed axes remain ground distance
  and height MSL in km.
- `DsMdvServer` normally returns the complete measured RHI from the radar to
  maximum range. `MdvReader` retains those returned waypoints and `HorizView`
  redraws the actual path when it differs from the user's shorter selection.
  The original route remains the request definition; adjusted terrain is
  requested against the returned geometry without repeating the primary read.
- The vertical configuration menu controls selection mode, height bounds, and
  the selected-horizontal-height overlay.
- For polar fields, the selected elevation is converted to a radar beam-height
  curve using radar location and altitude. Invalid radar metadata suppresses
  the curve.
- Cursor values and click reports in both views use independent immutable MRU
  caches of recently selected fields, bounded by
  `field_data_queue_max_size` and keyed by configured field index. Selecting
  an existing field moves its replacement snapshot to the front. Values are
  sampled directly from the retained grids, so filled contours are never
  regenerated for cursor motion.
- The horizontal cache is valid for one requested time and level. The vertical
  cache is valid for one requested time and route; it supports both Cartesian
  sections and native polar RHIs. Compatible height/RHI fields can coexist,
  while incompatible vertical coordinates or returned routes are omitted from
  a report. Field and presentation changes retain the cache; data-context
  changes and Reload clear it. A vertical click is retained across time or
  compatible field changes, but not across a route or vertical-coordinate
  change that would reinterpret its location.
- Model U/V winds can be rendered over horizontal and vertical fields using
  vectors or weather-map barbs. Vertical symbols retain their true-north
  orientation rather than representing along-section or vertical velocity.
- Terrain can mask model plan views where terrain exceeds the selected height,
  and can be drawn and toggled in the vertical section. It is not applied to
  polar plan-view radar grids.
- Concurrent MDV NetCDF/HDF5 access is serialized because the deployed stack
  was observed to crash when horizontal and vertical workers entered it
  concurrently.

## Symbolic products

- SPDB requests run independently of MDV reads. Per-product generations reject
  stale completions, and bounded retry prevents tight loops against failed
  servers.
- Product toggles, global enable, display changes, manual reload, and the
  unconditional realtime refresh cadence participate in request or repaint
  decisions. Realtime refresh does not depend on DataMapper availability.
- Retrieval or decode failure retains the previous valid interactive snapshot.
- Qt renderers cover text, polylines, icon lines, stroked icons, named and
  bitmap icons, arcs, rectangles, and station-report chunks.
- Product availability is queried independently of graphics requests and is
  displayed in `TimePlotWidget`.
- `symprod_debug != SYMPROD_DEBUG_OFF` enables request/result diagnostics.
  Request-local debug state is captured before the worker starts.
- Local METAR testing with `testing/CIDD.precip.test` returns and displays both
  `METARS-simple` and `METARS-labels` at the correct archive times.

Product details still worth revisiting:

- A successful zero-chunk response installs an empty snapshot. Decide whether
  that should mean a valid empty result or preserve the prior snapshot.
- Worker diagnostics can interleave because multiple threads write to `cerr`.

Multi-instance named and bitmap icons now test every rendered origin when
picking. Movie interaction also clears transient Product picks rather than
carrying a live hover selection into cached playback.

## Movie construction and playback

- `TimeControl` now represents live Archive, live Realtime, movie building,
  and movie playback as one mutually exclusive operating state. Starting a
  movie freezes the accepted range, switches visibly to Archive, and stops the
  realtime cadence. If the movie was started from Realtime, Stop restores
  Realtime and immediately advances to the live edge; an Archive movie stops
  back in Archive.
- All operating-state changes pass through one transition function which
  synchronizes the Realtime checkbox, external runtime mode, sequence
  notification, and update timer. Movie stop callers select an explicit
  restore-previous-mode or stay-in-Archive policy rather than independently
  manipulating those side effects.
- Historical frame selection, slider navigation, range expansion, and explicit
  start-time shifts also switch to Archive instead of leaving a hidden
  "Realtime but paused" state.
- Start builds sequentially from frame zero, independent of the selected frame
  at the time Start is pressed.
- Each Start creates a uniquely identified build session and copies the
  accepted timeline into an immutable snapshot used through construction and
  playback. Stop or a replacement build invalidates deferred callbacks from
  the previous session, even when both were working on the same frame index.
- Horizontal frames are captured only after the grid and exact symbolic-
  product request keys are ready. The primary grid must complete the exact MDV
  generation issued for that frame; frame number alone is not sufficient. If
  a vertical window has a valid route, matching vertical composites are
  captured at the same frame index.
- Playback uses immutable `QImage` caches rather than mutable live layers.
- The time plot shows the frame being built in orange and completed frames in
  green. During playback, the displayed frame is gray.
- Normal and sweep playback, dwell, endpoint delay, Stop, and return to live
  display are implemented.
- View changes that invalidate cached geometry are disabled while the movie
  owns the canvases. Height changes may proceed in the background and become
  visible after Stop.
- Each frame has a configurable dependency timeout. A missing grid, Product,
  wind, terrain profile, or vertical section stops the build with a message
  naming the outstanding layers instead of leaving the UI in Building state.
- A capture failure follows the same stop path, so movie construction cannot
  remain permanently active after an image-capture error.
- Left-drag zoom, middle-drag pan, and right-drag expansion all create the same
  pending, frame-aligned movie definition. They update the start, end, frame
  count, selection, and plot together, but do not publish or retrieve data
  until Accept; Cancel restores the accepted definition.
- The `<<` and `>>` buttons shift the complete pending range by one movie
  duration; `<<<` and `>>>` shift it by three. Repeated presses accumulate
  against one reset snapshot, retain the selected frame's relative index, and
  require Accept before publishing new request times. Cancel restores the
  accepted definition and prior mode. The single-chevron `<` and `>` buttons
  remain immediate frame navigation.
- The Reset snapshot also retains the pre-edit Archive/Realtime mode. A time
  edit made from Realtime enters Archive, while Reset or Cancel restores
  Realtime and resumes its live cadence.
- Editing the frame interval no longer starts a build implicitly.
- Reset is enabled after a movie-definition change and restores the pre-edit
  definition. The former double-click-to-fit gesture is disabled.
- A field selected after stopping a movie immediately returns to the normal
  non-movie request/render path.
- Delayed resize events from the hidden vertical window no longer cancel a
  horizontal-only movie. A vertical resize invalidates the movie only when the
  visible vertical view is part of its captured cache.
- Closing the vertical window hides its route overlay in the horizontal view
  without discarding the retained route. Reopening shows it again, and a late
  vertical completion cannot reopen a window the user closed. Closing during
  playback stops the movie first because cached horizontal frames already
  contain that route overlay.

## Interactive image output

- File -> Save-Image captures the horizontal view and, when visible, the
  vertical view. Names contain the view, sanitized field, selected UTC time,
  and a collision suffix so existing files are not replaced.
- Time controller Export writes the immutable movie caches. From idle it
  first builds the complete loop; during playback it exports the existing
  cache.
- Loop output can launch `movie_convert_script` asynchronously with the
  ordered horizontal and vertical still lists.

## Automatic catalog image generation

Automatic generation is implemented; older notes describing it as scaffolding
are obsolete.

- `AutomaticImageGenerator` creates horizontal jobs for every enabled display
  field, configured height, and configured zoom. Optional vertical jobs cover
  every enabled field and configured `images_vsection_spec` route.
- `CREATE_IMAGES_THEN_EXIT` runs one batch and returns a success/failure exit
  status.
- `CREATE_IMAGES_ON_ARCHIVE_SCHEDULE` runs serialized batches from archive
  start through archive end at the configured interval.
- `CREATE_IMAGES_ON_REALTIME_SCHEDULE` aligns target times to the realtime
  interval and delay. Missed intervals are coalesced instead of queued.
- Realtime batches save and restore the accepted interactive field, time,
  height, zoom, frame index, vertical route, and vertical-window visibility
  while the scheduler waits.
- Each job waits for its exact MDV generation. Requests have a configurable
  timeout, cancellation, failure recording, and continuation to the next job.
- Symbolic products have an explicit image policy:
  `images_require_all_symprods = TRUE` waits for all enabled Products and
  otherwise times out; the default `FALSE` waits for current requests to settle
  and saves with the available overlays.
- Images are published atomically with `QSaveFile`. Optional horizontal geo XML
  and `_latest_data_info` are written before the catalog notification.
- `make_images_transparent` converts exact matches of `background_color` to
  transparent pixels, following the CIDD transparency-key convention. Opaque
  output formats are rejected when transparency is enabled.
- Output naming distinguishes fields, multiple heights, multiple zooms, and
  vertical routes. Day directories and horizontal/vertical subdirectories are
  supported.
- Automatic-generation instances disable conflicting interactive controls.
  Generated captures suppress transient cursor text, click marks, rubber-band
  geometry, pan previews, and picked-Product graphics.
- Startup validation checks timeout range, image writer availability,
  transparency compatibility, output paths/subdirectories, delimiter safety,
  archive/realtime intervals, and scheduled filename time resolution.
- Per-batch and final summaries report attempted, saved, failed, timed-out, and
  product-omission image counts plus elapsed batch time.

The implementation has passed first-order archive generation, realtime
failure/recovery, and legacy CIDD-parameter translation tests. The next major
step is rigorous testing with the planned realtime and archive simulation
system, including delayed/missing MDV and SPDB data, recovery, naming,
sidecars, transparency, multiple heights/zooms, and vertical images.

## Parameters and legacy conversion

- `symprods_enabled_at_startup` is the canonical global Product startup
  parameter. Legacy `cidd.products_on` maps to it; the duplicate `products_on`
  parameter was removed.
- A static parameter audit is saved in `docs/parameter_status.txt`. It lists
  parameters with no current runtime read and noteworthy inconsistencies in
  `paramdef.Lucid` and `LegacyParams.cc`.
- The section catalog at the top of `paramdef.Lucid` now matches the actual
  sections. The nonexistent `WINDOWS` and retired `AUTO_VERT` entries were
  removed, and `VERT_VIEW` was corrected to `VSECTION_VIEW`.
- Route Winds was specialized legacy aviation functionality and will not be
  implemented in Lucid. Its parameters and code are currently commented out
  to retain context; remove the entire subsystem during later cleanup.
- Important cleanup candidates from the audit include duplicate vertical
  margin parameters, ignored projection offsets, ignored `terrain_active`, old
  debug booleans, obsolete XView rendering controls, and plugin/help settings
  with no Qt implementation.
- `LegacyParams::_readImageGenTdrp()` appears to overwrite `terrain_active`,
  likely from an old copy/paste error. Do not rely on that behavior when terrain
  cleanup begins.
- TDRP parameter design is still evolving. Current operational testing mainly
  uses CIDD parameter files through `LegacyParams`; checked-in Lucid parameter
  files under `testing/` may lag the generated schema.
- `tdrp_gen` regenerates `Params.hh` and `Params.cc` automatically when
  `paramdef.Lucid` changes and the CMake build runs.

## Recent reliability and cleanup work

- Recent-field sampling state now belongs to `HorizView` and `VertView`, not
  `MdvReader`. The snapshots copy the grid and metadata needed for sampling;
  the current reader remains the rendering source. This makes ownership and
  invalidation explicit and prevents later asynchronous reads from changing a
  cached value under the cursor.
- Horizontal and vertical value/click reports use the same MRU policy and the
  same configured capacity. The vertical implementation additionally checks
  route and coordinate compatibility before combining fields.
- Obsolete HawkEye How To content has been replaced with Lucid-wide control
  help, and the vertical view now has context help consistent with the plan
  and time views.
- The original CIDD movie structure in `GlobalData` has been replaced by the
  timeline owned by `TimeControl`.
- Horizontal MDV cache reuse is active, and a request arriving during a worker
  read replaces the bounded latest-pending slot rather than being lost.
- Movie and automatic-image waits are bounded independently. Live display
  readers may continue their normal retry policy without trapping a batch or
  movie build indefinitely.
- Qt parent ownership now covers the horizontal and vertical views, rubber
  band, menu helper objects, and their actions. Manager objects are still
  deleted early during `GuiManager` teardown to stop callbacks before Qt
  destroys child views.
- The unused `GuiManager` singleton, archive-mode mirror, archive start time,
  legacy timer fields, dead clear method, and unused selected-field getters
  were removed.
- Open and parameter-file Save remain visible but disabled. They are reserved
  for future parameter-file loading and serialization. Save-Image remains
  enabled in interactive mode.
- Routine successful horizontal-read messages are controlled by the debug
  setting; error diagnostics remain unconditional.
- Variable-length legacy contour and layer-field configuration is bounded
  before indexing fixed CIDD-compatible arrays, preventing startup memory
  corruption from oversized parameter lists.
- Field rendering no longer has a dynamic-contour branch; the supported field
  choices are polygons, filled contours, or no fill plus optional line
  contours.
- `docs/lrose-process-data-management.md` summarizes the LROSE process and
  data layers and records the intended approach for a Lucid realtime
  simulator.
- `docs/bug_status.txt` now records all seven concrete review defects as
  resolved. `docs/cleanup_status.txt` distinguishes completed structural work
  from lower-priority cleanup best deferred until simulator testing.

## Important design decisions

- Use CIDD as the behavioral reference, but render with Qt rather than carrying
  forward the X11 drawing context.
- Add concise higher-level comments around non-obvious ownership, lifetime,
  concurrency, invariants, failure policy, and tradeoffs. Do not restate
  obvious operations.
- Worker threads own request-local state. Only the GUI thread publishes MDV or
  Product results and requests repaints.
- Product snapshot replacement is all-or-nothing. Failed interactive requests
  should not erase a useful displayed snapshot.
- Temporal Product selection is centralized so drawing and picking follow the
  same configured validity rules.
- Normalize mouse buttons at press time and retain the effective button for the
  complete gesture.
- Movie frames are GUI-thread-owned immutable composites. Horizontal and
  active vertical caches share the same frame index and request generation.
- Vertical routes are display geometry, not field-specific state, and survive
  field changes.
- Preserve the user's selected vertical route as the request definition, but
  display server-returned geometry when an MDV service adjusts the route.
  Response geometry must not cause a recursive primary-data request.
- Keep recent-field value caches view-owned and immutable. Their identity is
  the configured field index, not the returned MDV field name, and their
  lifetime is tied to the requested data context rather than presentation
  settings. Populate them from normal completed field reads rather than
  issuing extra MDV requests; rendering itself continues to use the live
  current reader.
- Missing/bad grid values remain holes unless explicit mapping says otherwise.
  Invalid contour topology falls back to polygon rendering.
- Automatic image work is serialized through the GUI display state; fixed
  delays are not used to guess when asynchronous requests are complete.

## Outstanding work

1. Build the realtime/archive simulation environment described in
   `docs/lrose-process-data-management.md`. This is the next development
   focus and should begin in a new Codex thread.
2. Select the replay boundary and source datasets. Prefer immutable archive
   input and a separate writable realtime tree populated through normal LROSE
   file/latest-data or FMQ interfaces; Lucid should remain an ordinary client.
3. Define the simulation project layout, process instances, `proc_list`,
   `data_list`, logs, servers, replay clock/rate, looping policy, and late-data
   thresholds. Keep it isolated from operational data and shared-memory keys.
4. Create a repeatable image-generation test matrix covering success, timeout,
   stale completion, recovery, and scheduler coalescing.
5. Verify automatic PNG transparency, geo XML, `_latest_data_info`, day
   directories, and DataMapper behavior with downstream consumers.
6. Exercise automatic combinations of multiple fields, heights, zooms, and
   vertical routes, including filename uniqueness and state restoration.
7. Continue visual comparison of symbolic products with CIDD and decide the
   desired zero-chunk snapshot policy.
8. Exercise native polar RHIs against CIDD, including full-range returned
   routes, terrain, click values, movies, and Cartesian fallback when no
   measured RHI matches.
9. Consolidate `MdvReader`'s remaining public legacy validity flags with its
   private request/result state.
10. Continue removing demonstrably unused `GlobalData::layers` state and
   simplify terrain/wind request queuing where `MdvReader` now provides the
   latest-request policy.
11. Continue vertical-window presentation cleanup and regression testing.
12. Remove Route Winds completely when the current commented history is no
   longer needed.
13. Work through `docs/parameter_status.txt` incrementally as affected features
   are cleaned up.
14. There are no automated GUI tests yet; current validation is interactive.

## Build and test

Build out of source with CMake, from the top of lrose-core (see the
top-level `CLAUDE.md`; run `cmake --preset default` once first), then run
from `codebase/apps/displays/src/Lucid`:

```bash
cmake --build build/default --target Lucid -j8
git diff --check
../../../../../build/default/codebase/apps/displays/src/Lucid/Lucid \
  -p testing/CIDD.precip.test -debug
```

Do not build in the source directory. `Makefile.legacy` is only for
the legacy fall-back build; it runs qmake and moc in place, leaving
`Makefile.qmake`, `.qmake.stash` and `moc_*.cpp` here (ignored by git,
but stale copies can be picked up by mistake). Remove them after using it.

Suggested interactive smoke test:

1. Verify field, height, zoom, pan, render-method, contour, color-scale, and
   column-max changes in the horizontal view.
2. Select single- and multi-segment vertical sections; change fields and render
   settings while the vertical window is open. Close it and verify the route
   disappears from the horizontal view; reopen it and verify the route returns.
3. Request a measured polar RHI and compare it with
   `RHI_polar_rendering.png` and CIDD. Verify polygon geometry, km axes, RHI
   title azimuth, cursor/click values, the full-range line in `HorizView`, and
   fallback to a Cartesian section when no measured RHI is suitable.
4. Exercise horizontal and vertical cursor values and click reports. Select
   more than one field, revisit an earlier field, and verify MRU order and the
   configured queue limit. Confirm render-only changes retain the values,
   while Reload clears both caches, horizontal time/level changes clear the
   horizontal cache, and vertical time/route changes clear the vertical cache.
   For vertical sections, also test compatible Cartesian fields, native RHIs,
   and an incompatible vertical coordinate if one is available.
5. Toggle Products globally and individually, then compare METAR placement and
   timing with CIDD.
6. Build and play horizontal-only and horizontal-plus-vertical movies from
   both Archive and Realtime. Verify progress colors, displayed-frame gray,
   Stop and prior-mode restoration, field selection after Stop, dwell,
   endpoint delay, sweep playback, rapid Stop/Start, and request timeouts.
7. Test time-canvas selection and left-drag zoom, middle-drag pan, and
   right-drag expansion. Verify each produces one pending definition and that
   Accept, Cancel, and Reset update the complete range consistently; Reset and
   Cancel must also restore a pre-edit Realtime mode. Exercise all four
   multi-chevron range-shift buttons, including repeated shifts before Accept
   or Cancel, and confirm single-chevron frame navigation remains immediate.
8. Exercise Reload with an open vertical section and enabled Products.
9. Leave Realtime running with VertView open, switch focus to another
   application, and verify repeated refreshes neither steal focus nor change
   window stacking.
10. Verify the field menu remains directly below VertView after VertView is
    moved or resized. Exercise multi-segment routes and confirm all opaque
    legend rows remain distinct and above other rendered layers.
11. Test interactive Save-Image and Export without overwriting prior files.
12. Run automatic create-once, archive schedule, and realtime schedule modes;
   inspect image names, summaries, optional sidecars, and exit status.
13. Press Ctrl-C during active MDV/SPDB/image requests and verify orderly
    shutdown.

Before committing, run `git status --short`. Preserve unrelated worktree files
and leave comparison screenshots untracked unless intentionally adding them as
test assets.

## Continuing on another machine

Commit and push both Lucid source changes and this handoff. On the other
machine, pull `lrose-core` and the private `~/git/codex` configuration
repository, run its `install.sh` if links need refreshing, and start Codex in
this directory. A useful opening request is:

```text
Read AGENTS.md, docs/codex-handoff.md,
docs/lrose-process-data-management.md, docs/bug_status.txt, and
docs/cleanup_status.txt. Review the current worktree and recent Lucid history,
then design and build the isolated realtime/archive simulator described in the
handoff. Treat the merged movie state model as the current baseline and modify
Lucid display code only when simulator or regression testing identifies a
concrete defect.
```
