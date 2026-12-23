# TitanDP: plan for the next stage

Plan, 2026-12-21. Status: agreed 2026-12-21 (decisions in §6); stage 1
done 2026-12-21 (pull request #155, merged into master); stages 2 and
3 next, at the user's prompt.
Stage 2 planned in detail 2026-12-23
([TitanDP_storm_properties_plan.md](TitanDP_storm_properties_plan.md)),
for review.

Phase 1 (plan M0 to M10) is done: TitanDP gives the same storms and
tracks as Titan v5 on the test days, and Rview and TimeHist show them
through `TitanServer`. This page covers what comes next, in the order
the user set (2026-12-21):

1. Merge the TitanDP work into master, and into the next release
   (§2).
2. Dual-polarization storm properties in TitanDP (§3): Phase 2 of the
   design.
3. Display of the DP properties in Lucid (§4): the start of Phase 3.
4. Then the day boundary: replacing the v5 overlap restart (§5),
   designed in
   [TitanDP_day_boundary_design.md](TitanDP_day_boundary_design.md).

Stages 2 and 3 run partly in parallel: Lucid needs other upgrades
soon, and those go ahead alongside the TitanDP work (§4).

Related: [TitanDP_netcdf_io_design.md](TitanDP_netcdf_io_design.md)
(§6 phases, §3.3 extension columns),
[TitanDP_implementation_plan.md](TitanDP_implementation_plan.md),
[TitanDP_tests.md](TitanDP_tests.md),
[TitanDP_test_log.md](TitanDP_test_log.md).

## 1. Why this order

- **The DP work is what TitanDP is for.** The day boundary is a
  cleaner way of doing something v5 already does acceptably, so it can
  wait.
- **The two changes barely touch each other.** DP properties add
  columns to the storms file (extension columns, then compiled ones).
  The day boundary changes the tracks file (links), the tracking state
  at midnight and the run loop. Neither changes the other's tables.
- **The parity tests stay valid through stage 2.** DP properties are
  added alongside the v5 properties, and reflectivity-only
  identification stays the default. So `run_titandp_parity.sh` and
  `compare_tserver.sh` can be run after every change, as now, and
  catch any regression in the v5 part. Stage 4 then changes the
  reference (a continuous v5 run), once.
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

## 2. Stage 1: merge into master

`titandp-devel` is 46 commits ahead of master; master is 1 ahead (a
docs link). Shared code the branch changes, outside the new TitanDP
directories:

| Code | Change | Checked |
|---|---|---|
| `libs/titan` `TitanServer` | serves TitanDP files; class layout changed, so apps using `libtitan.so` must be rebuilt with it | v5 serving byte for byte against the 2026-12-16 build (`compare_tserver.sh` check 4) |
| `libs/titan` `TitanTrackFile` | range check in `ReadComplexParams` | single-track fix, 2026-12-21 |
| `libs/titan` `TitanFile` (v5 NetCDF) | NetCDF groups nested as in the TITAN data model (`87b8dbeeb`): **the layout of the v5 NetCDF files changes**, for any other reader of them | parity runs; other readers to check (§6) |
| `libs/titan` `storm.h`, `track.h` | no longer include the unused v6 headers | to confirm by a full clean build |
| `apps/titan` `Titan` | `Sounding.cc` debug level; `paramdef.Titan` text | user's log diff, 2026-12-20 |
| `apps/titan` `Tstorms2NetCDF` | file handling fix (`5237ef5ef`) | parity runs |
| `apps/titan` `PrintTitanFiles` | for `.nc` input: prints storms and tracks by default, fills the track scan index | parity runs |
| `apps/mdv_utils` `MdvSim` | NetCDF copy path and archive-time replay | the M7 restart tests |

Steps:

1. Merge master into `titandp-devel`.
2. A clean CMake build of everything (new build dir), to catch any
   code that relied on the v6 headers coming in through `storm.h` or
   `track.h`, and any target missing the new sources.
3. The legacy build (`tools/build_lrose_legacy.py`) of `libs/titan`,
   the TitanDP apps, and the changed apps, to check the
   `Makefile.legacy` files (the rule is to keep them matching; they
   have not been built yet).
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
master), so that each merge stays small.

## 3. Stage 2: dual-polarization properties

From the NetCDF design §6, Phase 2, with what M10 learned:

1. **Read the DP fields only when needed.** The field-name params
   exist (`zdr_field_name` and so on, marked reserved). Reading every
   field doubled the run time (M10), so each field is read only if a
   property or option uses it.
2. **Extension columns first** (design §3.3): DP statistics per storm,
   driven by (field x statistic) params, e.g. ZDR mean, max and 90th
   percentile; KDP mean and max; RHOHV min and mean; PID category
   fractions (a 2-D column). The `ExtColumns` model and its I/O exist
   (M1, M2); stage 2 computes and writes them.
3. **Per-layer and histogram statistics** for DP fields, as options.
4. **Promote** the columns that prove useful into compiled fields and
   field tables.
5. **Options for DP-based identification** (e.g. PID masks), with
   reflectivity-only identification as the default so parity holds.
6. **Per-storm model U and V** stored with the storm properties
   (optional), so retracking needs no input or model data (design
   §3.6).

The user started the stage 2 discussion on 2026-12-23, with a list of
properties and data paths (`TitanDP_prompt.txt`). The detailed plan
is [TitanDP_storm_properties_plan.md](TitanDP_storm_properties_plan.md):
inputs and the field registry, temperature on the radar grid, the
external (MRMS) and merged (`MdvMergeDP`) paths, the library changes
(2-D and layer extension columns, a `dp_params` group), each property's
definition (precip flux from a rate field, freezing level, temperature
and PID volume fractions, ECCO echo types, generic field statistics,
lightning, rotation and supercell motion, layers and histograms,
terrain and data quality), the PID class params, steps S1 to S10 and
the decisions needed (D1 to D11). It widens the items above beyond
the dual-pol fields to model, terrain, convectivity and lightning
data.

Testing:

- Parity after each step, as now: the v5 part must not change.
- Each statistic checked against an independent calculation from the
  input volumes for some storms (a Python script reading the MDV
  files and the storm runs).
- Run time: DP statistics on, against off, on the test days.
- `PrintTitanDP` prints the new columns; `TitanServer` leaves them out
  (v5 has no place for them).

Data: the KFTG test days have ZDR, KDP, PID and the QPE fields in the
`RadxCartDP` output, so no new data is needed to start.

## 4. Stage 3: Lucid displays

Rview/TimeHist-type displays in Lucid, reading TitanDP files, showing
the DP properties (the user, 2026-12-20: Rview stays as the v5 parity
check; TitanDP's own displays go into Lucid).

Lucid is the Qt replacement for CIDD, with its own docs
(`apps/radar/src/Lucid/docs`). The most recent Lucid work was done by
the user with Codex. Stage 3 starts, once stage 1 is done and at the
user's prompt, with:

1. A review of the current Lucid code and its docs (Claude).
2. A plan for the next stage of Lucid, covering both the upgrades
   Lucid needs soon and the TitanDP displays.
3. A short design for the TitanDP displays, to agree before code.

Points for that design:

- **Reading:** directly with the `titan_dp` library (`PairReader`,
  `Dataset`, `TrackSet`), local files first. Remote serving (a
  `DsTitanServer`-like path for TitanDP) only if needed.
- **One reader layer** that turns day files into what the display
  needs (storms at a time, a track's history, a family), and hides the
  day-file details: the overlap scans now, the links after stage 4
  (§1).
- **Horizontal view:** storm shapes (ellipses, polygons, runs), track
  history and forecasts, as Rview does, over the existing Lucid
  fields; colour or label storms by a chosen property, DP ones
  included.
- **Time plots:** a picked storm's properties against time, as
  TimeHist does (time-height, histograms, time series), for any
  column, compiled or extension.
- **Real time and archive,** following Lucid's existing time model.
- **Checks:** for the v5 properties, Lucid shows what Rview shows for
  the same storms (by eye, as the user's Rview test did).

## 5. Stage 4: the day boundary

As designed in
[TitanDP_day_boundary_design.md](TitanDP_day_boundary_design.md): its
decisions D1 to D6 first, then its steps 1 to 6. Notes for doing it
after stages 2 and 3:

- The storms file changes only by losing the overlap scans, so the DP
  columns are unaffected. The tracks file gains the link columns.
- Lucid's reader layer (§4) changes to follow the links across days.
- The parity reference becomes a continuous v5 run (design D6). The
  DP columns have no v5 counterpart; the parity comparison already
  skips columns v5 lacks.
- Files written before stage 4 still have the overlap scans; readers
  keep handling them (design §4.5).

## 6. Decisions (user, 2026-12-21)

- **v5 NetCDF layout change:** accepted, with a release note (§2).
- **Branches:** keep `titandp-devel` as the working branch, synced
  with master at intervals, starting with stage 1.
- **Release:** TitanDP goes into the release with the stage 1 merge.
- **Stage 2:** the user starts that discussion after stage 1,
  including which statistics and DP fields come first.
  Started 2026-12-23; its own decisions are in the storm properties
  plan, §10.
- **Lucid:** soon, partly in parallel with stage 2; Claude reviews the
  recent Lucid work (done with Codex) and plans the next Lucid stage
  (§4).
