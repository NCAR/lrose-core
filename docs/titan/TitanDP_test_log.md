# TitanDP test log

A dated record of the checks run during TitanDP development: what was
run, on which commit, and the result. It is for checks that are not
(yet) a script in the repo, and for the results of each script run
that a change depended on. How to run the repeatable tests is in
[TitanDP_tests.md](TitanDP_tests.md); milestone status is in
[TitanDP_implementation_plan.md](TitanDP_implementation_plan.md).

Entries are newest first. Each gives the date, the commit the check
was run on (or "before" a commit, when it checked the change that
commit holds), what was run, and the result. The log starts at M10;
earlier results are in the plan (M0 to M9) and the tests doc.

Conventions: "debug build" is `build/debug`. "Test days" are the KFTG
days 2015-06-25 and 2015-06-26 (plan D6). Until 2026-12-26, "parity
run" was `run_titandp_parity.sh` over the test days with
`PARITY_AUTO_RESTART=1`, against the v5 baseline in
`~/data/TitanDP/titan/v5_days`; that is now the "two-day parity run".
From 2026-12-26, "parity run" is the script's default: 2015-06-25
22:00 to 2015-06-26 02:00 with no restart, against
`~/data/TitanDP/titan/v5_window` (tests doc section 8). Scratch output was in the session
scratchpad and is not kept.

---

## 2026-12-31: dpcheck of the dominant PID layer columns (before the commit)

`dpcheck.py`'s `LayerCheck` now recomputes `pid_dominant` (the
weather class with the most cells in the layer, ties to the first in
`pid_class_code`), `pid_dominant_frac` and `pid_dominant_group` (the
group with the most cells, ties to the first of liquid, ice, mixed,
graupel, hail, numbered 1 to 5), all missing with no weather cells;
only when the storms file has the columns.

- **Run** on the project output from commit 051f3e671,
  `~/data/TitanDP/titanDP/kftg/storms/20150626.titandp.storms.nc`,
  against `~/data/TitanDP/mdv/radarCart/kftg`: 327 scans, 967
  storms, 12799 layers, about 44 minutes.
- **Result**: `dpcheck: OK`, all 97 columns. `pid_dominant` and
  `pid_dominant_group` match exactly (max diff 0, the missing layers
  included); `pid_dominant_frac` max diff 3e-8.

---

## 2026-12-30: dominant PID class and group per layer (commit 051f3e671)

The layer columns `pid_dominant`, `pid_dominant_frac` and
`pid_dominant_group` (with `compute_layer_props` and
`compute_pid_props`; groups 1 liquid, 2 ice, 3 mixed, 4 graupel, 5
hail), and the `pid_group_code`/`pid_group_label` table in
`dp_params`.

- **Synthetic volume** (before the commit): a 60 x 60 x 12 grid,
  through TitanDP, `PrintTitanDP` and Lucid offscreen. The dominant
  class, its fraction and the group matched the expected values in
  all 10 layers.
- **Project run**, both test days: `run_TitanDP.kftg`
  (`lrose-titan/projects/TitanDP`, `params/TitanDP.kftg`, every
  enhanced property group on) to `~/data/TitanDP/titanDP/kftg/storms`,
  about 40 min, exit 0. The only warning was that `AzShear` was not
  read (expected: RadxCartDP does not produce it). The tracks files
  are the same size as before the change (357912 and 384685 bytes);
  both storms files have the new columns and the group table.
- **Results, 26 Jun**: 12799 layers, 905 with `pid_dominant` missing
  (no weather class). `moderate_rain` is dominant below about 4.5 km;
  above 5 km, `graupel_small_hail` is dominant in 70-85% of the
  layers and `dry_snow` in the rest. Hail is never dominant.
- Checked by `dpcheck.py` on 2026-12-31 (entry above). The Lucid
  family rule not yet seen on a track with mergers.

---

## 2026-12-28: two-day parity on the regenerated volumes (commit c4a6b4a0f)

The KFTG volumes for both test days (543: 228 on the 25th, 315 on the
26th) were regenerated with
`lrose-titan/projects/TitanDP/scripts/run_RadxCartDP.kftg`, as 4
RadxCartDP processes of 12 h each. An earlier attempt with 12
processes ran the machine (62 GB RAM, 59 GB swap) out of memory: each
process peaks at about 11 GB. Four peaked at about 44 GB together, with
no swapping, and took 2 h 20 min. Then, with the debug build (up to
date with c4a6b4a0f), all with `PARITY_AUTO_RESTART=1` from 25 Jun
00:00 to 27 Jun 00:00:

- **New two-day v5 baseline**: `run_v5_baseline.sh` to
  `titan/v5_days`, 647 s. Against the 2026-12-19 baseline it differs
  only in file times, except that the 26th has one more scan
  (23:57:22, no storms; 327 scans, was 326). That volume was not among
  the old volumes. The 25th's `.sd5` and `.td5` files are identical
  byte for byte.
- **Two-day parity run**, to `titandp/parity_days`: exact on both
  days. The 25th: 228 scans, 595 storms, 167 simple and 99 complex
  tracks, 1,339,631 values. The 26th: 327 scans, 967 storms, 341
  simple and 131 complex tracks, 3,077,429 values. No value differed,
  even within the tolerance; the print diffs showed only the expected
  differences (421,248 and 911,363 lines). 619 s, while the dp_all_on
  run below ran at the same time.
- **With `TitanDP.dp_all_on`**, to `titandp/parity_days_dp_on`: exact,
  the same counts, 4906 s.
- **`dpcheck.py`** on the dp_all_on storms files: 93 of 94 columns OK
  on each day; `kdp_hist_vol` failed in 12 bins on the 25th and 6 on
  the 26th, by up to 0.0053. Each failing storm held one KDP cell
  within about 1e-6 of the bin edge at +-0.5 (0.49999936, 0.49999372,
  -0.50000016 as dpcheck unpacks them), which TitanDP put in the other
  bin: 6 storms on the 25th and 3 on the 26th, two bins each. dpcheck
  already snaps values near 0 as Mdvx does, but Mdvx's unpacking of
  the packed KDP rounds differently near other edges too. Unpacking in
  float32 in dpcheck did not reproduce it, and Mdvx's gridded read
  path was not traced. The window case has no such cell. dpcheck now
  allows a cell within 1e-5 of an inner bin edge in either bin (the
  tolerance of the two bins widened by one cell each). Rerun with
  that: OK on both days, all 94 columns.

---

## 2026-12-27: storm properties S5b, echo type (before the commit)

`compute_echo_type_props` (storm properties plan §5.5, §9.12), with
the `CONVECTIVE` and `STRATIFORM` statistics regions and the echo type
layer columns. Debug build, default parity window, on the KFTG volumes
regenerated on 2026-12-27 (with `EchoType3D`, `EchoType2D`).

- **New v5 baseline**: `run_v5_baseline.sh` on the regenerated
  volumes, to `titan/v5_window_new` (the old baseline left in place).
  It turned out identical to `v5_window` apart from the file times
  (the `.sd5` and `.td5` files byte for byte): v5 Titan reads only the
  reflectivity, which the regeneration did not change. It was deleted,
  and `v5_window` stays the baseline.
  Plain TitanDP parity against it: exact, 45 scans, 315 storms, 98
  simple and 36 complex tracks, 1,431,512 values, 53 s. With
  `TitanDP.dp_all_on`: exact, 401 s; `dpcheck` OK for every group.
  Against the S6d run on the old volumes, 291 of 312 storms-file
  variables are identical: only the PID columns (253 of 4410 class
  fractions moved, by up to 0.01) and the hybrid rate built on PID
  (155 storms; median change 0.01%, at most 24%) differ.
- **Parity scripts**: called through the `~/apps` symlink, they found
  the build tree at `/home/build/debug`. They now resolve their
  physical path (`pwd -P`); committed before S5b.
- **Build**: 0 errors. `TitanDPTest`: 11 tests, 306 checks, OK (no
  library change).
- **Parity, echo type only**, with the layers and a statistics table
  over the echo type regions (ZDR mean, max, P90 and KDP mean, P90
  convective; ZDR mean stratiform; convectivity mean, max over all and
  mean stratiform), and `echo_types` with code 34 listed twice:
  exact, 122 s. The repeated code was warned about once and left out
  (10 types).
- **Parity, `TitanDP.dp_all_on`** (the echo type group was already on
  in it; now with its columns): exact, 382 s.
- **`dpcheck.py`** (echo check added; the layer and statistics checks
  extended; the type table from `dp_params`) on both: OK. The
  fractions agree within 3e-8.
- **Results**: the storms are almost all convective. Convective
  volume fraction median 0.995 (0.88 of the total volume, weighting by
  storm volume), area fraction median 1.0, lowest 0.43; 75 storms
  wholly convective. `convective_deep` holds 0.91 of the volume on
  average, `convective_mid` 0.04, `mixed` 0.03 (in 235 storms),
  `convective_shallow` 0.02; stratiform cells are in 40 storms, at
  most a few percent; `stratiform`, `convective` and
  `convective_elevated` (15, 35, 32) do not occur. No storm cell is
  without an echo type. Medians: `zdr_mean_conv` 0.58 dB,
  `kdp_p90_conv` 0.48 deg/km, `convectivity_mean` 0.68;
  `zdr_mean_strat` 0.37 dB and `convectivity_mean_strat` 0.39 in the
  40 storms with stratiform cells (missing in the other 275).

---

## 2026-12-26: storm properties S6d, field statistics (before the commit)

`compute_storm_stats` (storm properties plan §5.6, §9.11). Debug
build, default parity window.

- **Build**: 0 errors. `TitanDPTest`: 11 tests, 306 checks, OK (no
  library change).
- **Parity, statistics only**, with a fuller table than the default
  (ZDR all seven statistics over `ALL`; ZDR mean, max, P90 above the
  freezing level; KDP all seven below it; RHOHV min, mean, P10 and a
  bad name `FOO`; convectivity mean, SD, P50 in the mixed-phase layer;
  a repeated `zdr_mean`): exact, 186 s. The bad statistic and the
  repeated column were each warned about once and left out: 23
  columns.
- **Parity, `TitanDP.dp_all_on`** (now with `compute_storm_stats`, the
  default table, 10 columns): exact, 382 s.
- **`dpcheck.py`** (statistics check added; `NcFile.read_strings` for
  the string arrays in `dp_params`) on both: OK. The first run failed
  on the KDP min, max and percentiles by up to 6e-6 (5.6e-5 near 0):
  numpy and Mdvx unpack a packed value a few parts in a million apart,
  and Mdvx sets a value near 0 to 0. The check now applies the zero
  snap and compares the value statistics to 1% of the packing step
  (a different cell would differ by a whole step); means and SDs
  within 4e-6.
- **Results** (medians over the storms): `zdr_mean` 0.57 dB, `zdr_p90`
  1.57, `zdr_max` 3.96; `zdr_mean_above_frz` 0.22, `zdr_p90_above_frz`
  0.53; `kdp_p90_below_frz` 0.69 deg/km; `rhohv_mean` 0.988. The
  above-freezing statistics are missing for 5 storms wholly below the
  freezing level, the below-freezing ones for 6 wholly above it.

---

## 2026-12-26: storm properties S6c, fixed-bin histograms (before the commit)

`compute_histograms` (storm properties plan §5.10, §9.10), with the
default `dp_histograms` table (ZDR, KDP, TEMP, convectivity). Debug
build, default parity window.

- **Build**: 0 errors. `TitanDPTest`: 11 tests, 306 checks, OK (no
  library change).
- **Parity, histograms only** (`ZDR`, `KDP`, `TEMP`,
  `Convectivity3D`): exact, 164 s.
- **Parity, `TitanDP.dp_all_on`** (now with `compute_histograms`):
  exact, 380 s.
- **`dpcheck.py`** (histogram check added) on both: OK; bins and
  missing fractions within 3e-8. The first run failed in 42 ZDR and
  10 KDP bins (the bin just below 0): Mdvx sets an unpacked value
  within 0.05 of a packing step of 0 to 0, and one packed code of each
  field decodes to about -1e-5. dpcheck now does the same.
- **Results**: the bins and the missing fraction add to 1 for every
  storm (within 4e-8). Over all storms, volume-weighted, the end bins
  hold under 1% (convectivity's last bin, 0.9 to 1, 5%); ZDR peaks in
  0 to 0.5 dB (0.48), KDP in 0 to 0.25 deg/km (0.43), convectivity in
  0.6 to 0.7 (0.29). The temperature histogram alternates from bin to
  bin, a sampling effect of the 0.5 km levels against 5 C bins.

---

## 2026-12-26: storm properties S6b, per-layer properties (before the commit)

`compute_layer_props` (storm properties plan §5.9, §9.9): layer
extension columns for the temperature, PID and column groups. Debug
build, default parity window.

- **Build**: 0 errors. `TitanDPTest`: 11 tests, 306 checks, OK (no
  library change).
- **Parity, layers** (`compute_temp_props`, `compute_pid_props`,
  `compute_zdr_kdp_columns` and `compute_layer_props`; `PID`, `ZDR`,
  `KDP`, `TEMP`): exact, 172 s.
- **Parity, `TitanDP.dp_all_on`** (now with `compute_layer_props`):
  exact, 382 s.
- **`dpcheck.py`** (layer check added) on both: OK; every storm's
  `n_layers` is its levels from the lowest to the highest cell; 5701
  layers, fractions within 3e-8, `temp_mean` within 4e-6, `zdr_mean`
  within 5e-7, `kdp_mean` within 3e-5 (float sums); the other groups
  as before.
- **`PrintTitanDP -full`** shows the layer columns, and
  `compute_layer_props` in `dp_params`.
- **Results**: no storm has an empty layer on this day; the weather,
  non-weather and missing fractions add to 1 in every layer. The
  largest storm (9528 km3, freezing level 4.9 km): liquid 0.5-0.7 of
  the layer below the freezing level, graupel 0.8-0.97 above it,
  hail 0.31 in the lowest layer, falling to 0 by 4 km; mean ZDR 3.0 dB
  at the lowest layer, 0.3 dB aloft; missing PID above 14 km.

---

## 2026-12-26: storm properties S6a, ZDR and KDP columns (before the commit)

`compute_zdr_kdp_columns` (storm properties plan §5.6, §9.8): the
largest 3-D clump, within each storm, of the cells at or above the
threshold with the temperature below `max_temp_c`. Defaults: 1 dB,
1 deg/km, 20 C, `min_overlap` 1 (first run with 0; changed to 1 on
review, for a rule symmetrical in x and y), 1 km3. Debug build,
default parity window.

- **Build**: 0 errors. `TitanDPTest` (size asserts updated,
  `GpropsRow` 792 bytes; `dp_zdr_col_n` in place of
  `dp_zdr_col_exists`): 11 tests, 306 checks, OK (T7, the include
  check, OK). The first print diff failed because the build tree's
  `PrintTitanDP` was older than the row change; after a full
  incremental build it passed. Rebuild every app that links libtitan
  after a `DpProps` change.
- **Parity, columns only** (`ZDR`, `KDP` and `TEMP`): exact, 154 s,
  with `min_overlap` 0 and again with 1.
- **Parity, `TitanDP.dp_all_on`** (with 0): exact, 385 s (365 s
  before).
- **`dpcheck.py`** (column check added, with its own run-by-run
  clumping) on all three: OK for 315 storms; counts, volumes and tops
  exact, max and depth within 6e-6; the other groups as before, so
  the `TempGrid` change to `Data.offset` leaves the temperature
  properties unchanged.
- **Results** (`min_overlap` 1): ZDR column in 267 of 315 storms,
  KDP in 182. ZDR: volume median 34 km3, top median 4.5 km (storm
  top 11.25 km), depth above the freezing level p10/50/90 -1.4, -0.4,
  3.3 km, negative in 148 storms. KDP: volume median 6 km3, depth
  median -0.85 km, negative in 129. Against `min_overlap` 0: 272 and
  185 columns; the top changed in 29 storms (ZDR) and 15 (KDP), the
  volume in most, slightly (fewer corner-joined cells). With the 20 C limit the largest
  clump is often the rain below the freezing level, not an updraft
  column (plan §5.6 TBD).

---

## 2026-12-26: storm properties S5a, PID properties (before the commit)

`compute_pid_props` (storm properties plan §9.7): the PID class table
with the graupel group, the compiled fractions, `pid_vol_frac` and the
two derived columns. Debug build, default parity window.

- **Build**: 0 errors, no warnings in the changed files.
  `TitanDPTest` (size asserts updated, `GpropsRow` 776 bytes): 11
  tests, 306 checks, OK. `check_includes.sh`: OK.
- **Parity, PID only** (`PID` and `TEMP`, `compute_pid_props`): exact,
  137 s.
- **Parity, `TitanDP.dp_all_on`**: exact, 365 s.
- **`dpcheck.py`** (PID check added) on both: OK for 315 storms;
  fractions within 3e-8, `graupel_hail_vol_mixed_phase` and
  `hail_top_ht` exact; the other groups as before.
- **`PrintTitanDP -full`** shows `pid_vol_frac`, the derived columns
  and the class table in `dp_params`.
- **Results**: weather, non-weather and missing add to 1 for every
  storm. Medians over the storms: weather 0.975, missing 0.024,
  non-weather 0.000; graupel 0.63, liquid 0.20, ice 0.05, mixed 0.02,
  hail 0.00 (95 of the 315 storms have a hail cell). With code 8 in
  the hail group, the hail fraction would have been about 0.63 for
  most storms.

---

## 2026-12-26: all eight hail metrics stored (before the commit)

TitanDP stores both hail metric sets for every storm, the Titan set
(FOKR, Waldvogel probability, hail mass aloft, VIHM) and the NEXRAD
HDA (POH, SHI, POSH, MEHS); `hail_detection_mode` removed. Debug
build, default parity window.

- **Build**: 0 errors. `TitanDPTest`: 11 tests, 306 checks, OK.
- **Parity** against `v5_window` (v5 in its default mode, the Titan
  set; `gprops_union_type` HAIL): exact. `compare_titan_titandp.py`
  now leaves out the set v5 did not compute (zero in v5), by the v5
  file's `gprops_union_type`, and lists it in the expected
  differences; the print diff blanks those values in both dumps.
- **HDA against v5**: a v5 baseline with `hail_detection_mode =
  NEXRAD_HDA` (new `PARITY_V5_EXTRA` in `run_v5_baseline.sh`), 45
  scans; the same TitanDP run compared against it: exact, so the
  stored HDA set equals v5's.
- **`compare_tserver.sh`**: first FAIL, then OK after a library fix.
  `TitanData::StormGprops::convertToLegacy` chose the set for the v5
  union by the values (the Titan set if any of it was non-zero), so a
  storm with an all-zero Titan set was served the HDA values in a
  union marked HAIL (`shi` read as the Waldvogel probability). It now
  takes the union type: `TitanServer` passes the storm params'
  `gprops_union_type`, and `TitanFile`'s legacy writes pass the
  header's, falling back to the old guess only when that is
  UNION_NONE.
- **v5 output unchanged**: a new v5 baseline (default mode) with the
  changed `TitanFile`: its dumps equal the saved `v5_window` dumps
  apart from the file time.

---

## 2026-12-26: storm properties S3b, shear relative to the terrain (before the commit)

The 0-6 km shear layer set from the terrain height of the wind column
(storm properties plan §5.2, §9.6); new `DpProps` members
`model_wind_terrain_ht` and `shear_base_ht` (`GpropsRow` 744 bytes).
Debug build, default parity window.

- **Build**: 0 errors, no warnings in the changed files.
  `TitanDPTest` (size asserts updated): 11 tests, 306 checks, OK.
  `check_includes.sh`: OK.
- **Parity**: exact for the winds with the terrain (153 s), the winds
  without it (156 s, the fallback) and `TitanDP.dp_all_on` (380 s).
- **`dpcheck.py`** (winds check extended) on all three: OK for 315
  storms; shear within 1e-6 m/s, terrain height within 3e-7 km, shear
  base exact, profiles exact. Without the terrain, the terrain height
  is missing and the shear is as in the first S3b run.
- **Effect** (with the terrain): wind-column terrain 1.34 to 3.49 km
  (median 1.91); the shear base is 0 to 0.66 km above it (median
  0.33); for 134 of the 315 storms the base is above the grid bottom
  (2 km MSL). The shear magnitude changes by -3.45 to +1.43 m/s
  (median +0.17) from the first rule.

---

## 2026-12-26: storm properties S3b, stored model winds (before the commit)

`DpAccumulator::finishWinds` and the first gprops extension columns
written by the app (storm properties plan §9.6). Debug build, default
parity window.

- **Build**: 0 errors, no warnings in the changed files.
  `TitanDPTest`: 11 tests, 306 checks, OK. `check_includes.sh`: OK.
- **Parity, winds only** (`UVEL`, `VVEL` from the input volume,
  `store_model_winds`): exact, 151 s.
- **Parity, `TitanDP.dp_all_on`**: exact, 368 s.
- **`dpcheck.py`** (winds check added) on both: OK for 45 scans and
  315 storms; steering-layer means within 5e-7 m/s, shear within
  1e-6 m/s, profiles exact (10710 values each); the other groups as
  in S4.
- **`PrintTitanDP -full`** reads the file: the `model_u_profile` and
  `model_v_profile` columns and the new `dp_params` entries are shown.
- The model winds are valid at every level of the KFTG volumes, so
  the shear layer is 2 to 8 km MSL for every storm. Not run: the
  restart scenarios with the winds on.

---

## 2026-12-26: storm properties S4, precip flux and terrain properties (before the commit)

`dp_precip_flux`, `precip_rate_mean` and `precip_rate_max`, and the
terrain and data-quality properties in `DpAccumulator` (storm
properties plan §9.5). Debug build, default parity window.

- **Build**: 0 errors, no warnings in the changed files.
  `TitanDPTest`: 11 tests, 306 checks, OK. `check_includes.sh`: OK.
- **Parity, `TitanDP.dp_all_on`** (every group on, precip from
  `QPE_HYBRID`): exact, 364 s.
- **Parity, 3-D rate** (`RATE_HYBRID`, column max over 0 to 6 km,
  with `compute_terrain_props`; the velocity and these fields only):
  exact, 140 s, against 52 s for the plain parity run; the four extra
  3-D fields and the 2-D terrain cost about 2 s per scan to decode.
- **`dpcheck.py`** on both: OK for 45 scans and 315 storms; the
  temperature checks as in S3a; precip flux within 9e-4 m3/s, rates
  within 4e-6 mm/hr (max exact for the 3-D rate); terrain and beam
  heights within 1e-6 km; coverage exact (1 for every storm, as
  expected: `Coverage` is never 0 in these volumes); blocked fraction
  within 2e-8. The first run showed one flux beyond tolerance (scan 9
  storm 0, 0.41122 against 0.41111 m3/s): the packed QPE value nearest
  0 decodes in numpy to 5.9e-6 mm/hr and in TitanDP to 0, over 260 of
  the storm's 285 columns. `dpcheck` now takes a rate within half a
  packing step of 0 as 0.
- **3-D rate plane modes**, `PRECIP_AT_SPECIFIED_HT` at 3 km and
  `PRECIP_FROM_LOWEST_AVAILABLE_REFL` in 2.5 to 5 km: `dpcheck` OK
  for all 315 storms (layers read from `dp_params`). Parity differs,
  as it must, only in v5's precip area, precip flux and 2-D
  histograms, which follow `precip_computation_mode`.

---

## 2026-12-26: storm properties S3a, temperature properties (before the commit)

`TempGrid` and the temperature properties in `DpAccumulator`
(storm properties plan §9.4). Debug build, default parity window.

- **Build**: 0 errors, no warnings in the changed files; the new
  source reconfigured CMake, and no tracked files were deleted.
- **Parity, `compute_temp_props` on** (with `TEMP` from the input
  volume): exact. TitanDP took 115 s, against 100 s for the S2b run
  reading `TEMP` without computing (`TempGrid` about 0.3 s per scan).
- **`dpcheck.py`** (new) on that run: OK for all 45 scans and 315
  storms: the runs give the gprops volume exactly; level heights and
  heights relative to the freezing level within 7e-7 km; fractions
  within 3e-8; volumes exact.
- **Edge states**, `divergence_level_temp_c` -80 C (level above the
  grid) and +40 C (below the grid): parity exact, `dpcheck` OK; the
  divergence height is missing, and the cold part of the storm is all
  mixed phase (-80) or all above the divergence level (+40), as
  designed.
- Example, scan 11 (23:00:46) storm 0: freezing level 4.91 km MSL,
  -20 C 7.81 km, divergence level 8.50 km; 18.8 % of the volume below
  the freezing level, 42.7 % mixed phase, 38.5 % above the divergence
  level.

---

## 2026-12-26: storm properties S2b, header read only when a read fails (before the commit)

`InputMdv` no longer reads the headers on every scan: the first read
asks for the ancillary fields the last header check found (all needed
fields before the first check, and again once an hour of data time);
only a failed read leads to a header read and a second read. A
required field missing at the last check is always asked for, so a
volume without it still fails the scan.

All runs over the default parity window (45 scans), debug build:

| Params | TitanDP time | Per scan | Parity |
|---|---|---|---|
| parity, before (2026-12-26, header read per scan) | 114 s | 2.5 s | exact |
| parity (velocity only) | 52 s | 1.2 s | exact |
| parity + `compute_temp_props` (adds `TEMP`) | 100 s | 2.2 s | exact |
| parity + `TitanDP.dp_all_on` (11 more 3-D fields, 2 more 2-D) | 400 s | 8.9 s | exact |

- The header read cost about 1.3 s per scan: fixed.
- **First options-on parity result:** with every group on, the v5
  values are unchanged (0 values differing even within tolerance).
- The volumes give no read failure for a missing field (`AzShear`):
  Mdvx leaves it out, and `DpFields` reports it once as not read. So
  the options-on run does no header reads either.
- **Still open:** decoding each extra field costs about 0.7 to 1.1 s
  per scan on these CF NetCDF volumes, so all groups on is about 7.7
  times the parity run, against the 1.3 target (storm properties plan
  §8). The skeleton accumulator's share is not separated yet.

---

## 2026-12-26: shorter default parity run (before the commit)

The parity scripts' default is now 2015-06-25 22:00 to 2015-06-26
02:00 with no daily restart (user), to keep runs short during stage 2.
With the daily restart, ARCHIVE mode runs whole days from the restart
before the start, so a short window needs the restart off.

- **v5 baseline** (`run_v5_baseline.sh`, defaults, debug build) into
  `~/data/TitanDP/titan/v5_window`: one file pair, `20150625`, 45
  scans from 22:02 to 01:55. 70 s.
- **Parity run** (defaults, at `5c3199b70`): exact, 45 scans, 315
  storms, 98 simple and 36 complex tracks, all numbered as in v5; 0
  values differing even within tolerance; print diff OK. TitanDP took
  114 s.
- **`compare_tserver.sh`**, requests moved into the window: OK, all
  requests. A first choice of 03:00 for `after_end` was past the 1 h
  search margin from the last scan, so both readers rightly failed;
  moved to 02:30.

---

## 2026-12-26: param cleanup, ancillary input fields (before the commit)

Params renamed and regrouped (user): `reflectivity_field_name`,
`negate_reflectivity_field`; `ancillary_input_fields`, with
`FIELD_VELOCITY` replacing `vel_available` and `vel_field_name`,
`FIELD_QPE_2D` for `FIELD_PRECIP_RATE_2D`, and `FIELD_ECHO_TYPE_2D`
dropped; `compute_precip_from_rate` dropped and `precip_rate_source`
renamed `dp_precip_flux_source`; mass in its own section. Library:
`DpProps::precip_flux_from_rate` renamed `precip_flux`
(`dp_precip_flux` in the file).

- **Debug build**: 0 errors, no warnings in the changed files.
- **`TitanDPTest`**: 11 tests (T0-T10, R1 skipped), 0 failed, 306
  checks. **`check_includes.sh`**: OK.
- **Parity run** (debug build, test days, against `v5_days`; the
  parity params now list only `FIELD_VELOCITY`, required): exact on
  both days (228 and 326 scans, 595 and 967 storms, all tracks
  numbered as in v5), 0 values differing even within tolerance; print
  diffs OK. TitanDP took 1408 s, against 616 s on 2026-12-23. Part of
  the run shared the machine with a v5 baseline run, but the velocity
  now goes through `DpFields`, so every scan also does the header read
  that is the suspect for the S2 slowdown (storm properties plan
  §9.2); to be measured.
- **`compare_tserver.sh`** on that run: OK, all requests.

---

## 2026-12-23: storm properties S2, field registry and skeleton (before the S2 commit)

Storm properties plan, step S2 (plan §9.2): `DpFields`,
`DpAccumulator` skeleton, the option switches, the DP settings in the
storms file, a refused append made fatal.

- **Debug build**: 0 errors, no warnings in the changed files. Adding
  the sources reconfigured CMake; no tracked files were deleted.
- **`TitanDPTest`**: 11 tests (T0-T10, R1 skipped), 0 failed. T6 and
  T10 now also check `lastFailureWasSettings()`.
- **Parity run, options off** (debug build): exact on both days (228
  and 326 scans, 595 and 967 storms, all tracks numbered as in v5), 0
  values differing even within tolerance; print diffs OK. TitanDP
  took 616 s for the two days. (The first run's comparisons failed
  with a bash syntax error, because `run_titandp_parity.sh` was edited
  while it ran; the comparisons were rerun with `-c` on the same files.)
- **`compare_tserver.sh`** on that run: OK, all requests.
- **Parity run, all options on** (`TITANDP_PARITY_EXTRA` =
  `TitanDP.dp_all_on`, output `~/data/TitanDP/titandp/parity_dp_on`):
  **stopped, not finished.** It did 111 scans of 554 in about 1060 s,
  about 9.6 s per scan against 1.1 s with the options off (about 8.5
  times). The missing `AzShear` gave one warning for the run, as
  designed. No parity result yet.

Open: find why the options-on run is so slow before going on. The
suspect is the header read added per scan (`InputMdv::_findDpFields`):
for CF NetCDF volumes, `readAllHeaders()` may decode the whole file.
Time one scan with the header read only, the extra field reads only,
and the accumulator only; then rerun the options-on parity.

---

## 2026-12-23: storm properties S1, data model (before the S1 commit)

Storm properties plan, step S1: `DpProps`, 2-D and layer extension
columns, `DpParams` and the settings check in `libs/titan`. Master
(`origin/master`, 50 commits) merged into `titandp-devel` first, with
no conflicts.

- **Debug build**, everything: 0 errors, no new warnings. No tracked
  files changed by the build.
- **`TitanDPTest`**: 12 tests (T0-T10, R1 with
  `titan_20150626.nc`), 0 failed, 327 checks. T9 and T10 are new; the
  synthetic day now carries a 2-D gprops column, 1-D and 2-D layer
  columns and DP settings, so T1, T5 and T8 cover them. `check_includes.sh`
  (T7) OK.
- **PrintTitanDP** on the T1 file: prints the DP settings, the 2-D
  columns and the layer columns.
- **Parity run** (debug build): exact on both days, 0 values differing
  even within tolerance; print diffs OK. The new `dp_` columns are
  only in TitanDP, so not compared. The app does not compute them yet;
  they hold missing values.
- **`compare_tserver.sh`** on that run: OK, all requests.

Note: do not set `LD_LIBRARY_PATH`. Programs in the build directory
find the build's libraries through their RUNPATH, and
`LD_LIBRARY_PATH` takes precedence over RUNPATH. In this session it
was still set to `~/lrose/lib`, inherited from the desktop login
session (the user's `.cshrc` now unsets it), so `TitanDPTest` loaded
the older installed `libtitan.so` and crashed; it passed with the
build's library. If it is set in a running desktop session, clear it
with `systemctl --user unset-environment LD_LIBRARY_PATH`, then start
a new terminal. The parity scripts put the build's libraries first in
`LD_LIBRARY_PATH` themselves, so they are not affected.

---

## 2026-12-21: stage 1 merge checks (at `54013edde`, master merged in)

Next-stage plan, stage 1, steps 1 to 4, before the pull request into
master. `54013edde` merges master (`9d37598af`, a docs link) into
`titandp-devel`, with no conflicts.

- **Clean CMake build**, Release, new build dir `build/stage1`, scratch
  install prefix: 31 libraries and 535 apps, 0 left out; 0 errors. 9
  warnings, none in Titan or TitanDP code (`rapformats` memcpy bounds,
  Qt deprecations in HawkEye, IpsEye, HawkEdit). Configure warns that
  netCDF has no CMake config file on this host; netCDF is found
  through the system paths, as in the other builds. No tracked files
  changed.
- **Legacy build** (`tools/build_lrose_legacy.py`), in a throwaway git
  worktree at the same commit, scratch prefix: completed, no make
  errors, 592 programs installed, TitanDP, PrintTitanDP, TitanDPTest,
  DsTitanServer, PrintTitanServer, Rview, TimeHist, Titan,
  Tstorms2NetCDF, MdvSim and PrintTitanFiles among them; no tracked
  files changed. The legacy `TitanDPTest`: 9 tests, 0 failed. The
  legacy `PrintTitanServer` reads the TitanDP parity run.
- **Unit and include checks** (Release build): `TitanDPTest` 9 tests,
  0 failed (243 checks); `check_includes.sh` OK.
- **Parity run** with the Release build (`TITANDP_BUILD=build/stage1`),
  test days, `PARITY_AUTO_RESTART=1`, against `v5_days` (made by the
  debug build), output in the scratchpad: exact on both days, 0 values
  differing even within tolerance; print diffs OK. 641 s, slowed by the
  legacy build running alongside.
- **`compare_tserver.sh`** on that run, with the 2026-12-16 build as v5
  reference: OK, all 18 requests.
- **Retrack:** RETRACK of both days with the run's params: tracks files
  identical to the real-time ones (`compare_tracks_files.py`); 6.9 s.

Not run: the M7 restart scenarios (`restart/run_scenarios.sh`); no
change since they last passed touches restart.

---

## 2026-12-21: install to `~/lrose-debug` (at `11b70dd81`)

- `make -j16 install` in `build/debug` (prefix `~/lrose-debug`): 565
  files installed (`libtitan.so`, Rview, TimeHist, DsTitanServer,
  PrintTitanServer among them), no errors; no tracked files changed.
  Replaces the install of 2026-12-20, adding the single-track fix.
- With no `LD_LIBRARY_PATH`, the installed PrintTitanServer asked for
  track 99999 on the v5 baseline reports "No such complex track"
  and exits 255 (no crash); the installed Rview finds
  `~/lrose-debug/lib/libtitan.so`.

---

## 2026-12-21: v5 single-track crash fixed (before the fix commit)

A single-track request for a track number that is not in the v5
tracks file crashed `TitanServer` (and the `DsTitanServer` child):
`TitanTrackFile::ReadComplexParams` indexed its offsets array with
the number unchecked. Now `TitanServer::_compileTrackSet` checks the
number against the file's complex track list, as the TitanDP path
does, and `ReadComplexParams` checks the index range.

- `PrintTitanServer`, track 99999 and -3, on v5 and TitanDP dirs:
  "No such complex track", exit 255, both. Track 8 (a simple track,
  not complex): error, exit 255, both (as before for v5).
- The same through a `DsTitanServer` on a local port: the error
  reaches the client; track 0 still served.
- `compare_tserver.sh` on `~/data/TitanDP/titandp/parity`, with the
  2026-12-16 build as v5 reference: OK, 18 requests (new
  `fail_not_complex`); `fail_` requests must now fail without a crash
  (exit 129 to 254 counts as a crash). The reference build still
  crashes on `fail_bad_track` (exit 139), so check 4 skips the two
  single-track error requests; the rest are byte for byte the same.
- `TitanDPTest`: 9 tests, 0 failed (243 checks). `check_includes.sh`:
  OK.
- Not rerun: the v5 baseline (Titan itself). `ReadComplexParams` only
  gains an early error return for an out-of-range number.

---

## 2026-12-20: visual check in Rview and TimeHist (user, at `0931a79e6`)

v5 server design, step 4, archive mode. Run by the user from
`~/git/lrose-titan/projects/TitanDP` (lrose-titan `add6f8c`), with
the installed build:

- `scripts/run_Titan.kftg` and `scripts/run_TitanDP.kftg`: the test
  days, params `params/Titan.kftg` and `params/TitanDP.kftg`, output
  to `$DATA_DIR/titan/storms` and `$DATA_DIR/titanDP/storms`. These
  are the project's own params, not the `parity/*.parity` files.
- `scripts/start_Rview.titan` and `scripts/start_Rview.titanDP`
  (with `TimeHist.titan` and `TimeHist.titanDP`): the tracks agree.
  Result: pass.
- The two `-debug` logs (`/tmp/Titan.kftg.log`,
  `/tmp/TitanDP.kftg.log`) differ only in the run time, once
  `Titan/Sounding.cc` printed its temperature-override message only
  at verbose level (`0931a79e6`).
- Real time (`MdvSim` replay) not yet checked.

---

## 2026-12-20: parity run kept in `~/data/TitanDP/titandp/parity` (at `019845ab2`)

For the visual check in Rview and TimeHist (v5 server design, step 4).

- `run_titandp_parity.sh` over the test days, `PARITY_AUTO_RESTART=1`,
  `TITANDP_PARITY_RUN=~/data/TitanDP/titandp/parity` (new dir):
  exact (0 values differing within tolerance, all tracks matched with
  the same numbers, print diffs OK); TitanDP 594 s.
- `compare_tserver.sh` on it, with the 2026-12-16 build (saved copy)
  as the v5 reference: OK, as in the step 3 entry.

---

## 2026-12-20: install to `~/lrose-debug` (at `019845ab2`)

- `make -j16 install` in `build/debug` (prefix `~/lrose-debug`): 581
  files installed, the rest up to date, no errors; no tracked files
  changed. Replaces the install of 2026-12-16.
- The 40 installed apps that link `libtitan.so` (Rview, TimeHist,
  DsTitanServer, PrintTitanServer ...) are all newer than the
  installed library; `ldd` of the installed Rview, with no
  `LD_LIBRARY_PATH`, finds `~/lrose-debug/lib/libtitan.so`, which
  holds the TitanDP server code. The installed PrintTitanServer reads
  the TitanDP parity run (25th 21:00, all at time, runs: 8 tracks).
- The old `PrintTitanServer` and `lib` of 2026-12-16 were copied to
  the session scratchpad first, as the v5 reference for
  `compare_tserver.sh` check 4; not kept.

---

## 2026-12-20: v5 server, step 3 (before the step 3 commit)

- New script `parity/compare_tserver.sh` (tests doc section 10), run
  on the parity run of the test days, with the installed build of
  2026-12-16 as the v5 reference:
  `TITANDP_TSERVER_REF_BIN=~/lrose-debug/bin/PrintTitanServer
  TITANDP_TSERVER_REF_LIB=~/lrose-debug/lib`. Result: OK. All 17
  requests agree v5 against TitanDP (only the expected differences)
  and remote against local; the three mixed-format reads fail with
  their messages; the 17 v5 outputs are byte for byte the same as
  the reference build's. About 12 s.
- First run: two findings, neither from the TitanDP code.
  `fail_bad_track` (single track 99999): v5 serving crashes (exit
  139), in the reference build too; TitanDP serving fails with "No
  such complex track". `ltime` through `DsTitanServer`: `dirInUse`
  is empty in the reply, for the v5 dir and the reference build
  too, so the script leaves `dirInUse` out of the remote check.
- Remote URL form that works: `titanp:://localhost:<port>:<abs dir>`
  (`titanp://...` fails to resolve).

---

## 2026-12-20: v5 server, step 2 (before `da4d24c90`)

`TitanServer` reading TitanDP files (design
[TitanDP_v5_server_design.md](TitanDP_v5_server_design.md), §9 step 2).

- **Server output against v5.** `PrintTitanServer` on the v5 baseline
  storms dir and on the parity run's storms dir, same request, outputs
  diffed and the differing fields tallied. Requests:
  - closest 2015-06-26 20:00, all in file, `-lprops -hist -runs
    -proj_runs` (929,103 lines);
  - first before 2015-06-25 21:00 (busiest time, 8 tracks): all at
    time with `-runs`; with `-lprops -hist`; with no details; current
    entries with `-runs`; all in file with `-runs`;
  - latest; latest time (`ltime`); next scan from 2015-06-25 23:59
    and previous scan from 2015-06-26 00:10 (across the day
    boundary); closest 2015-06-26 00:00:30 with `-runs`; interval
    2015-06-25 20:00 to 21:00; single track 5 with `-lprops`; first
    before 2015-06-26 23:30 (in the data gap).

  Result: every request returned the same time, scan and line count
  as v5. The only differing fields were `dirInUse`,
  `stormPathInUse`, `trackPathInUse` and the entry offsets
  (`first/prev/this/next_entry_offset`), all expected (design §7).
  The first run also differed in `nbytes_char` (scan header and grid,
  0 against 96): fixed in the server, then rerun clean.
- **Timing** (debug build, `/usr/bin/time` of `PrintTitanServer`):
  see the table in the design doc §6. Before the one-open details
  read: 1.0 s (Rview request), 0.97 s (TimeHist), 2.23 s (all in
  file with runs). After: 0.19, 0.15, 0.27 s.
- **Mixed formats.** A scratch dir with symlinks to the v5 files of
  the 25th and the TitanDP files of the 26th: closest 2015-06-26
  01:00 fails, exit 255, with "Both v5 and TitanDP storm files among
  the days read" and the file; latest fails with "Both v5 and TitanDP
  storm files in dir". With the v5 files of the 26th added too:
  "Both v5 and TitanDP storm files for one day", naming both files.
- **v5 serving unchanged.** `PrintTitanServer` on the v5 dir, the
  installed binary (`~/lrose-debug`, built 2026-12-16, run with its
  own `lib`) against the new build, six requests (latest; closest
  across midnight with runs; all in file with all details; current
  entries; interval; single track by next scan): all byte for byte
  identical.
  Found: the old binary run with the new `libtitan.so` crashes
  (`TitanServer` layout changed); apps must be rebuilt with the
  library.
- Rview, TimeHist, DsTitanServer, TitanSelect, Tstorms2Xml,
  Storms2Xml, PrintTitanDP, TitanDP build. `TitanDPTest`: 9 tests, 0
  failed (243 checks). `check_includes.sh`: OK.

## 2026-12-20: v5 server, step 1 (before `fbf051ef1`)

`TitanDPToV5` moved from `PrintTitanDP`'s `V5Printer` to `libs/titan`.

- `PrintTitanDP -v5` dumps of both test days: md5 of the existing
  parity-run dumps taken, `run_titandp_parity.sh -c` rerun with the
  new binary (dumps rewritten, timestamps checked): all four dumps
  byte for byte identical. Parity comparisons OK, print diffs OK.
- `check_includes.sh`: OK. `TitanDPTest`: 9 tests, 0 failed.

## 2026-12-20: TitanDP rejects unknown arguments (before `78b3fe052`)

- `TitanDP ... -print_params` with: `-gen "..."` (error, exit 255);
  a stray word `foo` (error); `-mode` with no value (error); `-mode
  RETRACK -tag "" -tracks_dir /x/y -instance abc -odir /o/d` (all
  applied, shown in the printed params); `-start/-end` with no
  `-mode` (`mode = ARCHIVE`); `-v --print_params short`;
  `-mode RETRACK -f a.nc b.nc -tag t -print_params norm`. All as
  expected.
- Real retrack, the `measure_retrack.sh` form (`-mode RETRACK -tag ""
  -f <copy of 20150626.storms.nc>`): tracks file identical to the
  real-time one (`compare_tracks_files.py`).
- `TitanDPTest`: 9 tests, 0 failed.

## 2026-12-19: M10 second pass (before `e3b85f23b`)

Consolidation quirks fixed, FORECAST mode dropped.

- Parity run: exact (0 values differing within tolerance, all
  tracks matched with the same numbers, print diffs OK); TitanDP 591
  s.
- Consolidations exercised: retrack of both days with `-v`, 87
  "Consolidating complex tracks" lines; retracked tracks files
  identical to the real-time ones.
- `TitanDPTest`: 9 tests, 0 failed.
- Incident: checking that `-gen` was gone, `TitanDP -gen "..."` was
  run with no params file. Unknown arguments were then ignored, so it
  started in REALTIME mode with the defaults; stopped after about 2
  minutes. Its default output dir (`$DATA_DIR/titan/storms`) was
  checked: nothing written. Led to the change above.

## 2026-12-19: M10 first pass (before `c86e9fc83`)

Unused input fields no longer read; `InputMdv` fixes.

- Profile (gdb sampling, case 1) before the change: most time in
  reading the input volume (`MdvxField::computeMinAndMax`,
  `Mdvx::_readNcf`, `_int16_to_float32`, `_check_finite`), for ZDR,
  KDP, PID and QPE as well as DBZ and VEL.
- Parity run after the field change: exact; TitanDP 591 s (was 1297
  s; v5 569 s). After the remaining `InputMdv` and param changes:
  exact again, 596 s.
- `vel_available = TRUE` with `vel_field_name = ""` (parity params
  edited), archive run of 2015-06-26 00:00 to 00:10: each scan fails
  with "vel_available is set, but cannot find vel field", no crash.
- `TitanDPTest`: 9 tests, 0 failed.
