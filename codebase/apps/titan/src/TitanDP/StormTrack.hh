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
/////////////////////////////////////////////////////////////
// StormTrack.hh
//
// StormTrack object
//
// Mike Dixon, RAP, NCAR,
// P.O.Box 3000, Boulder, CO, 80307-3000, USA
//
// April 1999
//
///////////////////////////////////////////////////////////////

#ifndef StormTrack_H
#define StormTrack_H

#include "Worker.hh"
#include "TrStorm.hh"
#include "TrScan.hh"
#include "ModelProfile.hh"
#include <titan/dp/CommitInfo.hh>
#include <titan/dp/Dataset.hh>
#include <titan/dp/TrackSet.hh>
#include <titan/dp/TracksFile.hh>
#include <toolsa/MemBuf.hh>
#include <euclid/point.h>
#include <memory>
using namespace std;

////////////////////////
// This class
//
// Tracks the storms of a titan_dp::Dataset, scan by scan, into a
// titan_dp::TrackSet, and writes the day's tracks file after each
// scan (or once, after tracking a whole file again).
//
// The Dataset is owned by the caller and must outlive this object.
// Tracking a scan needs its detail rows (the projected runs, and the
// layers and histogram for regression forecasts). The scan just added
// has them; for earlier scans, on restart and in RETRACK mode, they
// are read from the storms file.
//
// There is no tracking state file: on restart, the tracks are built
// again by tracking the scans already in the storms file (plan M7).
// That reads the model winds again, if they are used.

class StormTrack : public Worker {
  
public:

  // constructor

  // ds holds the storms. modelProfile supplies the model winds for
  // early storm motion. Both are owned by the caller, and must
  // outlive this object. The tracks file is written in tracks_dir
  // (default: storm_data_dir), named YYYYMMDD.titandp.tracks.nc, or
  // YYYYMMDD.titandp.tracks.<tag>.nc if tag is not empty (plan D8; RETRACK
  // mode).

  StormTrack (const string &prog_name, const Params &params,
	      titan_dp::Dataset &ds,
	      ModelProfile &modelProfile,
	      const string &tracks_dir = "",
	      const string &tag = "");

  // destructor
  
  ~StormTrack();

  // Track all scans in the dataset, from the first, and write the
  // tracks file. storms_path is the storms file the scans were read
  // from, for the detail rows of past scans; storms is its commit
  // state. Used in RETRACK mode, and on restart before appending.

  int TrackAll(const string &storms_path,
	       const titan_dp::CommitInfo &storms);

  // Start tracking with the first scan in the dataset, and write the
  // tracks file. storms is the storms file commit state.

  int PrepareNewFile(const titan_dp::CommitInfo &storms);

  // Track the last scan in the dataset, and write the tracks file.

  int TrackLastScan(const titan_dp::CommitInfo &storms);

  // was error fatal?

  bool fatalError() { return _fatalError; }

  // Did the last write of the tracks file fail? In real time a failed
  // write is not a tracking failure, since the next scan writes the
  // file again, so the tracking calls do not return an error for it.
  // RETRACK mode, which writes once, checks this.

  bool writeFailed() const { return _writeFailed; }

  // the tracks

  const titan_dp::TrackSet &tracks() const { return _tracks; }

protected:
  
private:

  bool _fatalError;
  bool _writeFailed;
  titan_dp::Dataset &_ds;
  titan_dp::TrackSet _tracks;
  titan_dp::TracksFileWriter _writer;
  string _stormsPath;          // for detail rows of past scans
  unique_ptr<TrScan> _scan;    // the scan being tracked (time 2)
  vector<TrStorm*> _storms1;
  vector<TrStorm*> _storms2;
  date_time_t _time1;
  date_time_t _time2;
  vector<TrackUtime> _trackUtime;
  bool _filePrepared;

  // model data for early storm motion, not owned

  ModelProfile &_modelProfile;

  int _scan_num;
  date_time_t _scan_time;
  int _n_storms;

  // clearing

  void _clearStorms1();
  void _clearStorms2();

  // load bounding box

  void _loadBounds(double d_hours);

  // load up storm props

  int _loadStormProps(vector<TrStorm*> &storms);

  // initialize for tracking

  void _initForTracking();
  int _startTracks();

  // do tracking

  int _track(int scan_num);

  // transfer storms2 to storms1

  void _transferStorms();

  // match routines

  void _matchStorms(double d_hours);

  bool _matchFeasible(TrStorm &storm1, TrStorm &storm2,
		       double d_hours, int grid_type);

  void _resolveMatches();

  void _checkMatches();
  
  void _deleteSmallestOverlap(int this_storm_num,
				vector<TrStorm*> &these_storms,
				vector<TrStorm*> &other_storms);

  void _deleteMatch(TrStorm &storm, int storm_num);

  void _printMatches();

  void _printStatus(TrStorm &storm);


  // update functions

  int _updateTracks(date_time_t *dtime,
		     int scan_num,
		     double d_hours);

  int _handleCombined(date_time_t *dtime,
		       int scan_num,
		       double d_hours,
		       TrStorm &storm2);

  void _getCorrectionForCombination(TrStorm &storm2,
				       Point_d *pos_corr,
				       double d_hours);
  
  void _getCorrectionForMerger(TrStorm &storm2,
				  Point_d *pos_corr);

  void _getCorrectionForSplit(TrStorm &storm2,
				 Point_d *pos_corr);

  // tracking params and tracks file

  void _initTrackingParams(titan_dp::TrackingParams &tparams);

  int _writeTrack(date_time_t *dtime,
		  vector<TrackUtime> &track_utime,
		  TrStorm &storm,
		  int storm_num,
		  int scan_num);

  int _setupScan(int scan_num);

  int _writeTracksFile(const titan_dp::CommitInfo &storms);

};

#endif
