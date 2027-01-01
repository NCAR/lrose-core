// *=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=* 
// ** Copyright UCAR (c) 1990 - 2026                                         
// ** University Corporation for Atmospheric Research (UCAR)                 
// ** National Center for Atmospheric Research (NCAR)                        
// ** Boulder, Colorado, USA                                                 
// ** BSD licence applies - redistribution and use in source and binary      
// ** forms, with or without modification, are permitted provided that       
// ** the following conditions are met:                                      
// ** 1) If the software is modified to produce derivative works,            
// ** such modified software should be clearly marked, so as not             
// ** to confuse it with the version available from UCAR.                    
// ** 2) Redistributions of source code must retain the above copyright      
// ** notice, this list of conditions and the following disclaimer.          
// ** 3) Redistributions in binary form must reproduce the above copyright   
// ** notice, this list of conditions and the following disclaimer in the    
// ** documentation and/or other materials provided with the distribution.   
// ** 4) Neither the name of UCAR nor the names of its contributors,         
// ** if any, may be used to endorse or promote products derived from        
// ** this software without specific prior written permission.               
// ** DISCLAIMER: THIS SOFTWARE IS PROVIDED "AS IS" AND WITHOUT ANY EXPRESS  
// ** OR IMPLIED WARRANTIES, INCLUDING, WITHOUT LIMITATION, THE IMPLIED      
// ** WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE.    
// *=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=* 
////////////////////////////////////////////////////////////////
// titan/dp/Rows.hh
//
// Row types of the TitanDP data model: one plain struct per table
// (design doc §3.1, §3.2), plus the parameter structs stored as group
// scalars.
//
// Members and their names are copied from TitanData (which keeps the
// v5 names), so the ported Titan algorithm code changes as little as
// possible. Differences from TitanData:
//
//  - Times are int64_t, not time_t, so the type in memory is the type
//    in the file on every platform.
//  - Types match the file exactly (float where the file has float),
//    so real-time tracking from memory and retracking from the file
//    see the same values (design doc §4.4).
//  - Hail metrics are plain gprops members, not a union.
//  - Values that are positions in the binary v5 files, or that are
//    derived from other data, are not held in memory: the track entry
//    linked-list offsets (prev/this/next/next_scan_entry_offset), the
//    simple track first_entry_offset, nparents/nchildren and the fixed
//    parent[8]/child[8] arrays (TrackSet holds parents and children as
//    ragged lists, design doc §5.1), and the scan first/last byte
//    offsets. The serializer writes the file variables that the
//    TitanData model has for these, as derived values (§3.1).
//  - The v5 lightning-count fields are dropped (not computed by
//    Titan, design doc §6.1), and so is gprops_union_type. TitanDP's
//    own lightning counts are in DpProps.
//  - Gprops embed DpProps: the derived storm properties added in
//    stage 2 (dual-pol, model, ECCO, terrain, lightning; storm
//    properties plan §4.1), stored with the prefix dp_.
//  - Verification results at the tracks-file level (TrackHeader
//    verify, forecast_bias, forecast_rmse) are left out until
//    verification is ported (deferred, plan D4). The per-complex-track
//    verification fields are kept.
//
// Layout rule: 8-byte members first, then 4-byte members and arrays
// or structs of them, so there is no padding between members; the
// only padding allowed is at the end of a struct. With that, the
// unit tests can check that every byte of a row is covered by its
// field table (design doc §3.2).
//
// All members are value-initialized to zero (like the v5 structs,
// which Titan clears with memset), except where noted: DpProps
// members start missing, since most are computed only if an option
// asks for them, and zero would read as a real value (no lightning,
// no column).
//
// Mike Dixon, EOL, NCAR, Boulder, CO, USA
// Dec 2026
//
////////////////////////////////////////////////////////////////

#ifndef TITANDP_ROWS_HH
#define TITANDP_ROWS_HH

#include <array>
#include <cstdint>
#include <titan/dp/Constants.hh>
#include <titan/dp/Grid.hh>

namespace titan_dp {

using PolyArray = std::array<float, kNPolySides>;
using WeightsArray = std::array<float, kMaxForecastWeights>;

/////////////////////////////////////////////////////////////
// Storm identification parameters.
// Scalars in the storms group of the storms file.

struct StormParams {

  // modes for computing precip, values as in
  // TitanData::StormParams::precip_mode_t. Named k... because v5
  // headers define macros with the v5 names.

  enum PrecipMode : int32_t {
    kPrecipFromColumnMax = 0,
    kPrecipAtSpecifiedHt = 1,
    kPrecipAtLowestValidHt = 2,
    kPrecipFromLowestAvailableRefl = 3
  };

  float low_dbz_threshold = 0.0f;
  float high_dbz_threshold = 0.0f;
  float dbz_hist_interval = 0.0f;
  float hail_dbz_threshold = 0.0f;
  float base_threshold = 0.0f;
  float top_threshold = 0.0f;
  float min_storm_size = 0.0f;
  float max_storm_size = 0.0f;
  float morphology_erosion_threshold = 0.0f;
  float morphology_refl_divisor = 0.0f;
  float min_radar_tops = 0.0f;
  float tops_edge_margin = 0.0f;
  float z_p_coeff = 0.0f;
  float z_p_exponent = 0.0f;
  float z_m_coeff = 0.0f;
  float z_m_exponent = 0.0f;
  float sectrip_vert_aspect = 0.0f;
  float sectrip_horiz_aspect = 0.0f;
  float sectrip_orientation_error = 0.0f;
  float poly_start_az = 0.0f;
  float poly_delta_az = 0.0f;
  float hail_z_m_coeff = 0.0f;
  float hail_z_m_exponent = 0.0f;
  float hail_mass_dbz_threshold = 0.0f;
  float tops_dbz_threshold = 0.0f;
  float precip_plane_ht = 0.0f;
  float low_convectivity_threshold = 0.0f;
  float high_convectivity_threshold = 0.0f;

  int32_t check_morphology = 0;
  int32_t check_tops = 0;
  int32_t vel_available = 0;
  int32_t n_poly_sides = kNPolySides;
  int32_t precip_computation_mode = kPrecipFromColumnMax;

};

/////////////////////////////////////////////////////////////
// Scan: one row per scan (volume), scans group.

struct ScanRow {

  int64_t time = 0;           // scan time, unix seconds
  int64_t gprops_offset = 0;  // row of the first storm of this scan in
                              // the gprops table (set by Dataset)

  Grid grid;                  // input grid for this scan

  float min_z = 0.0f;         // km MSL, ht of lowest layer
  float delta_z = 0.0f;       // km, layer thickness
  float ht_of_freezing = 0.0f; // km MSL
  int32_t scan_num = 0;       // set by Dataset
  int32_t nstorms = 0;        // set by Dataset

};

/////////////////////////////////////////////////////////////
// Derived storm properties with a fixed definition (storm properties
// plan §4.1, §5), embedded in gprops with the prefix dp_. Each group
// is computed only if its option is on, and is missing otherwise.
// Properties whose number or names come from class tables or other
// params (PID class and echo type fractions, field statistics,
// histograms, model profiles) are extension columns instead
// (ExtColumns.hh).
//
// Heights are km MSL unless the name says otherwise. Volume fractions
// are of the storm volume.

struct DpProps {

  // Source of the temperature used for a storm's temperature
  // properties (plan §3.2), in temp_source.

  enum TempSource : int32_t {
    kTempNone = 0,
    kTempFromInputVolume = 1,   // 3-D field in the input volume
    kTempFromModelData = 2,     // model data remapped to the radar grid
    kTempFromColumn = 3,        // the storm's model column profile
    kTempStandardAtmos = 4      // ICAO standard atmosphere
  };

  // DP precip flux, from the QPE or a 3-D precip rate field, over the
  // projected area (§5.1); the gprops precip_flux stays Z-R

  float precip_flux = kMissingFloat;             // m3/s
  float precip_rate_mean = kMissingFloat;        // mm/hr
  float precip_rate_max = kMissingFloat;         // mm/hr

  // temperature levels, means over the projected area (§5.2)

  float freezing_level_ht = kMissingFloat;       // km
  float ht_minus20 = kMissingFloat;              // km
  float divergence_level_ht = kMissingFloat;     // km
  float top_above_frz = kMissingFloat;           // km
  float base_below_frz = kMissingFloat;          // km
  float ht_of_dbz_max_above_frz = kMissingFloat; // km

  // temperature volume fractions and volumes (§5.3)

  float vol_frac_temp_above_0c = kMissingFloat;
  float vol_frac_temp_below_0c = kMissingFloat;
  float vol_frac_mixed_phase_layer = kMissingFloat;  // 0C to divergence level
  float vol_frac_above_div_level = kMissingFloat;
  float vol_frac_temp_missing = kMissingFloat;
  float vol_above_frz = kMissingFloat;           // km3
  float vol_mixed_phase_layer = kMissingFloat;   // km3

  // PID (§5.4): fractions of the storm volume with a weather class,
  // another code, and no PID (they add to 1), and in each group of the
  // class table (in dp_params); the per-class fractions are a 2-D
  // extension column

  float pid_weather_frac = kMissingFloat;
  float pid_nonweather_frac = kMissingFloat;
  float pid_missing_frac = kMissingFloat;
  float pid_vol_frac_liquid = kMissingFloat;
  float pid_vol_frac_ice = kMissingFloat;
  float pid_vol_frac_mixed = kMissingFloat;
  float pid_vol_frac_graupel = kMissingFloat;
  float pid_vol_frac_hail = kMissingFloat;
  // graupel and hail volume between the freezing and divergence
  // levels (the charging region), and the top of the hail classes
  float graupel_hail_vol_mixed_phase = kMissingFloat;  // km3
  float hail_top_ht = kMissingFloat;             // km

  // echo type (§5.5): fractions of the storm volume, and of the
  // projected area by the column's largest echo type, that are
  // convective, stratiform or have no echo type; the per-type
  // fractions are 2-D extension columns

  float convective_vol_frac = kMissingFloat;
  float stratiform_vol_frac = kMissingFloat;
  float echo_type_missing_frac = kMissingFloat;
  float convective_area_frac = kMissingFloat;
  float stratiform_area_frac = kMissingFloat;
  float echo_type_missing_area_frac = kMissingFloat;

  // ZDR and KDP columns (§5.6): the largest 3-D clump of the storm's
  // cells at or above a threshold, below a temperature limit (settings
  // in dp_params); the counts are below with the flags

  float zdr_col_vol = kMissingFloat;             // km3, 0 if no column
  float zdr_col_ht = kMissingFloat;              // km, column top
  float zdr_col_depth = kMissingFloat;           // km, top above freezing
  float zdr_col_max = kMissingFloat;             // dB
  float kdp_col_vol = kMissingFloat;             // km3, 0 if no column
  float kdp_col_ht = kMissingFloat;              // km, column top
  float kdp_col_depth = kMissingFloat;           // km, top above freezing
  float kdp_col_max = kMissingFloat;             // deg/km

  // model environment at the storm (§5.2)

  float model_u_mean = kMissingFloat;            // m/s, steering layer
  float model_v_mean = kMissingFloat;            // m/s
  float shear_0_6km_u = kMissingFloat;           // m/s
  float shear_0_6km_v = kMissingFloat;           // m/s
  // the column the winds come from: its terrain height, missing if
  // not known; and the base of the shear layer. The top of the layer
  // is 6 km above the terrain, or above the base if the terrain is
  // missing.
  float model_wind_terrain_ht = kMissingFloat;   // km MSL
  float shear_base_ht = kMissingFloat;           // km MSL
  float rh_mean_mid = kMissingFloat;             // %

  // rotation (§5.8)

  float az_shear_max_low = kMissingFloat;        // /s, 0-2 km AGL
  float az_shear_max_mid = kMissingFloat;        // /s, 3-6 km AGL
  float meso_depth = kMissingFloat;              // km

  // terrain and data quality (§5.11)

  float terrain_ht_mean = kMissingFloat;         // km
  float base_agl = kMissingFloat;                // km
  float top_agl = kMissingFloat;                 // km
  float coverage_frac = kMissingFloat;
  float lowest_beam_ht_mean = kMissingFloat;     // km
  float blocked_frac = kMissingFloat;

  // lightning (§5.7)

  float ltg_rate = kMissingFloat;                // per min
  float ltg_cg_pos_frac = kMissingFloat;

  int32_t ltg_count = kMissingInt32;
  int32_t ltg_count_cg = kMissingInt32;
  int32_t ltg_count_ic = kMissingInt32;

  // number of ZDR and KDP column clumps of at least the minimum
  // volume (0: no column)

  int32_t zdr_col_n = kMissingInt32;
  int32_t kdp_col_n = kMissingInt32;

  // flags: 1 true, 0 false

  int32_t meso_present = kMissingInt32;

  int32_t temp_source = kMissingInt32;           // TempSource

};

/////////////////////////////////////////////////////////////
// Storm global properties: one row per storm, storms/gprops group.
// Row i of gprops and row i of the track entries refer to the same
// storm.

struct GpropsRow {

  // navigation into the detail tables: global row index of this
  // storm's first row, and the count. Set by Dataset::addStorm().

  int64_t layer_props_offset = 0;
  int64_t dbz_hist_offset = 0;
  int64_t runs_offset = 0;
  int64_t proj_runs_offset = 0;
  int64_t n_runs = 0;
  int64_t n_proj_runs = 0;

  float vol_centroid_x = 0.0f;   // km or deg
  float vol_centroid_y = 0.0f;   // km or deg
  float vol_centroid_z = 0.0f;   // km
  float refl_centroid_x = 0.0f;  // km or deg
  float refl_centroid_y = 0.0f;  // km or deg
  float refl_centroid_z = 0.0f;  // km

  float top = 0.0f;              // km
  float base = 0.0f;             // km
  float volume = 0.0f;           // km3
  float area_mean = 0.0f;        // km2
  float precip_flux = 0.0f;      // m3/s
  float mass = 0.0f;             // ktons

  float tilt_angle = 0.0f;       // deg
  float tilt_dirn = 0.0f;        // degT

  float dbz_max = 0.0f;
  float dbz_mean = 0.0f;
  float dbz_max_gradient = 0.0f;   // dBZ/km
  float dbz_mean_gradient = 0.0f;  // dBZ/km
  float ht_of_dbz_max = 0.0f;      // km

  float rad_vel_mean = 0.0f;     // m/s
  float rad_vel_sd = 0.0f;       // m/s
  float vorticity = 0.0f;        // /s

  float precip_area = 0.0f;              // km2
  float precip_area_centroid_x = 0.0f;   // km or deg
  float precip_area_centroid_y = 0.0f;   // km or deg
  float precip_area_orientation = 0.0f;  // degT
  float precip_area_minor_radius = 0.0f; // km or deg
  float precip_area_major_radius = 0.0f; // km or deg

  float proj_area = 0.0f;                // km2
  float proj_area_centroid_x = 0.0f;     // km or deg
  float proj_area_centroid_y = 0.0f;     // km or deg
  float proj_area_orientation = 0.0f;    // degT
  float proj_area_minor_radius = 0.0f;   // km or deg
  float proj_area_major_radius = 0.0f;   // km or deg

  float vil_from_maxz = 0.0f;            // kg/m2
  float convectivity_median = 0.0f;

  // hail metrics

  float hailWaldvogelProb = 0.0f;   // 0 to 1
  float hailMassAloft = 0.0f;       // ktons
  float hailVertIntgMass = 0.0f;    // kg/m2, from maxz
  float hda_poh = 0.0f;             // Waldvogel probability (%)
  float hda_shi = 0.0f;             // severe hail index (J/m/s)
  float hda_posh = 0.0f;            // probability of severe hail (%)
  float hda_mehs = 0.0f;            // max expected hail size (mm)

  int32_t storm_num = 0;            // set by Dataset::addStorm()
  int32_t n_layers = 0;             // set by Dataset::addStorm()
  int32_t base_layer = 0;
  int32_t n_dbz_intervals = 0;      // set by Dataset::addStorm()

  int32_t top_missing = 0;          // flags: 1 true, 0 false
  int32_t range_limited = 0;
  int32_t second_trip = 0;
  int32_t hail_present = 0;
  int32_t anom_prop = 0;

  int32_t bounding_min_ix = 0;      // proj area bounding box,
  int32_t bounding_min_iy = 0;      // grid coords
  int32_t bounding_max_ix = 0;
  int32_t bounding_max_iy = 0;

  int32_t hailFOKRcategory = 0;     // 0 to 4

  // lengths, in grid units, of rays from the proj area centroid to the
  // polygon vertices

  PolyArray proj_area_polygon{};

  // derived properties, stored with the prefix dp_

  DpProps dp;

};

/////////////////////////////////////////////////////////////
// Derived layer properties (storm properties plan §5.9), embedded in
// the layers table without a prefix. Each group is computed only if
// compute_layer_props and the group's option are on, and is missing
// otherwise, and for a layer with no storm cells. The fractions are
// of the storm volume in the layer; fraction x the layer's area x the
// scan's delta_z gives the volume.

struct LayerDpProps {

  float temp_mean = kMissingFloat;               // C

  // PID: as the storm properties of the same names, and the weather
  // class and group with the most volume in the layer (missing for a
  // layer with no weather class). pid_dominant is a PID code;
  // pid_dominant_group 1 liquid, 2 ice, 3 mixed, 4 graupel, 5 hail.
  // The codes and labels are in dp_params.

  float pid_weather_frac = kMissingFloat;
  float pid_nonweather_frac = kMissingFloat;
  float pid_missing_frac = kMissingFloat;
  float pid_vol_frac_liquid = kMissingFloat;
  float pid_vol_frac_ice = kMissingFloat;
  float pid_vol_frac_mixed = kMissingFloat;
  float pid_vol_frac_graupel = kMissingFloat;
  float pid_vol_frac_hail = kMissingFloat;
  float pid_dominant = kMissingFloat;
  float pid_dominant_frac = kMissingFloat;
  float pid_dominant_group = kMissingFloat;

  // echo type

  float convective_frac = kMissingFloat;
  float stratiform_frac = kMissingFloat;
  float echo_type_missing_frac = kMissingFloat;

  // means over the cells with a valid value

  float zdr_mean = kMissingFloat;                // dB
  float kdp_mean = kMissingFloat;                // deg/km

};

/////////////////////////////////////////////////////////////
// Storm layer properties: one row per storm layer, storms/layers.

struct LayerRow {

  float vol_centroid_x = 0.0f;   // km or deg
  float vol_centroid_y = 0.0f;   // km or deg
  float refl_centroid_x = 0.0f;  // km or deg
  float refl_centroid_y = 0.0f;  // km or deg
  float area = 0.0f;             // km2
  float dbz_max = 0.0f;
  float dbz_mean = 0.0f;
  float mass = 0.0f;             // ktons
  float rad_vel_mean = 0.0f;     // m/s
  float rad_vel_sd = 0.0f;       // m/s
  float vorticity = 0.0f;        // /s
  float convectivity_median = 0.0f;

  LayerDpProps dp;

};

/////////////////////////////////////////////////////////////
// Reflectivity histogram interval: storms/hist.

struct HistRow {

  float percent_volume = 0.0f;
  float percent_area = 0.0f;

};

/////////////////////////////////////////////////////////////
// Run of contiguous grid cells in x: storms/runs and storms/proj_runs.

struct RunRow {

  int32_t run_ix = 0;
  int32_t run_iy = 0;
  int32_t run_iz = 0;
  int32_t run_len = 0;

};

/////////////////////////////////////////////////////////////
// Forecast properties: rates of change (track entries) or forecast
// errors (complex tracks). Embedded in other rows.

struct FcastProps {

  float proj_area_centroid_x = 0.0f;
  float proj_area_centroid_y = 0.0f;
  float vol_centroid_z = 0.0f;
  float refl_centroid_z = 0.0f;
  float top = 0.0f;
  float dbz_max = 0.0f;
  float volume = 0.0f;
  float precip_flux = 0.0f;
  float mass = 0.0f;
  float proj_area = 0.0f;
  float smoothed_proj_area_centroid_x = 0.0f;
  float smoothed_proj_area_centroid_y = 0.0f;
  float smoothed_speed = 0.0f;
  float smoothed_direction = 0.0f;

};

/////////////////////////////////////////////////////////////
// Contingency counts for forecast verification. Embedded in
// ComplexTrackRow.

struct Contingency {

  float n_success = 0.0f;
  float n_failure = 0.0f;
  float n_false_alarm = 0.0f;

};

/////////////////////////////////////////////////////////////
// Tracking parameters. Scalars in the tracks group of the tracks
// file, recording the params the tracks were produced with (design
// doc §4.4).

struct TrackingParams {

  // forecast types, values as in v5. Named k... because v5 track.h
  // defines FORECAST_BY_TREND etc. as macros.

  enum ForecastType : int32_t {
    kForecastByTrend = 1,
    kForecastByParabola = 2,
    kForecastByRegression = 3
  };

  float weight_distance = 0.0f;
  float weight_delta_cube_root_volume = 0.0f;
  float merge_split_search_ratio = 0.0f;
  float max_tracking_speed = 0.0f;            // km/hr
  float max_speed_for_valid_forecast = 0.0f;  // km/hr
  float parabolic_growth_period = 0.0f;       // secs
  float smoothing_radius = 0.0f;              // km
  float min_fraction_overlap = 0.0f;
  float min_sum_fraction_overlap = 0.0f;

  int32_t scale_forecasts_by_history = 0;
  int32_t use_runs_for_overlaps = 0;
  int32_t grid_type = 0;
  int32_t nweights_forecast = 0;
  int32_t forecast_type = kForecastByTrend;
  int32_t max_delta_time = 0;                 // secs
  int32_t min_history_for_valid_forecast = 0; // secs
  int32_t spatial_smoothing = 0;

  // algorithm limits on links per simple track (TrMatch); the file
  // has no limit (design doc §5.1)

  int32_t max_parents = kMaxParentsDefault;
  int32_t max_children = kMaxChildrenDefault;

  WeightsArray forecast_weights{};

};

/////////////////////////////////////////////////////////////
// Track entry: one per tracked storm, tracks/entries. Its row index
// is the storm's row in gprops.

struct EntryRow {

  int64_t time = 0;               // unix seconds
  int64_t time_origin = 0;        // time of first storm in any branch
                                  // leading to this entry

  int32_t scan_origin = 0;        // scan of that first storm
  int32_t scan_num = 0;
  int32_t storm_num = 0;
  int32_t simple_track_num = 0;
  int32_t complex_track_num = 0;
  int32_t history_in_scans = 0;
  int32_t history_in_secs = 0;
  int32_t duration_in_scans = 0;
  int32_t duration_in_secs = 0;
  int32_t forecast_valid = 0;

  FcastProps dval_dt;             // rate of change of forecast props

};

/////////////////////////////////////////////////////////////
// Simple track: tracks/simple, row = simple_track_num.
// Parents, children and the list of entries are held in TrackSet.

struct SimpleTrackRow {

  int64_t start_time = 0;
  int64_t end_time = 0;
  int64_t last_descendant_end_time = 0;
  int64_t time_origin = 0;

  int32_t simple_track_num = 0;
  int32_t complex_track_num = 0;
  int32_t last_descendant_simple_track_num = 0;
  int32_t start_scan = 0;
  int32_t end_scan = 0;
  int32_t last_descendant_end_scan = 0;
  int32_t scan_origin = 0;
  int32_t history_in_scans = 0;
  int32_t history_in_secs = 0;
  int32_t duration_in_scans = 0;
  int32_t duration_in_secs = 0;

};

/////////////////////////////////////////////////////////////
// Complex track: tracks/complex, row = complex_track_num (sparse, as
// in TitanData: a complex track takes the number of the first simple
// track in it).

struct ComplexTrackRow {

  int64_t start_time = 0;
  int64_t end_time = 0;

  int32_t complex_track_num = 0;
  int32_t n_simple_tracks = 0;     // kept in step by TrackSet
  int32_t start_scan = 0;
  int32_t end_scan = 0;
  int32_t duration_in_scans = 0;
  int32_t duration_in_secs = 0;
  int32_t n_top_missing = 0;
  int32_t n_range_limited = 0;
  int32_t start_missing = 0;
  int32_t end_missing = 0;
  int32_t n_samples_for_forecast_stats = 0;

  float volume_at_start_of_sampling = 0.0f;  // km3
  float volume_at_end_of_sampling = 0.0f;    // km3

  Contingency ellipse_verify;
  Contingency polygon_verify;
  FcastProps forecast_bias;
  FcastProps forecast_rmse;

};

} // namespace titan_dp

#endif
