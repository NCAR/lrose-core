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
///////////////////////////////////////////////////////////////
// TitanDP.cc
//
// TitanDP object
//
// Mike Dixon, EOL, NCAR, P.O.Box 3000, Boulder, CO, 80307-3000, USA
//
// Dec 2026
//
///////////////////////////////////////////////////////////////

#include "TitanDP.hh"
#include "FileLock.hh"
#include "StormIdent.hh"
#include "StormTrack.hh"
#include <chrono>
#include "DataTimes.hh"
#include <toolsa/pmu.h>
#include <titan/dp/Constants.hh>
#include <titan/dp/StormsFile.hh>
#include <sys/stat.h>
using namespace std;

// Constructor

TitanDP::TitanDP(int argc, char **argv) :
  _progName("TitanDP"),
  _args(_progName)

{

  OK = true;

  // copyright messaege

  ucopyright((char *) _progName.c_str());

  // parse command line args

  if (_args.parse(argc, (const char **) argv)) {
    cerr << "ERROR: " << _progName << endl;
    cerr << "Problem with command line args." << endl;
    OK = false;
    return;
  }

  // load TDRP params from command line

  _paramsPath = (char *) "unknown";
  if (_params.loadFromArgs(argc, argv,
			   _args.override.list,
			   &_paramsPath)) {
    cerr << "ERROR: " << _progName << endl;
    cerr << "Problem with TDRP parameters." << endl;
    OK = false;
    return;
  }

  // check history length

  if (_params.tracking_forecast_weights_n > titan_dp::kMaxForecastWeights) {
    cerr << "ERROR: " << _progName << endl;
    cerr << "Problem with TDRP parameters." << endl;
    cerr << "Max size of 'tracking_forecast_weights' array is "
	 << titan_dp::kMaxForecastWeights << endl;
    OK = false;
    return;
  }
  
  // check start and end in ARCHIVE and RETRACK mode
  
  bool haveFiles = (_params.mode == Params::RETRACK &&
                    !_args.stormsPaths.empty());
  if ((_params.mode == Params::ARCHIVE ||
       _params.mode == Params::RETRACK) && !haveFiles &&
      (_args.startTime == 0 ||
       _args.endTime == 0)) {
    fprintf(stderr, "ERROR - %s\n", _progName.c_str());
    fprintf(stderr,
	    "In ARCHIVE and RETRACK mode start and end times "
	    "must be specified.\n");
    fprintf(stderr, "Run '%s -h' for usage\n", _progName.c_str());
    OK = false;
    return;
  }
  if (_params.mode != Params::RETRACK && !_args.stormsPaths.empty()) {
    fprintf(stderr, "ERROR - %s\n", _progName.c_str());
    fprintf(stderr, "-f (storms files) is for RETRACK mode only.\n");
    OK = false;
    return;
  }

  // check dbz histogram interval is rational

  int nIntervals = (int)
    ((_params.high_dbz_threshold - _params.low_dbz_threshold) /
     (_params.dbz_hist_interval) + 1);
  if (nIntervals > 100) {
    cerr << "WARNING - TitanDP" << endl;
    cerr << "  Too many dbz intervals: " << nIntervals << endl;
    cerr << "  Requested dbz_hist_interval: "
         << _params.dbz_hist_interval << endl;
    _params.dbz_hist_interval =
      (_params.high_dbz_threshold - _params.low_dbz_threshold) / 100.0;
    cerr << "  Resetting dbz_hist_interval in params to: "
         << _params.dbz_hist_interval << endl;
  }

  // init process mapper registration

  PMU_auto_init(_progName.c_str(), _params.instance,
		PROCMAP_REGISTER_INTERVAL);

  // create file lock

  if (_params.mode == Params::REALTIME) {
    _fileLock = new FileLock(_progName, _params);
    if (!_fileLock->OK) {
      OK = false;
      return;
    }
  } else {
    _fileLock = nullptr;
  }
  
  return;

}

// destructor

TitanDP::~TitanDP()

{

  // unregister process

  PMU_auto_unregister();

  if (_fileLock) {
    delete(_fileLock);
  }

}

//////////////////////////////////////////////////
// Run

int TitanDP::Run ()
{

  // register with procmap
  
  PMU_auto_register("TitanDP::Run");

  if (_params.mode == Params::RETRACK) {

    return _runRetrack();

  } else if (_params.mode == Params::ARCHIVE) {

    return _runArchive();

  } else if (_params.mode == Params::FORECAST) {

    return _runForecast();

  } else {

    return _runRealtime();
    
  }

}

//////////////////////////////////////////////////
// _runRealtime

int TitanDP::_runRealtime ()
{

  // loop forever

  while (true) {
    
    // register with procmap
    
    PMU_auto_register("TitanDP::_runRealtime");
    
    // run StormIdent
    
    StormIdent ident(_progName, _params);
    if (ident.runRealtime()) {
      cerr << "ERROR - TitanDP::_runRealtime" << endl;
      umsleep (1000);
    }
   
  } // while
  
  return 0;

}


//////////////////////////////////////////////////
// _runArchive

int TitanDP::_runArchive ()
{

  if (_params.auto_restart) {
    
    // compute the restart time
    
    time_t overlapStartTime;
    time_t startTime;
    time_t restartTime;

    DataTimes::computeRestartTime(_args.startTime,
				  _params.restart_time.hour,
				  _params.restart_time.min,
				  _params.restart_overlap_period,
				  overlapStartTime,
				  startTime,
				  restartTime);
    
    while (startTime < _args.endTime) {
      
      // register with procmap
      
      PMU_auto_register("TitanDP::_runArchive");
      
      // run

      StormIdent ident(_progName, _params);
      if (ident.runArchive(overlapStartTime, startTime, restartTime)) {
	cerr << "ERROR - TitanDP::_runArchive" << endl;
	return -1;
      }

      // update time range

      overlapStartTime += SECS_IN_DAY;
      startTime += SECS_IN_DAY;
      restartTime += SECS_IN_DAY;

    } // while

  } else {

    // no auto restart

    StormIdent ident(_progName, _params);
    if (ident.runArchive(_args.startTime, _args.startTime, _args.endTime)) {
      cerr << "ERROR - TitanDP::_runArchive" << endl;
      return -1;
    }

  }

  return 0;

}


//////////////////////////////////////////////////
// run on forecast data

int TitanDP::_runForecast()
{

  StormIdent ident(_progName, _params);
  if (ident.runForecast(_args.genTime)) {
    cerr << "ERROR - TitanDP::_runForecast" << endl;
    return -1;
  }

  return 0;

}


//////////////////////////////////////////////////
// _runRetrack

int TitanDP::_runRetrack ()

{
  
  // register with procmap
  
  PMU_auto_register("TitanDP::_runRetrack");

  // model winds for early storm motion, kept across files so model
  // data is not reread needlessly

  ModelProfile modelProfile(_progName, _params);

  // The storms files: those given with -f, or else YYYYMMDD.storms.nc
  // for each day from the start to the end time. (A search with
  // DsInputPath does not find them: it skips file names that hold
  // only a date.)

  vector<string> paths = _args.stormsPaths;
  if (paths.empty()) {
    time_t startDay = (_args.startTime / SECS_IN_DAY) * SECS_IN_DAY;
    for (time_t day = startDay; day <= _args.endTime; day += SECS_IN_DAY) {
      string path = titan_dp::stormsFilePath(_params.storm_data_dir, day);
      struct stat fileStat;
      if (stat(path.c_str(), &fileStat) == 0) {
        paths.push_back(path);
      }
    }
  }
  if (paths.empty()) {
    cerr << "ERROR - TitanDP::_runRetrack" << endl;
    cerr << "  No storms files to retrack in: "
         << _params.storm_data_dir << endl;
    return -1;
  }

  int iret = 0;
  for (const string &stormsPath : paths) {
    if (_retrackFile(stormsPath, modelProfile)) {
      iret = -1;
    }
  }
  
  return iret;

}

//////////////////////////////////////////////////
// _retrackFile: retrack one storms file, writing its tracks file
// next to it, or in retrack_output_dir. Returns 0 on success, -1 on
// failure.

int TitanDP::_retrackFile(const string &stormsPath,
                          ModelProfile &modelProfile)

{

  if (_params.debug) {
    cerr << "Retracking file: " << stormsPath << endl;
  }
  auto t0 = std::chrono::steady_clock::now();

  string tracksDir = _params.retrack_output_dir;
  if (tracksDir.empty()) {
    size_t slash = stormsPath.rfind('/');
    tracksDir = (slash == string::npos ? string(".") :
                 stormsPath.substr(0, slash));
  }

  // Read the storms without their details; tracking reads each scan's
  // details in turn.

  titan_dp::Dataset dataset;
  titan_dp::StormsFileReader reader;
  titan_dp::StormsFileReader::Options options;
  options.details = titan_dp::StormsFileReader::Details::kNone;
  if (reader.read(stormsPath, dataset, options)) {
    cerr << "ERROR - TitanDP::_runRetrack" << endl;
    cerr << "  Cannot read storms file: " << stormsPath << endl;
    cerr << "  " << reader.errStr() << endl;
    return -1;
  }
  if (dataset.nScans() == 0) {
    cerr << "WARNING - TitanDP::_runRetrack" << endl;
    cerr << "  No scans in storms file: " << stormsPath << endl;
    cerr << "  No tracks file written" << endl;
    return 0;
  }

  // A failed tracks write is not an error for real-time tracking (the
  // next scan writes again), so check for it here.

  StormTrack strack(_progName, _params, dataset, modelProfile,
                    tracksDir, _params.retrack_tag);
  if (strack.TrackAll(stormsPath, reader.commitInfo()) ||
      strack.writeFailed()) {
    cerr << "ERROR - TitanDP::_runRetrack" << endl;
    cerr << "  Cannot retrack storms file: " << stormsPath << endl;
    return -1;
  }

  if (_params.debug) {
    double secs = std::chrono::duration<double>
      (std::chrono::steady_clock::now() - t0).count();
    const titan_dp::TrackSet &tracks = strack.tracks();
    fprintf(stderr,
            "Retracked %s: %d scans, %lld storms, %d simple and "
            "%d complex tracks, %.2f s\n",
            stormsPath.c_str(), dataset.nScans(),
            (long long) tracks.nEntries(), tracks.nSimple(),
            tracks.nComplex(), secs);
  }

  return 0;

}

  

