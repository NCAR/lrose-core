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
/////////////////////////////////////////////////////////////
// V5Printer.cc
//
// Mike Dixon, EOL, NCAR, P.O.Box 3000, Boulder, CO, 80307-3000, USA
//
// Dec 2026
//
/////////////////////////////////////////////////////////////
//
// The v5 output format of PrintTitanDP. See V5Printer.hh.
//
// The printing functions follow PrintTitanFiles::_printStormsNc(),
// _printTracksNc(), _printTrackFullNc() and _printTrackSummaryNc()
// line for line, so that the outputs can be diffed. Keep them in
// step if PrintTitanFiles changes.
//
/////////////////////////////////////////////////////////////

#include "V5Printer.hh"
#include "PrintTitanDP.hh"

#include <toolsa/utim.h>
#include <algorithm>
#include <cstring>
#include <stdexcept>
#include <string>

using namespace titan_dp;

// copy a member of the same name and compatible type
#define V5_COPY(m) out.m = in.m

V5Printer::V5Printer(PrintTitanDP &app, const Params &params,
                     const Dataset &ds, const TrackSet &ts) :
        _app(app),
        _params(params),
        _ds(ds),
        _ts(ts)
{
  _stormParams = _convert(ds.params());
}

/////////////////////////////////////////////////////////////
// storms, as PrintTitanFiles::_printStormsNc()

int V5Printer::printStorms(FILE *out)
{

  fprintf(out, "STORM FILE\n");
  fprintf(out, "==========\n");
  fprintf(out, "\n");
  _stormHeader().print(out, "  ");

  bool full = (_params.print_level == Params::LEVEL_FULL);

  for (int iscan = 0; iscan < _ds.nScans(); iscan++) {

    if (!_app.scanSelected(iscan)) {
      continue;
    }
    TitanData::ScanHeader scan = _scanHeader(iscan);

    if (_params.print_level == Params::LEVEL_SUMMARY) {

      fprintf(out, "Scan, time, nstorms : %4d %s %4d\n",
              scan.scan_num, utimstr(scan.time), scan.nstorms);

    } else {

      scan.print(out, "    ");

      if (full) {
        if (_app.loadDetails(iscan)) {
          return -1;
        }
        for (int istorm = 0; istorm < scan.nstorms; istorm++) {
          if (_params.storm_num >= 0 && istorm != _params.storm_num) {
            continue;
          }
          if (_printStorm(out, _ds.stormIndex(iscan, istorm))) {
            return -1;
          }
        } // istorm
      } // if (full)

    }

  } // iscan

  return 0;

}

// One storm, with its details, as PrintTitanFiles prints it in full.

int V5Printer::_printStorm(FILE *out, int64_t stormIndex)
{

  int iscan = _ds.scanOfStorm(stormIndex);
  if (_app.loadDetails(iscan)) {
    return -1;
  }
  TitanData::ScanHeader scan = _scanHeader(iscan);
  TitanData::StormGprops gprops = _gprops(stormIndex);

  gprops.print(out, "      ", _stormParams, scan);
  TitanData::StormLprops::print(out, "      ", scan, gprops, _lprops(stormIndex));
  TitanData::StormDbzHist::print(out, "      ", _stormParams, gprops, _hist(stormIndex));
  if (_params.print_runs) {
    TitanData::StormRun::printRuns(out, "      ", gprops, _runs(_ds.runs(stormIndex)));
    TitanData::StormRun::printProjRuns(out, "      ", gprops,
                                       _runs(_ds.projRuns(stormIndex)));
  }

  return 0;

}

/////////////////////////////////////////////////////////////
// tracks, as PrintTitanFiles::_printTracksNc()

int V5Printer::printTracks(FILE *out)
{

  TitanData::TrackHeader header = _trackHeader();

  fprintf(out, "TRACK FILE\n");
  fprintf(out, "==========\n");
  fprintf(out, "\n");
  
  header.print(out, "  ");
  
  if (_params.print_level == Params::LEVEL_FULL) {
    _printTrackArrays(out, header);
    return _printTracksFull(out);
  } else if (_params.print_level == Params::LEVEL_SUMMARY) {
    return _printTracksSummary(out);
  }

  return 0;

}

// as PrintTitanFiles::_printTrackFullNc()

int V5Printer::_printTracksFull(FILE *out)
{

  // TitanDP holds no verification results (plan D4)
  bool printVerification = false;

  for (int complexNum : _ts.complexTrackNums()) {

    if (_params.track_num >= 0 && _params.track_num != complexNum) {
      continue;
    }

    TitanData::ComplexTrackParams ct = _complex(complexNum);
    ct.print(out, "    ", printVerification, _simplesForComplex(complexNum));

    for (int32_t simpleNum : _ts.simplesForComplex(complexNum)) {

      TitanData::SimpleTrackParams st = _simple(simpleNum);
      st.print(out, "      ");

      // PrintTitanFiles reads duration_in_scans entries
      Span<const int64_t> entries = _ts.stormsForSimple(simpleNum);
      int nEntries = std::min<int>(st.duration_in_scans, (int) entries.size());

      for (int ientry = 0; ientry < nEntries; ientry++) {

        int64_t stormIndex = entries[ientry];
        TitanData::TrackEntry entry = _entry(stormIndex);
        entry.print(out, "        ", ientry);

        if (_params.track_num >= 0) {
          int iscan = _ds.scanOfStorm(stormIndex);
          _scanHeader(iscan).print(out, "    ");
          if (_printStorm(out, stormIndex)) {
            return -1;
          }
        }

      } // ientry

    } // simpleNum

    fprintf(out, "\n");

  } // complexNum

  return 0;

}

// as PrintTitanFiles::_printTrackSummaryNc(), with no minimum duration

int V5Printer::_printTracksSummary(FILE *out)
{

  bool printVerification = false;

  if (_ts.nComplex() > 0) {
    fprintf(out, "COMPLEX TRACKS\n\n");
  }

  for (int complexNum : _ts.complexTrackNums()) {

    if (_params.track_num >= 0 && _params.track_num != complexNum) {
      continue;
    }

    TitanData::ComplexTrackParams ct = _complex(complexNum);
    ct.print(out, "    ", printVerification, _simplesForComplex(complexNum));

    for (int32_t simpleNum : _ts.simplesForComplex(complexNum)) {

      TitanData::SimpleTrackParams st = _simple(simpleNum);
      Span<const int64_t> entries = _ts.stormsForSimple(simpleNum);
      int nEntries = std::min<int>(st.duration_in_scans, (int) entries.size());

      fprintf(out, "\nTRACK NUMBER %d/%d\n\n", complexNum, simpleNum);
      
      fprintf(out, "%4s %10s %8s %7s %7s %7s %7s %7s %7s %7s %7s\n",
              "scan", "date", "time", "refl-x", "refl-y", "refl-z", "delta-z",
              "volume", "mass", "av area", "max dbz");
      
      fprintf(out, "%4s %10s %8s %7s %7s %7s %7s %7s %7s %7s %7s\n",
              " ", " ", " ", "(km)", "(km)", "(km)", "(km)",
              "(km3)", "(ktons)", "(km2)", "(dbz)");

      for (int ientry = 0; ientry < nEntries; ientry++) {
        int64_t stormIndex = entries[ientry];
        const GpropsRow &gp = _ds.storm(stormIndex);
        const ScanRow &scan = _ds.scan(_ds.scanOfStorm(stormIndex));
        // the format is PrintTitanFiles', including the missing space
        // before the 6th value
        fprintf(out, 
                "%4d %s "
                "%7.1f %7.1f %7.1f %7.1f %7.1f"
                "%7.1f %7.1f %7.1f\n", 
                scan.scan_num,
                utimstr(scan.time),
                gp.refl_centroid_x,
                gp.refl_centroid_y,
                gp.refl_centroid_z,
                gp.refl_centroid_z - gp.vol_centroid_z,
                gp.volume,
                gp.mass,
                gp.area_mean,
                gp.dbz_max);
      } // ientry

    } // simpleNum

  } // complexNum

  fprintf(out, "\n");

  return 0;

}

// TitanData::printTrackArrays(), with the arrays TitanFile keeps:
// the scan index, and the simple tracks per complex track, indexed by
// complex track number. Offsets are TitanDP's derived row indexes.

void V5Printer::_printTrackArrays(FILE *out, const TitanData::TrackHeader &header)
{

  int nSimple = _ts.nSimple();
  vector<int> complexNums(_ts.complexTrackNums().begin(),
                          _ts.complexTrackNums().end());
  vector<int> nSimplesPerComplex(nSimple, 0);
  vector<int> offsets(nSimple, 0);
  vector<vector<int>> simplesPerComplex(nSimple);
  int offset = 0;
  for (int complexNum : complexNums) {
    simplesPerComplex[complexNum] = _simplesForComplex(complexNum);
    nSimplesPerComplex[complexNum] = (int) simplesPerComplex[complexNum].size();
    offsets[complexNum] = offset;
    offset += nSimplesPerComplex[complexNum];
  }

  // scan index: per scan, the entries of its storms. Storm indexes
  // are entry rows, and a scan's storms are consecutive.

  vector<TitanData::TrackScanIndex> scanIndex(_ds.nScans());
  for (int iscan = 0; iscan < _ds.nScans(); iscan++) {
    const ScanRow &scan = _ds.scan(iscan);
    TitanData::TrackScanIndex &index = scanIndex[iscan];
    index.utime = (time_t) scan.time;
    index.n_entries = 0;
    index.first_entry_offset = -1;
    for (int istorm = 0; istorm < scan.nstorms; istorm++) {
      int64_t stormIndex = scan.gprops_offset + istorm;
      if (stormIndex < _ts.nEntries() && _ts.hasEntry(stormIndex)) {
        if (index.n_entries == 0) {
          index.first_entry_offset = stormIndex;
        }
        index.n_entries++;
      }
    }
  }

  TitanData::printTrackArrays(out, "  ", header, complexNums,
                              nSimplesPerComplex, offsets,
                              simplesPerComplex, scanIndex);

}

/////////////////////////////////////////////////////////////
// conversion: storms

TitanData::StormHeader V5Printer::_stormHeader() const
{
  TitanData::StormHeader hdr;
  // file_time is not held by TitanDP; start and end are the scan times
  hdr.file_time = 0;
  if (_ds.nScans() > 0) {
    hdr.start_time = (time_t) _ds.scan(0).time;
    hdr.end_time = (time_t) _ds.scan(_ds.nScans() - 1).time;
  }
  hdr.n_scans = _ds.nScans();
  hdr.params = _stormParams;
  return hdr;
}

TitanData::ScanHeader V5Printer::_scanHeader(int iscan) const
{
  const ScanRow &in = _ds.scan(iscan);
  TitanData::ScanHeader out;
  out.time = (time_t) in.time;
  V5_COPY(gprops_offset);
  V5_COPY(min_z);
  V5_COPY(delta_z);
  V5_COPY(scan_num);
  V5_COPY(nstorms);
  V5_COPY(ht_of_freezing);
  out.grid = _convert(in.grid);
  return out;
}

TitanData::StormGprops V5Printer::_gprops(int64_t stormIndex) const
{

  const GpropsRow &in = _ds.storm(stormIndex);
  TitanData::StormGprops out;

  V5_COPY(layer_props_offset);
  V5_COPY(dbz_hist_offset);
  V5_COPY(runs_offset);
  V5_COPY(proj_runs_offset);
  V5_COPY(vol_centroid_x);
  V5_COPY(vol_centroid_y);
  V5_COPY(vol_centroid_z);
  V5_COPY(refl_centroid_x);
  V5_COPY(refl_centroid_y);
  V5_COPY(refl_centroid_z);
  V5_COPY(top);
  V5_COPY(base);
  V5_COPY(volume);
  V5_COPY(area_mean);
  V5_COPY(precip_flux);
  V5_COPY(mass);
  V5_COPY(tilt_angle);
  V5_COPY(tilt_dirn);
  V5_COPY(dbz_max);
  V5_COPY(dbz_mean);
  V5_COPY(dbz_max_gradient);
  V5_COPY(dbz_mean_gradient);
  V5_COPY(ht_of_dbz_max);
  V5_COPY(rad_vel_mean);
  V5_COPY(rad_vel_sd);
  V5_COPY(vorticity);
  V5_COPY(precip_area);
  V5_COPY(precip_area_centroid_x);
  V5_COPY(precip_area_centroid_y);
  V5_COPY(precip_area_orientation);
  V5_COPY(precip_area_minor_radius);
  V5_COPY(precip_area_major_radius);
  V5_COPY(proj_area);
  V5_COPY(proj_area_centroid_x);
  V5_COPY(proj_area_centroid_y);
  V5_COPY(proj_area_orientation);
  V5_COPY(proj_area_minor_radius);
  V5_COPY(proj_area_major_radius);
  for (int i = 0; i < TitanData::StormGprops::GPROPS_N_POLY_SIDES &&
         i < (int) in.proj_area_polygon.size(); i++) {
    out.proj_area_polygon[i] = in.proj_area_polygon[i];
  }
  V5_COPY(storm_num);
  V5_COPY(n_layers);
  V5_COPY(base_layer);
  V5_COPY(n_dbz_intervals);
  V5_COPY(n_runs);
  V5_COPY(n_proj_runs);
  V5_COPY(top_missing);
  V5_COPY(range_limited);
  V5_COPY(second_trip);
  V5_COPY(hail_present);
  V5_COPY(anom_prop);
  V5_COPY(bounding_min_ix);
  V5_COPY(bounding_min_iy);
  V5_COPY(bounding_max_ix);
  V5_COPY(bounding_max_iy);
  V5_COPY(vil_from_maxz);
  V5_COPY(convectivity_median);
  V5_COPY(hailFOKRcategory);
  V5_COPY(hailWaldvogelProb);
  V5_COPY(hailMassAloft);
  V5_COPY(hailVertIntgMass);
  V5_COPY(hda_poh);
  V5_COPY(hda_shi);
  V5_COPY(hda_posh);
  V5_COPY(hda_mehs);

  // TitanDP dropped ltg_count (design doc §6.1); a file that has it
  // (TitanFile) loads it as an extension column

  out.ltg_count = 0.0f;
  int icol = _ds.gpropsExt().findColumn("ltg_count");
  if (icol >= 0) {
    out.ltg_count = _ds.gpropsExt().value((size_t) icol, (size_t) stormIndex);
  }

  return out;

}

vector<TitanData::StormLprops> V5Printer::_lprops(int64_t stormIndex) const
{
  vector<TitanData::StormLprops> lprops;
  for (const LayerRow &in : _ds.layers(stormIndex)) {
    TitanData::StormLprops out;
    V5_COPY(vol_centroid_x);
    V5_COPY(vol_centroid_y);
    V5_COPY(refl_centroid_x);
    V5_COPY(refl_centroid_y);
    V5_COPY(area);
    V5_COPY(dbz_max);
    V5_COPY(dbz_mean);
    V5_COPY(mass);
    V5_COPY(rad_vel_mean);
    V5_COPY(rad_vel_sd);
    V5_COPY(vorticity);
    V5_COPY(convectivity_median);
    lprops.push_back(out);
  }
  return lprops;
}

vector<TitanData::StormDbzHist> V5Printer::_hist(int64_t stormIndex) const
{
  vector<TitanData::StormDbzHist> hist;
  for (const HistRow &in : _ds.hist(stormIndex)) {
    TitanData::StormDbzHist out;
    V5_COPY(percent_volume);
    V5_COPY(percent_area);
    hist.push_back(out);
  }
  return hist;
}

vector<TitanData::StormRun> V5Printer::_runs(Span<const RunRow> runs)
{
  vector<TitanData::StormRun> v5runs;
  for (const RunRow &in : runs) {
    TitanData::StormRun out;
    V5_COPY(run_ix);
    V5_COPY(run_iy);
    V5_COPY(run_iz);
    V5_COPY(run_len);
    v5runs.push_back(out);
  }
  return v5runs;
}

TitanData::StormParams V5Printer::_convert(const titan_dp::StormParams &in)
{
  TitanData::StormParams out;
  V5_COPY(low_dbz_threshold);
  V5_COPY(high_dbz_threshold);
  V5_COPY(dbz_hist_interval);
  V5_COPY(hail_dbz_threshold);
  V5_COPY(base_threshold);
  V5_COPY(top_threshold);
  V5_COPY(min_storm_size);
  V5_COPY(max_storm_size);
  V5_COPY(morphology_erosion_threshold);
  V5_COPY(morphology_refl_divisor);
  V5_COPY(min_radar_tops);
  V5_COPY(tops_edge_margin);
  V5_COPY(z_p_coeff);
  V5_COPY(z_p_exponent);
  V5_COPY(z_m_coeff);
  V5_COPY(z_m_exponent);
  V5_COPY(sectrip_vert_aspect);
  V5_COPY(sectrip_horiz_aspect);
  V5_COPY(sectrip_orientation_error);
  V5_COPY(poly_start_az);
  V5_COPY(poly_delta_az);
  V5_COPY(check_morphology);
  V5_COPY(check_tops);
  V5_COPY(vel_available);
  V5_COPY(n_poly_sides);
  // lightning params dropped by TitanDP (design doc §6.1)
  out.ltg_count_time = 0.0f;
  out.ltg_count_margin_km = 0.0f;
  V5_COPY(hail_z_m_coeff);
  V5_COPY(hail_z_m_exponent);
  V5_COPY(hail_mass_dbz_threshold);
  // TitanDP always holds the hail metrics (plain gprops members), so
  // this is what Titan writes
  out.gprops_union_type = UNION_HAIL;
  V5_COPY(tops_dbz_threshold);
  V5_COPY(precip_plane_ht);
  V5_COPY(low_convectivity_threshold);
  V5_COPY(high_convectivity_threshold);
  out.precip_computation_mode =
    (TitanData::StormParams::precip_mode_t) in.precip_computation_mode;
  return out;
}

// The grid, as TitanFile fills Mdvx::coord_t when it reads a scan:
// the projection parameters go into the union member for the
// projection type, and the units are those TitanFile writes.

Mdvx::coord_t V5Printer::_convert(const Grid &in)
{

  Mdvx::coord_t out;
  memset(&out, 0, sizeof(out));

  V5_COPY(nx);
  V5_COPY(ny);
  V5_COPY(nz);
  V5_COPY(minx);
  V5_COPY(miny);
  V5_COPY(minz);
  V5_COPY(dx);
  V5_COPY(dy);
  V5_COPY(dz);
  V5_COPY(dz_constant);
  V5_COPY(sensor_x);
  V5_COPY(sensor_y);
  V5_COPY(sensor_z);
  V5_COPY(sensor_lat);
  V5_COPY(sensor_lon);
  V5_COPY(proj_type);
  V5_COPY(proj_origin_lat);
  V5_COPY(proj_origin_lon);

  switch (in.proj_type) {
    case Mdvx::PROJ_FLAT:
      out.proj_params.flat.rotation = in.proj_rotation;
      break;
    case Mdvx::PROJ_LAMBERT_CONF:
      out.proj_params.lc2.lat1 = in.proj_lat1;
      out.proj_params.lc2.lat2 = in.proj_lat2;
      break;
    case Mdvx::PROJ_POLAR_STEREO:
      out.proj_params.ps.tan_lon = in.proj_tangent_lon;
      out.proj_params.ps.pole_type = in.proj_pole_type;
      out.proj_params.ps.central_scale = in.proj_central_scale;
      break;
    case Mdvx::PROJ_OBLIQUE_STEREO:
      out.proj_params.os.tan_lat = in.proj_tangent_lat;
      out.proj_params.os.tan_lon = in.proj_tangent_lon;
      out.proj_params.os.central_scale = in.proj_central_scale;
      break;
    case Mdvx::PROJ_TRANS_MERCATOR:
      out.proj_params.tmerc.central_scale = in.proj_central_scale;
      break;
    case Mdvx::PROJ_ALBERS:
      out.proj_params.albers.lat1 = in.proj_lat1;
      out.proj_params.albers.lat2 = in.proj_lat2;
      break;
    default: {}
  }

  std::string horiz = in.horizUnits();
  strncpy(out.unitsx, horiz.c_str(), sizeof(out.unitsx) - 1);
  strncpy(out.unitsy, horiz.c_str(), sizeof(out.unitsy) - 1);
  strncpy(out.unitsz, "km", sizeof(out.unitsz) - 1);

  return out;

}

/////////////////////////////////////////////////////////////
// conversion: tracks

TitanData::TrackHeader V5Printer::_trackHeader() const
{

  TitanData::TrackHeader hdr;
  const titan_dp::TrackingParams &tp = _ts.params();

  hdr.params = _convert(tp);
  hdr.file_valid = 1;
  hdr.modify_code = 0;
  hdr.n_simple_tracks = _ts.nSimple();
  hdr.n_complex_tracks = _ts.nComplex();
  hdr.n_samples_for_forecast_stats = 0;   // verification not held
  hdr.n_scans = _ds.nScans();
  hdr.last_scan_num = _ds.nScans() - 1;
  hdr.max_simple_track_num = _ts.nSimple() - 1;
  hdr.max_complex_track_num = -1;
  for (int complexNum : _ts.complexTrackNums()) {
    hdr.max_complex_track_num = std::max(hdr.max_complex_track_num, complexNum);
  }
  // the fixed array sizes of the v5 layout
  hdr.max_parents = TitanData::SimpleTrackParams::MAX_PARENTS_;
  hdr.max_children = TitanData::SimpleTrackParams::MAX_CHILDREN_;
  hdr.max_nweights_forecast = TitanData::TrackingParams::MAX_NWEIGHTS_FCAST;
  // verification is not held (plan D4): verify stays initialized,
  // with verification_performed false

  return hdr;

}

TitanData::TrackingParams V5Printer::_convert(const titan_dp::TrackingParams &in)
{
  TitanData::TrackingParams out;
  for (int i = 0; i < TitanData::TrackingParams::MAX_NWEIGHTS_FCAST &&
         i < (int) in.forecast_weights.size(); i++) {
    out.forecast_weights[i] = in.forecast_weights[i];
  }
  V5_COPY(weight_distance);
  V5_COPY(weight_delta_cube_root_volume);
  V5_COPY(merge_split_search_ratio);
  V5_COPY(max_tracking_speed);
  V5_COPY(max_speed_for_valid_forecast);
  V5_COPY(parabolic_growth_period);
  V5_COPY(smoothing_radius);
  V5_COPY(min_fraction_overlap);
  V5_COPY(min_sum_fraction_overlap);
  V5_COPY(scale_forecasts_by_history);
  V5_COPY(use_runs_for_overlaps);
  V5_COPY(grid_type);
  // TitanData::TrackingParams::print() loops nweights_forecast times
  // over its fixed weights array, so clamp it: a bad file must not
  // make the printer read past the array. Valid files never exceed it.
  out.nweights_forecast = std::max(0, std::min<int32_t>
                                   (in.nweights_forecast,
                                    TitanData::TrackingParams::MAX_NWEIGHTS_FCAST));
  V5_COPY(forecast_type);
  V5_COPY(max_delta_time);
  V5_COPY(min_history_for_valid_forecast);
  V5_COPY(spatial_smoothing);
  return out;
}

TitanData::TrackFcastProps V5Printer::_convert(const FcastProps &in)
{
  TitanData::TrackFcastProps out;
  V5_COPY(proj_area_centroid_x);
  V5_COPY(proj_area_centroid_y);
  V5_COPY(vol_centroid_z);
  V5_COPY(refl_centroid_z);
  V5_COPY(top);
  V5_COPY(dbz_max);
  V5_COPY(volume);
  V5_COPY(precip_flux);
  V5_COPY(mass);
  V5_COPY(proj_area);
  V5_COPY(smoothed_proj_area_centroid_x);
  V5_COPY(smoothed_proj_area_centroid_y);
  V5_COPY(smoothed_speed);
  V5_COPY(smoothed_direction);
  return out;
}

TitanData::TrackContingency V5Printer::_convert(const Contingency &in)
{
  TitanData::TrackContingency out;
  V5_COPY(n_success);
  V5_COPY(n_failure);
  V5_COPY(n_false_alarm);
  return out;
}

// The v5 struct holds at most 8 parents and 8 children, and its
// print() loops nparents and nchildren times over those arrays, so
// longer lists are cut to 8, counts included.

TitanData::SimpleTrackParams V5Printer::_simple(int simpleNum) const
{

  const SimpleTrackRow &in = _ts.simple(simpleNum);
  TitanData::SimpleTrackParams out;

  out.start_time = (time_t) in.start_time;
  out.end_time = (time_t) in.end_time;
  out.last_descendant_end_time = (time_t) in.last_descendant_end_time;
  out.time_origin = (time_t) in.time_origin;
  V5_COPY(simple_track_num);
  V5_COPY(complex_track_num);
  V5_COPY(last_descendant_simple_track_num);
  V5_COPY(start_scan);
  V5_COPY(end_scan);
  V5_COPY(last_descendant_end_scan);
  V5_COPY(scan_origin);
  V5_COPY(history_in_scans);
  V5_COPY(history_in_secs);
  V5_COPY(duration_in_scans);
  V5_COPY(duration_in_secs);

  Span<const int64_t> entries = _ts.stormsForSimple(simpleNum);
  out.first_entry_offset = entries.empty() ? -1 : entries[0];

  Span<const int32_t> parents = _ts.parentsOf(simpleNum);
  Span<const int32_t> children = _ts.childrenOf(simpleNum);
  out.nparents = std::min<int32_t>((int32_t) parents.size(),
                                   TitanData::SimpleTrackParams::MAX_PARENTS_);
  out.nchildren = std::min<int32_t>((int32_t) children.size(),
                                    TitanData::SimpleTrackParams::MAX_CHILDREN_);
  for (int i = 0; i < out.nparents; i++) {
    out.parent[i] = parents[i];
  }
  for (int i = 0; i < out.nchildren; i++) {
    out.child[i] = children[i];
  }

  return out;

}

TitanData::ComplexTrackParams V5Printer::_complex(int complexNum) const
{
  const ComplexTrackRow &in = _ts.complex(complexNum);
  TitanData::ComplexTrackParams out;
  out.start_time = (time_t) in.start_time;
  out.end_time = (time_t) in.end_time;
  V5_COPY(complex_track_num);
  V5_COPY(n_simple_tracks);
  V5_COPY(start_scan);
  V5_COPY(end_scan);
  V5_COPY(duration_in_scans);
  V5_COPY(duration_in_secs);
  V5_COPY(volume_at_start_of_sampling);
  V5_COPY(volume_at_end_of_sampling);
  V5_COPY(n_top_missing);
  V5_COPY(n_range_limited);
  V5_COPY(start_missing);
  V5_COPY(end_missing);
  V5_COPY(n_samples_for_forecast_stats);
  out.ellipse_verify = _convert(in.ellipse_verify);
  out.polygon_verify = _convert(in.polygon_verify);
  out.forecast_bias = _convert(in.forecast_bias);
  out.forecast_rmse = _convert(in.forecast_rmse);
  return out;
}

// An entry, with the linked-list offsets derived as the TitanDP
// tracks writer derives them: row indexes, -1 for none.

TitanData::TrackEntry V5Printer::_entry(int64_t stormIndex) const
{

  const EntryRow &in = _ts.entry(stormIndex);
  TitanData::TrackEntry out;

  out.time = (time_t) in.time;
  out.time_origin = (time_t) in.time_origin;
  V5_COPY(scan_origin);
  V5_COPY(scan_num);
  V5_COPY(storm_num);
  V5_COPY(simple_track_num);
  V5_COPY(complex_track_num);
  V5_COPY(history_in_scans);
  V5_COPY(history_in_secs);
  V5_COPY(duration_in_scans);
  V5_COPY(duration_in_secs);
  V5_COPY(forecast_valid);
  out.dval_dt = _convert(in.dval_dt);

  out.this_entry_offset = stormIndex;
  out.prev_entry_offset = -1;
  out.next_entry_offset = -1;
  out.next_scan_entry_offset = -1;
  Span<const int64_t> list = _ts.stormsForSimple(in.simple_track_num);
  for (size_t k = 0; k < list.size(); k++) {
    if (list[k] == stormIndex) {
      if (k > 0) {
        out.prev_entry_offset = list[k - 1];
      }
      if (k + 1 < list.size()) {
        out.next_entry_offset = list[k + 1];
      }
      break;
    }
  }

  return out;

}

vector<int> V5Printer::_simplesForComplex(int complexNum) const
{
  Span<const int32_t> simples = _ts.simplesForComplex(complexNum);
  return vector<int>(simples.begin(), simples.end());
}

#undef V5_COPY
