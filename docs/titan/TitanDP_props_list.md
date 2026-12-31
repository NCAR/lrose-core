# TitanDP storm and track properties

The properties TitanDP computes for each storm and each track, as
they are stored in its NetCDF day files:

- the storms file, `YYYYMMDD.titandp.storms.nc`: one row per storm per scan,
  in the `storms` group (section 1);
- the tracks file, `YYYYMMDD.titandp.tracks.nc`: the tracking of those
  storms, in the `tracks` group (section 2).

For each property the tables give its name in the software, its
NetCDF variable name, its units and a description (the NetCDF
`long_name`, expanded where it is terse).

**Names.** A property is a member of a row struct in
`libs/titan/src/include/titan/dp/Rows.hh` (`GpropsRow`, `LayerRow`,
`EntryRow`, ...), written to the file by the field tables in
`libs/titan/src/TitanDP/schema/Fields.cc`. Where every software name
in a table matches its NetCDF name, the table has one Name column.
They differ only for:

- the hail properties of `GpropsRow` (for example `hailMassAloft` is
  written as `hail_hailMassAloft`, as in the v5 files);
- embedded structs, whose members are written with a prefix: the
  dual-polarisation and environment properties `GpropsRow::dp`
  (`dp.zdr_col_vol` is `dp_zdr_col_vol`), the rates of change
  `EntryRow::dval_dt` (`dval_dt.volume` is `entry_dval_dt_volume`),
  and the forecast verification of `ComplexTrackRow`; the layer
  properties `LayerRow::dp` are embedded without a prefix
  (`dp.zdr_mean` is `zdr_mean`);
- not at all for the extension columns (sections 1.3 to 1.5), which
  have no struct member: the software names them by the same string
  as the file (`ExtColumnSet`).

**Compiled and extension properties.** The compiled properties
(sections 1.1, 1.2, 1.6, 1.7, 1.8, 2) are always in the files; those
of an option that is off, or of an input that is absent, are missing
(`_FillValue` -999999). The extension properties (sections 1.3 to
1.5) are those that take their number, names or sizes from the
params or the grid (the histograms, the statistics, the PID classes
and echo types, the model profiles); they are written only when
their option is on. The names listed for those are the ones the KFTG test
configuration produces, with every option on.

**Units.** Horizontal positions and lengths are in km on a flat
(Cartesian) grid, and in degrees on a lat/lon grid (`@horiz` in the
field tables); the units in the tables are those of a flat grid.
Heights are km above mean sea level unless the description says
otherwise.

**v5 heritage.** Sections 1.1, 1.6, 1.7 (compiled), 1.8 and 2 hold
the properties of the TITAN v5 storm and track files, under the same
names, so that `TitanServer` can serve TitanDP files to the v5
clients (Rview, TimeHist, ...). The rest is new in TitanDP. A few v5
track fields are kept but not filled by the TitanDP tracker; they are
marked *(not computed by TitanDP)* and are 0 in the file.

The params named are those of TitanDP (`paramdef.TitanDP`).

## 1. Storm properties

The `storms` group of the storms file. Each storm has one row in
`storms/gprops`; its layers, reflectivity histogram and runs are rows
of the detail tables (`storms/layers`, `storms/hist`, `storms/runs`,
`storms/proj_runs`), found from the offsets and counts in its gprops
row.

### 1.1 Bulk properties

`GpropsRow`, in `storms/gprops`: the TITAN v5 properties, from the
reflectivity, and the radial velocity where there is one.

**Position and size**

| Name | Units | Description |
|---|---|---|
| `vol_centroid_x` | km | volume centroid x |
| `vol_centroid_y` | km | volume centroid y |
| `vol_centroid_z` | km | volume centroid z |
| `refl_centroid_x` | km | reflectivity centroid x |
| `refl_centroid_y` | km | reflectivity centroid y |
| `refl_centroid_z` | km | reflectivity centroid z |
| `top` | km | storm top |
| `base` | km | storm base |
| `volume` | km3 | storm volume |
| `area_mean` | km2 | mean area |
| `mass` | ktons | storm mass, from the reflectivity (Z-M) |
| `tilt_angle` | deg | tilt angle |
| `tilt_dirn` | deg | tilt direction (deg true) |

**Reflectivity**

| Name | Units | Description |
|---|---|---|
| `dbz_max` | dBZ | max reflectivity |
| `dbz_mean` | dBZ | mean reflectivity |
| `dbz_max_gradient` | dBZ/km | max reflectivity gradient |
| `dbz_mean_gradient` | dBZ/km | mean reflectivity gradient |
| `ht_of_dbz_max` | km | height of max reflectivity |
| `vil_from_maxz` | kg/m2 | VIL from max reflectivity |
| `convectivity_median` |  | median convectivity (with a convectivity field) |

**Velocity**

| Name | Units | Description |
|---|---|---|
| `rad_vel_mean` | m/s | mean radial velocity |
| `rad_vel_sd` | m/s | sdev of radial velocity |
| `vorticity` | /s | vorticity |

**Precipitation**

| Name | Units | Description |
|---|---|---|
| `precip_flux` | m3/s | precip flux, from the reflectivity (Z-R) |
| `precip_area` | km2 | precip area |
| `precip_area_centroid_x` | km | precip area centroid x |
| `precip_area_centroid_y` | km | precip area centroid y |
| `precip_area_orientation` | deg | precip area ellipse orientation (deg true) |
| `precip_area_minor_radius` | km | precip area ellipse minor radius |
| `precip_area_major_radius` | km | precip area ellipse major radius |

**Projected area**

| Name | Units | Description |
|---|---|---|
| `proj_area` | km2 | projected area |
| `proj_area_centroid_x` | km | proj area centroid x |
| `proj_area_centroid_y` | km | proj area centroid y |
| `proj_area_orientation` | deg | proj area ellipse orientation (deg true) |
| `proj_area_minor_radius` | km | proj area ellipse minor radius |
| `proj_area_major_radius` | km | proj area ellipse major radius |
| `bounding_min_ix` |  | proj area bounding box min ix |
| `bounding_min_iy` |  | proj area bounding box min iy |
| `bounding_max_ix` |  | proj area bounding box max ix |
| `bounding_max_iy` |  | proj area bounding box max iy |

**Hail**

| Software name | NetCDF name | Units | Description |
|---|---|---|---|
| `hailWaldvogelProb` | `hail_waldvogelProbability` |  | Waldvogel hail probability |
| `hailMassAloft` | `hail_hailMassAloft` | ktons | hail mass aloft |
| `hailVertIntgMass` | `hail_vihm` | kg/m2 | vertically integrated hail mass |
| `hda_poh` | `hail_poh` | % | probability of hail |
| `hda_shi` | `hail_shi` | J/m/s | severe hail index |
| `hda_posh` | `hail_posh` | % | probability of severe hail |
| `hda_mehs` | `hail_mehs` | mm | max expected hail size |
| `hailFOKRcategory` | `hail_FOKRcategory` |  | Foote-Krauss hail category (0-4) |
| `hail_present` | `hail_present` |  | flag: reflectivity above hail threshold |

**Flags**

| Name | Units | Description |
|---|---|---|
| `top_missing` |  | flag: top not sampled |
| `range_limited` |  | flag: range limited |
| `second_trip` |  | flag: probably second trip |
| `anom_prop` |  | flag: anomalous propagation |

**Bookkeeping**

| Name | Units | Description |
|---|---|---|
| `storm_num` |  | storm number in scan |
| `layer_props_offset` |  | row of first layer |
| `dbz_hist_offset` |  | row of first histogram interval |
| `runs_offset` |  | row of first run |
| `proj_runs_offset` |  | row of first proj area run |
| `n_runs` |  | number of runs |
| `n_proj_runs` |  | number of proj area runs |
| `n_layers` |  | number of layers |
| `base_layer` |  | layer number of the storm base, in the grid |
| `n_dbz_intervals` |  | number of histogram intervals |

### 1.2 Dual-polarisation and environment properties

`GpropsRow::dp` (`DpProps`), in `storms/gprops`, each NetCDF name
prefixed `dp_`. Computed from the dual-polarisation and ancillary
fields of the input volume (RadxCartDP output), in groups, each with
its option. Volume fractions are of the whole storm volume, so
fraction x `volume` gives the volume. Properties marked *(reserved)*
have their column, but nothing computes them yet: they are always
missing.

**Precipitation**: always, from the field set by `dp_precip_flux_source` (`FIELD_QPE_2D` or `FIELD_PRECIP_RATE_3D`).

| Software name | NetCDF name | Units | Description |
|---|---|---|---|
| `dp.precip_flux` | `dp_precip_flux` | m3/s | precip flux from the QPE or precip rate field, over the projected area |
| `dp.precip_rate_mean` | `dp_precip_rate_mean` | mm/hr | mean precip rate over the projected area |
| `dp.precip_rate_max` | `dp_precip_rate_max` | mm/hr | max precip rate over the projected area |

**Temperature**: `compute_temp_props`; the temperature from the input volume or the model.

| Software name | NetCDF name | Units | Description |
|---|---|---|---|
| `dp.freezing_level_ht` | `dp_freezing_level_ht` | km | freezing level, mean over the projected area |
| `dp.ht_minus20` | `dp_ht_minus20` | km | height of -20C, mean over the projected area |
| `dp.divergence_level_ht` | `dp_divergence_level_ht` | km | height of the divergence level temperature, mean over the projected area |
| `dp.top_above_frz` | `dp_top_above_frz` | km | storm top above the freezing level |
| `dp.base_below_frz` | `dp_base_below_frz` | km | storm base below the freezing level |
| `dp.ht_of_dbz_max_above_frz` | `dp_ht_of_dbz_max_above_frz` | km | height of max reflectivity above the freezing level |
| `dp.vol_frac_temp_above_0c` | `dp_vol_frac_temp_above_0c` |  | volume fraction with temperature above 0C |
| `dp.vol_frac_temp_below_0c` | `dp_vol_frac_temp_below_0c` |  | volume fraction with temperature below 0C |
| `dp.vol_frac_mixed_phase_layer` | `dp_vol_frac_mixed_phase_layer` |  | volume fraction between 0C and the divergence level temperature |
| `dp.vol_frac_above_div_level` | `dp_vol_frac_above_div_level` |  | volume fraction colder than the divergence level temperature |
| `dp.vol_frac_temp_missing` | `dp_vol_frac_temp_missing` |  | volume fraction with no temperature |
| `dp.vol_above_frz` | `dp_vol_above_frz` | km3 | volume above the freezing level |
| `dp.vol_mixed_phase_layer` | `dp_vol_mixed_phase_layer` | km3 | volume between 0C and the divergence level temperature |
| `dp.temp_source` | `dp_temp_source` |  | temperature source: 1 input volume, 2 model data, 3 model column, 4 standard atmosphere |

**Particle ID (PID)**: `compute_pid_props`, with `pid_classes`.

| Software name | NetCDF name | Units | Description |
|---|---|---|---|
| `dp.pid_weather_frac` | `dp_pid_weather_frac` |  | volume fraction with a weather PID class |
| `dp.pid_nonweather_frac` | `dp_pid_nonweather_frac` |  | volume fraction with a non-weather PID code |
| `dp.pid_missing_frac` | `dp_pid_missing_frac` |  | volume fraction with no PID |
| `dp.pid_vol_frac_liquid` | `dp_pid_vol_frac_liquid` |  | volume fraction in the liquid PID classes |
| `dp.pid_vol_frac_ice` | `dp_pid_vol_frac_ice` |  | volume fraction in the ice PID classes |
| `dp.pid_vol_frac_mixed` | `dp_pid_vol_frac_mixed` |  | volume fraction in the mixed-phase PID classes |
| `dp.pid_vol_frac_graupel` | `dp_pid_vol_frac_graupel` |  | volume fraction in the graupel PID classes |
| `dp.pid_vol_frac_hail` | `dp_pid_vol_frac_hail` |  | volume fraction in the hail PID classes |
| `dp.graupel_hail_vol_mixed_phase` | `dp_graupel_hail_vol_mixed_phase` | km3 | graupel and hail volume between the freezing and divergence levels |
| `dp.hail_top_ht` | `dp_hail_top_ht` | km | height of the highest cell with a hail PID class |

**Echo type**: `compute_echo_type_props`, with `echo_types`; the ECCO convective/stratiform categories.

| Software name | NetCDF name | Units | Description |
|---|---|---|---|
| `dp.convective_vol_frac` | `dp_convective_vol_frac` |  | volume fraction with a convective echo type |
| `dp.stratiform_vol_frac` | `dp_stratiform_vol_frac` |  | volume fraction with a stratiform echo type |
| `dp.echo_type_missing_frac` | `dp_echo_type_missing_frac` |  | volume fraction with no echo type |
| `dp.convective_area_frac` | `dp_convective_area_frac` |  | projected area fraction whose column echo type is convective |
| `dp.stratiform_area_frac` | `dp_stratiform_area_frac` |  | projected area fraction whose column echo type is stratiform |
| `dp.echo_type_missing_area_frac` | `dp_echo_type_missing_area_frac` |  | projected area fraction with no echo type in the column |

**ZDR and KDP columns**: `compute_zdr_kdp_columns`, with `zdr_column` and `kdp_column`.

| Software name | NetCDF name | Units | Description |
|---|---|---|---|
| `dp.zdr_col_vol` | `dp_zdr_col_vol` | km3 | ZDR column volume |
| `dp.zdr_col_ht` | `dp_zdr_col_ht` | km | ZDR column top |
| `dp.zdr_col_depth` | `dp_zdr_col_depth` | km | ZDR column top above the freezing level |
| `dp.zdr_col_max` | `dp_zdr_col_max` | dB | max ZDR in the ZDR column |
| `dp.zdr_col_n` | `dp_zdr_col_n` |  | number of ZDR column clumps (0: no column) |
| `dp.kdp_col_vol` | `dp_kdp_col_vol` | km3 | KDP column volume |
| `dp.kdp_col_ht` | `dp_kdp_col_ht` | km | KDP column top |
| `dp.kdp_col_depth` | `dp_kdp_col_depth` | km | KDP column top above the freezing level |
| `dp.kdp_col_max` | `dp_kdp_col_max` | deg/km | max KDP in the KDP column |
| `dp.kdp_col_n` | `dp_kdp_col_n` |  | number of KDP column clumps (0: no column) |

**Model winds**: `store_model_winds`; from the grid column nearest the projected area centroid.

| Software name | NetCDF name | Units | Description |
|---|---|---|---|
| `dp.model_u_mean` | `dp_model_u_mean` | m/s | model U, steering layer mean |
| `dp.model_v_mean` | `dp_model_v_mean` | m/s | model V, steering layer mean |
| `dp.shear_0_6km_u` | `dp_shear_0_6km_u` | m/s | model 0-6 km bulk shear, U |
| `dp.shear_0_6km_v` | `dp_shear_0_6km_v` | m/s | model 0-6 km bulk shear, V |
| `dp.model_wind_terrain_ht` | `dp_model_wind_terrain_ht` | km | terrain height in the model wind column |
| `dp.shear_base_ht` | `dp_shear_base_ht` | km | base of the bulk shear layer |
| `dp.rh_mean_mid` | `dp_rh_mean_mid` | % | model RH, mid-level mean *(reserved)* |

**Terrain and data quality**: `compute_terrain_props`.

| Software name | NetCDF name | Units | Description |
|---|---|---|---|
| `dp.terrain_ht_mean` | `dp_terrain_ht_mean` | km | terrain height, mean over the projected area |
| `dp.base_agl` | `dp_base_agl` | km | storm base above ground |
| `dp.top_agl` | `dp_top_agl` | km | storm top above ground |
| `dp.coverage_frac` | `dp_coverage_frac` |  | volume fraction with radar coverage |
| `dp.lowest_beam_ht_mean` | `dp_lowest_beam_ht_mean` | km | lowest beam height, mean over the projected area |
| `dp.blocked_frac` | `dp_blocked_frac` |  | volume fraction with beam blockage |

**Rotation**: `compute_rotation`; needs `FIELD_AZ_SHEAR`, which RadxCartDP does not yet produce (storm properties plan, S8, deferred).

| Software name | NetCDF name | Units | Description |
|---|---|---|---|
| `dp.az_shear_max_low` | `dp_az_shear_max_low` | /s | max azimuthal shear, 0-2 km AGL *(reserved)* |
| `dp.az_shear_max_mid` | `dp_az_shear_max_mid` | /s | max azimuthal shear, 3-6 km AGL *(reserved)* |
| `dp.meso_depth` | `dp_meso_depth` | km | depth of rotation above the meso threshold *(reserved)* |
| `dp.meso_present` | `dp_meso_present` |  | flag: mesocyclone present *(reserved)* |

**Lightning**: reserved for the lightning step (storm properties plan, S7, deferred).

| Software name | NetCDF name | Units | Description |
|---|---|---|---|
| `dp.ltg_rate` | `dp_ltg_rate` | /min | lightning rate *(reserved)* |
| `dp.ltg_cg_pos_frac` | `dp_ltg_cg_pos_frac` |  | fraction of cloud-to-ground strikes with positive polarity *(reserved)* |
| `dp.ltg_count` | `dp_ltg_count` |  | lightning strike count *(reserved)* |
| `dp.ltg_count_cg` | `dp_ltg_count_cg` |  | cloud-to-ground strike count *(reserved)* |
| `dp.ltg_count_ic` | `dp_ltg_count_ic` |  | intra-cloud strike count *(reserved)* |

### 1.3 Extension properties

Gprops extension columns, one value per storm, written only when
their option is on. The software and NetCDF names are the same.

**Field statistics** (`compute_storm_stats`, with `dp_storm_stats`).
One column per field, statistic and region, named
`<field>_<stat>[_<region>]`: field `zdr`, `kdp`, `rhohv` or
`convectivity`; statistic `mean`, `sd`, `min`, `max`, `p10`, `p50` or
`p90` (volume weighted: each cell weighted by its volume); region
suffix none (the whole storm), `_below_frz`, `_above_frz`,
`_mixed_phase` (freezing level to divergence level), `_conv` or
`_strat` (convective or stratiform echo types). The KFTG
configuration gives:

| Name | Units | Description |
|---|---|---|
| `zdr_mean` | dB | volume-weighted mean of zdr |
| `zdr_max` | dB | volume-weighted maximum of zdr |
| `zdr_p90` | dB | volume-weighted 90th percentile of zdr |
| `zdr_mean_above_frz` | dB | volume-weighted mean of zdr, at or above the freezing level |
| `zdr_max_above_frz` | dB | volume-weighted maximum of zdr, at or above the freezing level |
| `kdp_mean_below_frz` | deg/km | volume-weighted mean of kdp, below the freezing level |
| `kdp_max_below_frz` | deg/km | volume-weighted maximum of kdp, below the freezing level |
| `kdp_p90_below_frz` | deg/km | volume-weighted 90th percentile of kdp, below the freezing level |
| `rhohv_min` |  | volume-weighted minimum of rhohv |
| `rhohv_mean` |  | volume-weighted mean of rhohv |

### 1.4 Distributions

Gprops extension columns with a second dimension: a value per class
or bin, for each storm. The labels of the classes, and the edges of
the bins, are stored in the `storms/dp_params` group. The fractions
are of the whole storm volume (or projected area), so fraction x
`volume` gives the volume in the class or bin.

| Name | Units | Description |
|---|---|---|
| `pid_vol_frac` |  | volume fraction in each PID weather class; dimension `n_pid_classes`. `compute_pid_props`; a class per weather class of `pid_classes` |
| `echo_type_vol_frac` |  | volume fraction in each echo type; dimension `n_echo_types`. `compute_echo_type_props`; a type per entry of `echo_types` |
| `echo_type_area_frac` |  | projected area fraction in each echo type, the type of a grid column being the largest (most convective) code in it; dimension `n_echo_types`. `compute_echo_type_props` |

**Histograms** (`compute_histograms`, with `dp_histograms`). For
each histogram field (`zdr`, `kdp`, `rhohv`, `temp`, `convectivity`),
`<field>_hist_vol`, the fraction of the storm volume in each bin,
dimension `n_<field>_hist_bins`, and `<field>_hist_missing_frac`, the
fraction with no value. The bins are fixed for the day file: the first
bin also takes the values below it and the last those above it, so the
bins and the missing fraction add to 1. The lower edges and the width
of the bins are `<field>_hist_bin_lower` and `<field>_hist_bin_width`
in `storms/dp_params`. The KFTG configuration gives:

| Name | Units | Description |
|---|---|---|
| `zdr_hist_vol` |  | fraction of the storm volume in each zdr bin; dimension `n_zdr_hist_bins` |
| `zdr_hist_missing_frac` |  | fraction of the storm volume with no zdr value |
| `kdp_hist_vol` |  | fraction of the storm volume in each kdp bin; dimension `n_kdp_hist_bins` |
| `kdp_hist_missing_frac` |  | fraction of the storm volume with no kdp value |
| `temp_hist_vol` |  | fraction of the storm volume in each temp bin; dimension `n_temp_hist_bins` |
| `temp_hist_missing_frac` |  | fraction of the storm volume with no temp value |
| `convectivity_hist_vol` |  | fraction of the storm volume in each convectivity bin; dimension `n_convectivity_hist_bins` |
| `convectivity_hist_missing_frac` |  | fraction of the storm volume with no convectivity value |

The reflectivity histogram of TITAN v5 is the `storms/hist` table
(section 1.6), not a gprops column.

### 1.5 Profiles

Gprops extension columns with a value per grid level
(`store_model_winds`).

| Name | Units | Description |
|---|---|---|
| `model_u_profile` | m/s | model U wind at each grid level, at the projected area centroid; dimension `n_grid_levels` |
| `model_v_profile` | m/s | model V wind at each grid level, at the projected area centroid; dimension `n_grid_levels` |

### 1.6 Reflectivity histogram

`HistRow`, in `storms/hist`: the v5 reflectivity histogram, a row
per interval of `dbz_hist_interval` dBZ from `low_dbz_threshold`,
`n_dbz_intervals` rows per storm from its `dbz_hist_offset`.

| Name | Units | Description |
|---|---|---|
| `percent_volume` | % | percent of volume in interval |
| `percent_area` | % | percent of area in interval |

### 1.7 Layer properties

`LayerRow`, in `storms/layers`: a row per grid level of the storm,
`n_layers` rows from its `layer_props_offset`, the first at layer
`base_layer` of the grid. The height of layer *i* of a storm is the
scan's `min_z` + (`base_layer` + *i*) x `delta_z` (`storms/scans`).

**Compiled (v5) properties**

| Name | Units | Description |
|---|---|---|
| `vol_centroid_x` | km | volume centroid x |
| `vol_centroid_y` | km | volume centroid y |
| `refl_centroid_x` | km | reflectivity centroid x |
| `refl_centroid_y` | km | reflectivity centroid y |
| `area` | km2 | layer area |
| `dbz_max` | dBZ | max reflectivity |
| `dbz_mean` | dBZ | mean reflectivity |
| `mass` | ktons | layer mass |
| `rad_vel_mean` | m/s | mean radial velocity |
| `rad_vel_sd` | m/s | sdev of radial velocity |
| `vorticity` | /s | vorticity |
| `convectivity_median` |  | median convectivity |

**Dual-polarisation properties**: `LayerRow::dp` (`LayerDpProps`),
embedded without a prefix; `compute_layer_props`, with the groups
they belong to. Fractions are of the layer's volume. The PID class
and group of `pid_dominant` and `pid_dominant_group` are labelled by
the `pid_class_code`/`pid_class_label` and
`pid_group_code`/`pid_group_label` tables in `storms/dp_params`.

| Software name | NetCDF name | Units | Description |
|---|---|---|---|
| `dp.temp_mean` | `temp_mean` | C | mean temperature of the storm cells in the layer (`compute_temp_props`) |
| `dp.pid_weather_frac` | `pid_weather_frac` |  | layer volume fraction with a weather PID class (`compute_pid_props`) |
| `dp.pid_nonweather_frac` | `pid_nonweather_frac` |  | layer volume fraction with another PID code (`compute_pid_props`) |
| `dp.pid_missing_frac` | `pid_missing_frac` |  | layer volume fraction with no PID (`compute_pid_props`) |
| `dp.pid_vol_frac_liquid` | `pid_vol_frac_liquid` |  | layer volume fraction in the liquid PID classes (`compute_pid_props`) |
| `dp.pid_vol_frac_ice` | `pid_vol_frac_ice` |  | layer volume fraction in the ice PID classes (`compute_pid_props`) |
| `dp.pid_vol_frac_mixed` | `pid_vol_frac_mixed` |  | layer volume fraction in the mixed-phase PID classes (`compute_pid_props`) |
| `dp.pid_vol_frac_graupel` | `pid_vol_frac_graupel` |  | layer volume fraction in the graupel PID classes (`compute_pid_props`) |
| `dp.pid_vol_frac_hail` | `pid_vol_frac_hail` |  | layer volume fraction in the hail PID classes (`compute_pid_props`) |
| `dp.pid_dominant` | `pid_dominant` |  | PID code of the weather class with the most volume in the layer, ties to the first in `pid_classes`; missing for a layer with no weather class (`compute_pid_props`) |
| `dp.pid_dominant_frac` | `pid_dominant_frac` |  | layer volume fraction in the dominant PID class (`compute_pid_props`) |
| `dp.pid_dominant_group` | `pid_dominant_group` |  | PID group with the most volume in the layer: 1 liquid, 2 ice, 3 mixed, 4 graupel, 5 hail, ties to the first; a class may be in more than one group (`compute_pid_props`) |
| `dp.convective_frac` | `convective_frac` |  | layer volume fraction with a convective echo type (`compute_echo_type_props`) |
| `dp.stratiform_frac` | `stratiform_frac` |  | layer volume fraction with a stratiform echo type (`compute_echo_type_props`) |
| `dp.echo_type_missing_frac` | `echo_type_missing_frac` |  | layer volume fraction with no echo type (`compute_echo_type_props`) |
| `dp.zdr_mean` | `zdr_mean` | dB | mean ZDR of the storm cells in the layer (`compute_zdr_kdp_columns`) |
| `dp.kdp_mean` | `kdp_mean` | deg/km | mean KDP of the storm cells in the layer (`compute_zdr_kdp_columns`) |

### 1.8 Shape

The storm's shape: the projected area polygon in `storms/gprops`,
and the runs of grid cells in x: in `storms/proj_runs`, the storm's
projected area (`n_proj_runs` rows from `proj_runs_offset`), always;
in `storms/runs`, the storm's 3-D cells (`n_runs` rows from
`runs_offset`), with `store_storm_runs`.

| Name | Units | Description |
|---|---|---|
| `proj_area_polygon` | grid_units | lengths of rays from proj area centroid to polygon vertices; dimension `n_poly`, the rays at equal azimuth steps from `poly_start_az` |

`RunRow`, in `storms/runs` and `storms/proj_runs`:

| Name | Units | Description |
|---|---|---|
| `run_ix` |  | run start x index |
| `run_iy` |  | run y index |
| `run_iz` |  | run z index |
| `run_len` |  | run length |

## 2. Track properties

The `tracks` group of the tracks file. A storm on a track has an
entry; the entries of a simple track (a storm followed from scan to
scan, with no merger or split) make it up; the simple tracks joined
by mergers and splits make a complex track. Track numbers restart
each day.

### 2.1 Track entry

`EntryRow`, in `tracks/entries`: a row per storm on a track, keyed
by the storm's row in the storms file.

| Name | Units | Description |
|---|---|---|
| `time` | seconds since 1970-01-01T00:00:00 | entry time |
| `time_origin` | seconds since 1970-01-01T00:00:00 | time of first storm in any branch |
| `scan_origin` |  | scan of first storm in any branch |
| `scan_num` |  | scan number |
| `storm_num` |  | storm number in scan |
| `simple_track_num` |  | simple track number |
| `complex_track_num` |  | complex track number |
| `history_in_scans` | scans | history |
| `history_in_secs` | seconds | history |
| `duration_in_scans` | scans | simple track duration |
| `duration_in_secs` | seconds | simple track duration |
| `forecast_valid` |  | flag: forecast valid |

### 2.2 Rates of change and motion

`EntryRow::dval_dt` (`FcastProps`), in `tracks/entries`, prefixed
`entry_dval_dt_`: the rate of change of each forecast property, per
hour, from which the forecast is made (value + rate x lead time); and
the storm's smoothed motion, which is a value, not a rate.

| Software name | NetCDF name | Units | Description |
|---|---|---|---|
| `dval_dt.proj_area_centroid_x` | `entry_dval_dt_proj_area_centroid_x` | km/hr | rate of change of proj area centroid x |
| `dval_dt.proj_area_centroid_y` | `entry_dval_dt_proj_area_centroid_y` | km/hr | rate of change of proj area centroid y |
| `dval_dt.vol_centroid_z` | `entry_dval_dt_vol_centroid_z` | km/hr | rate of change of volume centroid z |
| `dval_dt.refl_centroid_z` | `entry_dval_dt_refl_centroid_z` | km/hr | rate of change of reflectivity centroid z |
| `dval_dt.top` | `entry_dval_dt_top` | km/hr | rate of change of storm top |
| `dval_dt.dbz_max` | `entry_dval_dt_dbz_max` | dBZ/hr | rate of change of max reflectivity |
| `dval_dt.volume` | `entry_dval_dt_volume` | km3/hr | rate of change of storm volume |
| `dval_dt.precip_flux` | `entry_dval_dt_precip_flux` | (m3/s)/hr | rate of change of precip flux |
| `dval_dt.mass` | `entry_dval_dt_mass` | ktons/hr | rate of change of storm mass |
| `dval_dt.proj_area` | `entry_dval_dt_proj_area` | km2/hr | rate of change of projected area |
| `dval_dt.smoothed_proj_area_centroid_x` | `entry_dval_dt_smoothed_proj_area_centroid_x` | km/hr | rate of change of smoothed proj area centroid x |
| `dval_dt.smoothed_proj_area_centroid_y` | `entry_dval_dt_smoothed_proj_area_centroid_y` | km/hr | rate of change of smoothed proj area centroid y |
| `dval_dt.smoothed_speed` | `entry_dval_dt_smoothed_speed` | km/hr | smoothed storm speed (a value, not a rate) |
| `dval_dt.smoothed_direction` | `entry_dval_dt_smoothed_direction` | deg | smoothed storm direction of motion, degrees true (a value, not a rate) |

### 2.3 Simple track

`SimpleTrackRow`, in `tracks/simple`: a row per simple track,
indexed by `simple_track_num`. Its parents and children (mergers and
splits) are in the same group (`parents`, `children`, with their
counts and offsets).

| Name | Units | Description |
|---|---|---|
| `start_time` | seconds since 1970-01-01T00:00:00 | start time |
| `end_time` | seconds since 1970-01-01T00:00:00 | end time |
| `last_descendant_end_time` | seconds since 1970-01-01T00:00:00 | end time of last descendant *(not computed by TitanDP)* |
| `time_origin` | seconds since 1970-01-01T00:00:00 | time of first storm in any branch |
| `simple_track_num` |  | simple track number |
| `complex_track_num` |  | complex track number |
| `last_descendant_simple_track_num` |  | simple track number of last descendant *(not computed by TitanDP)* |
| `start_scan` |  | start scan |
| `end_scan` |  | end scan |
| `last_descendant_end_scan` |  | end scan of last descendant *(not computed by TitanDP)* |
| `scan_origin` |  | scan of first storm in any branch |
| `history_in_scans` | scans | history |
| `history_in_secs` | seconds | history |
| `duration_in_scans` | scans | duration |
| `duration_in_secs` | seconds | duration |

### 2.4 Complex track

`ComplexTrackRow`, in `tracks/complex`: a row per complex track.

| Name | Units | Description |
|---|---|---|
| `start_time` | seconds since 1970-01-01T00:00:00 | start time |
| `end_time` | seconds since 1970-01-01T00:00:00 | end time |
| `complex_track_num` |  | complex track number |
| `n_simple_tracks` |  | number of simple tracks |
| `start_scan` |  | start scan |
| `end_scan` |  | end scan |
| `duration_in_scans` | scans | duration |
| `duration_in_secs` | seconds | duration |
| `n_top_missing` |  | number of scans with top missing *(not computed by TitanDP)* |
| `n_range_limited` |  | number of scans range limited *(not computed by TitanDP)* |
| `start_missing` |  | flag: storm existed when sampling began *(not computed by TitanDP)* |
| `end_missing` |  | flag: storm existed when sampling ended *(not computed by TitanDP)* |
| `n_samples_for_forecast_stats` |  | number of samples for forecast stats *(not computed by TitanDP)* |
| `volume_at_start_of_sampling` | km3 | volume when sampling began *(not computed by TitanDP)* |
| `volume_at_end_of_sampling` | km3 | volume when sampling ended *(not computed by TitanDP)* |

### 2.5 Forecast verification

`ComplexTrackRow`, in `tracks/complex`, embedded structs: the
verification of the track's forecasts, as in the TITAN v5 track file:
the contingency counts of the ellipse and polygon forecasts, and the
bias and RMS error of each forecast property. Kept for v5
compatibility; TitanDP does not verify forecasts, so they are 0.

| Software name | NetCDF name | Units | Description |
|---|---|---|---|
| `ellipse_verify.n_success` | `ellipse_forecast_n_success` |  | ellipse forecast verification: number of successes |
| `ellipse_verify.n_failure` | `ellipse_forecast_n_failure` |  | ellipse forecast verification: number of failures |
| `ellipse_verify.n_false_alarm` | `ellipse_forecast_n_false_alarm` |  | ellipse forecast verification: number of false alarms |
| `polygon_verify.n_success` | `polygon_forecast_n_success` |  | polygon forecast verification: number of successes |
| `polygon_verify.n_failure` | `polygon_forecast_n_failure` |  | polygon forecast verification: number of failures |
| `polygon_verify.n_false_alarm` | `polygon_forecast_n_false_alarm` |  | polygon forecast verification: number of false alarms |
| `forecast_bias.proj_area_centroid_x` | `forecast_bias_proj_area_centroid_x` | km | forecast bias: proj area centroid x |
| `forecast_bias.proj_area_centroid_y` | `forecast_bias_proj_area_centroid_y` | km | forecast bias: proj area centroid y |
| `forecast_bias.vol_centroid_z` | `forecast_bias_vol_centroid_z` | km | forecast bias: volume centroid z |
| `forecast_bias.refl_centroid_z` | `forecast_bias_refl_centroid_z` | km | forecast bias: reflectivity centroid z |
| `forecast_bias.top` | `forecast_bias_top` | km | forecast bias: storm top |
| `forecast_bias.dbz_max` | `forecast_bias_dbz_max` | dBZ | forecast bias: max reflectivity |
| `forecast_bias.volume` | `forecast_bias_volume` | km3 | forecast bias: storm volume |
| `forecast_bias.precip_flux` | `forecast_bias_precip_flux` | m3/s | forecast bias: precip flux |
| `forecast_bias.mass` | `forecast_bias_mass` | ktons | forecast bias: storm mass |
| `forecast_bias.proj_area` | `forecast_bias_proj_area` | km2 | forecast bias: projected area |
| `forecast_bias.smoothed_proj_area_centroid_x` | `forecast_bias_smoothed_proj_area_centroid_x` | km | forecast bias: smoothed proj area centroid x |
| `forecast_bias.smoothed_proj_area_centroid_y` | `forecast_bias_smoothed_proj_area_centroid_y` | km | forecast bias: smoothed proj area centroid y |
| `forecast_bias.smoothed_speed` | `forecast_bias_smoothed_speed` | km/hr | forecast bias: smoothed storm speed |
| `forecast_bias.smoothed_direction` | `forecast_bias_smoothed_direction` | deg | forecast bias: smoothed storm direction of motion, degrees true |
| `forecast_rmse.proj_area_centroid_x` | `forecast_rmse_proj_area_centroid_x` | km | forecast rmse: proj area centroid x |
| `forecast_rmse.proj_area_centroid_y` | `forecast_rmse_proj_area_centroid_y` | km | forecast rmse: proj area centroid y |
| `forecast_rmse.vol_centroid_z` | `forecast_rmse_vol_centroid_z` | km | forecast rmse: volume centroid z |
| `forecast_rmse.refl_centroid_z` | `forecast_rmse_refl_centroid_z` | km | forecast rmse: reflectivity centroid z |
| `forecast_rmse.top` | `forecast_rmse_top` | km | forecast rmse: storm top |
| `forecast_rmse.dbz_max` | `forecast_rmse_dbz_max` | dBZ | forecast rmse: max reflectivity |
| `forecast_rmse.volume` | `forecast_rmse_volume` | km3 | forecast rmse: storm volume |
| `forecast_rmse.precip_flux` | `forecast_rmse_precip_flux` | m3/s | forecast rmse: precip flux |
| `forecast_rmse.mass` | `forecast_rmse_mass` | ktons | forecast rmse: storm mass |
| `forecast_rmse.proj_area` | `forecast_rmse_proj_area` | km2 | forecast rmse: projected area |
| `forecast_rmse.smoothed_proj_area_centroid_x` | `forecast_rmse_smoothed_proj_area_centroid_x` | km | forecast rmse: smoothed proj area centroid x |
| `forecast_rmse.smoothed_proj_area_centroid_y` | `forecast_rmse_smoothed_proj_area_centroid_y` | km | forecast rmse: smoothed proj area centroid y |
| `forecast_rmse.smoothed_speed` | `forecast_rmse_smoothed_speed` | km/hr | forecast rmse: smoothed storm speed |
| `forecast_rmse.smoothed_direction` | `forecast_rmse_smoothed_direction` | deg | forecast rmse: smoothed storm direction of motion, degrees true |
