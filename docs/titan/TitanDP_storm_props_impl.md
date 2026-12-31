# TitanDP enhanced storm properties: implementation notes

How the stage 2 storm properties are implemented in the TitanDP app,
step by step, with a suggested reading order for the code of each
step. This document is a companion to:

- [TitanDP_storm_properties_plan.md](TitanDP_storm_properties_plan.md):
  the plan. It holds the property definitions (§5), the decisions,
  and a record of each step (§9). The step names (S3a, S4, ...) come
  from its §9 table.
- [TitanDP_test_log.md](TitanDP_test_log.md): the checks run for each
  step, with their results.
- [TitanDP_tests.md](TitanDP_tests.md): how to run the tests,
  including the parity runs and `dpcheck.py`.

This document explains how the code is organized and how the
computations work. It follows the walkthroughs given at each step's
review, and the review notes that followed. Status at 2026-12-30: S2b,
S3a, S4, S3b, the hail metrics, S5a, S6a, S6b, S6c, S6d and S5b are
done and pushed on `titandp-devel`, and so is the per-layer dominant
PID class and group (2026-12-30, §9). S7 to S9 are deferred (§13).

Source paths below are relative to `codebase/apps/titan/src/TitanDP/`
unless they start with `codebase/` or `docs/`.

## 1. Overview of the code

### 1.1 Classes

| Class | Role |
|---|---|
| `DpFields` | The registry of the extra fields ("roles": ZDR, KDP, PID, the model temperature and winds, terrain, ...). It decides which fields the enabled property groups need, adds them to the read, checks each field's grid against the reflectivity, and holds, per scan, a `Data` per role: a pointer to the values, the missing and bad values, a `scale` and `offset` to the role's units, and whether the field is 2-D. It also writes the settings that define the properties into the storms file's `dp_params`. |
| `TempGrid` | Per grid column, the heights of the highest crossings of 0 C, -20 C and the divergence level temperature, with a state for each (found, below the grid, above the grid, no data). Computed once per scan by `InputMdv`. |
| `DpAccumulator` | Accumulates the enhanced properties over a storm's grid cells, then fills the storm's `titan_dp::DpProps` and its extension column values. One per `Props`. |
| `DpColumns` | The ZDR and KDP columns: clumps the candidate cells within a storm and measures the largest clump. Owned by `DpAccumulator`. |
| `Props` | The v5 storm properties. It calls `DpAccumulator` alongside its own passes, and leaves the v5 values unchanged. |
| `Identify` | Adds each storm to the `titan_dp::Dataset`, then stores the storm's extension column values in the gprops and layers tables. |

Library types, in `codebase/libs/titan/src/`:

- `titan_dp::DpProps` (`include/titan/dp/Rows.hh`): the compiled
  properties, embedded in `GpropsRow` and written with the prefix
  `dp_`. Every member starts missing (`kMissingFloat`,
  `kMissingInt32`), so a property that is not computed is never 0.
  Each member also needs an entry in `TitanDP/schema/Fields.cc`
  (name, units, long name). The size asserts in
  `apps/titan/src/TitanDPTest/TestModel.cc` must be updated when
  members are added.
- Extension columns: the gprops table's `ExtColumnSet`
  (`addColumn`, `addColumn2D`), and the layers table's columns in the
  `Dataset` (`addLayersExtColumn`, `layerExtValue`). A 2-D column
  has a dimension, such as `n_pid_classes`, defined in the storms
  group.
- `titan_dp::DpParams`: named scalars and 1-D arrays, stored in
  `storms/dp_params`. They hold the settings that define the
  properties, such as thresholds, class tables and bin edges. An
  array's dimension may be shared with a 2-D column, and must then
  have the same length.

### 1.2 Flow per scan

1. `InputMdv` reads the volume. `DpFields::choosePresent` and
   `addReadFields` add the needed fields to the read, and
   `DpFields::setFields` records each field's data after the read and
   the vertical remap.
2. If the temperature, PID, column or field statistics group is on,
   `InputMdv` computes the `TempGrid` from the model temperature.
3. `Identify` clumps the storms and calls `Props::compute` for each
   one.

### 1.3 Flow per storm (`Props::compute`)

1. `_dpAccum.initStorm(cprops)` clears the per-storm sums.
2. In the first pass over the storm's intervals,
   `_dpAccum.addInterval(iz, planeOffset, len)` is called for each run
   of cells. `iz` is the absolute grid level; `planeOffset` is
   `iy * nx + ix` in the plane. The per-cell sums of each group are
   kept here.
3. After the first pass:
   - `rows.gpropsExt` and `rows.layersExt` are cleared;
   - `_dpAccum.finish(stormNum, _gprops, rows.gpropsExt)` fills the
     `DpProps` and the gprops extension values;
   - `_dpAccum.finishLayers(_baseLayer, _topLayer, rows.layersExt)`
     makes the per-layer values.
4. After the v5 properties are loaded into the gprops row,
   `_dpAccum.finishWinds(gprops, rows.gpropsExt)` adds the model
   winds. It runs last because it needs the projected-area centroid,
   which the area computations set.
5. `Identify` calls `Dataset::addStorm`, then `_storeGpropsExt` and
   `_storeLayersExt` with the storm's extension values. A column is
   created in the day file's schema at its first use.

`StormRows` (in `Props.hh`) carries a storm's rows and extension
values from `Props` to `Identify`. Each extension value set is a
`GpropsExtValues`: a name, a dimension name (empty for a 1-D column),
units, a long name and the values. For a layer column there is one
value per storm layer.

### 1.4 Rules common to all groups

- **Volume weighting.** Each cell counts by the cell volume at the
  storm centroid for its layer (`ClumpProps::dVolAtCentroid`), as v5
  weights the storm volume, so the volumes and fractions are of the
  same volume as gprops `volume`. Areas use `dAreaAtCentroid`.
- **Fractions** are of the whole storm volume (user, 2026-12-26), so
  fraction x `volume` gives km3. Per-layer fractions are of the storm
  volume in that layer. A fraction is never of a subset: cells with
  no value have their own missing fraction.
- **Missing values.**
  - A property is missing when its field is not in the scan.
  - An extension column is added for every storm, missing where it is
    not computed, so that every storm has the same columns.
- **Units.**
  - `DpFields::Data` converts to each role's units:
    `value * scale + offset`.
    - Heights are converted to km, from m or km.
    - Precip rates must be in mm/hr; other units are rejected.
    - The model temperature is converted to C (from K: offset -273.15).
  - A field whose units are not acceptable for its role is treated as
    missing, with one warning.
- **Projected-area columns.**
  - `DpAccumulator` keeps a flag per grid column and a list of the
    columns set (`_colFlag`, `_cols`). Each storm's flags are cleared
    through the list, not by clearing the whole plane.
  - The per-column properties (the levels, precip, terrain and beam
    height) are computed in `finish()` from this list.
- **Settings fixed per day file.** The settings in `dp_params` (class
  tables, bin edges, thresholds) fix the file's dimensions and
  meaning. An append to a day file with other settings is refused.

### 1.5 How the steps are checked

- **Parity** (`parity/run_titandp_parity.sh`): TitanDP against the v5
  baseline, with a group switched on through `TITANDP_PARITY_EXTRA`.
  The enhanced properties must leave every v5 value unchanged.
  `parity/TitanDP.dp_all_on` turns every group on.
- **`dpcheck/dpcheck.py`**: an independent recomputation, in numpy,
  of every enhanced property for every storm. It works from the input
  volumes and the storm runs stored in the file. There is one check
  class per group; it runs the checks for the groups that are on in
  the file.
- **`TitanDPTest`**: the library unit tests, including the size
  asserts and the include check (T7).
- **`PrintTitanDP -f <file> -storms -full`**: prints the compiled
  members, the extension columns (gprops and layers) and `dp_params`.

Lessons recorded along the way:

- After a `DpProps` change, rebuild every app that links the titan
  library, such as `PrintTitanDP`, with a full incremental build. An
  older binary reads the new rows wrongly and prints nothing.
- **Mdvx unpacking.** Mdvx unpacks a packed (int16) field to float32,
  and sets a value within 0.05 of a packing step of 0 to exactly 0
  (`MdvxField::_int16_to_float32`). numpy does not. A check that
  compares at 0, such as a precip rate of 0 or a histogram bin edge
  at 0, must do the same.

The "KFTG day" figures in the sections below are from the default
parity window (25 Jun 22:00 to 26 Jun 02:00, 45 scans, 315 storms).

Parity run times on the default window (45 scans, debug build), as
measured at each step:

| Run | Time |
|---|---|
| Plain parity (v5 properties only) | about 52 s |
| 3-D rate as the precip flux source (S4) | 140 s |
| Winds only (S3b) | 151 s |
| PID group only (S5a) | 137 s |
| Columns only (S6a) | 154 s |
| Temperature, PID, columns and layers (S6b) | 172 s |
| Histograms only (S6c) | 164 s |
| Field statistics, 23 columns (S6d) | 186 s |
| Echo type, its layer columns and the echo type regions (S5b, regenerated volumes) | 122 s |
| Every group on, after S4 / S3b / S5a / S6a / S6b / S6c / S6d / S5b | 364 / 368 / 365 / 385 / 382 / 380 / 382 / 382 s |

Most of the cost is decoding the extra fields, about 0.7 to 1.1 s per
field per scan (plan §9.2), not the property computations: the
columns, the layers and the histograms each add little once their
fields are read.

## 2. S2b: the per-scan header read

Before S3a, a fix to the field reading. After velocity became an
ancillary field, the default parity run was about twice as slow per
scan as before:

| Run | Time | Per scan |
|---|---|---|
| Two-day parity, 2026-12-23 | 616 s for 554 scans | 1.1 s |
| Two-day parity, 2026-12-26, before the fix | 1408 s | 2.5 s |
| Window parity, 2026-12-26, before the fix | 114 s for 45 scans | 2.5 s |

**Cause.** `InputMdv::_findDpFields` read the volume's headers on
every scan to find which needed fields it holds. On CF NetCDF that
read costs about 1.3 s per scan. With velocity listed as an ancillary
field, even the parity run paid for it, and every new property group
would have added to the cost and muddied the timing of each step.

**Fix.** Try the full read with the fields the last header check
found, and read the headers only if that read fails
(`DpFields::choosePresent`, `findPresent`). The last check's result is
reused for an hour of data time, so a field that appears later is
picked up. The parity run went back to about 1.2 s per scan.

**Still open** (plan §9.2): each extra field costs about 0.7 to 1.1 s
per scan to decode, so every group on is about 7.7 times the parity
run. The user's view: per-storm threading later, and RadxCartDP's
NetCDF compression is probably the larger cost in the chain; timing
tests are deferred.

## 3. S3a: temperature properties

`compute_temp_props` (plan §5.2, §5.3).

**What it computes.**
- The freezing level, the height of -20 C and the divergence level
  (`divergence_level_temp_c`, default -25 C). Each is the mean over
  the storm's projected-area columns of the column's highest crossing
  of that temperature.
- The storm's top, base and height of max dBZ relative to the
  freezing level.
- The fractions of the storm volume in each temperature region, and
  the volumes above the freezing level and in the mixed-phase layer.

**How.**
- `TempGrid::compute` scans each column from the top down over its
  valid levels. The first level at or warmer than a threshold, coming
  down, is just below the highest crossing; the crossing is
  interpolated in height between it and the valid level above.
- Taking the highest crossing (decision D5) means that above that
  height the column is colder than the threshold throughout. So a
  cell's region can be told by its height alone, and the regions
  agree with the stored levels. A low-level inversion does not lower
  the freezing level.
- For the regions, a level below the grid counts as minus infinity
  and one above the grid as plus infinity
  (`TempGrid::atOrAbove`). Only columns with no temperature at all
  are left out; their cells count in `vol_frac_temp_missing`.

**Reading order.**
1. `TempGrid.hh`: the header comment explains the levels and the
   states.
2. `TempGrid.cc`: `compute`.
3. `InputMdv.cc`: where the `TempGrid` is computed, after the read.
4. `DpAccumulator.cc`:
   - `_addTemp` puts each cell in its region;
   - `_finishTemp` averages the levels over the columns and sets the
     fractions.

## 4. S4: precip flux, terrain and data quality

`dp_precip_flux` (plan §5.1) and `compute_terrain_props` (§5.11).

**Precip flux.**
- Listing the source field turns it on; there is no switch.
  `dp_precip_flux_source` chooses the 2-D QPE or the 3-D rate.
- The flux is the sum, over the projected-area columns with a valid
  rate, of rate x cell area, divided by 3.6 to give m3/s. That is the
  same unit and cell area as the v5 Z-R `precip_flux`, so the two can
  be compared. `precip_rate_mean` and `precip_rate_max` are taken
  over the same columns.
- For the 3-D rate, `_columnRate` takes the value as v5 takes the
  reflectivity, by `precip_computation_mode`: the column maximum or
  the lowest available value within `precip_min_ht` to
  `precip_max_ht`, or the value at the precip plane.

**Terrain and data quality.**
- `terrain_ht_mean` is the mean over the projected area. `base_agl`
  and `top_agl` are the storm base and top above it.
- `lowest_beam_ht_mean`: for each projected-area column, the lowest
  valid `BeamHt` at any level; then the mean over the columns.
- `coverage_frac` is the fraction of the storm volume with `Coverage`
  set.
- `blocked_frac` is the fraction of the storm volume whose
  `extinction` exceeds `blockage_extinction_threshold` (default 0.5).

**Reading order.**
1. `DpFields.cc`: `_unitsScale` (heights to km, rates in mm/hr).
2. `DpAccumulator.cc`:
   - `_needColumns`;
   - `_addQuality` sums the coverage and blocked volumes cell by
     cell;
   - `_finishPrecip` and `_columnRate`;
   - `_finishTerrain`.

**Design decisions** (reviewed by the user).
- **`blocked_frac` uses a threshold.** It is the fraction of the
  storm volume whose extinction exceeds
  `blockage_extinction_threshold`. The default, 0.5, matches
  RadxCartDP's `qpe_max_extinction_fraction`. A volume-weighted mean
  extinction, which needs no param, was the alternative; the user kept
  the threshold for now.
- **The 3-D rate is searched only between `precip_min_ht` and
  `precip_max_ht`,** as the param help says. v5 uses those limits only
  to pick its columns, then searches the whole column. Here the
  projected area picks the columns, so the limits apply to the levels
  instead.
- **`coverage_frac` is always 1 on KFTG.** There, `Coverage` is 1 or
  missing, never 0, and storms are found from reflectivity, so every
  storm cell is covered. It is kept for inputs where coverage and
  reflectivity differ.
- **`lowest_beam_ht_mean` uses the lowest beam at any level** of each
  column, not only within the storm's cells, so it says how low the
  radar sees under the storm.
- **Units.** The KFTG `terrain_ht` is in m, although the param help
  said km; hence the conversion from the field's units.

**Notes.**
- **TBD:** RadxCartDP should write `Coverage` as 0, not missing,
  outside coverage (plan §5.11).
- `dpcheck` treats a rate within half a packing step of 0 as 0. This
  is the Mdvx unpacking rule in §1.5. The first check failed on one
  small storm by about 3 parts in 10000: the packed QPE value that
  stands for 0 reads as 5.9e-6 mm/hr in numpy and as 0 in TitanDP,
  across 260 of that storm's 285 columns. The fix was to the checker;
  TitanDP was unchanged.
- In S4 `dpcheck` was restructured into one pass over the scans
  (`iter_scans`) with a class per group, which the later checks
  follow.

## 5. S3b: stored model winds

`store_model_winds` (plan §5.2). The aim is that storms can be
retracked from the storms file alone.

**What it computes.** Everything comes from the grid column nearest
the storm's projected-area centroid, as tracking chooses it.
- `model_u_mean`, `model_v_mean`: the mean wind in the steering
  layer, `model_winds_min_altitude_km` to
  `model_winds_max_altitude_km`. They follow the rule tracking uses
  (`ModelProfile::getLayerMeanWind`): the mean over the levels in the
  layer, or, if there are none, the level nearest its middle. A level
  counts only if U and V are both valid.
- `shear_0_6km_u`, `shear_0_6km_v`: the bulk shear, 0-6 km above the
  terrain as nearly as the grid allows (user, 2026-12-26).
  - The base is the lowest level at or above the terrain with a valid
    wind.
  - The top is the terrain height + 6 km (`kShearDepthKm`),
    interpolated between the valid levels around it.
  - Without `FIELD_TERRAIN_HT`, the base is the lowest valid level
    and the top 6 km above it.
  - `model_wind_terrain_ht` and `shear_base_ht` record the layer used.
- `model_u_profile`, `model_v_profile`: U and V at every grid level,
  as 2-D gprops extension columns (dimension `n_grid_levels`).

**Why relative to the terrain.** The first S3b rule ran the shear
from the lowest valid wind to 6 km above it. The user asked whether
that made sense with the radar and terrain at about 1.5 km MSL. The
KFTG data showed:
- The grid starts at 2.0 km MSL. The terrain runs from 1.0 to 4.3 km
  (median 1.67 km).
- In 39% of the grid columns the terrain is above the lowest grid
  level.
- The model winds are not missing below the ground: they are filled
  in at every level, and change smoothly with height, so they look
  extrapolated rather than real.
- So the lowest valid wind was always at 2.0 km MSL: about 0.3-0.5 km
  above the ground on the plains, but underground over the mountains,
  where the top "6 km above it" was only about 3.7 km above the
  ground.

The terrain rule makes the top a true 6 km above the ground; only the
base is approximate, at the lowest grid level above the ground.

**Effect on the KFTG storms.**
- The terrain in the storms' wind columns is 1.34 to 3.49 km (median
  1.91).
- The shear base is 0 to 0.66 km above the ground (median 0.33). The
  0.66 km cases are on the plains, where the terrain is below the
  2 km grid bottom.
- For 134 of the 315 storms the base moved up from underground.
- The shear magnitude changed by -3.45 to +1.43 m/s (median +0.17).

**Other design points.**
- **Profile heights.** The level heights of `model_u_profile` and
  `model_v_profile` come from each scan's grid in the scans table
  (`grid_minz`, `grid_dz`), not from `dp_params`: `dp_params` is set
  when the day file opens, before the first volume gives the grid.
- **The steering layer stays in MSL** (4-6 km), although it is partly
  underground over the highest terrain, because it must match what
  tracking uses. Making it relative to the ground would be a change
  to tracking as well.
- **Retracking.** With the terrain height of the wind column stored,
  a retrack can mask the underground part of the profile and compute
  quantities above ground (SRH, Bunkers motion) from the storms file
  alone.
- **The extension-value route** (`StormRows::gpropsExt` to
  `Identify::_storeGpropsExt`) was added here as a general mechanism,
  since these were the first extension columns the app wrote; the
  later groups use it.

**Reading order.**
1. `DpAccumulator.cc`: `finishWinds`, and its header comment.
2. `Props.cc`: where `finishWinds` is called, after `_loadGprops`.
3. `Identify.cc`: `_storeGpropsExt`. If a later scan's grid has
   another number of levels, its values are cut or padded, with one
   warning.
4. `DpFields.cc`: the terrain is read for the winds if it is listed.

**TBD:** a true 0-6 km AGL shear, which needs winds below the grid
(plan §5.2). Not run: the restart scenarios with the winds on; reading
2-D extension columns on restart is covered by the library tests (T9,
T10).

## 6. Hail metrics: all eight stored

In Titan v5 the two hail metric sets shared a union in the storm
properties, and `hail_detection_mode` chose one. TitanDP now stores
both sets for every storm:
- the Titan set: FOKR category, Waldvogel probability, hail mass
  aloft, VIHM;
- the NEXRAD HDA: POH, SHI, POSH, MEHS.

The param `hail_detection_mode` is gone.

**What changed.**
1. `Props.cc` stores both sets.
2. **The v5 conversion picks the set to serve by the file's union
   type.** When TitanServer serves TitanDP files to v5 clients, it
   converts each storm to the legacy v5 struct, which has room for one
   hail set. `TitanData::StormGprops::convertToLegacy` used to pick
   the set from the values: the Titan set if any of it was non-zero,
   otherwise the HDA set. For a storm whose Titan metrics were all
   zero, the HDA values went into a union marked as the Titan set, so
   v5 clients read SHI as the Waldvogel probability. This never showed
   before, because the HDA values had always been zero. Now:
   - `convertToLegacy(..., unionType)` takes the union type; the
     default argument keeps the old behaviour for other callers.
   - `TitanServer.cc` passes the storm params' `gprops_union_type`,
     which for TitanDP files is always the Titan set, so v5 clients
     get the Titan metrics as before.
   - `TitanFile`'s legacy writes pass the file header's union type
     (`_legacyUnionType()`), and fall back to the old guess only if
     it is unset.
3. **Parity tooling** skips the set that v5 did not compute (zero in
   v5):
   - `compare_titan_titandp.py` (`HAIL_TITAN`, `HAIL_HDA`,
     `hail_not_in_v5()`) leaves it out of the value comparison;
   - `run_titandp_parity.sh` (`hail_mask()`) blanks it in both print
     dumps;
   - `run_v5_baseline.sh` takes `PARITY_V5_EXTRA`, for a v5 baseline
     in HDA mode.

**Checks.**
- Parity against the default v5 baseline: exact, with the HDA metrics
  listed as expected differences.
- Against a new v5 baseline in `NEXRAD_HDA` mode: exact, so TitanDP's
  HDA values equal v5's.
- `compare_tserver.sh` failed at first, which exposed the bug above,
  and passes with the fix.
- The fix touches `TitanFile`'s legacy write path, so the default v5
  baseline was regenerated with it: its dumps match the saved ones
  apart from the file write time.
- `hail_detection_mode` was not a stored storm param, so restarts are
  not affected by its removal.

**Reading order.**
1. `Props.cc`, around line 1420: both sets stored.
2. `paramdef.TitanDP`: the hail section.
3. Library: `TitanData.hh` and `TitanData.cc` (the union-type
   argument), `TitanServer.cc` around line 1707, and
   `_legacyUnionType()` at the end of `TitanFile.cc` with its two
   callers.
4. The parity tooling, as above.

## 7. S5a: PID properties

`compute_pid_props` (plan §5.4), from `FIELD_PID`.

**Params.** The `pid_classes` table lists, for each NCAR PID code, a
label and flags: `is_weather`, `is_liquid`, `is_ice`, `is_mixed`,
`is_graupel`, `is_hail`.
- Graupel and small hail (code 8) is its own group, apart from hail
  (codes 6 and 7). On the KFTG data code 8 is most of the strong
  echo, and in the hail group it would swamp the hail fraction (user,
  2026-12-26; to be checked with more results).
- Code 0 (no PID) always counts as missing. A code that is not in the
  table counts as non-weather.

**What it computes.** All fractions are of the whole storm volume.
- `pid_weather_frac`, `pid_nonweather_frac`, `pid_missing_frac`: they
  add to 1.
- `pid_vol_frac_liquid`, `_ice`, `_mixed`, `_graupel`, `_hail`: the
  fraction in the classes with each group flag. A class may be in
  more than one group.
- `pid_vol_frac`: a 2-D extension column (`n_pid_classes`), the
  fraction in each weather class, in table order. The class codes,
  labels and group flags are in `dp_params`.
- `graupel_hail_vol_mixed_phase` (km3): the graupel and hail volume
  between the freezing level and the divergence level, the charging
  region, using the same rules as the S3a regions. It needs the
  temperature, so the `TempGrid` is computed for the PID group too.
- `hail_top_ht` (km): the height of the highest cell with a hail
  class.

**Reading order.**
1. `paramdef.TitanDP`: the `compute_pid_props` help defines every
   output; then `pid_classes`.
2. Library: `Rows.hh` and `Fields.cc`, the 8 compiled members.
3. `DpFields.cc`: `_loadPidClasses` (since 2026-12-30 it also stores
   the group table, `pid_group_code` and `pid_group_label`, for the
   layers' `pid_dominant_group`, §9).
4. `InputMdv.cc`: the `TempGrid` condition.
5. `DpAccumulator.cc`:
   - `_setPidClasses` builds a 256-entry code-to-class lookup once,
     in the constructor, warning about bad or repeated codes;
   - `_addPid` does the per-cell accounting;
   - `_finishPid` sets the fractions and adds the three extension
     columns.
6. `Props.cc`: the extension values are cleared before `finish()`,
   which takes them, and `finishWinds` appends to them.

**Missing versus 0.**
- A storm with no hail cell has a missing `hail_top_ht`, while its
  `graupel_hail_vol_mixed_phase` is 0 if it has no graupel or hail in
  the charging region.
- Both are missing if the scan has no PID field. The charging-region
  volume is also missing if the scan has no temperature.

**The PID field on KFTG.** Short integers, with no missing values
inside storm echo. In one scan, the cells of 35 dBZ or more held
codes 0, 3-11, 15 and 17, and code 8 was 69% of them, which led to
the graupel group. 14 codes are weather classes by default.

**On the KFTG day** (medians over 315 storms): weather 0.975,
missing 0.024, non-weather 0. Graupel 0.63, liquid 0.20, ice 0.05,
mixed 0.02, hail 0. 95 storms have at least one hail cell. With code
8 in the hail group, the hail fraction would have been about 0.63 for
most storms.

**Not in S5a:** the class fractions above and below the freezing
level (a proposed addition in the plan); the per-layer PID fractions
came in S6b.

## 8. S6a: ZDR and KDP columns

`compute_zdr_kdp_columns` (plan §5.6). These are candidate updraft
(ZDR) and heavy-rain (KDP) columns.

**The idea: clumping within the storm** (user, 2026-12-26).
- This follows the dual-threshold identification
  (`ClumpingDualThresh`), which finds sub-storms within a storm by
  clumping at a higher threshold.
- The storm's cells qualify if:
  - the field is at or above `threshold`;
  - the temperature is below `max_temp_c`.
- They are clumped in 3-D with `ClumpingMgr`, as the storms are. The
  largest clump by volume is the column.
- 3-D clumping keeps a column that tilts with height in one clump.
  Storm motion during a bottom-up or top-down volume scan often tilts
  a column.

**How `ClumpingDualThresh` works.** For reference, read
`codebase/libs/euclid/src/clump/ClumpingDualThresh.cc`:
1. A 2-D work grid covers the storm's x/y box, with a one-cell
   border.
2. It is filled with the column-maximum dBZ from the storm's runs.
3. It is clumped at the higher threshold.
4. Parts that are too small are dropped. If two or more remain, they
   are grown back out to the storm's edge.

The columns use steps 1 to 3 in 3-D, and no growing.

**How the design developed.**
1. **First proposal:** only cells at or above the freezing level of
   their grid column, since ZDR > 1 dB is normal in the rain below it
   and would join the column to the rain shaft. `min_overlap` 0, so
   that a narrow column shifting a cell per level stays joined.
2. **User decision:** all levels, with a temperature limit instead
   (`max_temp_c`, default 20 C), to err on the side of more layers
   while there is little experience of the columns.
3. **On review, `min_overlap` changed from 0 to 1,** for a rule
   symmetrical in x and y (below).

The effect of the overlap change on the KFTG storms:

| | `min_overlap` 0 | `min_overlap` 1 |
|---|---|---|
| Storms with a ZDR column | 272 | 267 |
| Storms with a KDP column | 185 | 182 |
| ZDR median volume | 36 km3 | 34 km3 |
| ZDR median top | 4.5 km | 4.5 km |
| ZDR depth, 10th/50th/90th percentile | -1.0, -0.4, 3.5 km | -1.4, -0.4, 3.3 km |
| ZDR columns with negative depth | 146 | 148 |

The column top changed in 29 storms for ZDR and 15 for KDP; the
volume changed slightly in most, as cells touching only at corners no
longer join.

**Why these properties.** `zdr_col_depth` is the usual ZDR column
measure in the literature, and compares better between storms than a
height above MSL. `zdr_col_n > 0` stands for the planned
`zdr_col_exists` flag, rather than a separate flag. `DpColumns` is an
app class, by the rule of keeping app code in the app.

**The temperature limit.**
- All levels take part, up to `max_temp_c` (default 20 C), rather
  than only the cells above the freezing level. Identifying
  meaningful columns is not easy, and good candidates should not be
  thrown out to begin with (user, 2026-12-26).
- The limit can be lowered with experience.

**The overlap rule** (`ClumpingMgr`, from `clump_intervals.c` and
`overlap.c`).
- Runs of cells join if they are in adjacent rows of a level, or in
  the same row of adjacent levels, and overlap by `min_overlap` cells.
- The default is 1 (user, 2026-12-26). Cells join if they share a
  face, the same in x, y and height. A tilted column holds together
  if it has some width and does not shift by its full width from one
  level to the next, which is not physically likely.
- With 0, runs whose corners touch also join, but only along x,
  because a run joins the level above only in the same row. So 0 is
  not symmetrical in x and y.

**Params.** `zdr_column` and `kdp_column`, each a `dp_column_t`:

| Member | Default | Meaning |
|---|---|---|
| `threshold` | 1 dB, 1 deg/km | a cell qualifies at or above this |
| `max_temp_c` | 20 C | and below this temperature |
| `min_overlap` | 1 | cells overlap needed to join runs |
| `min_vol_km3` | 1 km3 | a smaller clump is not counted, so one noisy cell is not a column |

**What it computes,** for ZDR and the same for KDP (compiled
`DpProps`):

| Property | Meaning |
|---|---|
| `zdr_col_n` | the number of clumps of at least `min_vol_km3`; 0 means no column (it replaced the `zdr_col_exists` flag) |
| `zdr_col_vol` | volume of the largest clump (km3; 0 if none) |
| `zdr_col_ht` | its top (km MSL) |
| `zdr_col_depth` | its top minus the mean freezing level over the clump's grid columns (km); negative if the clump ends below it |
| `zdr_col_max` | the largest value in the clump |

**How `DpColumns::_computeColumn` works.**
1. The work grid is the storm's x/y bounding box over the levels it
   occupies. The candidate values go in it, and a value below any
   threshold everywhere else.
2. It is clumped with `ClumpingMgr::performClumping(nx, ny, nz, ...)`.
3. Each clump's volume is summed by layer. Clumps of at least the
   minimum volume are counted, and the largest is kept.
4. The largest clump gives the top, the maximum value, and its grid
   columns for the freezing level.

The work grid and the `ClumpingMgr` are kept from storm to storm, so
`DpAccumulator::finish` is not const.

**Supporting change.** `DpFields::Data` gained `offset`, so that a
cell's model temperature is in C. `TempGrid` uses it in place of its
own Kelvin check.

**Reading order.**
1. `paramdef.TitanDP`: the `compute_zdr_kdp_columns` help, then
   `dp_column_t`, `zdr_column` and `kdp_column`.
2. Library: `Rows.hh` and `Fields.cc`, the column members.
3. `DpColumns.hh`: the header comment.
4. `DpColumns.cc`: `_computeColumn`.
5. `DpAccumulator.cc`: the `finish()` call.
6. `DpFields.cc`: `_unitsScale` and `Data.offset`, and the column
   settings in `loadSettings`.
7. `TempGrid.cc` and `InputMdv.cc`.
8. `dpcheck.py`: `clump_runs`, a run-by-run union-find written from
   the overlap rule, not from the C code; and `ColumnCheck`.

**On the KFTG day** (with `min_overlap` 1):
- ZDR column in 267 of 315 storms, KDP in 182.
- ZDR median top 4.5 km, against a median storm top of 11.25 km.
- ZDR depth 10th, 50th and 90th percentiles: -1.4, -0.4 and 3.3 km;
  negative in 148 storms.

**TBD (plan §5.6).**
- With the 20 C limit, the largest clump is often the rain shaft
  below the freezing level, not an updraft column.
- So `zdr_col_vol` measures the candidate region rather than the
  column above 0 C; `zdr_col_ht` and `zdr_col_depth` are the measures
  to look at first.
- Options:
  - choose the clump with the most volume above the freezing level,
    or the highest top;
  - lower `max_temp_c`.

## 9. S6b: per-layer properties

`compute_layer_props` (plan §5.9). These are columns of the layers
table, one value per storm layer.

**Design.**
- One switch. A group's layer columns are written when the switch
  and the group's own switch are both on, so no field is read for the
  layers alone.
- Layer 0 is the storm's lowest level with cells, as for the v5 layer
  rows.

| Group switch | Layer columns |
|---|---|
| `compute_temp_props` | `temp_mean` (C) |
| `compute_pid_props` | `pid_weather_frac`, `pid_nonweather_frac`, `pid_missing_frac`, `pid_vol_frac_liquid`, `_ice`, `_mixed`, `_graupel`, `_hail`; since 2026-12-30 `pid_dominant`, `pid_dominant_frac`, `pid_dominant_group` |
| `compute_echo_type_props` (S5b, §12) | `convective_frac`, `stratiform_frac`, `echo_type_missing_frac` |
| `compute_zdr_kdp_columns` | `zdr_mean` (dB, the mean of the dB values), `kdp_mean` (deg/km) |

**Values.**
- The fractions are of the storm volume in the layer. Every cell in a
  layer has the same volume, so they are ratios of cell counts.
- Fraction x the layer's `area` x the scan's `delta_z` gives the
  volume.
- The means are over the cells with a valid value.
- A value is missing for a layer with no cells, a mean with no valid
  value, and a scan without the field.

**Dominant PID** (added 2026-12-30, `051f3e671`; plan §5.9), for
time-height plots of storm stage in Lucid:
- `pid_dominant`: the PID code of the weather class with the most
  cells in the layer; ties go to the first class in `pid_classes`.
- `pid_dominant_frac`: that class's fraction of the layer volume.
- `pid_dominant_group`: the group with the most cells, numbered 1
  liquid, 2 ice, 3 mixed, 4 graupel, 5 hail; ties go to the first in
  that order. A class in two groups counts in both.
- All three are missing for a layer with no weather-class cells.
- `dp_params` holds the group table (`pid_group_code`,
  `pid_group_label`, dimension `n_pid_groups`) beside the class table.
- A median class was considered and dropped: the codes are
  categories, so a median would depend on their order.

**How.**
- `DpAccumulator::LayerSums` holds, per layer:
  - the cell count;
  - the PID counts: weather, non-weather, missing, and each group;
  - the sums and counts for the means.
- The sums are indexed by plane from the lowest valid layer, as
  `Props` counts its layers.
- `_addLayer` keeps the count and the sums for the means; `_addPid`
  keeps the PID counts, and the cells of each weather class per layer
  in `_layerPidClass` (layers x classes, for `pid_dominant`).
- `finishLayers(baseLayer, topLayer, layersExt)` turns them into one
  value per layer for each column.
- `Identify::_storeLayersExt` adds each column to the `Dataset`
  schema and stores the values with `layerExtValue`, after
  `addStorm`, while the scan's details are held.
- There is no library change: the layer extension columns built in S1
  are used here by the app for the first time.

**Reading order.**
1. `paramdef.TitanDP`: the `compute_layer_props` help.
2. `DpAccumulator.hh`: `LayerSums`, `_layerPidClass`, `finishLayers`.
3. `DpAccumulator.cc`: `_addLayer`, the layer counts in `_addPid`,
   `finishLayers` (the dominant class and group at the end of its PID
   part).
4. `Props.hh` and `Props.cc`: `StormRows::layersExt`, filled after
   the first pass for the same layers as `rows.layers`.
5. `Identify.cc`: `_storeLayersExt`.
6. `DpFields.cc`: `compute_layer_props` in `dp_params`.
7. `dpcheck.py`: `LayerCheck` (it does not yet check the dominant
   PID columns, which were checked on a synthetic volume).

**On the KFTG day,** for the largest storm (9528 km3, freezing level
4.9 km):
- Below the freezing level, liquid is 0.5-0.7 of each layer.
- Above it, graupel is 0.8-0.97.
- Hail is 0.31 of the lowest layer, falling to 0 by 4 km.
- Mean ZDR is 3.0 dB at the bottom and about 0.3 dB aloft.
- PID is mostly missing above about 14 km.

## 10. S6c: fixed-bin histograms

`compute_histograms` (plan §5.10). Unlike the v5 dBZ histogram, the
bins are fixed for the day file, which makes the histograms easier to
read and compare.

**Params.** The `dp_histograms` table, of (field, `bin_start`,
`bin_width`, `n_bins`). The field is one of ZDR, KDP, RHOHV, TEMP
(the model temperature, in C) or CONVECTIVITY. Defaults:

| Field | Bins | Range |
|---|---|---|
| ZDR | 16 of 0.5 dB | -2 to 6 |
| KDP | 20 of 0.25 deg/km | -1 to 4 |
| TEMP | 20 of 5 C | -70 to 30 |
| Convectivity | 10 of 0.1 | 0 to 1 |

**What it computes,** for each histogram, as gprops extension
columns:
- `<field>_hist_vol(n_storms, n_<field>_hist_bins)`: the fraction of
  the whole storm volume in each bin;
- `<field>_hist_missing_frac`: the fraction of the storm volume with
  no valid value.
- The bins and the missing fraction add to 1.
- The first and last bins are open-ended: they take the values below
  and above the range, so no value is dropped.
- `dp_params` holds:
  - `<field>_hist_bin_lower`, the lower edges, on the bins' dimension,
    so it labels the column;
  - `<field>_hist_bin_width`.

**How.**
- `DpFields::_setHistograms` builds the checked list once from the
  params (`histograms()`). An entry with a bad width or bin count, or
  a field already listed, is left out with a warning.
- The list is shared by three users:
  - `DpFields`, for the fields to read;
  - `DpFields::loadSettings`, for the bins in `dp_params`;
  - `DpAccumulator`, for the binning.
- `_addHist` converts each valid value to the field's units, finds
  its bin as `floor((v - start) / width)` clamped to the end bins,
  and adds the cell volume. A missing value adds to the missing
  volume.
- `_finishHist` divides by the storm volume and adds the two columns.

**Reading order.**
1. `paramdef.TitanDP`: `compute_histograms`, then `dp_histograms`.
2. `DpFields.hh`: `Hist`, `histograms()`.
3. `DpFields.cc`:
   - `_setHistograms`;
   - the histogram roles in `_setNeeded`;
   - the bins in `loadSettings`.
4. `DpAccumulator.cc`: `_histVol`, `_histMissing`, `_addHist`,
   `_finishHist`.
5. `dpcheck.py`: `HistCheck`. It bins the values as float32 and uses
   the Mdvx zero snap (§1.5). Since the two-day run of 2026-12-28
   (`1c42b148c`) it also allows a value within 1e-5 of an inner bin
   edge in either bin: Mdvx put a few KDP cells at +-0.5 in the other
   bin.

**On the KFTG day** (volume-weighted over all storms):
- The end bins hold under 1%. The exception is convectivity's last
  bin, 0.9 to 1, at 5%.
- The peaks:
  - ZDR in 0 to 0.5 dB (0.48);
  - KDP in 0 to 0.25 deg/km (0.43);
  - convectivity in 0.6 to 0.7 (0.29).
- The temperature histogram alternates from bin to bin. That is a
  sampling effect: each 0.5 km grid level spans about 3.3 C, which
  does not divide evenly into 5 C bins. Wider bins, or bins matched to
  the levels, would smooth it.
- The first `dpcheck` run failed on 42 ZDR and 10 KDP bins, all just
  below 0. TitanDP was right: one packed value of each field decodes
  to about -1e-5, which Mdvx sets to 0 (§1.5), moving those cells
  into the bin starting at 0. `dpcheck` now does the same.

## 11. S6d: field statistics

`compute_storm_stats` (plan §5.6), the last part of S6.

**Params.** The `dp_storm_stats` table, of (field, stats, region):
- field: ZDR, KDP, RHOHV or CONVECTIVITY;
- stats: a comma-separated list of `MEAN`, `SD`, `MIN`, `MAX`, `P10`,
  `P50`, `P90`, in any case, spaces ignored;
- region: `ALL`, `BELOW_FREEZING`, `ABOVE_FREEZING` or
  `MIXED_PHASE_LAYER` (and, since S5b, `CONVECTIVE` and `STRATIFORM`,
  §12).

The defaults are the plan's four example rows:

| Field | Stats | Region | Columns |
|---|---|---|---|
| ZDR | MEAN, MAX, P90 | ALL | `zdr_mean`, `zdr_max`, `zdr_p90` |
| ZDR | MEAN, MAX | ABOVE_FREEZING | `zdr_mean_above_frz`, `zdr_max_above_frz` |
| KDP | MEAN, MAX, P90 | BELOW_FREEZING | `kdp_mean_below_frz`, ... |
| RHOHV | MIN, MEAN | ALL | `rhohv_min`, `rhohv_mean` |

**What it computes.** One 1-D gprops column per statistic, named
`<field>_<stat>[_<region>]`, with region suffixes `_below_frz`,
`_above_frz` and `_mixed_phase`.
- Every statistic is over the storm's cells in the region with a
  valid value, each cell weighted by its volume.
- SD is the population standard deviation, weighted.
- A percentile p is the first value, in increasing order, at which
  the cumulative volume reaches p of the total (weighted nearest
  rank). It is always one of the storm's values, and is reproducible
  exactly, so `dpcheck` can check it to the value. (Interpolating
  between values was the alternative.)
- A statistic is missing if the region has no valid value, and for a
  scan without the field, or without the temperature for a region
  other than `ALL`.
- `dp_params` lists the columns, one entry per column:
  `storm_stats_column`, `storm_stats_field`, `storm_stats_stat` and
  `storm_stats_region`.

**Regions.** These are the temperature regions of S3a: a cell's height
against the levels of its grid column (`TempGrid`). A cell in a
column with no temperature is in no region but `ALL`. S5b added the
`CONVECTIVE` and `STRATIFORM` regions (§12).

**How.**
- `DpFields::_setStormStats` builds the checked list once from the
  params (`stormStats()`). An unknown statistic, or a column an
  earlier entry already gives, is left out with a warning; an entry
  left with no statistic is dropped.
- `_addStats` keeps, per entry, each valid value in the region with
  its cell volume. The values are needed for the percentiles; the
  vectors keep their capacity from storm to storm.
- `_finishStats` sorts each entry's values and computes the
  statistics. The percentile comparison allows a relative 1e-9, so
  that equal weights summed in floating point reach an exact fraction
  (9 of 10 cells for P90).

**Reading order.**
1. `paramdef.TitanDP`: `compute_storm_stats`, then `dp_storm_stats`.
2. `DpFields.hh`: `Stat`, `StatEntry`, `stormStats()`.
3. `DpFields.cc`:
   - `_setStormStats`, with the string parsing;
   - the roles in `_setNeeded`;
   - the column list in `loadSettings`.
4. `InputMdv.cc`: the `TempGrid` condition.
5. `DpAccumulator.cc`: `_addStats`, `_finishStats`.
6. `dpcheck.py`: `NcFile.read_strings`, `weighted_nearest_rank` and
   `StatsCheck`.

**Checks.** A fuller table than the default was used, so that every
statistic and region was checked, with a bad statistic name and a
repeated column to exercise the warnings. In `dpcheck`, numpy and
Mdvx unpack a packed value a few parts in a million apart, so the
value statistics (min, max, percentiles) are compared to 1% of the
field's packing step, with the Mdvx zero snap (§1.5); a different
choice of cell would differ by at least a whole step.

**On the KFTG day** (medians over the storms):
- `zdr_mean` 0.57 dB, `zdr_p90` 1.57 dB, `zdr_max` 3.96 dB;
- above the freezing level: `zdr_mean_above_frz` 0.22 dB,
  `zdr_p90_above_frz` 0.53 dB;
- `kdp_p90_below_frz` 0.69 deg/km;
- `rhohv_mean` 0.988;
- the above-freezing statistics are missing for 5 storms that lie
  wholly below the freezing level, the below-freezing ones for 6 that
  lie wholly above it.

## 12. S5b: echo type

`compute_echo_type_props` (plan §5.5), from `FIELD_ECHO_TYPE_3D`, the
ECCO categories that RadxCartDP writes as `EchoType3D`. The KFTG
volumes were regenerated for it on 2026-12-27 (the default parity
window; both full test days followed on 2026-12-28); only PID, the rates
built on it, and the new echo type fields changed, so the v5 parity
baseline (reflectivity only) did not (test log). S5b also adds the echo type regions to the
statistics, and echo type columns to the layers.

**Params.** The `echo_types` table, of (code, label, `is_convective`,
`is_stratiform`), as the plan's §6.2 has it for the categorical
tables. The defaults are the ECCO categories
(`ConvStratFinder::category_t`):

| Codes | Types | Group |
|---|---|---|
| 14, 15, 16, 18 | stratiform low, stratiform, mid, high | stratiform |
| 25 | mixed | neither |
| 32, 34, 35, 36, 38 | convective elevated, shallow, convective, mid, deep | convective |

A code outside 1 to 255, or listed again, is left out with a warning.
`dp_storm_stats` gains `REGION_CONVECTIVE` (suffix `_conv`) and
`REGION_STRATIFORM` (`_strat`).

**What it computes.** All gprops extension columns.
- Volume, as fractions of the whole storm volume:
  `convective_vol_frac`, `stratiform_vol_frac`,
  `echo_type_missing_frac` (no type: code 0, or no value), and
  `echo_type_vol_frac`, a 2-D column (`n_echo_types`), the fraction in
  each type in table order.
- Projected area, as fractions of the storm's projected area:
  `convective_area_frac`, `stratiform_area_frac`,
  `echo_type_missing_area_frac` and `echo_type_area_frac` (2-D). Each
  grid column takes one type, the largest code among the storm's
  cells in it. The ECCO codes rise from stratiform through mixed to
  convective, so this is the column's most convective type: a column
  with mixed cells under a convective core counts as convective.
  Every column of a storm has the same area (`dAreaAtCentroid`), so
  the fractions are column counts.
- A code not in the table is in no type and is not missing, so the
  fractions then add to less than 1; it still counts for a column's
  largest code.
- Layers, with `compute_layer_props`: `convective_frac`,
  `stratiform_frac`, `echo_type_missing_frac`, as fractions of the
  storm volume in the layer.
- Statistics over the echo type regions: the cells whose type has the
  flag. A cell with no type, or a code not in the table, is in
  neither.
- All are missing for a scan without the echo type.

**Convectivity.** The plan listed `convectivity_mean` and
`convectivity_max` for this group. They are not added here: the
statistics give them under the same names (`STATS_CONVECTIVITY`,
`MEAN,MAX`, `REGION_ALL`), with any other statistic or region, and two
sources for one column name would clash. The group therefore no
longer reads the convectivity. The v5 `convectivity_median` is
unchanged.

**How.**
- `DpFields::_setEchoTypes` builds the checked table once
  (`echoTypes()`), when the group is on or a statistic uses an echo
  type region. Both the accumulator and `dp_params` use it, so the
  columns and the stored table (`echo_type_code`, `_label`,
  `_is_convective`, `_is_stratiform`) always agree. (The PID table, by
  contrast, is checked in the accumulator and stored unchecked by
  `DpFields`; they differ only for a bad or repeated code.)
- `DpAccumulator`'s constructor builds a 256-entry code-to-type
  lookup from it. `_echoTypeIndex` gives a cell's type: the index,
  -1 for a code not in the table, -2 for no type.
- `_addEcho` sums the volume per type and with no type, the layer
  counts, and the largest code per grid column (`_colEchoMax`, one
  entry per grid column, cleared through the storm's column list at
  the next storm, as the column flags are). The group turns on the
  projected-area column list (`_needColumns`).
- `_finishEcho` adds the columns; `finishLayers` the layer fractions;
  `_addStats` selects the cells of an echo type region.

**Reading order.**
1. `paramdef.TitanDP`: `compute_echo_type_props`, then `echo_types`;
   the two new regions in `dp_storm_stats`.
2. `DpFields.hh`: `EchoType`, `echoTypes()`, `echoTypesUsed()`.
3. `DpFields.cc`: `_setEchoTypes`; the roles in `_setNeeded`; the
   suffixes in `_setStormStats`; the table in `loadSettings`.
4. `DpAccumulator.cc`: the lookup in the constructor, `initStorm`
   (the column maxima), `_echoTypeIndex`, `_addEcho`, `_finishEcho`,
   then the echo parts of `_addStats` and `finishLayers`.
5. `dpcheck.py`: `EchoTypes`, `EchoCheck`, and the echo parts of
   `LayerCheck` and `StatsCheck`.

**Checks.** A focused run with a duplicate code in `echo_types`, and
statistics over both echo type regions; then every group on.
`dpcheck` recomputes the column maxima with `np.maximum.at`. Every
fraction agrees within 3e-8, and the statistics as in S6d.

**On the KFTG day** the storms, cells of 35 dBZ or more, are almost
all convective:
- convective volume fraction median 0.995, area fraction median 1.0,
  lowest 0.43; 75 of 315 storms wholly convective;
- by type, on average: `convective_deep` 0.91 of the volume,
  `convective_mid` 0.04, `mixed` 0.03 (in 235 storms),
  `convective_shallow` 0.02; stratiform cells in 40 storms, a few
  percent at most; codes 15, 32 and 35 do not occur;
- mixed is 0.03 of the volume but 0.015 of the area: most mixed cells
  sit in columns with a convective cell;
- `zdr_mean_conv` median 0.58 dB; `zdr_mean_strat` 0.37 dB in the 40
  storms with stratiform cells; `convectivity_mean` 0.68.

On this case the echo type mainly separates the deep cores from the
shallow and mid-level convection; it will say more on days with
stratiform rain, or with a lower storm threshold.

## 13. Still to do

- **Testing and display** of the properties built so far. The KFTG
  volumes of both full test days were regenerated on 2026-12-28; the
  two-day parity is exact on them, plain and with every group on, and
  `dpcheck` is OK on both days (`1c42b148c`; test log). The Lucid
  TITAN display shows the properties in time series, time-height and
  distribution panels; its testing (L7 in
  [TitanDP_plan.md](TitanDP_plan.md) §4.8) is in progress, then the
  S10 review with the user.
- **S7 lightning, S8 rotation and S9 model-data temperature,** as in
  the plan's §9 table, deferred by the user (2026-12-27) until the
  testing and display are done.
- **Deferred by the user:**
  - timing and threading (plan §9.2);
  - param renames;
  - checking the graupel group with more data;
  - the RadxCartDP `Coverage` = 0 change;
  - a true 0-6 km AGL shear;
  - the column refinements in §8.
- **Possible additions to the statistics:** the reflectivity as a
  field.
