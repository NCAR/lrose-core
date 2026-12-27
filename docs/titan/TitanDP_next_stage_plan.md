# TitanDP: plan for the next stage

Plan, 2026-12-21; revised 2026-12-26 to follow the stage 2 decisions
and the Lucid work.

Status (2026-12-26):

- **Stage 1** (merge into master): done 2026-12-21, pull request #155
  (§2).
- **Stage 2** (storm properties): under way, on `titandp-devel`. The
  detailed plan is
  [TitanDP_storm_properties_plan.md](TitanDP_storm_properties_plan.md),
  with the user's decisions D1 to D14 (its §10) and the step status
  (its §9). S1 is done; S2's code is in, but with every option on the
  run takes about 8.5 times as long, and that cost is to be found
  before S3 (§3).
- **Stage 3** (Lucid): the general review of Lucid is done
  (`codebase/apps/radar/src/Lucid/docs/review_2026-12-21.md`), and its
  first work was merged (pull request #157). The plan for the TitanDP
  displays has not started (§4).
- **Stage 4** (day boundary): after stages 2 and 3 (§5).

Phase 1 (plan M0 to M10) is done: TitanDP gives the same storms and
tracks as Titan v5 on the test days, and Rview and TimeHist show them
through `TitanServer`. This page covers what comes next, in the order
the user set (2026-12-21):

1. Merge the TitanDP work into master, and into the next release
   (§2).
2. Dual-polarization and other enhanced storm properties in TitanDP
   (§3): Phase 2 of the design.
3. Display of the new properties in Lucid (§4): the start of Phase 3.
4. Then the day boundary: replacing the v5 overlap restart (§5),
   designed in
   [TitanDP_day_boundary_design.md](TitanDP_day_boundary_design.md).

Stages 2 and 3 run partly in parallel: Lucid needs other upgrades
soon, and those go ahead alongside the TitanDP work (§4).

The design documents number their decisions separately, so this page
names the document with the number: "properties D7" is in the storm
properties plan, "day boundary D6" in the day boundary design.

Related: [TitanDP_netcdf_io_design.md](TitanDP_netcdf_io_design.md)
(§6 phases, §3.3 extension columns),
[TitanDP_implementation_plan.md](TitanDP_implementation_plan.md),
[TitanDP_class_map.md](TitanDP_class_map.md) (the classes, and how
storms are held in memory),
[TitanDP_tests.md](TitanDP_tests.md),
[TitanDP_test_log.md](TitanDP_test_log.md).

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
- **Merging now is low risk to legacy code.** Almost all of the work
  is new code (`libs/titan/src/TitanDP`, `include/titan/dp`, the new
  apps). The changes to shared code are few, listed in §2, and the v5
  paths through them have been checked byte for byte.

What deferring the day boundary costs:

- Files written before stage 4 have the overlap scans, so every reader
  built in stages 2 and 3, Lucid included, has to handle them, and
  keep handling them for those files. `TitanServer` already does.
- Lucid's track display (§4) will see a track that crosses midnight
  as two tracks until stage 4. Keeping all day-file handling in one
  reader layer in Lucid limits what stage 4 has to change there.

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

TitanDP goes into the release with this merge (user, 2026-12-21),
marked as under development in its docs, help text and the release
notes, since the file format will still gain columns (stages 2 and
4). Readers key on which variables are present (`Constants.hh`), so
files written now stay readable. The release notes
(`release_notes/ReleaseNotes_next.md`, "Titan" and "MdvSim") cover
TitanDP, `TitanServer`'s new reader, the v5 NetCDF layout change and
the fixes.

`titandp-devel` stays as the working branch after the merge, synced
with master at intervals (master merged in, and the branch merged into
master), so that each merge stays small. Each sync to master: a clean
CMake build, the tests of step 4, and a test log entry.

## 3. Stage 2: enhanced storm properties

The detailed plan is
[TitanDP_storm_properties_plan.md](TitanDP_storm_properties_plan.md),
from the user's notes of 2026-12-23 (`TitanDP_prompt.txt`). It widens
Phase 2 of the design beyond the dual-pol fields to model, terrain,
convectivity (ECCO) and lightning data, and to the three data paths:
(a) `RadxCartDP -> TitanDP`, (b) through `MdvMergeDP`, and (c)
external sources such as MRMS. This section keeps only the outline;
the storm properties plan is the reference.

How the design's Phase 2 items came out:

1. **Read a field only if it is used.** Reading every field doubled
   the run time (M10). Done in S2: an `ancillary_input_fields` registry by role
   replaces the reserved field-name params, and `DpFields` reads only
   the fields the enabled property groups need.
2. **Compiled and extension columns** (properties D1, D2). Properties
   with a fixed definition are compiled from the start, in `DpProps`
   embedded in the gprops row, written with the prefix `dp_`. Those
   driven by params (generic field statistics, PID class and echo type
   fractions, fixed-bin histograms) are extension columns, 2-D where
   they have a class or bin dimension, with their labels and settings
   in a `dp_params` group. The library side is done (S1).
3. **Per-layer and histogram statistics**: layer extension columns
   and fixed-bin histograms, as options (S6).
4. **Promotion** of useful extension columns to compiled fields, after
   a review with the user on the test days (S10).
5. **DP-based identification** (e.g. PID masks): not in stage 2;
   reflectivity-only identification stays.
6. **Model winds with the storm**, so retracking needs no model data
   (design §3.6): the steering wind and 0-6 km shear as compiled
   members, and U and V at every grid level as 2-D extension columns
   (properties D7). The low-level winds below the radar grid are open
   (S3).

The steps (storm properties plan §9) are S1 to S11, in an order
decided as we go (properties D11):

- S1, the library data model: done 2026-12-23.
- S2, the field registry, `DpAccumulator` skeleton and switches: code
  in 2026-12-23. **Open:** with every option on, about 9.6 s per scan
  against 1.1 s, far over the 1.3 times target. Find the cost first
  (the per-scan header read is the first suspect), then rerun the
  options-on parity.
- S3 to S9, the properties: temperature levels and fractions and the
  stored winds (S3), precip from a rate field and terrain (S4), PID
  and echo type (S5), generic statistics, ZDR/KDP columns, layers and
  histograms (S6), lightning (S7), rotation (S8), path (c) (S9).
- S10, the review and promotion; S11, a DP regression check beside the
  v5 parity check.

Testing (storm properties plan §8):

- **v5 parity** after every step, with all options off and with all
  on (`TitanDP.dp_all_on`, v5 columns only): the v5 part must not
  change (properties D14).
- **Independent check** (`dpcheck/`): a Python script that recomputes
  each property for some storms from the input volumes and the storm
  runs.
- **Run time:** options on against off, per property group, on the
  test days; target about 1.3 times v5.
- **DP regression check** (S11): once the properties are judged solid,
  a frozen TitanDP baseline for the `dp_` and extension columns,
  beside the v5 parity check, not in its place.
- `PrintTitanDP` prints the new columns. `TitanServer` leaves them out
  (v5 has no place for them), except `dp_ltg_count`, which
  `TitanDPToV5` serves as v5's `ltg_count`.

Data: the KFTG test volumes from `RadxCartDP` hold the DP, rate,
ECCO, model, terrain and coverage fields, enough for S2 to S6 to
start. Still needed:

- the KFTG volumes regenerated with the fixed ECCO heights (properties
  D8; the user, offline), before the echo type checks and the S11
  baseline;
- an `AzShear` field, to be added to RadxCartDP (properties D6), and
  a case with rotation, for S8;
- lightning for the test days (deferred, properties D10), for S7;
- an MRMS case, for S9.

## 4. Stage 3: Lucid displays

Rview/TimeHist-type displays in Lucid, reading TitanDP files, showing
the new properties (the user, 2026-12-20: Rview stays as the v5
parity check; TitanDP's own displays go into Lucid).

Lucid is the Qt replacement for CIDD, with its own docs
(`codebase/apps/radar/src/Lucid/docs`). Work on it went on the
`lucid-devel` branch, kept separate from `titandp-devel`, until
2026-12-27, when the user dropped `lucid-devel`: with the TitanDP
displays starting, all the work, Lucid included, goes on
`titandp-devel`. The steps:

1. A review of the current Lucid code and its docs (Claude).
   **Done** 2026-12-21 (`review_2026-12-21.md`): bugs, cleanup, the
   use of signals and slots, and RGBA image fields as the first new
   feature, which is in (pull request #157). It did not cover the
   TitanDP displays.
2. A plan for the next stage of Lucid, covering both the upgrades
   Lucid needs soon and the TitanDP displays. Not started.
3. A short design for the TitanDP displays, to agree before code.
   Not started.

Points for that design:

- **Reading:** directly with the `titan_dp` library (`PairReader`,
  `Dataset`, `TrackSet`), local files first. Remote serving (a
  `DsTitanServer`-like path for TitanDP) only if needed.
- **One reader layer** that turns day files into what the display
  needs (storms at a time, a track's history, a family), and hides the
  day-file details: the overlap scans now, the links after stage 4
  (§1).
- **Columns found by name, not compiled in.** The column set grows
  during stage 2, and the `dp_` prefix may be dropped later
  (properties D2). The reader lists the columns a file has (compiled,
  extension, 2-D and layer), with the names in `Constants.hh` and the
  labels and bin edges in `dp_params`, so the display needs no change
  for a new column.
- **Horizontal view:** storm shapes (ellipses, polygons, runs), track
  history and forecasts, as Rview does, over the existing Lucid
  fields; colour or label storms by a chosen property, DP ones
  included.
- **Time plots:** a picked storm's properties against time, as
  TimeHist does (time-height, histograms, time series), for any
  column, compiled or extension; 2-D columns (PID class fractions,
  fixed-bin histograms) as stacked or time-bin plots.
- **Real time and archive,** following Lucid's existing time model.
- **Checks:** for the v5 properties, Lucid shows what Rview shows for
  the same storms (by eye, as the user's Rview test did).

## 5. Stage 4: the day boundary

As designed in
[TitanDP_day_boundary_design.md](TitanDP_day_boundary_design.md): its
decisions (day boundary D1 to D6) first, then its steps 1 to 6. Notes
for doing it after stages 2 and 3:

- The storms file changes only by losing the overlap scans, so the DP
  columns are unaffected. The tracks file gains the link columns.
- The supercell motion properties of S8 are track entry properties
  (storm properties plan §5.8), so they follow the tracks across
  midnight once the links are in; before stage 4 a track that crosses
  midnight starts them again.
- RETRACK across the boundary (day boundary §5.4) can use the model
  winds stored with the storms (properties D7) instead of reading
  model data.
- Lucid's reader layer (§4) changes to follow the links across days.
- The parity reference becomes a continuous v5 run (day boundary D6).
  The DP columns have no v5 counterpart; the parity comparison
  already skips columns v5 lacks. The S11 DP baseline is remade on
  the continuous run, as a logged rebaseline.
- Files written before stage 4 still have the overlap scans; readers
  keep handling them (day boundary design §4.5).

## 6. Decisions (user, 2026-12-21)

- **v5 NetCDF layout change:** accepted, with a release note (§2).
- **Branches:** keep `titandp-devel` as the working branch, synced
  with master at intervals, starting with stage 1.
- **Branches, 2026-12-27:** `lucid-devel` dropped; the Lucid work,
  including the TitanDP displays, goes on `titandp-devel` (§4).
- **Release:** TitanDP goes into the release with the stage 1 merge.
- **Stage 2:** the user starts that discussion after stage 1,
  including which properties and fields come first. Started
  2026-12-23; its decisions are in the storm properties plan, §10.
- **Lucid:** soon, partly in parallel with stage 2; Claude reviews the
  recent Lucid work (done with Codex) and plans the next Lucid stage
  (§4). The review is done (2026-12-21); the plan is not.
