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
// Fields.cc
//
// The field tables of the TitanDP data model. See titan/dp/Fields.hh.
//
// Variable names follow the TitanData model as written by TitanFile
// (TitanData.pdf, 2025/08/12), so TitanDP files keep that layout
// (design doc §5). Each table lists its members in struct order.
//
// Each table is a function-local static, built on first use, so
// there are no static initialization order problems between
// translation units.
//
// Mike Dixon, EOL, NCAR, Boulder, CO, USA
// Dec 2026
//
////////////////////////////////////////////////////////////////

#include <titan/dp/Fields.hh>

namespace titan_dp {

namespace {

// units strings, as in TitanFile

const char *const kNone = "";
const char *const kTime = "seconds since 1970-01-01T00:00:00";
const char *const kSecs = "seconds";
const char *const kScans = "scans";
const char *const kDeg = "deg";
const char *const kDbz = "dBZ";
const char *const kDbzPerKm = "dBZ/km";
const char *const kKm = "km";
const char *const kKm2 = "km2";
const char *const kKm3 = "km3";
const char *const kKtons = "ktons";
const char *const kPerSec = "/s";
const char *const kMPerSec = "m/s";
const char *const kM3PerSec = "m3/s";
const char *const kKgPerM2 = "kg/m2";
const char *const kKmPerHr = "km/hr";
const char *const kPercent = "%";
const char *const kMm = "mm";
const char *const kMmPerHr = "mm/hr";
const char *const kPerMin = "/min";
const char *const kDb = "dB";
const char *const kDegPerKm = "deg/km";
const char *const kDegC = "C";

} // namespace

/////////////////////////////////////////////////////////////
// units helpers

std::string resolveUnits(const std::string &units, const Grid &grid)
{
  std::string out = units;
  const std::pair<std::string, std::string> tokens[] = {
    { kUnitsHoriz, grid.horizUnits() },
    { kUnitsSpeed, grid.speedUnits() }
  };
  for (const auto &tok : tokens) {
    size_t pos;
    while ((pos = out.find(tok.first)) != std::string::npos) {
      out.replace(pos, tok.first.size(), tok.second);
    }
  }
  return out;
}

std::string unitsPerHour(const std::string &units)
{
  if (units.empty()) {
    return units;
  }
  // a compound unit is put in parentheses: (m3/s)/hr. The speed token
  // stands for km/hr or deg/hr, so it is compound too.
  if (units.find('/') != std::string::npos ||
      units.find(kUnitsSpeed) != std::string::npos) {
    return "(" + units + ")/hr";
  }
  return units + "/hr";
}

/////////////////////////////////////////////////////////////
// embedded structs

const std::vector<LeafField<Grid>> &gridFields()
{
  using G = Grid;
  static const std::vector<LeafField<G>> table = {
    { "grid_minx", &G::minx, kUnitsHoriz, "grid min x" },
    { "grid_miny", &G::miny, kUnitsHoriz, "grid min y" },
    { "grid_minz", &G::minz, kKm, "grid min z" },
    { "grid_dx", &G::dx, kUnitsHoriz, "grid spacing in x" },
    { "grid_dy", &G::dy, kUnitsHoriz, "grid spacing in y" },
    { "grid_dz", &G::dz, kKm, "grid spacing in z" },
    { "grid_sensor_x", &G::sensor_x, kUnitsHoriz, "sensor x" },
    { "grid_sensor_y", &G::sensor_y, kUnitsHoriz, "sensor y" },
    { "grid_sensor_z", &G::sensor_z, kKm, "sensor z" },
    { "grid_sensor_lat", &G::sensor_lat, kDeg, "sensor latitude" },
    { "grid_sensor_lon", &G::sensor_lon, kDeg, "sensor longitude" },
    { "proj_origin_lat", &G::proj_origin_lat, kDeg, "projection origin latitude" },
    { "proj_origin_lon", &G::proj_origin_lon, kDeg, "projection origin longitude" },
    { "proj_lat1", &G::proj_lat1, kDeg, "projection first standard latitude" },
    { "proj_lat2", &G::proj_lat2, kDeg, "projection second standard latitude" },
    { "proj_tangent_lat", &G::proj_tangent_lat, kDeg, "projection tangent latitude" },
    { "proj_tangent_lon", &G::proj_tangent_lon, kDeg, "projection tangent longitude" },
    { "grid_nx", &G::nx, kNone, "number of grid points in x" },
    { "grid_ny", &G::ny, kNone, "number of grid points in y" },
    { "grid_nz", &G::nz, kNone, "number of grid points in z" },
    { "grid_dz_constant", &G::dz_constant, kNone, "flag: constant spacing in z" },
    { "proj_type", &G::proj_type, kNone, "projection type (Mdvx)" },
    { "proj_pole_type", &G::proj_pole_type, kNone, "projection pole type: 0 north, 1 south" },
    { "proj_rotation", &G::proj_rotation, kDeg, "projection rotation" },
    { "proj_central_scale", &G::proj_central_scale, kNone, "projection central scale" },
  };
  return table;
}

const std::vector<LeafField<FcastProps>> &fcastPropsFields()
{
  using P = FcastProps;
  static const std::vector<LeafField<P>> table = {
    { "proj_area_centroid_x", &P::proj_area_centroid_x, kUnitsHoriz, "proj area centroid x" },
    { "proj_area_centroid_y", &P::proj_area_centroid_y, kUnitsHoriz, "proj area centroid y" },
    { "vol_centroid_z", &P::vol_centroid_z, kKm, "volume centroid z" },
    { "refl_centroid_z", &P::refl_centroid_z, kKm, "reflectivity centroid z" },
    { "top", &P::top, kKm, "storm top" },
    { "dbz_max", &P::dbz_max, kDbz, "max reflectivity" },
    { "volume", &P::volume, kKm3, "storm volume" },
    { "precip_flux", &P::precip_flux, kM3PerSec, "precip flux" },
    { "mass", &P::mass, kKtons, "storm mass" },
    { "proj_area", &P::proj_area, kKm2, "projected area" },
    { "smoothed_proj_area_centroid_x", &P::smoothed_proj_area_centroid_x, kUnitsHoriz,
      "smoothed proj area centroid x" },
    { "smoothed_proj_area_centroid_y", &P::smoothed_proj_area_centroid_y, kUnitsHoriz,
      "smoothed proj area centroid y" },
    // Storm speed and direction of motion, not rates, in dval_dt too
    // (TrForecast::_compute_motion). The speed is converted to km/hr
    // on lat/lon grids as well, so it is always km/hr.
    { "smoothed_speed", &P::smoothed_speed, kKmPerHr,
      "smoothed storm speed", true },
    { "smoothed_direction", &P::smoothed_direction, kDeg,
      "smoothed storm direction of motion, degrees true", true },
  };
  return table;
}

const std::vector<LeafField<Contingency>> &contingencyFields()
{
  using C = Contingency;
  static const std::vector<LeafField<C>> table = {
    { "n_success", &C::n_success, kNone, "number of successes" },
    { "n_failure", &C::n_failure, kNone, "number of failures" },
    { "n_false_alarm", &C::n_false_alarm, kNone, "number of false alarms" },
  };
  return table;
}

const std::vector<LeafField<DpProps>> &dpPropsFields()
{
  using D = DpProps;
  static const std::vector<LeafField<D>> table = {
    { "precip_flux", &D::precip_flux, kM3PerSec,
      "precip flux from the QPE or precip rate field, over the projected area" },
    { "precip_rate_mean", &D::precip_rate_mean, kMmPerHr,
      "mean precip rate over the projected area" },
    { "precip_rate_max", &D::precip_rate_max, kMmPerHr,
      "max precip rate over the projected area" },
    { "freezing_level_ht", &D::freezing_level_ht, kKm,
      "freezing level, mean over the projected area" },
    { "ht_minus20", &D::ht_minus20, kKm,
      "height of -20C, mean over the projected area" },
    { "divergence_level_ht", &D::divergence_level_ht, kKm,
      "height of the divergence level temperature, mean over the projected area" },
    { "top_above_frz", &D::top_above_frz, kKm, "storm top above the freezing level" },
    { "base_below_frz", &D::base_below_frz, kKm, "storm base below the freezing level" },
    { "ht_of_dbz_max_above_frz", &D::ht_of_dbz_max_above_frz, kKm,
      "height of max reflectivity above the freezing level" },
    { "vol_frac_temp_above_0c", &D::vol_frac_temp_above_0c, kNone,
      "volume fraction with temperature above 0C" },
    { "vol_frac_temp_below_0c", &D::vol_frac_temp_below_0c, kNone,
      "volume fraction with temperature below 0C" },
    { "vol_frac_mixed_phase_layer", &D::vol_frac_mixed_phase_layer, kNone,
      "volume fraction between 0C and the divergence level temperature" },
    { "vol_frac_above_div_level", &D::vol_frac_above_div_level, kNone,
      "volume fraction colder than the divergence level temperature" },
    { "vol_frac_temp_missing", &D::vol_frac_temp_missing, kNone,
      "volume fraction with no temperature" },
    { "vol_above_frz", &D::vol_above_frz, kKm3, "volume above the freezing level" },
    { "vol_mixed_phase_layer", &D::vol_mixed_phase_layer, kKm3,
      "volume between 0C and the divergence level temperature" },
    { "pid_weather_frac", &D::pid_weather_frac, kNone,
      "volume fraction with a weather PID class" },
    { "pid_nonweather_frac", &D::pid_nonweather_frac, kNone,
      "volume fraction with a non-weather PID code" },
    { "pid_missing_frac", &D::pid_missing_frac, kNone,
      "volume fraction with no PID" },
    { "pid_vol_frac_liquid", &D::pid_vol_frac_liquid, kNone,
      "volume fraction in the liquid PID classes" },
    { "pid_vol_frac_ice", &D::pid_vol_frac_ice, kNone,
      "volume fraction in the ice PID classes" },
    { "pid_vol_frac_mixed", &D::pid_vol_frac_mixed, kNone,
      "volume fraction in the mixed-phase PID classes" },
    { "pid_vol_frac_graupel", &D::pid_vol_frac_graupel, kNone,
      "volume fraction in the graupel PID classes" },
    { "pid_vol_frac_hail", &D::pid_vol_frac_hail, kNone,
      "volume fraction in the hail PID classes" },
    { "graupel_hail_vol_mixed_phase", &D::graupel_hail_vol_mixed_phase, kKm3,
      "graupel and hail volume between the freezing and divergence levels" },
    { "hail_top_ht", &D::hail_top_ht, kKm,
      "height of the highest cell with a hail PID class" },
    { "convective_vol_frac", &D::convective_vol_frac, kNone,
      "volume fraction with a convective echo type" },
    { "stratiform_vol_frac", &D::stratiform_vol_frac, kNone,
      "volume fraction with a stratiform echo type" },
    { "echo_type_missing_frac", &D::echo_type_missing_frac, kNone,
      "volume fraction with no echo type" },
    { "convective_area_frac", &D::convective_area_frac, kNone,
      "projected area fraction whose column echo type is convective" },
    { "stratiform_area_frac", &D::stratiform_area_frac, kNone,
      "projected area fraction whose column echo type is stratiform" },
    { "echo_type_missing_area_frac", &D::echo_type_missing_area_frac, kNone,
      "projected area fraction with no echo type in the column" },
    { "zdr_col_vol", &D::zdr_col_vol, kKm3, "ZDR column volume" },
    { "zdr_col_ht", &D::zdr_col_ht, kKm, "ZDR column top" },
    { "zdr_col_depth", &D::zdr_col_depth, kKm,
      "ZDR column top above the freezing level" },
    { "zdr_col_max", &D::zdr_col_max, kDb, "max ZDR in the ZDR column" },
    { "kdp_col_vol", &D::kdp_col_vol, kKm3, "KDP column volume" },
    { "kdp_col_ht", &D::kdp_col_ht, kKm, "KDP column top" },
    { "kdp_col_depth", &D::kdp_col_depth, kKm,
      "KDP column top above the freezing level" },
    { "kdp_col_max", &D::kdp_col_max, kDegPerKm, "max KDP in the KDP column" },
    { "model_u_mean", &D::model_u_mean, kMPerSec, "model U, steering layer mean" },
    { "model_v_mean", &D::model_v_mean, kMPerSec, "model V, steering layer mean" },
    { "shear_0_6km_u", &D::shear_0_6km_u, kMPerSec, "model 0-6 km bulk shear, U" },
    { "shear_0_6km_v", &D::shear_0_6km_v, kMPerSec, "model 0-6 km bulk shear, V" },
    { "model_wind_terrain_ht", &D::model_wind_terrain_ht, kKm, "terrain height in the model wind column" },
    { "shear_base_ht", &D::shear_base_ht, kKm, "base of the bulk shear layer" },
    { "rh_mean_mid", &D::rh_mean_mid, kPercent, "model RH, mid-level mean" },
    { "az_shear_max_low", &D::az_shear_max_low, kPerSec, "max azimuthal shear, 0-2 km AGL" },
    { "az_shear_max_mid", &D::az_shear_max_mid, kPerSec, "max azimuthal shear, 3-6 km AGL" },
    { "meso_depth", &D::meso_depth, kKm, "depth of rotation above the meso threshold" },
    { "terrain_ht_mean", &D::terrain_ht_mean, kKm,
      "terrain height, mean over the projected area" },
    { "base_agl", &D::base_agl, kKm, "storm base above ground" },
    { "top_agl", &D::top_agl, kKm, "storm top above ground" },
    { "coverage_frac", &D::coverage_frac, kNone, "volume fraction with radar coverage" },
    { "lowest_beam_ht_mean", &D::lowest_beam_ht_mean, kKm,
      "lowest beam height, mean over the projected area" },
    { "blocked_frac", &D::blocked_frac, kNone, "volume fraction with beam blockage" },
    { "ltg_rate", &D::ltg_rate, kPerMin, "lightning rate" },
    { "ltg_cg_pos_frac", &D::ltg_cg_pos_frac, kNone,
      "fraction of cloud-to-ground strikes with positive polarity" },
    { "ltg_count", &D::ltg_count, kNone, "lightning strike count" },
    { "ltg_count_cg", &D::ltg_count_cg, kNone, "cloud-to-ground strike count" },
    { "ltg_count_ic", &D::ltg_count_ic, kNone, "intra-cloud strike count" },
    { "zdr_col_n", &D::zdr_col_n, kNone,
      "number of ZDR column clumps (0: no column)" },
    { "kdp_col_n", &D::kdp_col_n, kNone,
      "number of KDP column clumps (0: no column)" },
    { "meso_present", &D::meso_present, kNone, "flag: mesocyclone present" },
    { "temp_source", &D::temp_source, kNone,
      "temperature source: 1 input volume, 2 model data, 3 model column, "
      "4 standard atmosphere" },
  };
  return table;
}

/////////////////////////////////////////////////////////////
// storms file

const std::vector<Field<StormParams>> &stormParamsFields()
{
  using S = StormParams;
  static const std::vector<Field<S>> table = {
    { "low_dbz_threshold", &S::low_dbz_threshold, kDbz, "low reflectivity threshold" },
    { "high_dbz_threshold", &S::high_dbz_threshold, kDbz, "high reflectivity threshold" },
    { "dbz_hist_interval", &S::dbz_hist_interval, kDbz, "reflectivity histogram interval" },
    { "hail_dbz_threshold", &S::hail_dbz_threshold, kDbz, "hail reflectivity threshold" },
    { "base_threshold", &S::base_threshold, kKm, "min height for storm base" },
    { "top_threshold", &S::top_threshold, kKm, "max height for storm top" },
    { "min_storm_size", &S::min_storm_size, kKm3, "min storm size" },
    { "max_storm_size", &S::max_storm_size, kKm3, "max storm size" },
    { "morphology_erosion_threshold", &S::morphology_erosion_threshold, kKm,
      "morphology erosion threshold" },
    { "morphology_refl_divisor", &S::morphology_refl_divisor, kDbzPerKm,
      "morphology reflectivity divisor" },
    { "min_radar_tops", &S::min_radar_tops, kKm, "min radar tops" },
    { "tops_edge_margin", &S::tops_edge_margin, kKm, "tops edge margin" },
    { "z_p_coeff", &S::z_p_coeff, kNone, "Z-R coefficient" },
    { "z_p_exponent", &S::z_p_exponent, kNone, "Z-R exponent" },
    { "z_m_coeff", &S::z_m_coeff, kNone, "Z-M coefficient" },
    { "z_m_exponent", &S::z_m_exponent, kNone, "Z-M exponent" },
    { "sectrip_vert_aspect", &S::sectrip_vert_aspect, kNone,
      "second trip vertical aspect ratio threshold" },
    { "sectrip_horiz_aspect", &S::sectrip_horiz_aspect, kNone,
      "second trip horizontal aspect ratio threshold" },
    { "sectrip_orientation_error", &S::sectrip_orientation_error, kDeg,
      "second trip orientation error" },
    { "poly_start_az", &S::poly_start_az, kDeg, "azimuth of first polygon ray" },
    { "poly_delta_az", &S::poly_delta_az, kDeg, "azimuth step between polygon rays" },
    { "hail_z_m_coeff", &S::hail_z_m_coeff, kNone, "hail Z-M coefficient" },
    { "hail_z_m_exponent", &S::hail_z_m_exponent, kNone, "hail Z-M exponent" },
    { "hail_mass_dbz_threshold", &S::hail_mass_dbz_threshold, kDbz,
      "hail mass reflectivity threshold" },
    { "tops_dbz_threshold", &S::tops_dbz_threshold, kDbz, "reflectivity threshold for tops" },
    { "precip_plane_ht", &S::precip_plane_ht, kKm, "height of precip plane" },
    { "low_convectivity_threshold", &S::low_convectivity_threshold, kNone,
      "low convectivity threshold" },
    { "high_convectivity_threshold", &S::high_convectivity_threshold, kNone,
      "high convectivity threshold" },
    { "check_morphology", &S::check_morphology, kNone, "flag: check morphology" },
    { "check_tops", &S::check_tops, kNone, "flag: check tops" },
    { "vel_available", &S::vel_available, kNone, "flag: velocity available" },
    { "n_poly_sides", &S::n_poly_sides, kNone, "number of polygon sides" },
    { "precip_computation_mode", &S::precip_computation_mode, kNone,
      "precip mode: 0 column max, 1 specified ht, 2 lowest valid ht, "
      "3 lowest available refl" },
  };
  return table;
}

const std::vector<Field<ScanRow>> &scanFields()
{
  using S = ScanRow;
  static const std::vector<Field<S>> table = {
    { "scan_time", &S::time, kTime, "scan time" },
    { "scan_gprops_offset", &S::gprops_offset, kNone, "gprops row of first storm in scan" },
    { "", Embed<S, Grid>{ &S::grid, &gridFields, false }, kNone, "" },
    { "scan_min_z", &S::min_z, kKm, "height of lowest layer" },
    { "scan_delta_z", &S::delta_z, kKm, "layer thickness" },
    { "scan_ht_of_freezing", &S::ht_of_freezing, kKm, "height of freezing level" },
    { "scan_num", &S::scan_num, kNone, "scan number" },
    { "scan_nstorms", &S::nstorms, kNone, "number of storms in scan" },
  };
  return table;
}

const std::vector<Field<GpropsRow>> &gpropsFields()
{
  using G = GpropsRow;
  static const std::vector<Field<G>> table = {
    { "layer_props_offset", &G::layer_props_offset, kNone, "row of first layer" },
    { "dbz_hist_offset", &G::dbz_hist_offset, kNone, "row of first histogram interval" },
    { "runs_offset", &G::runs_offset, kNone, "row of first run" },
    { "proj_runs_offset", &G::proj_runs_offset, kNone, "row of first proj area run" },
    { "n_runs", &G::n_runs, kNone, "number of runs" },
    { "n_proj_runs", &G::n_proj_runs, kNone, "number of proj area runs" },
    { "vol_centroid_x", &G::vol_centroid_x, kUnitsHoriz, "volume centroid x" },
    { "vol_centroid_y", &G::vol_centroid_y, kUnitsHoriz, "volume centroid y" },
    { "vol_centroid_z", &G::vol_centroid_z, kKm, "volume centroid z" },
    { "refl_centroid_x", &G::refl_centroid_x, kUnitsHoriz, "reflectivity centroid x" },
    { "refl_centroid_y", &G::refl_centroid_y, kUnitsHoriz, "reflectivity centroid y" },
    { "refl_centroid_z", &G::refl_centroid_z, kKm, "reflectivity centroid z" },
    { "top", &G::top, kKm, "storm top" },
    { "base", &G::base, kKm, "storm base" },
    { "volume", &G::volume, kKm3, "storm volume" },
    { "area_mean", &G::area_mean, kKm2, "mean area" },
    { "precip_flux", &G::precip_flux, kM3PerSec, "precip flux" },
    { "mass", &G::mass, kKtons, "storm mass" },
    { "tilt_angle", &G::tilt_angle, kDeg, "tilt angle" },
    { "tilt_dirn", &G::tilt_dirn, kDeg, "tilt direction (degT)" },
    { "dbz_max", &G::dbz_max, kDbz, "max reflectivity" },
    { "dbz_mean", &G::dbz_mean, kDbz, "mean reflectivity" },
    { "dbz_max_gradient", &G::dbz_max_gradient, kDbzPerKm, "max reflectivity gradient" },
    { "dbz_mean_gradient", &G::dbz_mean_gradient, kDbzPerKm, "mean reflectivity gradient" },
    { "ht_of_dbz_max", &G::ht_of_dbz_max, kKm, "height of max reflectivity" },
    { "rad_vel_mean", &G::rad_vel_mean, kMPerSec, "mean radial velocity" },
    { "rad_vel_sd", &G::rad_vel_sd, kMPerSec, "sdev of radial velocity" },
    { "vorticity", &G::vorticity, kPerSec, "vorticity" },
    { "precip_area", &G::precip_area, kKm2, "precip area" },
    { "precip_area_centroid_x", &G::precip_area_centroid_x, kUnitsHoriz,
      "precip area centroid x" },
    { "precip_area_centroid_y", &G::precip_area_centroid_y, kUnitsHoriz,
      "precip area centroid y" },
    { "precip_area_orientation", &G::precip_area_orientation, kDeg,
      "precip area ellipse orientation (degT)" },
    { "precip_area_minor_radius", &G::precip_area_minor_radius, kUnitsHoriz,
      "precip area ellipse minor radius" },
    { "precip_area_major_radius", &G::precip_area_major_radius, kUnitsHoriz,
      "precip area ellipse major radius" },
    { "proj_area", &G::proj_area, kKm2, "projected area" },
    { "proj_area_centroid_x", &G::proj_area_centroid_x, kUnitsHoriz, "proj area centroid x" },
    { "proj_area_centroid_y", &G::proj_area_centroid_y, kUnitsHoriz, "proj area centroid y" },
    { "proj_area_orientation", &G::proj_area_orientation, kDeg,
      "proj area ellipse orientation (degT)" },
    { "proj_area_minor_radius", &G::proj_area_minor_radius, kUnitsHoriz,
      "proj area ellipse minor radius" },
    { "proj_area_major_radius", &G::proj_area_major_radius, kUnitsHoriz,
      "proj area ellipse major radius" },
    { "vil_from_maxz", &G::vil_from_maxz, kKgPerM2, "VIL from max reflectivity" },
    { "convectivity_median", &G::convectivity_median, kNone, "median convectivity" },
    { "hail_waldvogelProbability", &G::hailWaldvogelProb, kNone,
      "Waldvogel hail probability" },
    { "hail_hailMassAloft", &G::hailMassAloft, kKtons, "hail mass aloft" },
    { "hail_vihm", &G::hailVertIntgMass, kKgPerM2, "vertically integrated hail mass" },
    { "hail_poh", &G::hda_poh, kPercent, "probability of hail" },
    { "hail_shi", &G::hda_shi, "J/m/s", "severe hail index" },
    { "hail_posh", &G::hda_posh, kPercent, "probability of severe hail" },
    { "hail_mehs", &G::hda_mehs, kMm, "max expected hail size" },
    { "storm_num", &G::storm_num, kNone, "storm number in scan" },
    { "n_layers", &G::n_layers, kNone, "number of layers" },
    { "base_layer", &G::base_layer, kNone, "layer number of storm base" },
    { "n_dbz_intervals", &G::n_dbz_intervals, kNone, "number of histogram intervals" },
    { "top_missing", &G::top_missing, kNone, "flag: top not sampled" },
    { "range_limited", &G::range_limited, kNone, "flag: range limited" },
    { "second_trip", &G::second_trip, kNone, "flag: probably second trip" },
    { "hail_present", &G::hail_present, kNone, "flag: reflectivity above hail threshold" },
    { "anom_prop", &G::anom_prop, kNone, "flag: anomalous propagation" },
    { "bounding_min_ix", &G::bounding_min_ix, kNone, "proj area bounding box min ix" },
    { "bounding_min_iy", &G::bounding_min_iy, kNone, "proj area bounding box min iy" },
    { "bounding_max_ix", &G::bounding_max_ix, kNone, "proj area bounding box max ix" },
    { "bounding_max_iy", &G::bounding_max_iy, kNone, "proj area bounding box max iy" },
    { "hail_FOKRcategory", &G::hailFOKRcategory, kNone, "Foote-Krauss hail category (0-4)" },
    { "proj_area_polygon", &G::proj_area_polygon, "grid_units",
      "lengths of rays from proj area centroid to polygon vertices" },
    { "dp_", Embed<G, DpProps>{ &G::dp, &dpPropsFields, false }, kNone, "" },
  };
  return table;
}

const std::vector<LeafField<LayerDpProps>> &layerDpPropsFields()
{
  using D = LayerDpProps;
  static const std::vector<LeafField<D>> table = {
    { "temp_mean", &D::temp_mean, kDegC,
      "mean temperature of the storm cells in the layer" },
    { "pid_weather_frac", &D::pid_weather_frac, kNone,
      "layer volume fraction with a weather PID class" },
    { "pid_nonweather_frac", &D::pid_nonweather_frac, kNone,
      "layer volume fraction with another PID code" },
    { "pid_missing_frac", &D::pid_missing_frac, kNone,
      "layer volume fraction with no PID" },
    { "pid_vol_frac_liquid", &D::pid_vol_frac_liquid, kNone,
      "layer volume fraction in the liquid PID classes" },
    { "pid_vol_frac_ice", &D::pid_vol_frac_ice, kNone,
      "layer volume fraction in the ice PID classes" },
    { "pid_vol_frac_mixed", &D::pid_vol_frac_mixed, kNone,
      "layer volume fraction in the mixed-phase PID classes" },
    { "pid_vol_frac_graupel", &D::pid_vol_frac_graupel, kNone,
      "layer volume fraction in the graupel PID classes" },
    { "pid_vol_frac_hail", &D::pid_vol_frac_hail, kNone,
      "layer volume fraction in the hail PID classes" },
    { "pid_dominant", &D::pid_dominant, kNone,
      "PID code of the weather class with the most volume in the layer" },
    { "pid_dominant_frac", &D::pid_dominant_frac, kNone,
      "layer volume fraction in the dominant PID class" },
    { "pid_dominant_group", &D::pid_dominant_group, kNone,
      "PID group with the most volume in the layer: 1 liquid, 2 ice,"
      " 3 mixed, 4 graupel, 5 hail" },
    { "convective_frac", &D::convective_frac, kNone,
      "layer volume fraction with a convective echo type" },
    { "stratiform_frac", &D::stratiform_frac, kNone,
      "layer volume fraction with a stratiform echo type" },
    { "echo_type_missing_frac", &D::echo_type_missing_frac, kNone,
      "layer volume fraction with no echo type" },
    { "zdr_mean", &D::zdr_mean, kDb, "mean ZDR of the storm cells in the layer" },
    { "kdp_mean", &D::kdp_mean, kDegPerKm,
      "mean KDP of the storm cells in the layer" },
  };
  return table;
}

const std::vector<Field<LayerRow>> &layerFields()
{
  using L = LayerRow;
  static const std::vector<Field<L>> table = {
    { "vol_centroid_x", &L::vol_centroid_x, kUnitsHoriz, "volume centroid x" },
    { "vol_centroid_y", &L::vol_centroid_y, kUnitsHoriz, "volume centroid y" },
    { "refl_centroid_x", &L::refl_centroid_x, kUnitsHoriz, "reflectivity centroid x" },
    { "refl_centroid_y", &L::refl_centroid_y, kUnitsHoriz, "reflectivity centroid y" },
    { "area", &L::area, kKm2, "layer area" },
    { "dbz_max", &L::dbz_max, kDbz, "max reflectivity" },
    { "dbz_mean", &L::dbz_mean, kDbz, "mean reflectivity" },
    { "mass", &L::mass, kKtons, "layer mass" },
    { "rad_vel_mean", &L::rad_vel_mean, kMPerSec, "mean radial velocity" },
    { "rad_vel_sd", &L::rad_vel_sd, kMPerSec, "sdev of radial velocity" },
    { "vorticity", &L::vorticity, kPerSec, "vorticity" },
    { "convectivity_median", &L::convectivity_median, kNone, "median convectivity" },
    { "", Embed<L, LayerDpProps>{ &L::dp, &layerDpPropsFields, false }, kNone, "" },
  };
  return table;
}

const std::vector<Field<HistRow>> &histFields()
{
  using H = HistRow;
  static const std::vector<Field<H>> table = {
    { "percent_volume", &H::percent_volume, kPercent, "percent of volume in interval" },
    { "percent_area", &H::percent_area, kPercent, "percent of area in interval" },
  };
  return table;
}

const std::vector<Field<RunRow>> &runFields()
{
  using R = RunRow;
  static const std::vector<Field<R>> table = {
    { "run_ix", &R::run_ix, kNone, "run start x index" },
    { "run_iy", &R::run_iy, kNone, "run y index" },
    { "run_iz", &R::run_iz, kNone, "run z index" },
    { "run_len", &R::run_len, kNone, "run length" },
  };
  return table;
}

/////////////////////////////////////////////////////////////
// tracks file

const std::vector<Field<TrackingParams>> &trackingParamsFields()
{
  using T = TrackingParams;
  static const std::vector<Field<T>> table = {
    { "weight_distance", &T::weight_distance, kNone, "tracking weight for distance" },
    { "weight_delta_cube_root_volume", &T::weight_delta_cube_root_volume, kNone,
      "tracking weight for change in cube root of volume" },
    { "merge_split_search_ratio", &T::merge_split_search_ratio, kNone,
      "search radius ratio for merges and splits" },
    { "max_tracking_speed", &T::max_tracking_speed, kKmPerHr, "max tracking speed" },
    { "max_speed_for_valid_forecast", &T::max_speed_for_valid_forecast, kKmPerHr,
      "max speed for valid forecast" },
    { "parabolic_growth_period", &T::parabolic_growth_period, kSecs,
      "growth period for parabolic forecast" },
    { "smoothing_radius", &T::smoothing_radius, kKm, "forecast smoothing radius" },
    { "min_fraction_overlap", &T::min_fraction_overlap, kNone,
      "min fraction overlap for a match" },
    { "min_sum_fraction_overlap", &T::min_sum_fraction_overlap, kNone,
      "min sum of fraction overlaps for a match" },
    { "scale_forecasts_by_history", &T::scale_forecasts_by_history, kNone,
      "flag: scale forecasts by history" },
    { "use_runs_for_overlaps", &T::use_runs_for_overlaps, kNone,
      "flag: use runs to find overlaps" },
    { "grid_type", &T::grid_type, kNone, "grid type" },
    { "nweights_forecast", &T::nweights_forecast, kNone, "number of forecast weights" },
    { "forecast_type", &T::forecast_type, kNone,
      "forecast type: 1 trend, 2 parabola, 3 regression" },
    { "max_delta_time", &T::max_delta_time, kSecs, "max time between scans for tracking" },
    { "min_history_for_valid_forecast", &T::min_history_for_valid_forecast, kSecs,
      "min history for valid forecast" },
    { "spatial_smoothing", &T::spatial_smoothing, kNone, "flag: spatial smoothing" },
    { "max_parents", &T::max_parents, kNone, "max parents per simple track" },
    { "max_children", &T::max_children, kNone, "max children per simple track" },
    { "forecast_weights", &T::forecast_weights, kNone, "forecast weights" },
  };
  return table;
}

const std::vector<Field<EntryRow>> &entryFields()
{
  using E = EntryRow;
  static const std::vector<Field<E>> table = {
    { "time", &E::time, kTime, "entry time" },
    { "time_origin", &E::time_origin, kTime, "time of first storm in any branch" },
    { "scan_origin", &E::scan_origin, kNone, "scan of first storm in any branch" },
    { "scan_num", &E::scan_num, kNone, "scan number" },
    { "storm_num", &E::storm_num, kNone, "storm number in scan" },
    { "simple_track_num", &E::simple_track_num, kNone, "simple track number" },
    { "complex_track_num", &E::complex_track_num, kNone, "complex track number" },
    { "history_in_scans", &E::history_in_scans, kScans, "history" },
    { "history_in_secs", &E::history_in_secs, kSecs, "history" },
    { "duration_in_scans", &E::duration_in_scans, kScans, "simple track duration" },
    { "duration_in_secs", &E::duration_in_secs, kSecs, "simple track duration" },
    { "forecast_valid", &E::forecast_valid, kNone, "flag: forecast valid" },
    { "entry_dval_dt_", Embed<E, FcastProps>{ &E::dval_dt, &fcastPropsFields, true },
      kNone, "rate of change: " },
  };
  return table;
}

const std::vector<Field<SimpleTrackRow>> &simpleTrackFields()
{
  using S = SimpleTrackRow;
  static const std::vector<Field<S>> table = {
    { "start_time", &S::start_time, kTime, "start time" },
    { "end_time", &S::end_time, kTime, "end time" },
    { "last_descendant_end_time", &S::last_descendant_end_time, kTime,
      "end time of last descendant" },
    { "time_origin", &S::time_origin, kTime, "time of first storm in any branch" },
    { "simple_track_num", &S::simple_track_num, kNone, "simple track number" },
    { "complex_track_num", &S::complex_track_num, kNone, "complex track number" },
    { "last_descendant_simple_track_num", &S::last_descendant_simple_track_num, kNone,
      "simple track number of last descendant" },
    { "start_scan", &S::start_scan, kNone, "start scan" },
    { "end_scan", &S::end_scan, kNone, "end scan" },
    { "last_descendant_end_scan", &S::last_descendant_end_scan, kNone,
      "end scan of last descendant" },
    { "scan_origin", &S::scan_origin, kNone, "scan of first storm in any branch" },
    { "history_in_scans", &S::history_in_scans, kScans, "history" },
    { "history_in_secs", &S::history_in_secs, kSecs, "history" },
    { "duration_in_scans", &S::duration_in_scans, kScans, "duration" },
    { "duration_in_secs", &S::duration_in_secs, kSecs, "duration" },
  };
  return table;
}

const std::vector<Field<ComplexTrackRow>> &complexTrackFields()
{
  using C = ComplexTrackRow;
  static const std::vector<Field<C>> table = {
    { "start_time", &C::start_time, kTime, "start time" },
    { "end_time", &C::end_time, kTime, "end time" },
    { "complex_track_num", &C::complex_track_num, kNone, "complex track number" },
    { "n_simple_tracks", &C::n_simple_tracks, kNone, "number of simple tracks" },
    { "start_scan", &C::start_scan, kNone, "start scan" },
    { "end_scan", &C::end_scan, kNone, "end scan" },
    { "duration_in_scans", &C::duration_in_scans, kScans, "duration" },
    { "duration_in_secs", &C::duration_in_secs, kSecs, "duration" },
    { "n_top_missing", &C::n_top_missing, kNone, "number of scans with top missing" },
    { "n_range_limited", &C::n_range_limited, kNone, "number of scans range limited" },
    { "start_missing", &C::start_missing, kNone, "flag: storm existed when sampling began" },
    { "end_missing", &C::end_missing, kNone, "flag: storm existed when sampling ended" },
    { "n_samples_for_forecast_stats", &C::n_samples_for_forecast_stats, kNone,
      "number of samples for forecast stats" },
    { "volume_at_start_of_sampling", &C::volume_at_start_of_sampling, kKm3,
      "volume when sampling began" },
    { "volume_at_end_of_sampling", &C::volume_at_end_of_sampling, kKm3,
      "volume when sampling ended" },
    { "ellipse_forecast_", Embed<C, Contingency>{ &C::ellipse_verify, &contingencyFields, false },
      kNone, "ellipse forecast verification: " },
    { "polygon_forecast_", Embed<C, Contingency>{ &C::polygon_verify, &contingencyFields, false },
      kNone, "polygon forecast verification: " },
    { "forecast_bias_", Embed<C, FcastProps>{ &C::forecast_bias, &fcastPropsFields, false },
      kNone, "forecast bias: " },
    { "forecast_rmse_", Embed<C, FcastProps>{ &C::forecast_rmse, &fcastPropsFields, false },
      kNone, "forecast rmse: " },
  };
  return table;
}

} // namespace titan_dp
