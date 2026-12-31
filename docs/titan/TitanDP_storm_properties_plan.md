# TitanDP: enhanced storm properties (stage 2)

Plan, 2026-12-23; status updated 2026-12-30. Status: decisions D1 to
D14 made by the user, 2026-12-23 (§10); the order of the steps is
decided as we go (§9). S1 is done (§9.1); S2 is in, and S2b fixed the header-read cost; the
field-decode cost is logged, not pass/fail (§9.2, user 2026-12-28); S3a, the temperature properties,
is done (§9.4); S4, `dp_precip_flux` and the terrain and data-quality
properties, is done (§9.5); S3b, the stored model winds, is done
(§9.6); S5a, the PID properties, is done (§9.7); S5b, the echo type
properties, is done (§9.12); S6a, the ZDR and
KDP columns, is done (§9.8); S6b, the per-layer properties, is done
(§9.9); S6c, the fixed-bin histograms, is done (§9.10); S6d, the field
statistics, is done (§9.11). The ECCO changes of D3 and D8 are done (§2.2).
S7, S8 and S9 are deferred (user, 2026-12-27) until the properties
built so far are fully tested and their results displayed. Since
then (status 2026-12-30): the KFTG volumes of both test days were
regenerated and the two-day parity is exact on them (2026-12-28,
§8); the per-layer dominant PID class and group were added
(2026-12-30, §5.9, §9.9); and the Lucid TITAN display shows the
properties in time series, time-height and distribution panels, now
under test (L7 in [TitanDP_plan.md](TitanDP_plan.md) §4.8). Open items
are marked **TBD**.

How each step is implemented, with a reading order for its code, is
in [TitanDP_storm_props_impl.md](TitanDP_storm_props_impl.md).

This expands stage 2 of
[TitanDP_plan.md](TitanDP_plan.md) (§3), from the
user's notes of 2026-12-23 (`TitanDP_prompt.txt`), the design's
Phase 2 ([TitanDP_netcdf_io_design.md](TitanDP_netcdf_io_design.md)
§3.3, §3.6, §6) and a survey of the code (§2).

## 1. Goal and scope

TitanDP builds on Titan with dual-polarization radar data and
independent data: terrain, numerical models, convectivity (ECCO) and
lightning. Stage 2 adds the storm properties derived from them.

In scope:

- The properties in the user's list (§5), with the inputs they need
  (§3) and the file layout to store them (§4).
- Data paths (a) `RadxCartDP -> TitanDP` and (c) external sources
  (MRMS) as far as TitanDP's side goes (§3.3). Path (b), through
  `MdvMergeDP`, adds requirements on TitanDP that are listed in §3.4;
  `MdvMergeDP` itself gets its own plan.

Not in scope:

- Changes to tracking. Tracking stays as in Phase 1. DP-based
  identification (design Phase 2 item 4) stays a later option.
- The day boundary (stage 4).
- Displays (stage 3, Lucid), apart from keeping the new columns easy
  to read.

Constraints carried over from stage 1:

- **Parity holds throughout.** Every new property is off by default,
  or stored in new columns only. The v5 columns do not change, so
  `run_titandp_parity.sh` and `compare_tserver.sh` stay the regression
  suite after every step.
- **Read a field only if something uses it.** Reading every field
  doubled the run time (M10).
- **App code stays in the app** until a second real user needs it.
  The library (`libs/titan`, `titan_dp`) changes only for the file
  model (§4).

## 2. What exists

### 2.1 Input volumes

The KFTG test volumes (`~/data/TitanDP/mdv/radarCart/kftg`, written by
`RadxCartDP`) already hold every field stage 2 needs to start, on an
800 x 800 x 34 grid, 2 to 18.5 km MSL every 0.5 km:

| Field | Dims | Notes |
|---|---|---|
| `DBZ`, `VEL`, `WIDTH` | 3-D | |
| `ZDR`, `PHIDP`, `RHOHV`, `KDP` | 3-D | |
| `PID` | 3-D | NCAR PID codes 0-20, mode-filtered (§2.3) |
| `RATE_ZR`, `RATE_HYBRID` | 3-D | precip rate, mm/hr |
| `QPE_ZR`, `QPE_HYBRID` | 2-D | surface precip rate, mm/hr (long name "precip_rate_from_reflectivity") |
| `EchoType3D`, `EchoType2D` | 3-D, 2-D | ECCO categories (§2.2) |
| `Convectivity3D` | 3-D | 0 to 1 |
| `TEMP`, `RH` | 3-D | model, on the radar grid |
| `UVEL`, `VVEL` | 3-D | model, m/s |
| `WVEL` | 3-D | model **pressure** vertical velocity ("Vertical velocity (pressure)"): Pa/s, not m/s |
| `terrain_ht` | 2-D | DEM |
| `extinction`, `Coverage`, `BeamHt`, `SlantRange` | 3-D | beam blockage and geometry |

Some default field names in `paramdef.TitanDP` differ from these
(`QPE` against `QPE_HYBRID`, `U`/`V` against `UVEL`/`VVEL`); the test
params set them.

Before S2, `InputMdv` read only `DBZ`, `VEL` (if `vel_available`), the
convectivity (if thresholding on it) and the model fields (if used).
The vertical remap to constant dz (`InputMdv::_setDzConstant`)
applies to every field read; `MdvxField::remapVlevels` takes the
closest plane, so categorical fields (PID, echo type) stay valid.

### 2.2 ECCO (`libs/radar/src/convstrat`, `apps/radar/src/Ecco`)

- `ConvStratFinder` runs in-process on an `fl32` volume
  (`setGrid`, `setTempBasedHts`, `setTerrainHtField`,
  `computeEchoType`), as v5 Titan's `ConvectionFinder` did. RadxCartDP
  runs it and writes `EchoType3D`, `EchoType2D` and `Convectivity3D`.
- 3-D categories (`ConvStratFinder.hh:57-69`): `STRATIFORM_LOW` 14,
  `STRATIFORM_MID` 16, `STRATIFORM_HIGH` 18, `MIXED` 25,
  `CONVECTIVE_ELEVATED` 32, `CONVECTIVE_SHALLOW` 34,
  `CONVECTIVE_MID` 36, `CONVECTIVE_DEEP` 38; the 2-D type is the
  column maximum.
- The three layers are bounded by the freezing level (shallow) and
  the **divergence level** (deep), each a 2-D height grid from the
  model temperature, floored at 2 km and 4 km above the terrain.
- **Divergence level temperature:** the paper uses -25 C; the code
  default (`deep_threshold_temp` in `paramdef.ConvStrat` and
  `paramdef.Ecco`) was -12 C. **Changed to -25 C** (D3, 2026-12-23).
  Params files that set it keep their value (`Ecco.thills` sets -12).
  TitanDP has its own param with the same default (§5.3), and the
  value is recorded with the storms.
- **Bug fixed** (D8, 2026-12-23) in `ConvStratFinder::_setHts` and
  the same code in `Ecco::_computeHts`: the interpolated height
  started from `_zKm[iz]` instead of `_zKm[iz-1]`, so the freezing and
  divergence heights came out one level spacing (0.5 km on the KFTG
  grid) too high, shifting the ECCO categories in RadxCartDP output.
  Also guarded against two levels both at the threshold temperature
  (a division by zero). The user regenerates the KFTG test volumes
  with the fixed RadxCartDP.
- Also noted: RadxCartDP's `_computeConvStrat` dereferences the
  terrain field when beam blockage is not read
  (`RadxCartDP.cc:2329`).

### 2.3 PID (`libs/radar/src/pid`, `NcarParticleId.hh`)

Codes (`NcarParticleId.hh:61-80`), 0 for none (low SNR or interest):

| Code | Type | Code | Type |
|---|---|---|---|
| 1 | CLOUD | 11 | WET_SNOW |
| 2 | DRIZZLE | 12 | ICE_CRYSTALS |
| 3 | LIGHT_RAIN | 13 | IRREG_ICE_CRYSTALS |
| 4 | MODERATE_RAIN | 14 | SUPERCOOLED_DROPS |
| 5 | HEAVY_RAIN | 15 | FLYING_INSECTS |
| 6 | HAIL | 16 | SECOND_TRIP |
| 7 | RAIN_HAIL_MIXTURE | 17 | GROUND_CLUTTER |
| 8 | GRAUPEL_SMALL_HAIL | 18 | SATURATED_SNR |
| 9 | GRAUPEL_RAIN | 19 | CHAFF |
| 10 | DRY_SNOW | 20 | MISC |

The library's own grouping (`category_t`: ICE, HAIL, MIXED, RAIN) is
set only in `computePidBeam` and puts clutter and insects in RAIN, so
TitanDP defines its own groups in its params (§6).

### 2.4 Titan's existing properties

- **Precip flux** (`Area.cc`): Z-R over the precip area, from the
  plane chosen by `precip_computation_mode`.
- **Vorticity** (`Props::_computeSecondPass`): the mean of
  (Vr - mean Vr) / (distance across the beam from the centroid), per
  layer, times a model factor. It assumes a circular storm centred on
  the centroid and a single radar.
- **Freezing level and -20 C height per storm:** already computed
  for the hail metrics from the model column closest to the volume
  centroid (`ModelProfile`), but not stored.
- **Lightning:** v5 has `ltg_count`, `ltg_count_time` and
  `ltg_count_margin_km`, but no current app computes them; only
  `TitanSelect` reads them. TitanDP dropped them; `TitanDPToV5`
  already serves a `ltg_count` extension column if a file has one.
  Lightning reaches LROSE as SPDB strikes (`rapformats/ltg.h`,
  `LTG_strike_t` and the extended form with altitude and type), and
  `LtgSpdb2Mdv` grids strikes into MDV.
- **Mesocyclone:** `apps/Radx/src/RadxMesoCyclone` detects
  mesocyclones on polar sweeps (template matching) and writes shapes
  to SPDB and fields.

### 2.5 The file model

- Extension columns (`titan_dp::ExtColumnSet`) exist for the gprops
  table only, as 1-D float columns. The reader loads unknown
  variables as extension columns.
- The dBZ histogram is a ragged table (`n_dbz_intervals` per storm).

## 3. Inputs

### 3.1 A field registry

The reflectivity is the only primary input field
(`reflectivity_field_name`). Every other field is ancillary, in one
table by role (renamed and extended 2026-12-26, user):

```
ancillary_input_fields = {
  { FIELD_ZDR,            "ZDR",         FALSE },
  { FIELD_KDP,            "KDP",         FALSE },
  { FIELD_RHOHV,          "RHOHV",       FALSE },
  { FIELD_PID,            "PID",         FALSE },
  { FIELD_PRECIP_RATE_3D, "RATE_HYBRID", FALSE },
  { FIELD_QPE_2D,         "QPE_HYBRID",  FALSE },
  { FIELD_ECHO_TYPE_3D,   "EchoType3D",  FALSE },
  { FIELD_VELOCITY,       "VEL",         FALSE },
  { FIELD_AZ_SHEAR,       "AzShear",     FALSE },
  { FIELD_TERRAIN_HT,     "terrain_ht",  FALSE },
  { FIELD_COVERAGE,       "Coverage",    FALSE },
  { FIELD_BEAM_HT,        "BeamHt",      FALSE },
  { FIELD_EXTINCTION,     "extinction",  FALSE }
};
```

(role, name, required).

- **Velocity** is a role, placed before `FIELD_AZ_SHEAR`, which is to
  replace it (§5.8). It replaces `vel_available` and
  `vel_field_name`: the velocity is used, for the v5 vorticity,
  whenever it is listed, and per scan only if the volume holds it on
  the reflectivity grid. The stored storm params' `vel_available` is
  set if it is listed. The parity params list it with `required`
  TRUE, which keeps v5's behaviour of failing a scan without it.
- **The DP precip flux source** (`FIELD_QPE_2D`, or
  `FIELD_PRECIP_RATE_3D`, by `dp_precip_flux_source`, §5.1) is also
  used whenever it is listed: it has no switch.
- **No 2-D echo type.** `FIELD_ECHO_TYPE_2D` was dropped: the 2-D type
  is the column maximum of the 3-D type, so it is computed from that
  (§5.5).
- The other roles are read only when an enabled property group uses
  them (§6.3).

The convectivity and the model fields are roles too, but
keep their own params (`convectivity_field_name`, which the
thresholding also uses, and `model_*_field_name`, with RH and W to be
added), so each field has one name; the model fields are roles only
with `use_model_data_from_input_volume`.

- A new app class, `DpFields` (owned by `InputMdv`), works out from
  the enabled property groups which roles are needed, adds only
  those to the read, checks each field's grid against `DBZ` (same
  projection, nx, ny and horizontal geometry; 3-D fields on the DBZ
  levels after the remap; 2-D fields with nz = 1), and gives
  `DpAccumulator` each field's data with its missing and bad values.
  The values are not rewritten to `kMissingFloat`: the convectivity
  and model fields are shared with `InputMdv` and `ModelProfile`,
  which use the field's own missing value.
- **Missing fields.** Mdvx fails the whole read if a requested field
  is missing. When any property group is on, `InputMdv` first reads
  the volume's headers, and requests only the needed fields the
  volume holds; the model-field fallback stays as it was. A missing
  field marked `required` fails the scan; otherwise its role is absent
  for the scan, the properties that use it stay missing, and it is
  warned about once per run, not per scan. The same holds for a field
  on another grid.
- **Run time.** Measure each added field (§8). If decoding dominates
  again, options are reading only the storm's bounding box of each
  extra field (no: storms are known only after identification), or
  asking RadxCartDP to write the categorical fields as bytes
  (`PID` is INT16 now).

### 3.2 Temperature on the radar grid

The volume-fraction properties (§5.3) need a temperature in every
storm grid cell. One accessor, `TempGrid`, gives it, from the first of:

1. the 3-D model temperature in the input volume (path a; the test
   volumes have `TEMP`);
2. the model data at `model_data_url`, remapped to the radar grid:
   horizontally with `MdvxRemapInterp` (as RadxCartDP's
   `_interpModelToOutputGrid` does), vertically by linear
   interpolation to the radar levels; computed once per model file and
   cached, since model files change hourly and scans every few
   minutes (path c);
3. the storm's column profile from `ModelProfile` (what the hail
   metrics use now), as a function of height only;
4. the ICAO standard atmosphere.

Which source was used is stored per scan (`temp_source`), so a
fraction computed from the standard atmosphere is not mistaken for a
model one.

The freezing level and divergence level per column follow from the
same grid: the height of the **highest** crossing of the threshold
temperature (D5, revised 2026-12-23). Above it the column is colder
than the threshold throughout, so the temperature regions of §5.3 can
be defined by height and agree with the stored levels. This differs
from ConvStratFinder, which uses the lowest crossing: with a low-level
inversion, the ECCO categories in the input volume may use a lower
freezing level than TitanDP's.

Each column level has a state (S3a, `TempGrid`): found (a crossing
between two grid levels, interpolated in height); below the grid (the
column is colder than the threshold at every valid level); above the
grid (warmer at the top valid level); or no data. Only a found level
is averaged into the stored heights. For the regions, a level below
the grid counts as below every cell and one above the grid as above
every cell, so every cell of a column with temperature data is in a
region; only columns with no temperature are missing (§5.3).

### 3.3 Path (c): external sources

For MRMS-type input the main volume has reflectivity only (MRMS
3-D mosaic, via `MrmsGribIngest`), on a lat-lon grid, and the other
data come from separate URLs:

- **Model data:** `model_data_url`, as now, remapped as in §3.2.
- **QPE / precip rate:** a new `precip_rate_url` with its field name,
  read for the closest time within a margin, remapped to the radar
  grid only if the grids differ. No MRMS QPE ingest exists in LROSE
  yet (only `MrmsGribIngest` for 3-D reflectivity); writing one is
  outside this plan.
- **ECCO and PID:** for MRMS, ECCO can be run in-process with
  `ConvStratFinder` (an option, `compute_echo_type_in_app`). PID needs
  polarimetric fields and is not available on the MRMS path; its
  properties are then missing.
- **Lightning:** always a separate source (§5.7).

Every property must therefore handle "field not available" (§3.1),
and the registry needs a source per role (input volume or a URL), not
only a name. That generalization can wait until the first external
source is added (S9).

### 3.4 Path (b): requirements on MdvMergeDP

`MdvMergeDP` (new, replacing `MdvMerge2`, which merges each field by
MIN, MAX, MEAN, SUM, LATEST or CLOSEST) gets its own plan. What
TitanDP needs from it:

- **Categorical fields** (`PID`, `EchoType3D/2D`) must not be averaged:
  take them from the same radar as the merged reflectivity (CLOSEST,
  or the radar with the highest DBZ or best coverage), so a cell's
  PID matches its DBZ.
- **Echo type after the merge:** better to run ECCO on the merged
  reflectivity than to merge per-radar categories, since texture and
  clumps cross radar boundaries.
- **Radial velocity has no meaning after a merge.** Velocity-based
  properties (vorticity, azimuthal shear) must come from fields
  computed per radar upstream and merged as scalars (MAX of
  |AzShear|), never from a merged `VEL`. When the input has no single
  radar location, the params must not list `FIELD_VELOCITY` (D13;
  formerly `vel_available` FALSE), and rotation comes from `AzShear`
  (§5.8).
- **Model fields** pass through once, not merged.
- **Provenance:** a per-cell field saying which radar each value came
  from, or a coverage count, so properties can be flagged where the
  coverage changes within a storm.

## 4. Storing the new properties

### 4.1 Compiled or extension columns

The design's rule is extension columns first (§3.3), compiled once a
property proves useful. Decided (§10, D1):

- **Compiled from the start** (D1): properties with a fixed
  definition that do not depend on a class table in the params:
  freezing level and -20 C height, temperature volume fractions,
  precip flux from a rate field, terrain and coverage properties,
  lightning counts, model wind summaries. They go in a new struct
  embedded in `GpropsRow` (`DpProps`, name prefix `dp_`, D2), with
  their own field table, as `FcastProps` is embedded now. Compiled
  members are always written; with their option off they hold the
  missing value.
- **Extension columns:** everything driven by params: the generic
  (field x statistic) columns, PID class and group fractions, echo
  type fractions, per-field histograms. These are the research
  columns; the ones that prove useful are compiled later, as planned.

### 4.2 Library changes (`titan_dp`)

1. **2-D extension columns.** PID class fractions and fixed-bin
   histograms are a vector per storm. Add a width and a dimension
   name to `ExtColumn` (`width = 1` as now). The serializer defines
   the dimension (`n_pid_classes`, `n_zdr_bins`) and writes
   `name(n_storms, width)`; the tolerant reader loads any 2-D float
   variable on the row dimension as a 2-D extension column. Readers
   such as xarray see an ordinary 2-D variable.
2. **Extension columns on the layers table**, for expanded layer
   properties (§5.9). They follow the layers table's detail window
   (design §3.1): rows leave memory with the layers they belong to.
3. **Coordinate and class variables.** A column with a class or bin
   dimension needs its labels in the file: the PID class codes and
   labels and their group flags, the histogram bin edges, the echo
   type codes. Store them in a `dp_params` group in the storms file,
   beside the stored `StormParams`, with the other settings that
   define the columns (field names used, divergence temperature,
   lightning window and margin, Z-R or rate source).
4. **Settings fixed per day file.** The class list and bin edges fix
   the dimensions of the day file. If they change between runs on the
   same day (a restart with edited params), the writer refuses to
   append and logs why; the day is rerun or the params put back. An
   append that starts from the file's first scan is not refused: the
   file is made again (§9.1). The same check covers the set of
   extension columns, so a column does not silently stop part way
   through a day.
5. `PrintTitanDP` prints 2-D columns and layer extension columns;
   `TitanServer` leaves them out, as now (except the lightning count,
   §5.7).
6. Unit tests in `TitanDPTest`: 2-D column round trip, reading a file
   with columns the code does not know, the per-file settings check.

### 4.3 Names

- Compiled: prefixed `dp_` (D2, for now; it can be dropped later),
  e.g. `dp_freezing_level_ht`, `dp_ht_minus20`,
  `dp_vol_frac_temp_above_0c`, `dp_precip_flux`,
  `dp_ltg_count`. Below, compiled properties are named without the
  prefix for brevity.
- Generic statistics: `<field>_<stat>[_<region>]`, e.g. `zdr_mean`,
  `kdp_p90`, `zdr_max_above_frz`.
- Class fractions: one 2-D column per (field, weighting), e.g.
  `pid_vol_frac(n_storms, n_pid_classes)`, plus 1-D group fractions
  `pid_vol_frac_liquid`, `pid_vol_frac_ice`, `pid_vol_frac_mixed`.

## 5. Properties

Each property below gives its definition, input and storage. All are
computed in `Props::compute`, from the storm's intervals, alongside
the v5 passes: a new app class `DpAccumulator` holds the accumulators and
is called once per interval cell in the first pass, then finishes
after the freezing level is known. The v5 code paths are unchanged.

**Volume weighting.** Fractions are of storm volume: each cell
counts by its volume (equal on a flat grid; on a lat-lon grid by
latitude, as v5 computes volume). **Every storm fraction is of the
total storm volume** (user, 2026-12-26), in every group: temperature,
PID classes and groups, echo type, coverage, blockage, histogram bins.
So fraction x `volume` (gprops) gives the volume in km3, and readers
can use either. A fraction is never of a subset, such as the cells
with a valid PID; the cells without a value have their own missing
fraction. The S3a and S4 fractions already follow this rule.
Per-layer fractions (§5.9) are of the storm volume **in that layer**
(user, 2026-12-26), for direct reading; fraction x the layer's volume
(its `area` in the layers table x the scan's `delta_z`) gives the
volume. Mass weighting is not planned (D4):
it needs a mass estimate, which is not well understood, while volume
is.

### 5.1 Precip flux

Both are storm-total fluxes at each scan (user, 2026-12-26):

- `precip_flux` (v5, m3/s) stays Z-R, unchanged, and is always
  computed, so a flux is available when only reflectivity is.
- `dp_precip_flux` (m3/s; first named `precip_flux_from_rate`): the
  sum over the storm's **projected area** cells of rate x cell area
  (user, 2026-12-23). The projected area, not v5's precip area, since
  the precip area comes from one reflectivity plane and the rate field
  has its own coverage. Source, by param `dp_precip_flux_source`:
  `PRECIP_FLUX_FROM_2D_QPE`, the surface QPE (`FIELD_QPE_2D`,
  `QPE_HYBRID`), the default; or `PRECIP_FLUX_FROM_3D_RATE`, the 3-D
  rate field (`FIELD_PRECIP_RATE_3D`, `RATE_HYBRID`) on the plane
  chosen by `precip_computation_mode`, within the projected area
  columns. No switch: computed whenever the source field is listed
  and present; otherwise missing, and readers use `precip_flux`. Both
  flux columns are kept, so they can be compared (they differ in area
  as well as in method).
- Also `precip_rate_max` and `precip_rate_mean` (mm/hr) from the same
  cells.
- Units: the field must be a rate (mm/hr); an accumulation field is
  rejected by its units.
- S4 (§9.5): the 3-D rate per column follows v5's choice of
  reflectivity for `precip_flux`: with `PRECIP_FROM_COLUMN_MAX`, the
  max over the levels from `precip_min_ht` to `precip_max_ht`; with
  `PRECIP_FROM_LOWEST_AVAILABLE_REFL`, the lowest valid value in those
  levels; otherwise the value at the precip plane. v5 uses those
  limits only to choose its columns, and then searches the whole
  column; here the columns are the projected area, so the limits
  apply to the levels, as the param help says. A missing value adds
  nothing to the flux and is left out of the mean.

### 5.2 Freezing level and environment

Per storm, from `TempGrid` (§3.2):

- `freezing_level_ht` (km MSL): the mean over the storm's projected
  area columns of the column freezing level ("storm-averaged", D5).
  The hail metrics keep using the centroid column, so their v5
  columns do not change (parity, D14). If the area mean proves
  better on the test days, hail metrics from it go in new columns;
  the v5 columns stay as they are.
- `ht_minus20` (km): the same for -20 C.
- `divergence_level_ht` (km): the same for the divergence level
  temperature (§5.3).
- Heights relative to these: `top_above_frz` (km), `base_below_frz`,
  `ht_of_dbz_max_above_frz`.
- Model wind summaries at the storm (design Phase 2 item 6, so
  retracking needs only the storms file): `model_u_mean`,
  `model_v_mean` (the steering wind tracking uses), and the 0-6 km
  bulk shear `shear_0_6km_u`, `shear_0_6km_v` (m/s) for §5.8.
- The model wind profile at the storm, U and V at **every grid level**
  (D7), as 2-D extension columns `model_u_profile(n_storms, n_levels)`
  and `model_v_profile` (no `dp_` prefix: that is for compiled
  members, §4.3), from the column the steering wind uses. The levels
  are the radar grid's on every path (on path (c), after the remap
  of §3.2); their heights go in `dp_params`, and `n_levels` comes
  under the per-file settings check (§4.2). With it, SRH, Bunkers
  motion and other steering definitions can be computed on retrack,
  from the storms file alone. File size is not a concern for now
  (34 levels x 2 x 4 bytes per storm on KFTG); revisit if it becomes
  one.
- **TBD: low-level winds.** The radar grid does not reach the ground:
  the KFTG grid starts at 2 km MSL, the radar is at about 1.7 km, and
  the plains to the east are lower. The lowest few hundred metres AGL,
  which matter most for 0-6 km shear, 0-3 km SRH and the Bunkers
  0-0.5 km mean wind, are not on the grid. Options: take the profile
  from the model data on its own levels, extrapolate down to the
  surface (flagged), or store the profile against AGL. Decide before
  the shear and profile columns are filled (S3).
  **For now** (user, 2026-12-26, S3b): the shear layer is set
  relative to the terrain in the storm's wind column
  (`FIELD_TERRAIN_HT`): the base is the lowest grid level at or above
  the terrain with a valid wind, the nearest the grid comes to a
  surface wind, and the top is 6 km above the terrain
  (`shear_layer_depth_km` in `dp_params`), interpolated. Without the
  terrain, the base is the lowest level with a valid wind and the top
  6 km above the base (the first S3b rule). `model_wind_terrain_ht`
  and `shear_base_ht` record the layer used. Why: the KFTG model winds
  have values at every grid level, below the ground too (filled in by
  the model or the remap); in 39% of the grid columns the terrain is
  above the lowest level (2 km MSL), up to 4.3 km. On the plains the
  base is about 0.3 to 0.5 km above the ground; over the mountains,
  within 0.5 km of it.
  **Future:** a true 0-6 km AGL shear needs a surface wind (one of the
  options above). The stored profiles and `model_wind_terrain_ht` let
  the shear, SRH and Bunkers motion be computed again on retrack,
  leaving out the levels below the ground. The steering layer
  (4-6 km MSL by default) stays as tracking defines it, though over
  the highest terrain it is below the ground too.
- As built (S3b, §9.6): the profiles are 2-D gprops columns
  `model_u_profile` and `model_v_profile` (n_storms, n_grid_levels).
  Their level heights are the scan's grid levels (`grid_minz`,
  `grid_dz` in the scans table), not in `dp_params` as first planned:
  `dp_params` is set when the day file is opened, before the first
  volume gives the grid, and the scans table already records each
  scan's grid. The column's width is fixed by the first scan with a
  storm; a later grid with another number of levels is cut or padded,
  with a warning.
- `rh_mean_mid` (%): model RH mean over the storm column in a layer
  (default 0 C to -20 C), as a measure of dry-air entrainment. Low
  priority.
- Model vertical velocity: the test data has pressure vertical
  velocity (Pa/s). Converted to m/s with the hydrostatic approximation
  (w = -omega / (rho g), rho from the model temperature and the
  height); stored only if asked for. Low priority.

### 5.3 Temperature volume fractions

The regions are defined by height against the column's levels
(highest crossings, §3.2, D5), so they agree with the stored heights.
The denominator is the whole storm volume (within the outer
threshold), the same as the other fractions.

- `vol_frac_temp_above_0c`: fraction of the storm volume below the
  column freezing level.
- `vol_frac_temp_below_0c`: at or above the column freezing level.
- `vol_frac_mixed_phase_layer`: from the freezing level up to the
  divergence level, the mid region, as in ECCO.
- `vol_frac_above_div_level`: at or above the divergence level, the
  upper region, as in ECCO.
- `vol_frac_temp_missing`: cells in columns with no temperature. A
  level off the grid is not missing: it counts as below or above every
  cell (§3.2; first planned as missing, changed in S3a, 2026-12-26).
  The missing cells are in no region, so
  `above_0c + mixed_phase_layer + above_div_level` and
  `above_0c + below_0c` each add to `1 - vol_frac_temp_missing`.
- Param `divergence_level_temp_c`, default -25 C (the paper, and now
  the ConvStrat default; D3).
- Also as volumes (km3), since a fraction hides size: `vol_above_frz`,
  `vol_mixed_phase_layer`. Cheap, and useful for the lightning
  relationships (§5.7).

### 5.4 PID fractions

- Class table in the params (§6), one entry per PID code used.
- `pid_vol_frac(n_storms, n_pid_classes)`: fraction of the whole
  storm volume (within the outer threshold, D12) in each class whose
  code has `is_weather`. Non-weather codes (clutter, insects, second
  trip, chaff, saturated, and any code not in the table) have no class
  column; `pid_nonweather_frac` and `pid_missing_frac` give their
  share of the storm volume, as a quality check, so the class
  fractions, `pid_nonweather_frac` and `pid_missing_frac` add to 1.
  Code 0 (no PID: low SNR or interest) and cells with no PID value
  always count as missing, never as non-weather.
- `pid_weather_frac` (user, 2026-12-26): the fraction of the storm
  volume with any weather PID code (`is_weather`), the sum of the
  class fractions; a compiled `DpProps` member, so it is there
  whatever the class table. `pid_weather_frac`, `pid_nonweather_frac`
  and `pid_missing_frac` add to 1, and each x `volume` gives its
  volume.
- Group fractions, 1-D: `pid_vol_frac_liquid`, `pid_vol_frac_ice`,
  `pid_vol_frac_mixed`, `pid_vol_frac_graupel`, `pid_vol_frac_hail`,
  from the class flags,
  as fractions of the whole storm volume (within the outer threshold,
  D12). A class may be in more than one group; the groups need not
  add to 1. Hail has its own flag (D9), so it is not hidden in ice or
  mixed.
- **Graupel group** (user, 2026-12-26, S5a): graupel and small hail
  (code 8) has its own flag, `is_graupel`, and is no longer in the
  hail group, which keeps codes 6 and 7. In one KFTG scan, code 8 is
  69% of the cells of 35 dBZ or more; in the hail group it would make
  `pid_vol_frac_hail` mostly graupel for nearly every storm.
  **To check later**, once there are more results: whether this split
  is the best one.
- **Storage** (user, 2026-12-26): the weather, non-weather and
  missing fractions and the group fractions are compiled `DpProps`
  members, since their names do not depend on the class table; the
  per-class fractions are the 2-D extension column `pid_vol_frac`
  (n_pid_classes), with the weather classes' codes, labels and group
  flags in `dp_params` (`pid_class_code`, `pid_class_label`,
  `pid_class_is_<group>`), and since 2026-12-30 the group numbers and
  labels used by the layers' `pid_dominant_group` (`pid_group_code`,
  `pid_group_label`, §5.9).
- Derived, physically motivated (proposed additions), stored as
  extension columns since they depend on the class table:
  - `graupel_hail_vol_mixed_phase` (km3): volume of the graupel and
    hail classes (`is_graupel` or `is_hail`) in the 0 C to divergence
    level layer, the charging region; a known lightning predictor.
    Needs the temperature, as `compute_temp_props` does.
  - `hail_top_ht` (km): highest cell with a hail class.
  - Optionally, fractions above and below the freezing level
    (a second 2-D column with the same class dimension); not in S5a
    (user, 2026-12-26).
- Per-layer PID group fractions are in S6, with the other layer
  properties (§5.9).

### 5.5 ECCO echo type and convectivity

- `echo_type_vol_frac(n_storms, n_echo_types)` over the 3-D categories,
  and `echo_type_area_frac` over the projected area from the column
  maximum of the 3-D type (computed in the app; the 2-D type field is
  not read).
- `convectivity_mean`, `convectivity_max`: extension columns for now,
  with the echo type fractions (not in the compiled `DpProps`).
  `convectivity_median` exists (v5 column, set only when thresholding
  on convectivity) and stays as it is, for parity.
- Echo type is available from the input (path a) or computed in the
  app (path c, §3.3).
- As built in S5b (§9.12), from `EchoType3D` in the input (path a;
  the in-app path waits for S9):
  - the `echo_types` table (code, label, `is_convective`,
    `is_stratiform`; §6.2), with the ECCO categories as defaults:
    stratiform low, stratiform, mid and high, mixed (in neither
    group), and convective elevated, shallow, convective, mid and
    deep;
  - gprops extension columns: `convective_vol_frac`,
    `stratiform_vol_frac`, `echo_type_missing_frac` (no type: code 0
    or no value), `echo_type_vol_frac` (2-D, `n_echo_types`), all
    fractions of the storm volume;
  - the same for the projected area, with one type per grid column,
    the largest code among the storm's cells in it: the ECCO codes
    rise from stratiform through mixed to convective, so this is the
    column's most convective type (`convective_area_frac`,
    `stratiform_area_frac`, `echo_type_missing_area_frac`,
    `echo_type_area_frac`);
  - `convectivity_mean` and `convectivity_max` are not separate
    columns: `dp_storm_stats` gives them (`STATS_CONVECTIVITY`, any
    statistic and region), under the same names, and two sources would
    clash. The group no longer reads the convectivity.

### 5.6 Generic (field x statistic) columns

As in the design (§3.3): a params array of (field role, statistics,
region), producing extension columns:

```
dp_storm_stats = {
  { field = ZDR,   stats = "MEAN,MAX,P90", region = ALL },
  { field = ZDR,   stats = "MEAN,MAX",     region = ABOVE_FREEZING },
  { field = KDP,   stats = "MEAN,MAX,P90", region = BELOW_FREEZING },
  { field = RHOHV, stats = "MIN,MEAN",     region = ALL }
}
```

- Statistics: `MEAN`, `SD`, `MIN`, `MAX`, `P10`, `P50`, `P90`
  (percentiles need the storm's values in memory: fine per storm).
- Regions: `ALL`, `BELOW_FREEZING`, `ABOVE_FREEZING`,
  `MIXED_PHASE_LAYER`, `CONVECTIVE` (echo type convective).
- As built in S6d (§9.11): `compute_storm_stats` and the table
  `dp_storm_stats` of (field, stats, region), the defaults as above.
  Fields: ZDR, KDP, RHOHV, convectivity. Regions: `ALL`,
  `BELOW_FREEZING` (suffix `_below_frz`), `ABOVE_FREEZING`
  (`_above_frz`), `MIXED_PHASE_LAYER` (`_mixed_phase`), by the
  temperature regions of §5.3; S5b adds `CONVECTIVE` (`_conv`) and
  `STRATIFORM` (`_strat`), by the cell's echo type and the flags in
  `echo_types`. Every
  statistic is volume-weighted over the cells in the region with a
  valid value; SD is the population SD; a percentile p is the first
  value, in increasing order, at which the cumulative volume reaches p
  (weighted nearest rank: always one of the storm's values, and
  exactly reproducible). One 1-D gprops column per statistic; the
  columns are listed in `dp_params` (`storm_stats_column`, `_field`,
  `_stat`, `_region`).
- ZDR and KDP columns (user, 2026-12-23), as updraft and heavy-rain
  proxies, compiled (`DpProps`). Supercell signatures (§5.8) build on
  these. As built in S6a (§9.8; user, 2026-12-26):
  - **Clumping within the storm**, as the dual-threshold
    identification finds sub-storms (`ClumpingDualThresh`): the
    storm's cells with the field at or above `threshold` and the
    temperature below `max_temp_c` are clumped in 3-D with
    `ClumpingMgr`, and the largest clump by volume is the column.
    Clumping in 3-D keeps a column that tilts with height in one
    clump: storm motion during a bottom-up or top-down volume scan
    often tilts it.
  - **All levels, with a temperature limit**, not only the cells above
    the freezing level: identifying meaningful columns is not easy,
    and good candidates should not be thrown out to begin with.
    `max_temp_c` defaults to 20 C, which keeps nearly all of the storm;
    it is to be adjusted with experience. **TBD**: with the default,
    the ZDR clump will often take in the rain below the freezing level,
    so `zdr_col_vol` is the volume of the candidate region, not of the
    column above 0 C; `zdr_col_ht` and `zdr_col_depth` are the measures
    to look at first.
  - **Params** `zdr_column`, `kdp_column` (`dp_column_t`):
    `threshold` (1 dB; 1 deg/km), `max_temp_c` (20 C), `min_overlap`
    (1: cells that share a face join) and `min_vol_km3` (1 km3: a
    single noisy cell is not a column); stored in `dp_params` as
    `zdr_col_threshold` etc.
  - **Properties**, for ZDR and the same for KDP: `zdr_col_n` (the
    number of clumps of at least `min_vol_km3`; 0: no column; replaces
    the `zdr_col_exists` flag), `zdr_col_vol` (km3, 0 if none),
    `zdr_col_ht` (top, km MSL), `zdr_col_depth` (top minus the mean
    freezing level over the clump's grid columns, km; can be negative)
    and `zdr_col_max`.
  - **Overlap rule** (`ClumpingMgr`): runs join if they are in adjacent
    rows of a level, or in the same row of adjacent levels, and overlap
    by `min_overlap` cells. The default is 1 (user, 2026-12-26): cells
    join if they share a face, symmetrically in x and y. A tilted
    column still holds together if it has some width and does not
    shift by its full width per level, which is not physically likely.
    With 0, corners touching along x also join, but not along y (a run
    joins the level above only in the same row), so 0 is not
    symmetrical.

### 5.7 Lightning

- **Source:** SPDB strikes (`LTG_strike_t`, extended form with type
  and altitude), read once per scan for the window. Optionally a
  gridded lightning field (from `LtgSpdb2Mdv`) in the input volume,
  summed over the storm area, for path (b) and (c) where strikes are
  not at hand.
- **Window:** the `ltg_count_time` seconds up to the scan time
  (default: the scan interval, 300 s), so successive scans do not
  count a strike twice. In real time, wait up to
  `ltg_realtime_wait_secs` for the window to fill (network latency).
- **Assignment:** a strike counts for a storm if it is in the storm's
  projected area grown by `ltg_count_margin_km`. A strike near two
  storms goes to the one whose area contains it, else the nearest, so
  each strike counts once. Implementation: a 2-D label grid of the
  scan's projected areas (from the proj runs), dilated by the margin,
  built once per scan after all storms are identified; then each
  strike is a lookup. This runs after the per-storm passes, in
  `Identify`, before the scan is committed.
- **Columns:** `ltg_count` (stored as `dp_ltg_count`; `TitanDPToV5`
  maps it to the v5 `ltg_count`, so `TitanSelect` sees it), `ltg_count_cg`, `ltg_count_ic`,
  `ltg_rate` (per min), `ltg_cg_pos_frac`; the window and margin in
  `dp_params`.
- Total lightning with 3-D sources (LMA flashes) is later.
- **TBD: review the lightning design** once data is chosen (D10),
  before S7. In particular the window: a fixed `ltg_count_time` only
  avoids double counting if scans are evenly spaced (KFTG volume
  intervals vary, e.g. 318 s). A window from the previous scan time to
  this one, capped by `ltg_count_time` after a data gap, avoids gaps
  and overlaps.

### 5.8 Rotation, mesocyclones and supercells

**Rotation.** v5's `vorticity` stays as it is (parity). Improve on it
with azimuthal shear:

- **Upstream (primary, D6):** azimuthal shear by linear least squares
  derivatives (LLSD, as in MRMS rotation tracks) computed on the
  dealiased polar velocity, then gridded by RadxCartDP as `AzShear`.
  Polar space is where the shear is defined and the noise is known.
  It has to be added to RadxCartDP (a new `AzShear` output field,
  with its params). It also suits path (b), since a scalar shear can
  be merged (§3.4).
- **In TitanDP (fallback):** the derivative of Vr across the beam on
  the Cartesian grid, using the radar location, for single-radar input
  only (`FIELD_VELOCITY` listed). Merged and multi-radar input uses
  `AzShear` only (D13).
- **Columns:** `az_shear_max_low` (0-2 km AGL), `az_shear_max_mid`
  (3-6 km AGL), and per layer `az_shear_max` (layer extension column),
  so rotation depth can be measured. AGL needs `terrain_ht`.

**Mesocyclone.** Flag from the per-layer shear: `meso_depth` (km), the
depth of contiguous layers with shear above `meso_shear_threshold`,
and `meso_present` if the depth reaches `meso_min_depth_km` (e.g.
3 km). Persistence over scans is a track property and comes later
(it needs the tracks file, §5.10). An alternative is to use
RadxMesoCyclone's output upstream, as a field; considered only if
the shear-based flag falls short.

**Supercell motion.** Deviant motion needs the storm's motion, so it
is a **track entry** property, computed when the tracks file is
written (it is derived from the storms file and so can be recomputed
on retrack), from the stored model winds (§5.2):

- `motion_dev_speed`, `motion_dev_dirn`: the storm motion relative to
  the 0-6 km mean wind; `motion_dev_cross` (m/s), the component across
  the shear vector, positive to the right: right movers positive,
  left movers negative.
- **TBD: which mean wind.** The 0-6 km mean wind is not the stored
  `model_u_mean`/`model_v_mean`, which are the steering layer
  (`model_winds_min/max_altitude_km`, default 4-6 km MSL). Either
  compute the 0-6 km mean from the stored profile on retrack, or store
  it as its own compiled member; and decide whether 0-6 km is AGL
  (Bunkers) or MSL. Depends on the low-level wind TBD (§5.2).
- Bunkers right- and left-mover motions from the mean wind and shear,
  and the distance of the observed motion from each.
- Storm-relative helicity 0-3 km from the stored model wind profile
  (§5.2) and the observed motion.
- **Supercell indicator:** a research composite of persistent
  rotation, deviant motion, shear above a threshold, and DP signatures
  (ZDR column, hail aloft, KDP foot). Not attempted until the parts
  have been looked at on real cases.

### 5.9 Expanded layer properties

Per layer (layer extension columns, optional): temperature mean,
PID group fractions, echo type convective fraction, ZDR and KDP means,
azimuthal shear max, from the same accumulators as the storm values.
The fractions are of the storm volume in the layer, not of the whole
storm (§5, Volume weighting).

As built in S6b (§9.9): one switch, `compute_layer_props`; a group's
layer columns are written when the switch and the group's own switch
are both on, so no field is read for the layers alone. One value per
storm layer, layer 0 the storm's lowest level with cells, as for the
v5 layer rows:

- `compute_temp_props`: `temp_mean` (C), the mean model temperature
  of the storm's cells in the layer.
- `compute_pid_props`: `pid_weather_frac`, `pid_nonweather_frac`,
  `pid_missing_frac` (they add to 1 in each layer) and
  `pid_vol_frac_liquid`, `_ice`, `_mixed`, `_graupel`, `_hail`. Every
  cell in a layer has the same volume, so the fractions are cell
  counts over the layer's.
  Also the dominant class and group (user, 2026-12-30), for
  time-height plots of storm stage: `pid_dominant`, the PID code of
  the weather class with the most cells in the layer (ties to the
  first in `pid_classes`); `pid_dominant_frac`, that class's fraction
  of the layer volume, which shows how dominant it is; and
  `pid_dominant_group`, the group with the most cells, numbered 1
  liquid, 2 ice, 3 mixed, 4 graupel, 5 hail (ties to the first; a
  class in two groups counts in both). All three are missing for a
  layer with no weather class (the group also if none of the layer's
  classes is in a group). The group table is stored in
  `dp_params` beside the class table (`pid_group_code`,
  `pid_group_label`), so readers can label both. A median class was
  considered and dropped: PID codes are categories, and a median
  would depend on the arbitrary code order.
- `compute_zdr_kdp_columns`: `zdr_mean` (dB, the mean of the dB
  values) and `kdp_mean` (deg/km), over the cells with a valid value.

A value is missing for a layer with no cells, a mean with no valid
value, and a scan without the field. The per-class PID fractions per
layer (a 2-D layer column, n_pid_classes) are not stored; the
azimuthal shear column waits for S8. S5b adds, with
`compute_echo_type_props`, `convective_frac`, `stratiform_frac` and
`echo_type_missing_frac`, fractions of the layer volume.

### 5.10 Expanded histograms

Fixed-bin histograms per field, as 2-D extension columns:
`zdr_hist_vol(n_storms, n_zdr_bins)` (fraction of volume per bin),
with bin edges from the params in `dp_params`. Fixed bins are simpler
for readers than v5's ragged dBZ histogram, which stays as it is. A
dBZ histogram on fixed bins can be added the same way if wanted.
Candidates: ZDR, KDP, convectivity, temperature (the vertical
distribution of the storm in temperature space).

As built in S6c (§9.10):

- **Params**: `compute_histograms` and the table `dp_histograms`, of
  (field, `bin_start`, `bin_width`, `n_bins`); field one of ZDR, KDP,
  RHOHV, TEMP (the model temperature, in C), CONVECTIVITY. Defaults:
  ZDR 16 bins of 0.5 dB from -2; KDP 20 of 0.25 deg/km from -1; TEMP
  20 of 5 C from -70; convectivity 10 of 0.1 from 0.
- **Columns**: `<field>_hist_vol(n_storms, n_<field>_hist_bins)`, the
  fraction of the whole storm volume in each bin, and
  `<field>_hist_missing_frac`, the fraction with no value; they add to
  1. The first and last bins are open-ended (they take the values
  below and above the range), so no value is dropped.
- **`dp_params`**: `<field>_hist_bin_lower` (the lower edges, on the
  bins' dimension, so it labels the column) and `<field>_hist_bin_width`.
- On the KFTG day the end bins hold under 1% of the volume (5% for
  convectivity's last bin, 0.9 to 1). The temperature histogram
  alternates from bin to bin, a sampling effect of the 0.5 km grid
  levels (about 3.3 C per level) against 5 C bins.

### 5.11 Terrain and data quality

- `terrain_ht_mean` under the projected area; `base_agl`, `top_agl`.
- `coverage_frac`: fraction of the storm volume with radar coverage
  (`Coverage`), and `lowest_beam_ht_mean` (`BeamHt`) under the storm:
  flags precip and lower-level properties that the radar cannot see.
- `blocked_frac` from `extinction`.

As built in S4 (§9.5), from the KFTG fields:

- `terrain_ht` is in m (the paramdef help said km); `DpFields` now
  converts the heights (`FIELD_TERRAIN_HT`, `FIELD_BEAM_HT`) to km from
  the field's units, and rejects other units.
- `lowest_beam_ht_mean`: per projected-area column, the lowest valid
  `BeamHt` at any level, then the mean over the columns. `BeamHt` is
  the height of the gate used at each grid point (km MSL).
- `Coverage` is 1 where the radar sees the point and missing elsewhere
  (never 0). A storm is found from reflectivity, so its cells are
  always covered, and `coverage_frac` is 1 on the KFTG data; it is
  kept for inputs whose coverage differs from the reflectivity's.
  **TBD** (user, 2026-12-26): RadxCartDP is to write `Coverage` as 0,
  not missing, outside the radar coverage.
- `extinction` is the fraction of the beam blocked by terrain, 0 to 1.
  A cell counts as blocked if its value exceeds the new param
  `blockage_extinction_threshold` (default 0.5, RadxCartDP's
  `qpe_max_extinction_fraction`), stored in `dp_params`. In one KFTG
  scan, 81% of the grid points at the lowest level (2 km MSL) exceed
  it, 6% at 7 km and none at 12 km, and 3.6% of the cells of 35 dBZ or
  more.

## 6. Parameters

### 6.1 PID classes

```
typedef struct {
  int pid_code;          // NcarParticleId code
  string label;          // e.g. "hail"
  boolean is_weather;
  boolean is_liquid;
  boolean is_ice;
  boolean is_mixed;
  boolean is_graupel;
  boolean is_hail;
} pid_class_t;

paramdef struct pid_class_t {
  p_default = {
    {  1, "cloud",              TRUE,  TRUE,  FALSE, FALSE, FALSE, FALSE },
    {  2, "drizzle",            TRUE,  TRUE,  FALSE, FALSE, FALSE, FALSE },
    {  3, "light_rain",         TRUE,  TRUE,  FALSE, FALSE, FALSE, FALSE },
    {  4, "moderate_rain",      TRUE,  TRUE,  FALSE, FALSE, FALSE, FALSE },
    {  5, "heavy_rain",         TRUE,  TRUE,  FALSE, FALSE, FALSE, FALSE },
    {  6, "hail",               TRUE,  FALSE, FALSE, FALSE, FALSE, TRUE  },
    {  7, "rain_hail_mixture",  TRUE,  FALSE, FALSE, TRUE,  FALSE, TRUE  },
    {  8, "graupel_small_hail", TRUE,  FALSE, FALSE, FALSE, TRUE,  FALSE },
    {  9, "graupel_rain",       TRUE,  FALSE, FALSE, TRUE,  FALSE, FALSE },
    { 10, "dry_snow",           TRUE,  FALSE, TRUE,  FALSE, FALSE, FALSE },
    { 11, "wet_snow",           TRUE,  FALSE, FALSE, TRUE,  FALSE, FALSE },
    { 12, "ice_crystals",       TRUE,  FALSE, TRUE,  FALSE, FALSE, FALSE },
    { 13, "irreg_ice_crystals", TRUE,  FALSE, TRUE,  FALSE, FALSE, FALSE },
    { 14, "supercooled_drops",  TRUE,  TRUE,  FALSE, FALSE, FALSE, FALSE },
    { 15, "flying_insects",     FALSE, FALSE, FALSE, FALSE, FALSE, FALSE },
    ...
    { 20, "misc",               FALSE, FALSE, FALSE, FALSE, FALSE, FALSE }
  };
} pid_classes[];
```

`is_hail` (D9) marked the classes the library groups as HAIL (codes
6, 7, 8), not counted as ice; since S5a code 8 is in its own group,
`is_graupel` (§5.4), and `is_hail` holds codes 6 and 7. Graupel-rain
stays mixed.
The group assignments are a starting point, to be tuned in the
params. Only listed codes get a class column; unlisted codes
count as non-weather. The table is stored in `dp_params` (§4.2), so a
file carries the meaning of its columns.

### 6.2 Other categorical tables

The same pattern for the ECCO echo types (code, label, and
`is_convective`, `is_stratiform`), so new ECCO categories need no code
change.

### 6.3 Option switches

One boolean per property group: `compute_temp_props` (§5.2, §5.3),
`compute_pid_props` (§5.4), `compute_echo_type_props` (§5.5),
`compute_zdr_kdp_columns` (§5.6), `compute_rotation` (§5.8),
`compute_terrain_props` (§5.11) and `store_model_winds` (§5.2), all
added in S2; `compute_lightning` comes with S7, and the
`dp_storm_stats`, `dp_layer_stats` and `dp_histograms` arrays with S6.
As built in S6 (2026-12-26/27): `compute_layer_props` (§5.9; no
`dp_layer_stats` array, the layer columns follow the group switches),
`compute_histograms` with `dp_histograms` (§5.10), and
`compute_storm_stats` with `dp_storm_stats` (§5.6). `compute_rotation`
is in the params, but its properties stay missing until S8.
The switches drive which fields are read (§3.1). All default to off,
so a v5-style params file runs as now. The DP precip flux has no
switch (§5.1); `compute_precip_from_rate` was dropped 2026-12-26.

The switches and the fields they read are stored in `dp_params`, and
left out when all are off, so the file is then as before. On
restart, settings that differ from the day file's start the day's
files again (`StormIdent::_openAndCheck`), as a change in the storm
params does.

## 7. Code structure

App (`apps/titan/src/TitanDP`), new classes:

| Class | Job |
|---|---|
| `DpFields` | registry, read list, grid checks, field data; owned by `InputMdv` (§3.1) |
| `TempGrid` | temperature per cell, column freezing and divergence levels (§3.2) |
| `DpAccumulator` | per-storm and per-layer accumulators, fractions, statistics, histograms; fills the library's `titan_dp::DpProps` members and the extension columns (§5) |
| `DpColumns` | the ZDR and KDP columns, by clumping within the storm (§5.6; added in S6a) |
| `LtgCounter` (S7, not written) | reads strikes per scan, label grid, counts per storm (§5.7) |
| `TrackDpProps` (S8, not written) | motion-dependent entry properties (§5.8) |

`Props::compute` calls `DpAccumulator` per cell in the first pass and at
the end; `Identify` calls `LtgCounter` after all storms of a scan;
`NcStormsOutput` adds the extension columns. `ModelProfile` gains the
remap to the radar grid (§3.2) or hands that to `TempGrid`.
As built: there is no `NcStormsOutput`; `Props` hands each storm's
extension values to `Identify` (`StormRows::gpropsExt`, `layersExt`),
which stores them after `addStorm` (`_storeGpropsExt`,
`_storeLayersExt`; §9.6, §9.9). The model remap of path (c) waits for
S9.

Library (`libs/titan`): §4.2 only.

## 8. Testing

As planned for stage 2 ([TitanDP_plan.md](TitanDP_plan.md) §3), made concrete:

- **Parity** after every step: `run_titandp_parity.sh` (all options
  off) and `compare_tserver.sh`. Also a parity run with all options
  **on**, comparing only the v5 columns: the new code must not change
  them. The v5 parity check stays for as long as D14 holds: it is the
  only check that the v5 columns still agree with Titan. Once the DP
  properties are judged solid, a DP regression check is added beside
  it, not in its place (S11).
- **Independent check** (`apps/titan/src/TitanDP/dpcheck/dpcheck.py`,
  from S3a): a Python script that reads the input volumes (the
  `.mdv.cf.nc` files, through the system libnetcdf with ctypes, so it
  needs only numpy; xarray is not installed) and the storm runs
  (`store_storm_runs = TRUE`), recomputes each new property for every
  storm of a storms file, or a scan range, with numpy written apart
  from the C++, and compares.
  For lightning, a synthetic SPDB strike file with strikes placed in,
  near and between known storms.
- **Unit tests** in `TitanDPTest`: 2-D extension columns, the settings
  check (§4.2), `TempGrid` crossings (inversion, no crossing, missing
  levels), the PID class table, the lightning assignment rules.
- **Run time** on the two test days, options off against on, per
  property group; recorded in the test log. Logged, not pass/fail
  (user, 2026-12-28): the earlier target of about 1.3 x the v5 run
  time with all groups on is dropped as a test criterion, and speed
  optimization waits until the system is more mature. The field reads
  are the expected cost.
- **Plausibility** on the test days: plots (Python) of the new
  properties against time for some long tracks, for the user to judge
  before anything is promoted.

**Data still needed** (the KFTG volumes regenerated with the fixed
ECCO heights, D8, are done: the default parity window on 2026-12-27,
both full test days, 2015-06-25 and 26, on 2026-12-28, with the
two-day parity exact on them, `1c42b148c`; the v5 baseline was
unchanged by them, `c717c954b`): lightning for 2015-06-25/26
around KFTG (source deferred, D10); a supercell case with rotation (KFTG data with dealiased
velocity, or another radar); an MRMS case for path (c).

## 9. Steps

Each step ends with a build, the tests above passing, a commit, and a
test log entry. Parity is run after each. The order is decided as we
go (D11); S1 comes first, since the rest store into it.

| Step | Content | Depends on |
|---|---|---|
| S1 | Library: 2-D and layer extension columns, `dp_params` group, per-file settings check, PrintTitanDP; unit tests (§4.2). **Done** 2026-12-23 (§9.1) | D1, D2 |
| S2 | App: `DpFields` registry and read on demand; `DpAccumulator` skeleton in `Props`; option switches; run-time baseline. **Done** 2026-12-23, S2b 2026-12-26; the run time with options on is logged, not pass/fail (§9.2) | S1 |
| S3 | `TempGrid` (input volume source); freezing level, -20 C and divergence heights; temperature fractions and volumes; stored model winds and shear (§5.2, §5.3). **Done**: S3a 2026-12-26 (§9.4), S3b 2026-12-26 (§9.6) | S2, D3, D5 |
| S4 | Precip flux from rate fields (§5.1); terrain and data-quality props (§5.11). **Done** 2026-12-26 (§9.5) | S2 |
| S5 | PID class table, PID class and group fractions, derived PID props; echo type fractions and convectivity stats (§5.4, §5.5). **Done**: S5a 2026-12-26 (§9.7), S5b 2026-12-27 (§9.12) | S2, S3 |
| S6 | Generic (field x statistic) columns with regions; ZDR/KDP columns; layer stats; fixed-bin histograms (§5.6, §5.9, §5.10). **Done**: S6a, S6b, S6c 2026-12-26, S6d 2026-12-27 (§9.8 to §9.11); layer dominant PID 2026-12-30 (§9.9) | S3 |
| S7 | Lightning (§5.7), after the lightning design review (TBD in §5.7). **Deferred** (user, 2026-12-27) | S2, lightning data |
| S8 | Rotation: LLSD `AzShear` added to RadxCartDP, then its storm and layer stats in TitanDP; meso depth; deviant motion, Bunkers and SRH in the tracks (§5.8); the Cartesian fallback only if needed. **Deferred** (user, 2026-12-27) | S3 |
| S9 | Path (c): `TempGrid` from `model_data_url`, `precip_rate_url`, in-app ECCO; an MRMS test case (§3.3). **Deferred** (user, 2026-12-27) | S3-S5 |
| S10 | Review on the test days with the user; promote useful extension columns to compiled fields. **Next**, after L7 (in progress from 2026-12-29) and L8 | S5, S6, and the Lucid TITAN display ([TitanDP_plan.md](TitanDP_plan.md) §4.8, L7, L8); S7 deferred |
| S11 | DP regression baseline and check, beside the v5 parity check (§9.3) | S10, regenerated KFTG volumes (done 2026-12-28) |

**Order** (D11; user, 2026-12-26): S2b (the header-read fix), then the
properties that are not dual-pol: S3a (temperature levels, fractions
and volumes), S4 (`dp_precip_flux` and the terrain and data-quality
properties), S3b (stored model winds; the 0-6 km shear after the
low-level wind TBD of §5.2), then S5b (echo type and convectivity,
after the KFTG volumes are regenerated, D8). The dual-pol groups
follow (PID in S5, S6); S7 waits for lightning data, S8 for `AzShear`
in RadxCartDP.

### 9.1 S1, done 2026-12-23

The data model in `libs/titan` (`titan_dp`):

- **`DpProps`** (`Rows.hh`), embedded in `GpropsRow` as `dp`, written
  with the prefix `dp_`: the compiled properties of §5 (precip from a
  rate field; temperature levels, fractions and volumes; ZDR and KDP
  columns; model environment; rotation; terrain and data quality;
  lightning; `temp_source`). Members start missing (`kMissingFloat`,
  `kMissingInt32`), not zero. `GpropsRow` grows from 568 to 736 bytes.
- **2-D extension columns** (`ExtColumns.hh`): `addColumn2D(name,
  width, dimName)`, `value(icol, irow, k)`. In the file, a variable
  (row, dim), with the dimension defined in the storms group, so the
  gprops and layers tables and `dp_params` share it. The tolerant
  reader loads unknown 2-D variables as 2-D columns.
- **Layer extension columns** (`Dataset`): a schema of columns in the
  `Dataset` and a set per scan in `ScanDetails`, following the detail
  window; `addLayersExtColumn()`, `addLayersExtColumn2D()`,
  `layerExtValue(icol, stormIndex, ilayer, k)`.
- **`DpParams`** (`DpParams.hh`): named int, double and string scalars
  and 1-D arrays, held in the `Dataset` and stored in
  `storms/dp_params`.
- **Settings check** (`StormsFileWriter`): an append to a file whose
  stored settings differ is refused, naming the difference, unless it
  starts from the file's first scan, when the file is made again.
- `PrintTitanDP` prints the settings, 2-D columns and layer columns;
  `TitanDPToV5` serves `dp_ltg_count` as v5's `ltg_count`.
- Tests: T9 and T10 (`TitanDP_tests.md`), and the synthetic day
  extended; all pass.

For the app (S2): a refused append must not leave the app retrying
every scan with growing memory; treat it as an unreadable day file is
treated now (NetCDF output off for the day, with an error), and say
how to recover.

Done in S2: a refused append is fatal (§9.2).

Separately, not blocking: the RadxCartDP terrain crash (§2.2) and
the `MdvMergeDP` plan (§3.4). The ECCO height fix is done (D8).

### 9.2 S2, code in 2026-12-23; run time logged

In the app (`apps/titan/src/TitanDP`):

- **Params:** `input_fields` (role, name, required; renamed
  `ancillary_input_fields` 2026-12-26, with the velocity added, §3.1)
  replaces the four reserved field-name params; the switches of §6.3 in a new
  section, ENHANCED STORM PROPERTIES, all off by default. Each
  switch's help says the properties are not computed yet.
- **`DpFields`** (owned by `InputMdv`): the needed roles from the
  switches; per scan, a header read to find which needed fields the
  volume holds, only those added to the read, then a grid check
  against `DBZ` after the vertical remap; field data with its own
  missing and bad values; one warning per field per run.
- **`DpAccumulator`** (in `Props`): `initStorm`, `addInterval` per
  run of cells in the first pass, `finish` into `GpropsRow::dp`. The
  skeleton visits every needed field at every storm cell and counts
  the valid values (printed per storm at `DEBUG_EXTRA`); the `dp_`
  members stay missing.
- **Settings:** the switches and fields read go in `dp_params`, empty
  when all are off. On restart, settings that differ from the file's
  start the day again (`StormIdent::_openAndCheck`).
- **Refused append:** the library's writer now says when an append was
  refused for its settings (`lastFailureWasSettings()`). `Identify`
  makes that fatal, so the app does not keep retrying with growing
  memory; the realtime loop starts again, and the restart check above
  starts the day's files again with the current settings.
- **Tests:** `parity/TitanDP.dp_all_on` and `TITANDP_PARITY_EXTRA` in
  `run_titandp_parity.sh`, for the parity run with every group on.

Results (test log, 2026-12-23): options off, parity exact on both
days and `compare_tserver.sh` OK; 616 s for the two days. With every
group on, the run was stopped at about 9.6 s per scan against 1.1 s,
so about 8.5 times, far over the 1.3 target then set (§8; dropped as
a test criterion 2026-12-28).

**Next** (done in S2b, below): find the cost before S3. Suspect first the per-scan header
read (`readAllHeaders()` on CF NetCDF may decode the whole file); if
so, read the field list another way, or try the read and fall back
only when it fails. Then measure each field group's read cost, and
rerun the options-on parity, which has no result yet.

**S2b, 2026-12-26** (test log): the header read cost about 1.3 s per
scan; it is now done only after a failed read, with the last check's
result reused for an hour of data time. The parity run is back to
about 1.2 s per scan. The options-on parity is exact. Each
extra field costs about 0.7 to 1.1 s per scan to decode, so all groups
on is about 7.7 times the parity run; options for the field reads are
in §3.1 (Run time).

**Performance, later** (user, 2026-12-26): once a storm's geometry is
known, the per-storm property computation should thread well, if the
code it calls is thread safe; threading the reads may not be worth it.
The larger cost in the chain is probably RadxCartDP's NetCDF
compression as it writes the volumes, so TitanDP's reads may be minor
beside it. Timing tests are deferred.

**Threading review, 2026-12-31**
([TitanDP_threading_review.md](TitanDP_threading_review.md)): stack
sampling of the release build puts about 95% of the run time in the
input read and no measurable time in the storm properties, so
per-storm threading would save under 2%. The review ranks what would
pay off instead.

### 9.3 S11, the DP regression check (planned)

The v5 parity check covers only the v5 columns. Once the DP properties
are judged solid, a second check guards everything else: the `dp_`
columns, the extension columns (gprops and layers) and `dp_params`.
Both run after every change from then on.

- **Baseline:** a frozen TitanDP run, made after the S10 review, when
  the user is satisfied with the properties. Before that the
  properties change on purpose, so a baseline would only get in the
  way; the independent check (`dpcheck`, §8) verifies them meanwhile.
- **Inputs:** on the KFTG volumes regenerated with the ECCO height fix
  (D8). The baseline records the input data version and the commit it
  was made with.
- **Coverage:** every option on (`TitanDP.dp_all_on`), over both test
  days with the daily restart, as the parity run; later a case for
  path (c) once MRMS data is at hand.
- **Comparison:** simpler than `compare_titan_titandp.py`, since both
  sides are TitanDP files: scans, storms and track numbers must match
  exactly, so every variable in both files is compared, with the same
  float tolerances (D5 of the implementation plan), and a variable on
  one side only is reported.
- **Rebaselining:** a deliberate, logged step, with its reason in the
  test log, when a property's definition changes on purpose, so a
  regression is never taken as the new reference by accident.

### 9.4 S3a, done 2026-12-26

The temperature properties (`compute_temp_props`, §5.2, §5.3), from
the 3-D temperature in the input volume:

- **`TempGrid`** (app, owned by `InputMdv`, computed once per scan
  after the read): per grid column, the highest crossings of 0 C,
  -20 C and `divergence_level_temp_c`, with their states (§3.2).
  About 0.3 s per scan on the KFTG grid (debug build).
- **`DpAccumulator`**: the storm's projected-area columns (a flag per
  column, cleared through the list of those set) and the volume in
  each region, weighted by `ClumpProps::dVolAtCentroid` as v5 weights
  the storm volume. `finish()` takes the gprops row, for the heights
  relative to `top`, `base` and `ht_of_dbz_max`. The S2 skeleton's
  valid-value counts now run only at `DEBUG_EXTRA`.
- **Param** `divergence_level_temp_c` (default -25 C), stored in
  `dp_params`. `temp_source` is 1 (input volume) with temperature,
  0 when the group is on and the scan has none.
- **Checks** (test log): parity window exact with the group on;
  `dpcheck.py` agrees for all 315 storms (max differences 5e-7 km,
  3e-8 in the fractions); with `divergence_level_temp_c` -80 C and
  +40 C, the above-grid and below-grid states, parity and `dpcheck`
  agree too. Columns with missing temperature levels are not in the
  test data, so that path is checked only by reading the code.

Not in S3a: the other temperature sources (model data, column
profile, standard atmosphere; S9), `rh_mean_mid`, and the model winds
(S3b).

### 9.5 S4, done 2026-12-26

`dp_precip_flux` (§5.1) and the terrain and data-quality properties
(`compute_terrain_props`, §5.11):

- **`DpFields`**: each field's `Data` carries a scale to the role's
  units: km for `FIELD_TERRAIN_HT` and `FIELD_BEAM_HT` (from m or km),
  and the precip rates must be in mm/hr; a field with other units is
  treated as missing, with one warning. `dpPrecipFluxRole()` is now
  public, for `DpAccumulator`.
- **`DpAccumulator`**: the projected-area columns are now collected
  whenever a property needs them (temperature, terrain, or the precip
  source present). The coverage and blocked volumes are summed cell by
  cell; `finish()` computes the per-column properties from the column
  list: `_finishPrecip` (with `_columnRate` for the 2-D QPE or the 3-D
  rate's plane) and `_finishTerrain`. Each property is missing when
  its field is not in the scan.
- **Params**: `blockage_extinction_threshold` (default 0.5), stored in
  `dp_params`; with the 3-D rate source, `precip_min_ht` and
  `precip_max_ht` are stored there too, since the v5 storm params
  hold only `precip_computation_mode` and `precip_plane_ht`. The
  `FIELD_TERRAIN_HT` help no longer says km.
- **`dpcheck.py`**: restructured around one pass over the scans
  (`iter_scans`) with a class per group; the precip and terrain checks
  added. A packed field's value nearest 0 decodes in numpy to a little
  above 0 (5.9e-6 mm/hr for `QPE_HYBRID`) and in TitanDP to 0, which
  shifts a small storm's flux by a few parts in 10000; `dpcheck` takes
  a rate within half a packing step of 0 as 0.
- **Checks** (test log): parity exact with every group on (2-D QPE
  source) and with the 3-D rate source; `dpcheck` OK for all 315
  storms in both, and with the 3-D rate on a specified plane (3 km)
  and the lowest available rate in 2.5 to 5 km.

Not in S4: `precip_flux` (v5) is unchanged; the precip and terrain
properties per layer or per region come with the generic columns (S6).

### 9.6 S3b, done 2026-12-26

The stored model winds (`store_model_winds`, §5.2), from the model U
and V in the input volume:

- **`DpAccumulator::finishWinds`**, called by `Props` after the v5
  properties are loaded, since it needs the projected-area centroid:
  in the grid column nearest it, `model_u_mean` and `model_v_mean`
  over the steering layer, by the rule tracking uses
  (`ModelProfile::getLayerMeanWind`); `shear_0_6km_u` and
  `shear_0_6km_v`, 0-6 km above the terrain as nearly as the grid
  allows (`kShearDepthKm`; user, 2026-12-26, §5.2), with the terrain
  height of the column and the base of the layer
  (`model_wind_terrain_ht`, `shear_base_ht`, new `DpProps` members;
  `GpropsRow` is now 744 bytes); and the U and V profiles at every
  grid level. The terrain is read for the winds when
  `FIELD_TERRAIN_HT` is listed; without it the shear falls back to
  the lowest valid wind. (The first S3b commit used the lowest valid
  wind always; the terrain rule followed the same day.)
- **Extension values**: `StormRows::gpropsExt` carries a storm's
  extension column values from `Props` to `Identify`, which stores
  them once `addStorm` has made the row (`_storeGpropsExt`), creating
  each column at its first use. The first gprops extension columns
  the app writes: `model_u_profile`, `model_v_profile` (n_storms,
  n_grid_levels).
- **`dp_params`**: `model_winds_min_altitude_km`,
  `model_winds_max_altitude_km` and `shear_layer_depth_km`.
- **Checks** (test log): parity exact with the winds only and with
  every group on; `dpcheck` (winds check added) OK for all 315
  storms; `PrintTitanDP` reads the profile columns back.

Not in S3b: the true 0-6 km AGL shear (the low-level winds, §5.2),
and winds from `model_data_url` (S9). The restart scenarios were not
run with the winds on; the reading of 2-D extension columns on
restart is covered by the library tests (T9, T10).

### 9.7 S5a, done 2026-12-26

The PID properties (`compute_pid_props`, §5.4), from `FIELD_PID`; S5b
(echo type and convectivity) waits for the regenerated volumes (done
2026-12-27, §9.12).

- **Params**: `pid_classes` (§6.1), with the new `is_graupel` flag;
  graupel and small hail (code 8) is its own group (§5.4; to be
  checked with more results). `divergence_level_temp_c` is stored
  with the PID group too, for the charging region.
- **Library**: `DpProps` gains `pid_weather_frac`,
  `pid_nonweather_frac`, `pid_missing_frac` and the five group
  fractions (`GpropsRow` 776 bytes).
- **`DpFields`**: the weather classes' codes, labels and group flags
  in `dp_params`. **`InputMdv`**: the `TempGrid` is computed for the
  PID group too.
- **`DpAccumulator`**: a code-to-class lookup from the params
  (`_setPidClasses`); per cell, the volume in each weather class, with
  another code and with no PID, the graupel and hail volume in the
  charging region, and the highest hail level (`_addPid`);
  `_finishPid` sets the fractions and adds the extension columns
  `pid_vol_frac` (n_pid_classes), `graupel_hail_vol_mixed_phase` and
  `hail_top_ht`. `finish()` now takes the extension values too.
- **Checks** (test log): parity exact with the PID group only and
  with every group on; `dpcheck` (PID check added) OK for all 315
  storms; `PrintTitanDP` reads the columns and class table back.

Not in S5a: the class fractions above and below the freezing level,
and the per-layer PID fractions (S6).

### 9.8 S6a, done 2026-12-26

S6 is split: S6a the ZDR and KDP columns, then the generic (field x
statistic) columns, the layer properties (with the per-layer PID
fractions) and the fixed-bin histograms. The columns come first, as
they were the user's next interest.

- **Params**: `zdr_column` and `kdp_column` (§5.6), stored in
  `dp_params`; the `compute_zdr_kdp_columns` help rewritten.
- **Library**: `DpProps` column members as in §5.6: `zdr_col_depth`,
  `zdr_col_max` added, `zdr_col_exists` replaced by `zdr_col_n`; the
  same for KDP (`GpropsRow` 792 bytes).
- **`DpColumns`** (new): per storm and field, the work grid (the
  storm's x/y box over its levels) holds the candidate values, is
  clumped with `ClumpingMgr::performClumping`, and the largest clump
  gives the properties. Called from `DpAccumulator::finish`, which is
  no longer const (the work grid is reused).
- **`DpFields`**: `Data.offset`, so that the model temperature is in C
  cell by cell (K converted); `TempGrid` now uses it, in place of its
  own Kelvin check. **`InputMdv`**: the `TempGrid` is computed for the
  columns too, for the depth.
- **Checks** (test log): see there.

### 9.9 S6b, done 2026-12-26

The per-layer properties (`compute_layer_props`, §5.9), as extension
columns of the layers table.

- **Params**: `compute_layer_props`, stored in `dp_params`.
- **`DpAccumulator`**: per-layer counts and sums (`LayerSums`, indexed
  by plane from the lowest valid layer), kept in `_addLayer` and, for
  PID, in `_addPid`; `finishLayers(baseLayer, topLayer, layersExt)`
  makes one value per storm layer for each column of the groups that
  are on.
- **`Props`**: `StormRows::layersExt`, filled after the first pass,
  for the same layers as `rows.layers`. **`Identify`**:
  `_storeLayersExt` adds the columns to the `Dataset` schema and
  stores the values after `addStorm`.
- **Library**: no change; the layer extension columns of S1 (§9.1)
  are used for the first time by the app.
- **Checks** (test log): see there.

**Dominant PID per layer, 2026-12-30** (`051f3e671`; user, for
time-height plots in Lucid): with `compute_layer_props` and
`compute_pid_props`, the layer columns `pid_dominant`,
`pid_dominant_frac` and `pid_dominant_group` (§5.9).
`DpAccumulator` counts the cells of each weather class per layer in
`_addPid` (`_layerPidClass`, layers x classes), and `finishLayers`
picks the class and the group with the most cells, ties to the first.
`DpFields::_loadPidClasses` stores the group table
(`pid_group_code`, `pid_group_label`, dimension `n_pid_groups`) beside
the class table. Checked on a synthetic volume (TitanDP,
`PrintTitanDP`, Lucid offscreen), and by `dpcheck`'s `LayerCheck`
on the 26 Jun project output (2026-12-31, all OK).

### 9.10 S6c, done 2026-12-26

The fixed-bin histograms (`compute_histograms`, §5.10), as 2-D gprops
extension columns.

- **Params**: `compute_histograms`, `dp_histograms`.
- **`DpFields`**: the checked list of histograms (`histograms()`, a
  bad entry or a repeated field left out with a warning), their fields
  added to the needed roles, and their bins in `dp_params`.
- **`DpAccumulator`**: per storm, the volume in each bin and with no
  value (`_addHist`); `_finishHist` adds the columns.
- **Checks** (test log): see there. `dpcheck` bins the values as
  float32, and sets a packed value within 0.05 of a packing step of 0
  to 0, as Mdvx unpacks it: without that, a packed code that decodes
  to -1e-5 fell in the bin below 0. Since the two-day run of
  2026-12-28 (`1c42b148c`), it also allows a value within 1e-5 of an
  inner bin edge in either bin: Mdvx rounds a few KDP cells at +-0.5
  into the other bin.

### 9.11 S6d, done 2026-12-27

The field statistics (`compute_storm_stats`, §5.6), the last part of
S6, as 1-D gprops extension columns.

- **Params**: `compute_storm_stats`, `dp_storm_stats`.
- **`DpFields`**: the checked list (`stormStats()`): the statistics
  parsed from each entry's string (any case, spaces ignored), an
  unknown statistic or a repeated column left out with a warning; the
  fields, and the temperature for a region other than `ALL`, added to
  the needed roles; one `dp_params` entry per column.
- **`InputMdv`**: the `TempGrid` is computed for the statistics too.
- **`DpAccumulator`**: per storm and entry, each valid value in the
  region with its cell volume (`_addStats`); `_finishStats` sorts
  them and computes each statistic.
- **Checks** (test log): see there.

### 9.12 S5b, done 2026-12-27

The echo type properties (`compute_echo_type_props`, §5.5), from
`FIELD_ECHO_TYPE_3D` in the regenerated KFTG volumes, as extension
columns; with the echo type regions for the statistics (§5.6) and the
echo type layer columns (§5.9).

- **Params**: `echo_types` (§6.2); `REGION_CONVECTIVE` and
  `REGION_STRATIFORM` in `dp_storm_stats`. The ENHANCED STORM
  PROPERTIES header no longer says that most groups are not computed.
- **`DpFields`**: the checked type table (`echoTypes()`), a bad or
  repeated code left out with a warning, built once and used by both
  the accumulator and `dp_params` (`echo_type_code`, `_label`,
  `_is_convective`, `_is_stratiform`), so the columns and the table
  agree; the echo type added to the needed roles for the group and for
  a statistic over an echo type region; the convectivity no longer
  needed by the group.
- **`DpAccumulator`**: a 256-entry code-to-type lookup;
  `_addEcho` sums the volume per type and with no type, the layer
  counts, and the largest code per grid column; `_finishEcho` adds the
  columns; `_addStats` selects the cells of the echo type regions;
  `finishLayers` adds the layer fractions.
- **Checks** (test log): see there.

## 10. Decisions (user, 2026-12-23)

- **D1. Compiled or extension columns:** as recommended. The
  fixed-definition properties are compiled from the start, in an
  embedded `DpProps` struct; the param-driven ones are extension
  columns (§4.1).
- **D2. Prefix:** `dp_` on the compiled DP columns, for now, to see
  how it looks; it can be dropped later (§4.3). `TitanDPToV5` maps
  `dp_ltg_count` to v5's `ltg_count`.
- **D3. Divergence level temperature:** -25 C, and the ConvStrat and
  Ecco code default set to -25 C (done, §2.2).
- **D4. Weighting:** volume only. Mass weighting needs a mass
  estimate, which is not well understood; volume is.
- **D5. Freezing level:** the **highest** crossing (revised on review,
  2026-12-23; first the lowest), so the temperature regions can be
  defined by height and agree with the stored levels (§3.2, §5.3);
  averaged over the storm's projected area (§5.2).
- **Precip flux from a rate field** (QPE): over the projected area
  (§5.1).
- **D6. Rotation:** azimuthal shear computed in RadxCartDP, as the
  primary source; it has to be added there (§5.8).
- **D7. Wind profile per storm:** U and V at every grid level; decide
  later if that takes too much space (§5.2). File size is not a worry:
  Titan output is a compact summary of the gridded data.
- **D8. ECCO height bug:** fixed (§2.2). The user regenerates the KFTG
  volumes offline.
- **D9. PID groups:** an `is_hail` flag added, for clarity (§6.1).
- **D10. Lightning data:** deferred; the lightning design is reviewed
  before S7 (§5.7).
- **D11. Order:** decided step by step as we go.

From the review of the plan, 2026-12-23:

- **D12. PID fractions:** class and group fractions are both of the
  whole storm volume, within the outer threshold (§5.4). Extended
  2026-12-26: every storm fraction is of the total storm volume, and
  every per-layer fraction of the storm volume in that layer (§5,
  Volume weighting); `pid_weather_frac` is added.
- **D13. Velocity on multi-radar input:** with no single radar
  location, `FIELD_VELOCITY` is not listed (formerly `vel_available`
  FALSE), and rotation comes from
  `AzShear` (§3.4, §5.8).
- **D14. Parity:** no stage 2 change alters a v5 column. The hail
  metrics keep the centroid column; anything better goes in new
  columns (§5.2).
- Low-level winds and the mean wind for deviant motion are open
  (TBD, §5.2, §5.8).
