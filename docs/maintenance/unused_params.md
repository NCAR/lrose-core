# Unused TDRP parameters: candidates

Written by `tools/findUnusedParams.py` (version 2), 2026-12-22, from lrose-core `cfb0aa4b3`, with the build check. See [unused_params_plan.md](./unused_params_plan.md).

Every entry is a candidate to check, not a parameter to delete. **No reference**: no member access of the parameter in its app's own sources. *Elsewhere* counts other app and library dirs with a member of the same name; 0 ranks first. *Build*: **confirmed** if the app builds without the parameter, **read** if a compiler error named it (the search missed a reference; not a candidate), **unchecked** if the build failed for another reason; empty if no build check was run.

| Group | Apps | Parameters | No reference | Confirmed | Read | Unchecked |
|---|---:|---:|---:|---:|---:|---:|
| radar | 87 | 3768 | 134 | 134 | 0 | 0 |

## radar

### codebase/apps/radar/src/AcGeorefCompare

1 of 29 parameters have no reference.
Build check: built without 1 of 1 candidates

| Parameter | paramdef | Elsewhere | Build | Category | Verdict | Notes |
|---|---|---:|---|---|---|---|
| `print_single_period_stats` | paramdef.AcGeorefCompare:168 | 0 | confirmed | no reference | | |

### codebase/apps/radar/src/AltCpCompute

1 of 76 parameters have no reference.
Build check: built without 1 of 1 candidates

| Parameter | paramdef | Elsewhere | Build | Category | Verdict | Notes |
|---|---|---:|---|---|---|---|
| `n_pairs_for_time_series_mode` | paramdef.AltCpCompute:373 | 0 | confirmed | no reference | | |

### codebase/apps/radar/src/CalCompute

1 of 16 parameters have no reference.
Build check: built without 1 of 1 candidates

| Parameter | paramdef | Elsewhere | Build | Category | Verdict | Notes |
|---|---|---:|---|---|---|---|
| `output_dir` | paramdef.CalCompute:153 | 89 | confirmed | no reference | | |

### codebase/apps/radar/src/CedricPrint

6 of 9 parameters have no reference.
Build check: built without 6 of 6 candidates

| Parameter | paramdef | Elsewhere | Build | Category | Verdict | Notes |
|---|---|---:|---|---|---|---|
| `save_no_print` | paramdef.CedricPrint:72 | 0 | confirmed | no reference | | |
| `save_dir` | paramdef.CedricPrint:78 | 0 | confirmed | no reference | | |
| `save_to_file` | paramdef.CedricPrint:66 | 1 | confirmed | no reference | | |
| `set_field_names` | paramdef.CedricPrint:36 | 4 | confirmed | no reference | | |
| `field_names` | paramdef.CedricPrint:41 | 15 | confirmed | no reference | | |
| `debug` | paramdef.CedricPrint:19 | 444 | confirmed | no reference | | |

### codebase/apps/radar/src/ChillCal2Xml

2 of 34 parameters have no reference.
Build check: built without 2 of 2 candidates

| Parameter | paramdef | Elsewhere | Build | Category | Verdict | Notes |
|---|---|---:|---|---|---|---|
| `testPowerHDbm` | paramdef.ChillCal2Xml:186 | 0 | confirmed | no reference | | |
| `testPowerVDbm` | paramdef.ChillCal2Xml:191 | 0 | confirmed | no reference | | |

### codebase/apps/radar/src/ChillTsFile2Fmq

2 of 23 parameters have no reference.
Build check: built without 2 of 2 candidates

| Parameter | paramdef | Elsewhere | Build | Category | Verdict | Notes |
|---|---|---:|---|---|---|---|
| `n_pulses_per_info` | paramdef.ChillTsFile2Fmq:143 | 1 | confirmed | no reference | | |
| `data_mapper_report_interval` | paramdef.ChillTsFile2Fmq:149 | 21 | confirmed | no reference | | |

### codebase/apps/radar/src/CmdVerify

1 of 19 parameters have no reference.
Build check: built without 1 of 1 candidates

| Parameter | paramdef | Elsewhere | Build | Category | Verdict | Notes |
|---|---|---:|---|---|---|---|
| `set_ngates_constant` | paramdef.CmdVerify:82 | 10 | confirmed | no reference | | |

### codebase/apps/radar/src/Colide

4 of 12 parameters have no reference.
Derived from a TDRP class (Parms : Params): bare names were counted, so this list may be short.
Build check: built without 4 of 4 candidates

| Parameter | paramdef | Elsewhere | Build | Category | Verdict | Notes |
|---|---|---:|---|---|---|---|
| `fixed_const` | paramdef.Colide:14 | 0 | confirmed | no reference | | |
| `user_data` | paramdef.Colide:20 | 0 | confirmed | no reference | | |
| `volume_before_filter` | paramdef.Colide:26 | 0 | confirmed | no reference | | |
| `volume_after_filter` | paramdef.Colide:100 | 0 | confirmed | no reference | | |

### codebase/apps/radar/src/Cov2Mom

1 of 14 parameters have no reference.
Build check: built without 1 of 1 candidates

| Parameter | paramdef | Elsewhere | Build | Category | Verdict | Notes |
|---|---|---:|---|---|---|---|
| `change_aiq_sign` | paramdef.Cov2Mom:190 | 3 | confirmed | no reference | | |

### codebase/apps/radar/src/DowSendFreq

1 of 16 parameters have no reference.
Build check: built without 1 of 1 candidates

| Parameter | paramdef | Elsewhere | Build | Category | Verdict | Notes |
|---|---|---:|---|---|---|---|
| `output_interval_secs` | paramdef.DowSendFreq:102 | 0 | confirmed | no reference | | |

### codebase/apps/displays/src/HawkEdit

5 of 144 parameters have no reference.
Build check: built without 5 of 5 candidates

| Parameter | paramdef | Elsewhere | Build | Category | Verdict | Notes |
|---|---|---:|---|---|---|---|
| `bscan_subsec_precision` | paramdef.HawkEdit:658 | 0 | confirmed | no reference | | |
| `rhi_main_legend_pos` | paramdef.HawkEdit:618 | 1 | confirmed | no reference | | |
| `background_render_mins` | paramdef.HawkEdit:314 | 2 | confirmed | no reference | | |
| `register_with_procmap` | paramdef.HawkEdit:48 | 43 | confirmed | no reference | | |
| `instance` | paramdef.HawkEdit:54 | 403 | confirmed | no reference | | |

### codebase/apps/displays/src/HawkEye

2 of 150 parameters have no reference.
Build check: built without 2 of 2 candidates

| Parameter | paramdef | Elsewhere | Build | Category | Verdict | Notes |
|---|---|---:|---|---|---|---|
| `bscan_subsec_precision` | paramdef.HawkEye:677 | 0 | confirmed | no reference | | |
| `rhi_main_legend_pos` | paramdef.HawkEye:637 | 1 | confirmed | no reference | | |

### codebase/apps/radar/src/HcrMomentsCombine

2 of 35 parameters have no reference.
Build check: built without 2 of 2 candidates

| Parameter | paramdef | Elsewhere | Build | Category | Verdict | Notes |
|---|---|---:|---|---|---|---|
| `combine_mode` | paramdef.HcrMomentsCombine:82 | 0 | confirmed | no reference | | |
| `perform_velocity_unfolding` | paramdef.HcrMomentsCombine:192 | 0 | confirmed | no reference | | |

### codebase/apps/radar/src/HcrShortLongCombine

3 of 39 parameters have no reference.
Build check: built without 3 of 3 candidates

| Parameter | paramdef | Elsewhere | Build | Category | Verdict | Notes |
|---|---|---:|---|---|---|---|
| `perform_velocity_unfolding` | paramdef.HcrShortLongCombine:293 | 0 | confirmed | no reference | | |
| `set_max_range` | paramdef.HcrShortLongCombine:185 | 24 | confirmed | no reference | | |
| `max_range_km` | paramdef.HcrShortLongCombine:190 | 30 | confirmed | no reference | | |

### codebase/apps/radar/src/HcrTs2Moments

2 of 87 parameters have no reference.
Build check: built without 2 of 2 candidates

| Parameter | paramdef | Elsewhere | Build | Category | Verdict | Notes |
|---|---|---:|---|---|---|---|
| `override_primary_axis` | paramdef.HcrTs2Moments:161 | 4 | confirmed | no reference | | |
| `beam_wait_msecs` | paramdef.HcrTs2Moments:775 | 11 | confirmed | no reference | | |

### codebase/apps/radar/src/HcrVelCorrect

1 of 55 parameters have no reference.
Build check: built without 1 of 1 candidates

| Parameter | paramdef | Elsewhere | Build | Category | Verdict | Notes |
|---|---|---:|---|---|---|---|
| `write_results_to_stdout` | paramdef.HcrVelCorrect:29 | 1 | confirmed | no reference | | |

### codebase/apps/radar/src/Hsrl2Radx

5 of 102 parameters have no reference.
Build check: built without 5 of 5 candidates

| Parameter | paramdef | Elsewhere | Build | Category | Verdict | Notes |
|---|---|---:|---|---|---|---|
| `rate_censoring_threshold` | paramdef.Hsrl2Radx:376 | 0 | confirmed | no reference | | |
| `apply_speckle_filter` | paramdef.Hsrl2Radx:382 | 0 | confirmed | no reference | | |
| `speckle_filter_len` | paramdef.Hsrl2Radx:388 | 0 | confirmed | no reference | | |
| `mhayman_combine_bins_on_read` | paramdef.Hsrl2Radx:398 | 0 | confirmed | no reference | | |
| `mhayman_n_bins_per_gate` | paramdef.Hsrl2Radx:404 | 0 | confirmed | no reference | | |

### codebase/apps/radar/src/HsrlMon

2 of 24 parameters have no reference.
Build check: built without 2 of 2 candidates

| Parameter | paramdef | Elsewhere | Build | Category | Verdict | Notes |
|---|---|---:|---|---|---|---|
| `file_prefix` | paramdef.HsrlMon:86 | 0 | confirmed | no reference | | |
| `file_ext` | paramdef.HsrlMon:92 | 4 | confirmed | no reference | | |

### codebase/apps/radar/src/IntfRemove

1 of 24 parameters have no reference.
Build check: built without 1 of 1 candidates

| Parameter | paramdef | Elsewhere | Build | Category | Verdict | Notes |
|---|---|---:|---|---|---|---|
| `mode_threshold` | paramdef.IntfRemove:104 | 0 | confirmed | no reference | | |

### codebase/apps/displays/src/IpsEye

2 of 129 parameters have no reference.
Build check: built without 2 of 2 candidates

| Parameter | paramdef | Elsewhere | Build | Category | Verdict | Notes |
|---|---|---:|---|---|---|---|
| `axes_label_color` | paramdef.IpsEye:395 | 0 | confirmed | no reference | | |
| `bscan_subsec_precision` | paramdef.IpsEye:608 | 0 | confirmed | no reference | | |

### codebase/apps/radar/src/IpsTs2Moments

9 of 76 parameters have no reference.
Build check: built without 9 of 9 candidates

| Parameter | paramdef | Elsewhere | Build | Category | Verdict | Notes |
|---|---|---:|---|---|---|---|
| `cal_recheck_period` | paramdef.IpsTs2Moments:337 | 0 | confirmed | no reference | | |
| `specify_coefficients_for_attenuation_correction` | paramdef.IpsTs2Moments:448 | 0 | confirmed | no reference | | |
| `dbz_attenuation_coefficient` | paramdef.IpsTs2Moments:454 | 0 | confirmed | no reference | | |
| `dbz_attenuation_exponent` | paramdef.IpsTs2Moments:460 | 0 | confirmed | no reference | | |
| `zdr_attenuation_coefficient` | paramdef.IpsTs2Moments:466 | 0 | confirmed | no reference | | |
| `zdr_attenuation_exponent` | paramdef.IpsTs2Moments:472 | 0 | confirmed | no reference | | |
| `check_for_missing_pulses` | paramdef.IpsTs2Moments:233 | 4 | confirmed | no reference | | |
| `use_ldata_info_file` | paramdef.IpsTs2Moments:91 | 14 | confirmed | no reference | | |
| `max_realtime_valid_age` | paramdef.IpsTs2Moments:97 | 78 | confirmed | no reference | | |

### codebase/apps/radar/src/IpsTs2NetCDF

1 of 15 parameters have no reference.
Build check: built without 1 of 1 candidates

| Parameter | paramdef | Elsewhere | Build | Category | Verdict | Notes |
|---|---|---:|---|---|---|---|
| `one_file_only` | paramdef.IpsTs2NetCDF:129 | 3 | confirmed | no reference | | |

### codebase/apps/radar/src/IpsTsPrint

4 of 42 parameters have no reference.
Build check: built without 4 of 4 candidates

| Parameter | paramdef | Elsewhere | Build | Category | Verdict | Notes |
|---|---|---:|---|---|---|---|
| `packing_scale` | paramdef.IpsTsPrint:288 | 0 | confirmed | no reference | | |
| `packing_offset` | paramdef.IpsTsPrint:294 | 0 | confirmed | no reference | | |
| `print_burst_iq` | paramdef.IpsTsPrint:115 | 1 | confirmed | no reference | | |
| `invert_hv_flag` | paramdef.IpsTsPrint:196 | 10 | confirmed | no reference | | |

### codebase/apps/radar/src/IpsTsSim

1 of 30 parameters have no reference.
Build check: built without 1 of 1 candidates

| Parameter | paramdef | Elsewhere | Build | Category | Verdict | Notes |
|---|---|---:|---|---|---|---|
| `udp_n_channels` | paramdef.IpsTsSim:100 | 0 | confirmed | no reference | | |

### codebase/apps/radar/src/Iq2Dsr

15 of 276 parameters have no reference.
Build check: built without 15 of 15 candidates

| Parameter | paramdef | Elsewhere | Build | Category | Verdict | Notes |
|---|---|---:|---|---|---|---|
| `cal_recheck_period` | paramdef.Iq2Dsr:790 | 0 | confirmed | no reference | | |
| `noise_mon_tag_main` | paramdef.Iq2Dsr:1011 | 0 | confirmed | no reference | | |
| `specify_coefficients_for_attenuation_correction` | paramdef.Iq2Dsr:1070 | 0 | confirmed | no reference | | |
| `dbz_attenuation_coefficient` | paramdef.Iq2Dsr:1076 | 0 | confirmed | no reference | | |
| `dbz_attenuation_exponent` | paramdef.Iq2Dsr:1082 | 0 | confirmed | no reference | | |
| `zdr_attenuation_coefficient` | paramdef.Iq2Dsr:1088 | 0 | confirmed | no reference | | |
| `zdr_attenuation_exponent` | paramdef.Iq2Dsr:1094 | 0 | confirmed | no reference | | |
| `phase_decoding_ntrips_save` | paramdef.Iq2Dsr:1511 | 0 | confirmed | no reference | | |
| `selected_region` | paramdef.Iq2Dsr:2556 | 0 | confirmed | no reference | | |
| `do_selected_print` | paramdef.Iq2Dsr:2570 | 0 | confirmed | no reference | | |
| `write_individual_spectra_files` | paramdef.Iq2Dsr:2583 | 0 | confirmed | no reference | | |
| `min_snr_for_combined_spectra_file` | paramdef.Iq2Dsr:2597 | 0 | confirmed | no reference | | |
| `override_primary_axis` | paramdef.Iq2Dsr:278 | 4 | confirmed | no reference | | |
| `use_ldata_info_file` | paramdef.Iq2Dsr:90 | 14 | confirmed | no reference | | |
| `max_realtime_valid_age` | paramdef.Iq2Dsr:96 | 78 | confirmed | no reference | | |

### codebase/apps/displays/src/Lucid

2 of 261 parameters have no reference.
Build check: built without 2 of 2 candidates

| Parameter | paramdef | Elsewhere | Build | Category | Verdict | Notes |
|---|---|---:|---|---|---|---|
| `height_scaler` | paramdef.Cidd_terrain:49 | 1 | confirmed | no reference | | |
| `land_use_render_method` | paramdef.Cidd_terrain:77 | 1 | confirmed | no reference | | |

### codebase/apps/radar/src/MdvFold

1 of 11 parameters have no reference.
Build check: built without 1 of 1 candidates

| Parameter | paramdef | Elsewhere | Build | Category | Verdict | Notes |
|---|---|---:|---|---|---|---|
| `encoding_type` | paramdef.MdvFold:102 | 112 | confirmed | no reference | | |

### codebase/apps/radar/src/MdvRadarShear

2 of 29 parameters have no reference.
Build check: built without 2 of 2 candidates

| Parameter | paramdef | Elsewhere | Build | Category | Verdict | Notes |
|---|---|---:|---|---|---|---|
| `censor_min_value` | paramdef.MdvRadarShear:146 | 2 | confirmed | no reference | | |
| `censor_max_value` | paramdef.MdvRadarShear:152 | 2 | confirmed | no reference | | |

### codebase/apps/radar/src/NexradPowerStats

1 of 4 parameters have no reference.
Build check: built without 1 of 1 candidates

| Parameter | paramdef | Elsewhere | Build | Category | Verdict | Notes |
|---|---|---:|---|---|---|---|
| `instance` | paramdef.NexradPowerStats:29 | 403 | confirmed | no reference | | |

### codebase/apps/radar/src/NoiseMon

2 of 32 parameters have no reference.
Build check: built without 2 of 2 candidates

| Parameter | paramdef | Elsewhere | Build | Category | Verdict | Notes |
|---|---|---:|---|---|---|---|
| `min_elevation_deg` | paramdef.NoiseMon:206 | 1 | confirmed | no reference | | |
| `min_elevation` | paramdef.NoiseMon:121 | 2 | confirmed | no reference | | |

### codebase/apps/radar/src/PidZdrStats

3 of 28 parameters have no reference.
Build check: built without 3 of 3 candidates

| Parameter | paramdef | Elsewhere | Build | Category | Verdict | Notes |
|---|---|---:|---|---|---|---|
| `pid_min_gate_run` | paramdef.PidZdrStats:116 | 0 | confirmed | no reference | | |
| `pid_min_npoints_valid` | paramdef.PidZdrStats:122 | 0 | confirmed | no reference | | |
| `write_results_to_spdb` | paramdef.PidZdrStats:410 | 5 | confirmed | no reference | | |

### codebase/apps/radar/src/PointingCpCompute

1 of 24 parameters have no reference.
Build check: built without 1 of 1 candidates

| Parameter | paramdef | Elsewhere | Build | Category | Verdict | Notes |
|---|---|---:|---|---|---|---|
| `delta_snr` | paramdef.PointingCpCompute:139 | 0 | confirmed | no reference | | |

### codebase/apps/radar/src/Qmap2Cidd

1 of 2 parameters have no reference.
Build check: built without 1 of 1 candidates

| Parameter | paramdef | Elsewhere | Build | Category | Verdict | Notes |
|---|---|---:|---|---|---|---|
| `debug` | paramdef.Qmap2Cidd:19 | 444 | confirmed | no reference | | |

### codebase/apps/radar/src/RadarCal

2 of 13 parameters have no reference.
Build check: built without 2 of 2 candidates

| Parameter | paramdef | Elsewhere | Build | Category | Verdict | Notes |
|---|---|---:|---|---|---|---|
| `append_to_global_results_file` | paramdef.RadarCal:94 | 1 | confirmed | no reference | | |
| `global_file_name` | paramdef.RadarCal:99 | 1 | confirmed | no reference | | |

### codebase/apps/radar/src/RadarMdvCompare

1 of 38 parameters have no reference.
Build check: built without 1 of 1 candidates

| Parameter | paramdef | Elsewhere | Build | Category | Verdict | Notes |
|---|---|---:|---|---|---|---|
| `min_time_between_file_triggers` | paramdef.RadarMdvCompare:76 | 1 | confirmed | no reference | | |

### codebase/apps/radar/src/RadxDealias

2 of 51 parameters have no reference.
Build check: built without 2 of 2 candidates

| Parameter | paramdef | Elsewhere | Build | Category | Verdict | Notes |
|---|---|---:|---|---|---|---|
| `sounding_location_name` | paramdef.RadxDealias:322 | 4 | confirmed | no reference | | |
| `output_filename_prefix` | paramdef.RadxDealias:65 | 10 | confirmed | no reference | | |

### codebase/apps/radar/src/SimCpCompute

2 of 28 parameters have no reference.
Build check: built without 2 of 2 candidates

| Parameter | paramdef | Elsewhere | Build | Category | Verdict | Notes |
|---|---|---:|---|---|---|---|
| `delta_snr` | paramdef.SimCpCompute:128 | 0 | confirmed | no reference | | |
| `atmos_attenuation` | paramdef.SimCpCompute:202 | 1 | confirmed | no reference | | |

### codebase/apps/radar/src/SpectraPrint

4 of 44 parameters have no reference.
Build check: built without 4 of 4 candidates

| Parameter | paramdef | Elsewhere | Build | Category | Verdict | Notes |
|---|---|---:|---|---|---|---|
| `min_snr_for_spectra` | paramdef.SpectraPrint:260 | 0 | confirmed | no reference | | |
| `use_ldata_info_file` | paramdef.SpectraPrint:59 | 14 | confirmed | no reference | | |
| `max_realtime_valid_age` | paramdef.SpectraPrint:65 | 78 | confirmed | no reference | | |
| `input_dir` | paramdef.SpectraPrint:53 | 140 | confirmed | no reference | | |

### codebase/apps/displays/src/Sprite

11 of 190 parameters have no reference.
Build check: built without 11 of 11 candidates

| Parameter | paramdef | Elsewhere | Build | Category | Verdict | Notes |
|---|---|---:|---|---|---|---|
| `start_elevation` | paramdef.Sprite:118 | 0 | confirmed | no reference | | |
| `waterfall_tdbz_color_scale_name` | paramdef.Sprite:603 | 0 | confirmed | no reference | | |
| `waterfall_line_color` | paramdef.Sprite:710 | 0 | confirmed | no reference | | |
| `waterfall_fill_color` | paramdef.Sprite:721 | 0 | confirmed | no reference | | |
| `iqplot_fill_color` | paramdef.Sprite:925 | 0 | confirmed | no reference | | |
| `iqplot_draw_instrument_height_line` | paramdef.Sprite:985 | 0 | confirmed | no reference | | |
| `iqplot_main_legend_pos` | paramdef.Sprite:1011 | 0 | confirmed | no reference | | |
| `indexed_beams` | paramdef.Sprite:1147 | 0 | confirmed | no reference | | |
| `click_point_search_angle_error` | paramdef.Sprite:1360 | 0 | confirmed | no reference | | |
| `check_for_missing_pulses` | paramdef.Sprite:1177 | 4 | confirmed | no reference | | |
| `start_azimuth` | paramdef.Sprite:124 | 5 | confirmed | no reference | | |

### codebase/apps/radar/src/StormShapeSim

1 of 20 parameters have no reference.
Build check: built without 1 of 1 candidates

| Parameter | paramdef | Elsewhere | Build | Category | Verdict | Notes |
|---|---|---:|---|---|---|---|
| `scan_name` | paramdef.StormShapeSim:169 | 10 | confirmed | no reference | | |

### codebase/apps/radar/src/SunCal

2 of 101 parameters have no reference.
Build check: built without 2 of 2 candidates

| Parameter | paramdef | Elsewhere | Build | Category | Verdict | Notes |
|---|---|---:|---|---|---|---|
| `npoints_power_ranking` | paramdef.SunCal:445 | 0 | confirmed | no reference | | |
| `test_pulse_n_samples` | paramdef.SunCal:619 | 3 | confirmed | no reference | | |

### codebase/apps/radar/src/Ts2Moments

9 of 261 parameters have no reference.
Build check: built without 9 of 9 candidates

| Parameter | paramdef | Elsewhere | Build | Category | Verdict | Notes |
|---|---|---:|---|---|---|---|
| `cal_recheck_period` | paramdef.Ts2Moments:760 | 0 | confirmed | no reference | | |
| `noise_mon_tag_main` | paramdef.Ts2Moments:957 | 0 | confirmed | no reference | | |
| `specify_coefficients_for_attenuation_correction` | paramdef.Ts2Moments:1016 | 0 | confirmed | no reference | | |
| `dbz_attenuation_coefficient` | paramdef.Ts2Moments:1022 | 0 | confirmed | no reference | | |
| `dbz_attenuation_exponent` | paramdef.Ts2Moments:1028 | 0 | confirmed | no reference | | |
| `zdr_attenuation_coefficient` | paramdef.Ts2Moments:1034 | 0 | confirmed | no reference | | |
| `zdr_attenuation_exponent` | paramdef.Ts2Moments:1040 | 0 | confirmed | no reference | | |
| `phase_decoding_ntrips_save` | paramdef.Ts2Moments:1366 | 0 | confirmed | no reference | | |
| `override_primary_axis` | paramdef.Ts2Moments:262 | 4 | confirmed | no reference | | |

### codebase/apps/radar/src/TsFile2Fmq

2 of 39 parameters have no reference.
Build check: built without 2 of 2 candidates

| Parameter | paramdef | Elsewhere | Build | Category | Verdict | Notes |
|---|---|---:|---|---|---|---|
| `n_pulses_per_info` | paramdef.TsFile2Fmq:129 | 1 | confirmed | no reference | | |
| `data_mapper_report_interval` | paramdef.TsFile2Fmq:135 | 21 | confirmed | no reference | | |

### codebase/apps/radar/src/TsGamic2Iwrf

3 of 22 parameters have no reference.
Build check: built without 3 of 3 candidates

| Parameter | paramdef | Elsewhere | Build | Category | Verdict | Notes |
|---|---|---:|---|---|---|---|
| `add_scan_mode_to_file_name` | paramdef.TsGamic2Iwrf:238 | 4 | confirmed | no reference | | |
| `register_with_procmap` | paramdef.TsGamic2Iwrf:35 | 43 | confirmed | no reference | | |
| `instance` | paramdef.TsGamic2Iwrf:29 | 403 | confirmed | no reference | | |

### codebase/apps/radar/src/TsPrint

3 of 47 parameters have no reference.
Build check: built without 3 of 3 candidates

| Parameter | paramdef | Elsewhere | Build | Category | Verdict | Notes |
|---|---|---:|---|---|---|---|
| `packing_scale` | paramdef.TsPrint:305 | 0 | confirmed | no reference | | |
| `packing_offset` | paramdef.TsPrint:311 | 0 | confirmed | no reference | | |
| `invert_hv_flag` | paramdef.TsPrint:201 | 10 | confirmed | no reference | | |

### codebase/apps/radar/src/TsSim

3 of 15 parameters have no reference.
Build check: built without 3 of 3 candidates

| Parameter | paramdef | Elsewhere | Build | Category | Verdict | Notes |
|---|---|---:|---|---|---|---|
| `clut_power_dbm` | paramdef.TsSim:65 | 0 | confirmed | no reference | | |
| `clut_velocity` | paramdef.TsSim:70 | 0 | confirmed | no reference | | |
| `clut_width` | paramdef.TsSim:75 | 0 | confirmed | no reference | | |

### codebase/apps/radar/src/TsTcp2Fmq

1 of 27 parameters have no reference.
Build check: built without 1 of 1 candidates

| Parameter | paramdef | Elsewhere | Build | Category | Verdict | Notes |
|---|---|---:|---|---|---|---|
| `n_pulses_per_power_info` | paramdef.TsTcp2Fmq:174 | 0 | confirmed | no reference | | |

## Not built (unchecked)

These dirs are not listed with `lrose_add_app()`, so they were not checked further.
No candidates in: `codebase/apps/radar/src/Ecco/ResTestEcco`, `codebase/apps/radar/src/HcrVelCorrect/ReadEgm2008`, `codebase/apps/radar/src/RadarModelQc`, `codebase/apps/radar/src/TerrainHtServer`.

### codebase/apps/displays/src/HawkEye/legacy/HawkEyeGl

3 of 24 parameters have no reference.

| Parameter | paramdef | Elsewhere | Build | Category | Verdict | Notes |
|---|---|---:|---|---|---|---|
| `input_tcp_host` | paramdef.HawkEyeGl:62 | 5 |  | no reference | | |
| `input_tcp_port` | paramdef.HawkEyeGl:67 | 6 |  | no reference | | |
| `instance` | paramdef.HawkEyeGl:30 | 403 |  | no reference | | |

