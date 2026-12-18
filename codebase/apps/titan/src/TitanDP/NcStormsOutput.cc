// *=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=* 
// ** Copyright UCAR (c) 1990 - 2016                                         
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
//////////////////////////////////////////////////////////////////////////
// NcStormsOutput.cc
//
// Writes the TitanDP NetCDF storms file alongside the v5 storm file.
//
// EOL, NCAR, Boulder CO
//
// Dec 2026
//
// Mike Dixon
//
//////////////////////////////////////////////////////////////////////////

#include "NcStormsOutput.hh"
#include <titan/titan_hail.h>
#include <toolsa/DateTime.hh>
#include <sys/stat.h>
#include <iostream>
using namespace std;
using namespace titan_dp;

static_assert(N_POLY_SIDES == kNPolySides,
              "v5 and TitanDP polygon sizes differ");

static const long long kSecsPerDay = 86400;

static long long utcDay(time_t tt)
{
  long long secs = (long long) tt;
  return (secs >= 0) ? secs / kSecsPerDay : (secs - kSecsPerDay + 1) / kSecsPerDay;
}

// Constructor

NcStormsOutput::NcStormsOutput(const string &prog_name, const Params &params) :
        Worker(prog_name, params),
        _writer(params.storm_data_dir)
{
  _day = -1;
  _dayDisabled = false;
}

// destructor

NcStormsOutput::~NcStormsOutput()
{
}

/////////////////////////////////////////////////////////
// Start a scan

void NcStormsOutput::beginScan()
{
  _pending.clear();
}

/////////////////////////////////////////////////////////
// Add a storm just written to the v5 file. Its gprops are in
// sfile.gprops()[stormNum]; its layers, histogram and runs are still
// in the sfile buffers that WriteProps() wrote from.

void NcStormsOutput::addStorm(const TitanStormFile &sfile, int stormNum)
{

  const storm_file_global_props_t &gp = sfile.gprops()[stormNum];
  PendingStorm storm;
  storm.gprops = _convert(gp, sfile.params().gprops_union_type);
  for (int ii = 0; ii < gp.n_layers; ii++) {
    storm.layers.push_back(_convert(sfile.lprops()[ii]));
  }
  for (int ii = 0; ii < gp.n_dbz_intervals; ii++) {
    storm.hist.push_back(_convert(sfile.hist()[ii]));
  }
  for (int ii = 0; ii < gp.n_runs; ii++) {
    storm.runs.push_back(_convert(sfile.runs()[ii]));
  }
  for (int ii = 0; ii < gp.n_proj_runs; ii++) {
    storm.projRuns.push_back(_convert(sfile.proj_runs()[ii]));
  }
  _pending.push_back(storm);

}

/////////////////////////////////////////////////////////
// Add the scan to the Dataset and append it to the file.

int NcStormsOutput::commitScan(const TitanStormFile &sfile,
                               const Mdvx::coord_t &coord)
{

  const storm_file_scan_header_t &scan = sfile.scan();
  time_t scanTime = scan.time;

  // a new UTC day: finish the old one, then pick up the new day's file

  long long day = utcDay(scanTime);
  if (day != _day) {
    if (_day >= 0 && !_dayDisabled &&
        _dataset.nScansCommitted() < _dataset.nScans()) {
      _append();
    }
    _dayDisabled = (_startDay(scanTime) != 0);
    _day = day;
  }
  if (_dayDisabled) {
    _pending.clear();
    return -1;
  }

  // A scan at or before one already held means data is being
  // reprocessed: drop the held scans from there, so the file is
  // overwritten from that point.

  int keep = _dataset.nScans();
  while (keep > 0 && _dataset.scan(keep - 1).time >= scanTime) {
    keep--;
  }
  if (keep < _dataset.nScans()) {
    _dataset.truncateToScans(keep);
  }

  // add the scan

  _dataset.params() = _convert(sfile.params());

  ScanRow hdr;
  hdr.time = scanTime;
  hdr.grid = _convert(coord);
  hdr.min_z = scan.min_z;
  hdr.delta_z = scan.delta_z;
  hdr.ht_of_freezing = scan.ht_of_freezing;

  _dataset.beginScan(hdr);
  for (size_t ii = 0; ii < _pending.size(); ii++) {
    const PendingStorm &storm = _pending[ii];
    _dataset.addStorm(storm.gprops, storm.layers, storm.hist,
                      storm.runs, storm.projRuns);
  }
  _dataset.endScan();
  _pending.clear();

  return _append();

}

/////////////////////////////////////////////////////////
// Start a UTC day. If the day's file exists, keep its scans before
// scanTime. Returns 0 on success, -1 if the file exists but cannot be
// read.

int NcStormsOutput::_startDay(time_t scanTime)
{

  _dataset.clear();

  string path = stormsFilePath(_params.storm_data_dir, scanTime);
  struct stat fileStat;
  if (stat(path.c_str(), &fileStat) != 0) {
    return 0;
  }

  StormsFileReader reader;
  StormsFileReader::Options options;
  options.details = StormsFileReader::Details::kWindow;
  if (reader.read(path, _dataset, options)) {
    cerr << "ERROR - NcStormsOutput::_startDay" << endl;
    cerr << "  Cannot read existing NetCDF storms file: " << path << endl;
    cerr << "  " << reader.errStr() << endl;
    cerr << "  No NetCDF storms output for this day, so the file"
         << " is not overwritten" << endl;
    _dataset.clear();
    return -1;
  }

  int keep = 0;
  while (keep < _dataset.nScans() && _dataset.scan(keep).time < scanTime) {
    keep++;
  }
  if (_params.debug) {
    cerr << "NcStormsOutput - existing file: " << path << endl;
    cerr << "  Keeping " << keep << " of " << _dataset.nScans()
         << " scans, before " << DateTime::strm(scanTime) << endl;
  }
  _dataset.truncateToScans(keep);
  return 0;

}

/////////////////////////////////////////////////////////
// Append the uncommitted scans

int NcStormsOutput::_append()
{
  if (_writer.append(_dataset)) {
    cerr << "WARNING - NcStormsOutput::_append" << endl;
    cerr << "  Cannot append to NetCDF storms file: " << _writer.path() << endl;
    cerr << "  " << _writer.errStr() << endl;
    cerr << "  The scan is kept, and written with the next one" << endl;
    return -1;
  }
  if (_params.debug >= Params::DEBUG_VERBOSE) {
    cerr << "NcStormsOutput - wrote " << _writer.path()
         << ", scans: " << _writer.commitInfo().nScansCommitted << endl;
  }
  return 0;
}

/////////////////////////////////////////////////////////
// Conversions from v5. Field names are the same unless noted.

StormParams NcStormsOutput::_convert(const storm_file_params_t &in)
{

  StormParams out;
  out.low_dbz_threshold = in.low_dbz_threshold;
  out.high_dbz_threshold = in.high_dbz_threshold;
  out.dbz_hist_interval = in.dbz_hist_interval;
  out.hail_dbz_threshold = in.hail_dbz_threshold;
  out.base_threshold = in.base_threshold;
  out.top_threshold = in.top_threshold;
  out.min_storm_size = in.min_storm_size;
  out.max_storm_size = in.max_storm_size;
  out.morphology_erosion_threshold = in.morphology_erosion_threshold;
  out.morphology_refl_divisor = in.morphology_refl_divisor;
  out.min_radar_tops = in.min_radar_tops;
  out.tops_edge_margin = in.tops_edge_margin;
  out.z_p_coeff = in.z_p_coeff;
  out.z_p_exponent = in.z_p_exponent;
  out.z_m_coeff = in.z_m_coeff;
  out.z_m_exponent = in.z_m_exponent;
  out.sectrip_vert_aspect = in.sectrip_vert_aspect;
  out.sectrip_horiz_aspect = in.sectrip_horiz_aspect;
  out.sectrip_orientation_error = in.sectrip_orientation_error;
  out.poly_start_az = in.poly_start_az;
  out.poly_delta_az = in.poly_delta_az;
  out.hail_z_m_coeff = in.hail_z_m_coeff;
  out.hail_z_m_exponent = in.hail_z_m_exponent;
  out.hail_mass_dbz_threshold = in.hail_mass_dbz_threshold;
  out.tops_dbz_threshold = in.tops_dbz_threshold;
  out.precip_plane_ht = in.precip_plane_ht;
  out.low_convectivity_threshold = in.low_convectivity_threshold;
  out.high_convectivity_threshold = in.high_convectivity_threshold;
  out.check_morphology = in.check_morphology;
  out.check_tops = in.check_tops;
  out.vel_available = in.vel_available;
  out.n_poly_sides = in.n_poly_sides;

  switch (in.precip_computation_mode) {
    case TITAN_PRECIP_AT_SPECIFIED_HT:
      out.precip_computation_mode = StormParams::kPrecipAtSpecifiedHt;
      break;
    case TITAN_PRECIP_AT_LOWEST_VALID_HT:
      out.precip_computation_mode = StormParams::kPrecipAtLowestValidHt;
      break;
    case TITAN_PRECIP_FROM_LOWEST_AVAILABLE_REFL:
      out.precip_computation_mode =
        StormParams::kPrecipFromLowestAvailableRefl;
      break;
    case TITAN_PRECIP_FROM_COLUMN_MAX:
    default:
      out.precip_computation_mode = StormParams::kPrecipFromColumnMax;
  }

  return out;

}

// The grid comes from the input coord_t rather than the v5
// titan_grid_t, which has only some of the projection params.

Grid NcStormsOutput::_convert(const Mdvx::coord_t &in)
{

  Grid out;
  out.nx = in.nx;
  out.ny = in.ny;
  out.nz = in.nz;
  out.minx = in.minx;
  out.miny = in.miny;
  out.minz = in.minz;
  out.dx = in.dx;
  out.dy = in.dy;
  out.dz = in.dz;
  out.dz_constant = in.dz_constant;
  out.sensor_x = in.sensor_x;
  out.sensor_y = in.sensor_y;
  out.sensor_z = in.sensor_z;
  out.sensor_lat = in.sensor_lat;
  out.sensor_lon = in.sensor_lon;
  out.proj_type = in.proj_type;
  out.proj_origin_lat = in.proj_origin_lat;
  out.proj_origin_lon = in.proj_origin_lon;

  switch (in.proj_type) {
    case Mdvx::PROJ_FLAT:
      out.proj_rotation = in.proj_params.flat.rotation;
      break;
    case Mdvx::PROJ_LAMBERT_CONF:
      out.proj_lat1 = in.proj_params.lc2.lat1;
      out.proj_lat2 = in.proj_params.lc2.lat2;
      break;
    case Mdvx::PROJ_POLAR_STEREO:
      out.proj_tangent_lon = in.proj_params.ps.tan_lon;
      out.proj_pole_type = in.proj_params.ps.pole_type;
      out.proj_central_scale = in.proj_params.ps.central_scale;
      break;
    case Mdvx::PROJ_OBLIQUE_STEREO:
      out.proj_tangent_lat = in.proj_params.os.tan_lat;
      out.proj_tangent_lon = in.proj_params.os.tan_lon;
      out.proj_central_scale = in.proj_params.os.central_scale;
      break;
    case Mdvx::PROJ_TRANS_MERCATOR:
      out.proj_central_scale = in.proj_params.tmerc.central_scale;
      break;
    case Mdvx::PROJ_ALBERS:
      out.proj_lat1 = in.proj_params.albers.lat1;
      out.proj_lat2 = in.proj_params.albers.lat2;
      break;
    default: {}
  }

  return out;

}

// The offsets, counts and storm_num are set by Dataset::addStorm().
// The hail metrics are a union in v5; gpropsUnionType says which
// member is set (as in TitanData::StormGprops::setFromLegacy).

GpropsRow NcStormsOutput::_convert(const storm_file_global_props_t &in,
                                   int gpropsUnionType)
{

  GpropsRow out;
  out.vol_centroid_x = in.vol_centroid_x;
  out.vol_centroid_y = in.vol_centroid_y;
  out.vol_centroid_z = in.vol_centroid_z;
  out.refl_centroid_x = in.refl_centroid_x;
  out.refl_centroid_y = in.refl_centroid_y;
  out.refl_centroid_z = in.refl_centroid_z;
  out.top = in.top;
  out.base = in.base;
  out.volume = in.volume;
  out.area_mean = in.area_mean;
  out.precip_flux = in.precip_flux;
  out.mass = in.mass;
  out.tilt_angle = in.tilt_angle;
  out.tilt_dirn = in.tilt_dirn;
  out.dbz_max = in.dbz_max;
  out.dbz_mean = in.dbz_mean;
  out.dbz_max_gradient = in.dbz_max_gradient;
  out.dbz_mean_gradient = in.dbz_mean_gradient;
  out.ht_of_dbz_max = in.ht_of_dbz_max;
  out.rad_vel_mean = in.rad_vel_mean;
  out.rad_vel_sd = in.rad_vel_sd;
  out.vorticity = in.vorticity;
  out.precip_area = in.precip_area;
  out.precip_area_centroid_x = in.precip_area_centroid_x;
  out.precip_area_centroid_y = in.precip_area_centroid_y;
  out.precip_area_orientation = in.precip_area_orientation;
  out.precip_area_minor_radius = in.precip_area_minor_radius;
  out.precip_area_major_radius = in.precip_area_major_radius;
  out.proj_area = in.proj_area;
  out.proj_area_centroid_x = in.proj_area_centroid_x;
  out.proj_area_centroid_y = in.proj_area_centroid_y;
  out.proj_area_orientation = in.proj_area_orientation;
  out.proj_area_minor_radius = in.proj_area_minor_radius;
  out.proj_area_major_radius = in.proj_area_major_radius;
  out.vil_from_maxz = in.vil_from_maxz;
  out.convectivity_median = in.convectivity_median;
  out.base_layer = in.base_layer;
  out.top_missing = in.top_missing;
  out.range_limited = in.range_limited;
  out.second_trip = in.second_trip;
  out.hail_present = in.hail_present;
  out.anom_prop = in.anom_prop;
  out.bounding_min_ix = in.bounding_min_ix;
  out.bounding_min_iy = in.bounding_min_iy;
  out.bounding_max_ix = in.bounding_max_ix;
  out.bounding_max_iy = in.bounding_max_iy;
  for (int ii = 0; ii < kNPolySides; ii++) {
    out.proj_area_polygon[ii] = in.proj_area_polygon[ii];
  }

  if (gpropsUnionType == UNION_HAIL) {
    out.hailFOKRcategory = in.add_on.hail_metrics.FOKRcategory;
    out.hailWaldvogelProb = in.add_on.hail_metrics.waldvogelProbability;
    out.hailMassAloft = in.add_on.hail_metrics.hailMassAloft;
    out.hailVertIntgMass = in.add_on.hail_metrics.vihm;
  } else if (gpropsUnionType == UNION_NEXRAD_HDA) {
    out.hda_poh = in.add_on.hda.poh;
    out.hda_shi = in.add_on.hda.shi;
    out.hda_posh = in.add_on.hda.posh;
    out.hda_mehs = in.add_on.hda.mehs;
  }

  return out;

}

LayerRow NcStormsOutput::_convert(const storm_file_layer_props_t &in)
{
  LayerRow out;
  out.vol_centroid_x = in.vol_centroid_x;
  out.vol_centroid_y = in.vol_centroid_y;
  out.refl_centroid_x = in.refl_centroid_x;
  out.refl_centroid_y = in.refl_centroid_y;
  out.area = in.area;
  out.dbz_max = in.dbz_max;
  out.dbz_mean = in.dbz_mean;
  out.mass = in.mass;
  out.rad_vel_mean = in.rad_vel_mean;
  out.rad_vel_sd = in.rad_vel_sd;
  out.vorticity = in.vorticity;
  out.convectivity_median = in.convectivity_median;
  return out;
}

HistRow NcStormsOutput::_convert(const storm_file_dbz_hist_t &in)
{
  HistRow out;
  out.percent_volume = in.percent_volume;
  out.percent_area = in.percent_area;
  return out;
}

// v5 runs: ix, iy, iz, n

RunRow NcStormsOutput::_convert(const storm_file_run_t &in)
{
  RunRow out;
  out.run_ix = in.ix;
  out.run_iy = in.iy;
  out.run_iz = in.iz;
  out.run_len = in.n;
  return out;
}
