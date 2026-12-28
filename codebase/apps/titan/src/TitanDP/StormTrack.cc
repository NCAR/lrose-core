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
///////////////////////////////////////////////////////////////
// StormTrack.cc
//
// StormTrack object
//
// Mike Dixon, RAP, NCAR,
// P.O.Box 3000, Boulder, CO, 80307-3000, USA
//
// April 1999
//
// Dec 2026: ported to titan_dp::Dataset and TrackSet (TitanDP M7).
//
///////////////////////////////////////////////////////////////

#include "StormTrack.hh"
#include "TrOverlaps.hh"
#include "TrConsolidate.hh"
#include "TrForecast.hh"
#include <titan/dp/StormsFile.hh>
#include <toolsa/pmu.h>
#include <toolsa/mem.h>
#include <rapmath/umath.h>
using namespace std;

// Constructor

StormTrack::StormTrack(const string &prog_name, const Params &params,
		       titan_dp::Dataset &ds,
		       ModelProfile &modelProfile,
		       const string &tracks_dir,
		       const string &tag) :
  Worker(prog_name, params),
  _ds(ds),
  _writer(tracks_dir.empty() ? string(params.storm_data_dir) : tracks_dir,
          tag),
  _modelProfile(modelProfile)
  
{

  _fatalError = false;
  _writeFailed = false;
  _filePrepared = false;
  _scan_num = 0;
  _n_storms = 0;
  MEM_zero(_time1);
  MEM_zero(_time2);
  MEM_zero(_scan_time);

}

// destructor

StormTrack::~StormTrack()

{
  _clearStorms1();
  _clearStorms2();
}

///////////////////////
// clear storms1 vector

void StormTrack::_clearStorms1()

{
  for (size_t ii = 0; ii < _storms1.size(); ii++) {
    delete _storms1[ii];
  }
  _storms1.clear();
}

///////////////////////
// clear storms2 vector

void StormTrack::_clearStorms2()

{
  for (size_t ii = 0; ii < _storms2.size(); ii++) {
    delete _storms2[ii];
  }
  _storms2.clear();
}

//////////////////////////////////////////////////
// TrackAll()
//
// Track all the scans in the dataset, from the first, then write the
// tracks file once.

int StormTrack::TrackAll(const string &storms_path,
			 const titan_dp::CommitInfo &storms)

{

  _fatalError = false;
  _filePrepared = false;
  _stormsPath = storms_path;

  int nScans = _ds.nScans();
  if (nScans == 0) {
    return 0;
  }

  // set up scan 0, and start a track for each storm

  if (_setupScan(0)) {
    cerr << "ERROR - StormTrack::TrackAll" << endl;
    cerr << "  Cannot setup scan 0" << endl;
    return -1;
  }
  _time1 = _scan_time;

  _clearStorms1();
  if (_loadStormProps(_storms1)) {
    cerr << "ERROR - StormTrack::TrackAll" << endl;
    return -1;
  }

  if (_startTracks()) {
    cerr << "ERROR - StormTrack::TrackAll" << endl;
    return -1;
  }
  
  // loop through scans

  for (int iscan = 1; iscan < nScans; iscan++) {
    
    // set up this scan

    if (_setupScan(iscan)) {
      cerr << "ERROR - StormTrack::TrackAll" << endl;
      cerr << "  Cannot setup scan " << iscan << endl;
      return -1;
    }
    _time2 = _scan_time;

    // load the storm props for this scan into _storms2
    
    _clearStorms2();
    if (_loadStormProps(_storms2)) {
      cerr << "ERROR - StormTrack::TrackAll" << endl;
      cerr << "  Cannot load storm props" << endl;
      return -1;
    }
    
    // init arrays for tracking

    _initForTracking();

    // track

    if (_track(iscan)) {
      cerr << "ERROR - StormTrack::TrackAll" << endl;
      cerr << "  Cannot track scan number: " << iscan << endl;
      return -1;
    }
    
    // copy the continuing tracks from _storms2 across to
    // _storms1, freeing the rest

    _transferStorms();
    
  } // iscan

  _filePrepared = true;
  _writeTracksFile(storms);

  return 0;

}

//////////////////////////////////////////////////
// PrepareNewFile()
//
// Start tracking with the first scan

int StormTrack::PrepareNewFile(const titan_dp::CommitInfo &storms)

{

  _fatalError = false;
  _filePrepared = false;

  // set up scan 0

  if (_setupScan(0)) {
    cerr << "ERROR - StormTrack::PrepareNewFile" << endl;
    cerr << "  Cannot setup scan 0" << endl;
    return -1;
  }
  _time1 = _scan_time;

  // load the storm props for scan 0 into array _storms1
  
  _clearStorms1();
  if (_loadStormProps(_storms1)) {
    cerr << "ERROR - StormTrack::PrepareNewFile" << endl;
    return -1;
  }

  // start a track for each storm
  
  if (_startTracks()) {
    cerr << "ERROR - StormTrack::PrepareNewFile" << endl;
    return -1;
  }

  _filePrepared = true;
  _writeTracksFile(storms);

  return 0;

}

//////////////////////////////////////////////////
// TrackLastScan()
//
// Track the last scan in the dataset

int StormTrack::TrackLastScan(const titan_dp::CommitInfo &storms)

{

  _fatalError = false;

  if (!_filePrepared) {
    cerr << "ERROR - StormTrack::TrackLastScan" << endl;
    cerr << "  Tracking has not been started yet." << endl;
    return -1;
  }

  // set up latest scan

  if (_setupScan(_ds.nScans() - 1)) {
    cerr << "ERROR - StormTrack::TrackLastScan" << endl;
    cerr << "  Cannot setup latest scan" << endl;
    return -1;
  }
  _time2 = _scan_time;

  // load the storm props for this scan into _storms2
  
  _clearStorms2();
  if (_loadStormProps(_storms2)) {
    cerr << "ERROR - StormTrack::TrackLastScan" << endl;
    cerr << "  Cannot load storm props" << endl;
    return -1;
  }
  
  // init arrays for tracking
  
  _initForTracking();
  
  // track
  
  if (_track(_scan_num)) {
    cerr << "ERROR - TitanDP::StormTrack::TrackLastScan" << endl;
    cerr << "  Cannot track scan number: " << _scan_num << endl;
    return -1;
  }
  
  // copy the continuing tracks from _storms2 across to
  // _storms1, freeing the rest
  
  _transferStorms();
  
  // A failed write of the tracks file is not a tracking failure: the
  // tracks are complete in memory, and the next scan writes the file
  // again.
  
  _writeTracksFile(storms);

  return (0);

}

/////////////////////
// _loadStormProps()
//
// load storm props
//
// Returns 0 on success, -1 on failure.
//

int StormTrack::_loadStormProps(vector<TrStorm*> &storms)

{
     
  for (int istorm = 0; istorm < _n_storms; istorm++) {
    TrStorm *storm = new TrStorm;
    if (storm->load_props(istorm, _scan_time, _ds, _scan_num)) {
      cerr << "ERROR - StormTrack::_loadStormProps" << endl;
      cerr << "  Storm proj runs not available" << endl;
      delete storm;
      return -1;
    }
    storm->status.match = -1;
    storms.push_back(storm);
  }
  return 0;

}

/******************************************************************
 * _initForTracking()
 *
 * reallocate and initialize vectors
 */

void StormTrack::_initForTracking()

{
  
  // vector reallocation: room for a new track for every storm

  int nToAdd =
    (_tracks.nSimple() + _storms2.size()) - _trackUtime.size();
  
  for (int i = 0; i < nToAdd; i++) {
    TrackUtime ttime;
    MEM_zero(ttime);
    _trackUtime.push_back(ttime);
  }
  
  // reset storms1 array values
    
  for (size_t istorm = 0; istorm < _storms1.size(); istorm++) {
    TrStorm &storm = *_storms1[istorm];
    storm.status.sum_overlap = 0.0;
    storm.status.sum_simple_tracks = 0;
    storm.status.n_match = 0;
    storm.status.match = -1;
  }

}

//////////////////////////////////////////////////
// _startTracks()
//
// Start the tracks with the storms of the first scan, in _storms1

int StormTrack::_startTracks()

{

  // clear the tracks, and set the params

  _tracks.clear();
  _initTrackingParams(_tracks.params());

  // a track time slot for each storm

  _trackUtime.clear();
  for (size_t i = 0; i < _storms1.size(); i++) {
    TrackUtime ttime;
    MEM_zero(ttime);
    _trackUtime.push_back(ttime);
  }
  
  /*
   * initialize new tracks for all the storms
   */
    
  int scan_num = 0;
  
  for (size_t istorm = 0; istorm < _storms1.size(); istorm++) {
    
    _storms1[istorm]->track.init_new(_tracks,
				     &_time1,
				     _trackUtime,
				     scan_num,
				     true, -1, 0, 0,
				     &_time1,
				     _params.debug >= Params::DEBUG_EXTRA);
    
    _storms1[istorm]->update_times(&_time1,
				   _trackUtime,
				   _params.tracking_forecast_weights_n);
    
    if (_writeTrack(&_time1,
		    _trackUtime,
		    *_storms1[istorm],
		    istorm,
		    scan_num)) {
      cerr << "ERROR - StormTrack::_startTracks" << endl;
      return -1;
    }
    
  } /* istorm */

  return 0;

}

///////////////////////////////////////////////////////////////////
// _track()
//
// performs tracking algorithm from previous scan to this scan

int StormTrack::_track(int scan_num)
  
{
  
  PMU_auto_register("in _track()");

  // compute delta time in hours and mins
  
  int d_secs = _time2.unix_time - _time1.unix_time;
  double d_hours = (double) d_secs / 3600.0;
  
  // debug print
  
  if (_params.debug) {
    fprintf(stderr, "------------ tracking ------------\n");
    fprintf(stderr, "Tracking scan %d to scan %d\n",
	    (int) (scan_num - 1), (int) scan_num);
    fprintf(stderr, "  Time 1: %2d/%2d/%2d %2d:%2d:%2d, nstorms %d\n",
	    _time1.year, _time1.month, _time1.day,
	    _time1.hour, _time1.min, _time1.sec, (int) _storms1.size());
    fprintf(stderr, "  Time 2: %2d/%2d/%2d %2d:%2d:%2d, nstorms %d\n",
	    _time2.year, _time2.month, _time2.day,
	    _time2.hour, _time2.min, _time2.sec, (int) _storms2.size());
    fprintf(stderr, "  Dtime (secs) : %d\n", (int) d_secs);
  }
  
  if (d_secs <= 0) {
    fprintf(stderr, "ERROR - %s::StormTrack::_track\n", _progName.c_str());
    fprintf(stderr, "Illegal condition - Dtime <= 0\n");
    _fatalError = true;
    return -1;
  }

  // match the storms from time1 to time2 - if match_scans returns failure,
  // set track numbers to next available ones, and reinitialize forecast
  
  if (d_secs <= _params.tracking_max_delta_time &&
      _storms1.size() != 0 && _storms2.size() != 0) {
      
    // compute bounding box limits for each current storm
    // and for the forecast position of each previous storm
    
    _loadBounds(d_hours);
    
    // load up overlap areas between polygons from time 1 and
    // polygons at time 2
    
    TrOverlaps overlaps(_progName, _params);
    overlaps.find(_scan->grid, _ds.params(), _storms1, _storms2, d_hours);

    // check overlap matches for max number of parents and children
    
    _checkMatches();

    // perform optimal match on storms which were not matched
    // using overlaps
    
    _matchStorms(d_hours);
    
    // resolve matches for those storms which do not have overlaps
    // but had a match identified by match_storms()
    
    _resolveMatches();

    // consolidate complex tracks

    TrConsolidate consolidate(_progName, _params);
    if (consolidate.run(_tracks, _storms1, _storms2, _trackUtime)) {
      cerr << "ERROR - StormTrack::_track()" << endl;
      cerr << "  Cannot consolidate tracks" << endl;
      return -1;
    }
    
    if (_params.debug >= Params::DEBUG_VERBOSE) {
      _printMatches();
    }
    
  } else {
    
    for (size_t jstorm = 0; jstorm < _storms2.size(); jstorm++) {
      _storms2[jstorm]->status.starts = true;
    }
    
  } // if (d_secs ...
  
  // set up the tracks at time 2
  
  if (_updateTracks(&_time2, scan_num, d_hours)) {
    cerr << "ERROR - StormTrack::_track()" << endl;
    cerr << "  Cannot update tracks" << endl;
    return -1;
  }
  
  // update the track times and compute the forecasts
  
  TrForecast forecast(_progName, _params, _modelProfile);
  
  for (size_t jstorm = 0; jstorm < _storms2.size(); jstorm++) {
    
    _storms2[jstorm]->update_times(&_time2, _trackUtime,
				   _params.tracking_forecast_weights_n);
    
    forecast.compute(*_scan, *_storms2[jstorm], jstorm);
    
  } // jstorm
  
  if (_storms2.size() > 0) {

    // compute speed and direction
    
    forecast.compute_speed_and_dirn(*_scan, _storms2);
    
  }
  
  // add the track entries for this scan
  
  for (size_t jstorm = 0; jstorm < _storms2.size(); jstorm++) {
    
    if (_writeTrack(&_time2,
		    _trackUtime,
		    *_storms2[jstorm],
		    jstorm,
		    scan_num)) {
      cerr << "ERROR - StormTrack::_track" << endl;
      return -1;
    }
    
  } // jstorm
  
  return 0;

}

////////////////////////////////////////////////////////////////////
// _transferStorms()
//
// Copy continuing storms across from _storms2 to _storms1, freeing
// the rest.

void StormTrack::_transferStorms()

{

  _clearStorms1();
  for (size_t j = 0; j < _storms2.size(); j++) {
    _storms1.push_back(_storms2[j]);
  }
  _storms2.clear();
  _time1 = _time2;

}

/////////////////////////////////////////////////////////////
// _loadBounds()
//
// Compute the bounding limits for the projected area of each
// storm, either in it's present or forecast state
 
void StormTrack::_loadBounds(double d_hours)
  
{
  
  double current_x, current_y, current_area;
  double forecast_x, forecast_y, forecast_area;
  double dx_dt, dy_dt, darea_dt;
  double length_ratio;
  double current_minx, current_miny, current_maxx, current_maxy;

  const titan_grid_t &grid = _scan->grid;
  double fcast_minx, fcast_miny, fcast_maxx, fcast_maxy;
  
  for (size_t istorm = 0; istorm < _storms1.size(); istorm++) {

    /*
     * for storms in prev scan, compute the bounding limits
     * based on the forecast as well as the current position
     */

    TrStorm &storm = *_storms1[istorm];
	    
    dx_dt = storm.track.status.dval_dt.proj_area_centroid_x;
    dy_dt = storm.track.status.dval_dt.proj_area_centroid_y;
    darea_dt = storm.track.status.dval_dt.proj_area;
	    
    current_x = storm.current.proj_area_centroid_x;
    current_y = storm.current.proj_area_centroid_y;
    current_area = storm.current.proj_area;
	    
    forecast_x = current_x + dx_dt * d_hours;
    forecast_y = current_y + dy_dt * d_hours;
	    
    forecast_area = current_area + darea_dt * d_hours;
    if (forecast_area < 1.0) {
      forecast_area = 1.0;
    }

    if (current_area > 0) {
      length_ratio = pow((forecast_area / current_area), 0.5);
    } else {
      length_ratio = 1.0;
    }

    current_minx =
      grid.minx + (storm.current.bound.min_ix - 0.5) * grid.dx;
    current_miny =
      grid.miny + (storm.current.bound.min_iy - 0.5) * grid.dy;
    current_maxx =
      grid.minx + (storm.current.bound.max_ix + 0.5) * grid.dx;
    current_maxy =
      grid.miny + (storm.current.bound.max_iy + 0.5) * grid.dy;

    fcast_minx =
      forecast_x - (current_x - current_minx) * length_ratio;
    fcast_miny =
      forecast_y - (current_y - current_miny) * length_ratio;
    fcast_maxx =
      forecast_x - (current_x - current_maxx) * length_ratio;
    fcast_maxy =
      forecast_y - (current_y - current_maxy) * length_ratio;

    storm.box_for_overlap.min_ix =
      (si32) ((fcast_minx - grid.minx) / grid.dx + 0.5);
    storm.box_for_overlap.min_iy =
      (si32) ((fcast_miny - grid.miny) / grid.dy + 0.5);
    storm.box_for_overlap.max_ix =
      (si32) ((fcast_maxx - grid.minx) / grid.dx + 0.5);
    storm.box_for_overlap.max_iy =
      (si32) ((fcast_maxy - grid.miny) / grid.dy + 0.5);

    storm.track.status.forecast_x = forecast_x;
    storm.track.status.forecast_y = forecast_y;
    storm.track.status.forecast_area = forecast_area;
    storm.track.status.forecast_length_ratio = length_ratio;

  } /* istorm */

  for (size_t jstorm = 0; jstorm < _storms2.size(); jstorm++) {

    /*
     * for storms in current scan, bounding box is based
     * on the current scan
     */

    TrStorm &storm = *_storms2[jstorm];
    storm.box_for_overlap = storm.current.bound;

  } // jstorm

}

///////////////////////
// _initTrackingParams()
//
// Tracking params, stored with the tracks
//

void StormTrack::_initTrackingParams(titan_dp::TrackingParams &tparams)

{

  tparams = titan_dp::TrackingParams();

  tparams.grid_type = _scan->grid.proj_type;
  tparams.nweights_forecast = _params.tracking_forecast_weights_n;
  
  if (_params.tracking_forecast_type == Params::TREND) {
    tparams.forecast_type = titan_dp::TrackingParams::kForecastByTrend;
  } else if (_params.tracking_forecast_type == Params::PARABOLIC) {
    tparams.forecast_type = titan_dp::TrackingParams::kForecastByParabola;
  } else {
    tparams.forecast_type = titan_dp::TrackingParams::kForecastByRegression;
  }

  for (int iweight  = 0;
       iweight < _params.tracking_forecast_weights_n; iweight++) {
    tparams.forecast_weights[iweight] =
      _params._tracking_forecast_weights[iweight];
  }

  tparams.weight_distance = _params.tracking_weight_distance;
  tparams.weight_delta_cube_root_volume = 
    _params.tracking_weight_delta_cube_root_volume;
  tparams.max_tracking_speed = _params.tracking_max_speed;
  tparams.max_delta_time = _params.tracking_max_delta_time;
  tparams.min_history_for_valid_forecast =
    _params.tracking_min_history_for_valid_forecast;
  tparams.max_speed_for_valid_forecast = 
    _params.tracking_max_speed_for_valid_forecast;
  tparams.parabolic_growth_period = 
    _params.tracking_parabolic_growth_period;
  tparams.spatial_smoothing = _params.tracking_spatial_smoothing;
  tparams.smoothing_radius = _params.tracking_smoothing_radius;
  tparams.use_runs_for_overlaps = _params.tracking_use_runs_for_overlaps;
  tparams.scale_forecasts_by_history =
    _params.tracking_scale_forecasts_by_history;
  tparams.min_fraction_overlap = 0;
  tparams.min_sum_fraction_overlap = 
    _params.tracking_min_sum_fraction_overlap;
  
}

/**************************************************************************
 * _writeTrack()
 *
 * Set the track entry for a storm, and update its simple and complex
 * tracks
 *
 * Returns 0 on success, -1 on failure
 *
 *******************************************************************************/

int StormTrack::_writeTrack(date_time_t *dtime,
			    vector<TrackUtime> &track_utime,
			    TrStorm &storm,
			    int storm_num,
			    int scan_num)
     
{
  
  TrTrack &track = storm.track;
  int simple_track_num = track.status.simple_track_num;
  int complex_track_num = track.status.complex_track_num;

  /*
   * set up entry
   */
  
  titan_dp::EntryRow t_entry;

  t_entry.simple_track_num = simple_track_num;
  t_entry.complex_track_num = complex_track_num;
  t_entry.scan_num = scan_num;
  t_entry.storm_num = storm_num;
  t_entry.history_in_scans = track.status.history_in_scans;
  t_entry.history_in_secs = track.status.history_in_secs;
  t_entry.scan_origin = track.status.scan_origin;
  t_entry.duration_in_scans = track.status.duration_in_scans;
  t_entry.duration_in_secs = track.status.duration_in_secs;
  t_entry.forecast_valid = track.status.forecast_valid;
  t_entry.time = _scan_time.unix_time;
  t_entry.time_origin = track.status.time_origin.unix_time;

  /*
   * load up forecast rates of change
   */

  t_entry.dval_dt.proj_area_centroid_x =
    track.status.dval_dt.proj_area_centroid_x;
  t_entry.dval_dt.proj_area_centroid_y =
    track.status.dval_dt.proj_area_centroid_y;
  t_entry.dval_dt.vol_centroid_z = track.status.dval_dt.vol_centroid_z;
  t_entry.dval_dt.refl_centroid_z = track.status.dval_dt.refl_centroid_z;
  t_entry.dval_dt.top = track.status.dval_dt.top;
  t_entry.dval_dt.dbz_max = track.status.dval_dt.dbz_max;
  t_entry.dval_dt.volume = track.status.dval_dt.volume;
  t_entry.dval_dt.precip_flux = track.status.dval_dt.precip_flux;
  t_entry.dval_dt.mass = track.status.dval_dt.mass;
  t_entry.dval_dt.proj_area = track.status.dval_dt.proj_area;
  t_entry.dval_dt.smoothed_proj_area_centroid_x =
    track.status.dval_dt.smoothed_proj_area_centroid_x;
  t_entry.dval_dt.smoothed_proj_area_centroid_y =
    track.status.dval_dt.smoothed_proj_area_centroid_y;
  t_entry.dval_dt.smoothed_speed = track.status.dval_dt.smoothed_speed;
  t_entry.dval_dt.smoothed_direction = track.status.dval_dt.smoothed_direction;

  /*
   * the entry is indexed by the storm's gprops row; this appends it
   * to the simple track's entry list
   */
  
  _tracks.setEntry(_ds.stormIndex(scan_num, storm_num), t_entry);

  /*
   * update the simple track params
   */

  titan_dp::SimpleTrackRow &st_params = _tracks.simple(simple_track_num);

  st_params.end_scan = scan_num;
  st_params.history_in_scans = track.status.history_in_scans;
  st_params.history_in_secs = track.status.history_in_secs;
  st_params.duration_in_scans =
    st_params.end_scan - st_params.start_scan + 1;
  st_params.duration_in_secs = track.status.duration_in_secs;
  st_params.end_time = dtime->unix_time;
  track_utime[simple_track_num].end_simple = dtime->unix_time;
  
  /*
   * update the complex track if it has not already been
   * brought up to date
   */

  titan_dp::ComplexTrackRow &ct_params = _tracks.complex(complex_track_num);

  if ((ct_params.end_scan != scan_num) ||
      ct_params.duration_in_scans == 0) {
    
    ct_params.end_scan = scan_num;

    ct_params.duration_in_scans = 
      ct_params.end_scan - ct_params.start_scan + 1;

    track_utime[complex_track_num].end_complex = dtime->unix_time;
      
    if (ct_params.duration_in_scans == 1) {

      ct_params.duration_in_secs = 0;

    } else {

      ct_params.duration_in_secs = (int)
	(((double) dtime->unix_time -
	  (double) track_utime[complex_track_num].start_complex) *
	 (ct_params.duration_in_scans /
	  (ct_params.duration_in_scans - 1.0)) + 0.5);

    }
      
    ct_params.end_time = dtime->unix_time;

  } /* if (ct_params.end_scan != scan_num) */

  return (0);

}

/****************************************************************
 * _setupScan()
 *
 * Sets up the scan to be tracked: loads its detail rows from the
 * storms file if the dataset does not hold them, and sets
 * _scan, _scan_num, _scan_time and _n_storms.
 *
 * returns 0 on success, -1 on failure.
 */

int StormTrack::_setupScan(int scan_num)

{

  if (scan_num < 0 || scan_num >= _ds.nScans()) {
    cerr << "ERROR - " << _progName << "::StormTrack::_setupScan" << endl;
    cerr << "  No scan number " << scan_num
         << ", nScans: " << _ds.nScans() << endl;
    return -1;
  }

  if (!_ds.hasDetails(scan_num)) {
    if (_stormsPath.empty()) {
      cerr << "ERROR - " << _progName << "::StormTrack::_setupScan" << endl;
      cerr << "  No details held for scan: " << scan_num << endl;
      return -1;
    }
    titan_dp::StormsFileReader reader;
    if (reader.readScanDetails(_stormsPath, _ds, scan_num)) {
      cerr << "ERROR - " << _progName << "::StormTrack::_setupScan" << endl;
      cerr << "  Cannot read details for scan " << scan_num
           << " from: " << _stormsPath << endl;
      cerr << "  " << reader.errStr() << endl;
      return -1;
    }
  }

  _scan.reset(new TrScan(_ds, scan_num));
  _scan_num = scan_num;
  _scan_time.unix_time = _scan->time;
  uconvert_from_utime(&_scan_time);
  _n_storms = _scan->nStorms;

  return (0);

}

/****************************************************************
 * _writeTracksFile()
 *
 * Writes the whole tracks file. storms is the commit state of the
 * storms file the scans are in.
 *
 * Returns 0 on success, -1 on failure (logged; the previous file is
 * left in place).
 */

int StormTrack::_writeTracksFile(const titan_dp::CommitInfo &storms)

{

  _writeFailed = false;
  if (_writer.write(_tracks, _ds, storms)) {
    _writeFailed = true;
    cerr << "ERROR - " << _progName << "::StormTrack::_writeTracksFile" << endl;
    cerr << "  Cannot write tracks file: " << _writer.path() << endl;
    cerr << "  " << _writer.errStr() << endl;
    return -1;
  }

  if (_params.debug >= Params::DEBUG_VERBOSE) {
    cerr << "Wrote tracks file: " << _writer.path() << endl;
  }

  return 0;

}
