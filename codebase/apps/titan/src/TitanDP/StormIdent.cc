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
// StormIdent.cc
//
// StormIdent object
//
// Mike Dixon, RAP, NCAR, P.O.Box 3000, Boulder, CO, 80307-3000, USA
//
// Nov 1998
//
///////////////////////////////////////////////////////////////

#include "StormIdent.hh"
#include "DataTimes.hh"

#include <toolsa/umisc.h>
#include <toolsa/file_io.h>
#include <toolsa/str.h>
#include <toolsa/pmu.h>
#include <toolsa/Path.hh>
#include <toolsa/DateTime.hh>
#include <dsserver/DsLdataInfo.hh>
#include <Mdv/DsMdvxTimes.hh>

#include <titan/dp/CommitInfo.hh>
#include <titan/dp/StormsFile.hh>
#include <titan/dp/TracksFile.hh>

#include <sys/types.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <fcntl.h>
#include <cerrno>
#include <cstring>
using namespace std;

const int StormIdent::maxEigDim = 3;
const float StormIdent::missingVal = -9999.0;

// Constructor

StormIdent::StormIdent(const string &prog_name,
		       const Params &params) :
  Worker(prog_name, params),
  _inputMdv(_progName, _params),
  _modelProfile(_progName, _params),
  _stormsWriter(_params.storm_data_dir),
  _fileTime(0),
  _identify(_progName, _params, _inputMdv, _modelProfile,
            _dataset, _stormsWriter)
  
{

  _fatalError = false;

}

// destructor

StormIdent::~StormIdent()

{

}

//////////////////////////////////////////////////
// runRealtime

int StormIdent::runRealtime()
{
  
  // register with procmap
  
  PMU_auto_register("StormIdent::runRealtime");

  // get the latest available data time
  
  DataTimes dataTimes(_progName, _params);
  time_t latestTime = dataTimes.getLatest();

  // compute the startup and restart times

  time_t overlapStartTime;
  time_t startTime;
  time_t restartTime;
  
  DataTimes::computeRestartTime(latestTime,
				_params.restart_time.hour,
				_params.restart_time.min,
				_params.restart_overlap_period,
				overlapStartTime,
				startTime,
				restartTime);
  
  if (_params.debug) {
    cerr << "******************* RESTART *************************" << endl;
    cerr << "  latestTime: " << DateTime::str(latestTime) << endl;
    cerr << "  overlapStartTime: " << DateTime::str(overlapStartTime) << endl;
    cerr << "  startTime: " << DateTime::str(startTime) << endl;
    cerr << "  restartTime: " << DateTime::str(restartTime) << endl;
    cerr << "*****************************************************" << endl;
  }
  
  // load up the list of data times available in archive so far
  
  DsMdvxTimes mdvTimes;
  mdvTimes.setArchive(_params.input_url,
		      overlapStartTime, latestTime);
  const vector<time_t> &times = mdvTimes.getArchiveList();
  
  // load header file path - name is based on start time
  
  _setFileTime(startTime);
  
  // load storm params - this is used for checking with existing
  // files to ensure the params have not changed.
  
  titan_dp::StormParams sparams;
  _loadStormParams(sparams);
  
  // Check for an existing storms file, with the same params, and find
  // the last of its scans that matches the input data times: those
  // scans are kept, and processing continues after them.
  
  int currentScan = -1;
  time_t currentTime = -1;
  
  if (_openAndCheck(sparams) == 0) {
    _findCurrentScan(mdvTimes, currentScan, currentTime);
  }

  // prepare the storms files
  
  if (currentScan < 0) {
    // prepare new files
    if (_prepareNew(sparams)) {
      return -1;
    }
  } else {
    // keep the scans up to currentScan; later rows in the file are
    // overwritten by the next append
    _dataset.truncateToScans(currentScan + 1);
  }

  // Tracking. On restart, the tracks are built again from the scans
  // kept, reading their details from the storms file.
  
  StormTrack tracking(_progName, _params, _dataset, _modelProfile);
  if (_params.perform_tracking && currentScan >= 0) {
    if (tracking.TrackAll(_stormsPath, _stormsCommit())) {
      _prepareNew(sparams);
      return -1;
    }
  }
  
  // process data found on disk but not yet processed
  
  int scanNum = currentScan;
  time_t prevTime = latestTime;

  for (int itime = currentScan + 1; itime < (int) times.size(); itime++) {
    if (_processScan(scanNum + 1, times[itime], tracking)) {
      cerr << "ERROR - StormIdent::runRealtime" << endl;
      if (_fatalError) {
	_prepareNew(sparams);
	return -1;
      }
    } else {
      scanNum++;
      prevTime = times[itime];
    }
  } // itime

  // Write latest data info for the last scan in the file, even if no
  // scan was processed above: a previous run may have committed that
  // scan and been stopped before writing it, and downstream apps would
  // then not see the scan until the next one arrives.

  _writeLdataInfo();

  // realtime loop - restart condition will be checked in the loop
  
  while (true) {
    
    PMU_auto_register("Processing realtime data");
    
    // get the latest time available
    // will block until new data arrives

    if (_params.debug) {
      cerr << "  -->> Getting new data <<--" << endl;
    }

    latestTime = dataTimes.getNext();

    if (_params.debug) {
      cerr << "  -->> latestTime: " << utimstr(latestTime) << endl;
      cerr << "  -->>   prevTime: " << utimstr(prevTime) << endl;
    }
    
    if (latestTime == prevTime) {
      if (_params.debug) {
	cerr << "  ---->> Times equal - skipping ..." << endl;
      }
      continue;
    }
    
    // if elapsed time is negative, data is from the past
    // so ignore this scan
    
    if (latestTime < prevTime) {
      fprintf(stderr, "WARNING: %s\n", _progName.c_str());
      fprintf(stderr, "  Scan time is from the past\n");
      fprintf(stderr, "  Prev time: %s\n", utimstr(prevTime));
      fprintf(stderr, "  This time: %s\n", utimstr(latestTime));
      fprintf(stderr, "  Ignoring this scan ...\n");
      continue;
    }
	
    // Get a new times list. If we are keeping up with the data 
    // the new list will contain only a single entry
    
    mdvTimes.setArchive(_params.input_url, prevTime + 1, latestTime);
    
    // process the times list
    
    for (int itime = 0; itime < (int) times.size(); itime++) {
      
      char pmu_message[128];
      sprintf(pmu_message, "Processing %s\n", utimstr(times[itime]));
      PMU_auto_register(pmu_message);
      
      // check restart condition
      
      time_t scanTime = times[itime];
      if (scanTime > restartTime) {
	return 0;
      }
      
      // check for time reversal
      
      if (scanNum >= 0) {
	
	time_t elapsed_time = scanTime - prevTime;
	
	// if elapsed time is negative, data is from past
        // so do not process this data
	
	if (elapsed_time < 0) {
	  fprintf(stderr, "WARNING: %s\n", _progName.c_str());
	  fprintf(stderr, "  Scan time is from the past\n");
	  fprintf(stderr, "  Prev time: %s\n", utimstr(prevTime));
	  fprintf(stderr, "  This time: %s\n", utimstr(scanTime));
	  fprintf(stderr, "  Ignoring this scan...\n");
	  continue;
	}
	
      } // if (scanNum > 0)
      
      // process this scan

      if (_processScan(scanNum + 1, scanTime, tracking)) {

	if (_fatalError) {
	  cerr << "ERROR - StormIdent::runRealtime" << endl;
	  _prepareNew(sparams);
	  return -1;
	}

      } else {
	
	// write latest data info file
	
	_writeLdataInfo();
	
	// increment scan num
	
	scanNum++;
	
	// store prev time
	
	prevTime = scanTime;
	
      }
	
    } // itime
  
  } // while 

  return 0;

}

      
//////////////////////////////////////////////////
// runArchive

int StormIdent::runArchive(time_t overlap_start_time,
			   time_t start_time,
			   time_t end_time)

{

  if (_params.debug) {
    cerr << "***************** ARCHIVE MODE **********************" << endl;
    cerr << "  overlapStartTime: "
	 << DateTime::str(overlap_start_time) << endl;
    cerr << "  startTime: " << DateTime::str(start_time) << endl;
    cerr << "  endTime: " << DateTime::str(end_time) << endl;
    cerr << "*****************************************************" << endl;
  }
  
  // register with procmap
  
  PMU_auto_register("StormIdent::runArchive");
  
  // create data times object

  DsMdvxTimes mdvTimes;
  mdvTimes.setArchive(_params.input_url,
		      overlap_start_time, end_time);
  
  // load header file path based on start time
  
  _setFileTime(start_time);
  
  // load storm params - this is used for checking with existing
  // files to ensure the params have not changed.
  
  titan_dp::StormParams sparams;
  _loadStormParams(sparams);
  
  // prepare new storm files
  
  if (_prepareNew(sparams)) {
    return -1;
  }

  // create storm track object in case we need it
  
  StormTrack tracking(_progName, _params, _dataset, _modelProfile);
  
  // loop through the input radar MDV files
  
  int scanNum = 0;
  time_t scanTime;
  
  while (mdvTimes.getNext(scanTime) == 0) {
    
    PMU_auto_register("Processing forecast data");
    
    // process this scan

    if (_processScan(scanNum, scanTime, tracking) == 0) {

      if (_fatalError) {

	cerr << "ERROR - StormIdent::runForecast" << endl;
	return -1;

      } else {

	_writeLdataInfo();

	// increment scan num
	
	scanNum++;
	
      }

    } // if (_processScan( ...
      
  } // while (mdvTimes.getNext(scanTime) == 0)

  return 0;

}

//////////////////////////////////////////////////
// runForecast

int StormIdent::runForecast(time_t gen_time)

{

  if (_params.debug) {
    cerr << "***************** FORECAST MODE **********************" << endl;
    cerr << "  genTime: " << DateTime::str(gen_time) << endl;
    cerr << "*****************************************************" << endl;
  }
  
  // register with procmap
  
  PMU_auto_register("StormIdent::runForecast");
  
  // create data times object

  DsMdvxTimes mdvTimes;
  mdvTimes.setArchiveFcst(_params.input_url, gen_time, gen_time);
  
  // load header file path based on start time
  
  _setFileTime(gen_time);
  
  // load storm params - this is used for checking with existing
  // files to ensure the params have not changed.
  
  titan_dp::StormParams sparams;
  _loadStormParams(sparams);
  
  // prepare new storm files
  
  if (_prepareNew(sparams)) {
    return -1;
  }
  
  // create storm track object in case we need it
  
  StormTrack tracking(_progName, _params, _dataset, _modelProfile);
  
  // loop through the input radar MDV files
  
  int scanNum = 0;
  time_t scanTime;

  while (mdvTimes.getForecastTime(scanTime, scanNum) == 0) {
    
    PMU_auto_register("Processing archive data");
    
    // process this scan

    if (_params.debug) {
      cerr << "-->> Got forecast time: " << DateTime::strm(scanTime) << endl;
    }
    
    if (_processScan(scanNum, scanTime, tracking) == 0) {
      
      if (_fatalError) {
        cerr << "ERROR - StormIdent::runArchive" << endl;
        return -1;
      }

      _writeLdataInfo();
      scanNum++;
	
    } // if (_processScan( ...
      
  } // while (mdvTimes.getNext(scanTime) == 0)

  return 0;

}

//////////////////
// process a scan

int StormIdent::_processScan(int scan_num, time_t scan_time,
			     StormTrack &tracking)

{

  char pmu_message[128];
  sprintf(pmu_message, "Processing %s\n", utimstr(scan_time));
  PMU_auto_register(pmu_message);
  
  _fatalError = false;
    
  // read in MDV data
  
  if (_inputMdv.read(scan_time)) {
    cerr << "ERROR - StormIdent::_identAndTrack" << endl;
    cerr << "  Cannot read data for time: " << utimstr(scan_time) << endl;
    return -1;
  }

  // Lend the input volume to the model profile for this scan only,
  // for the model temperature and winds. The guard takes it back on
  // every return from this function, so the profile never uses a
  // volume that has been cleared or read again.

  struct InputVolumeLoan {
    ModelProfile &profile;
    InputVolumeLoan(ModelProfile &prof, const DsMdvx *mdvx) : profile(prof) {
      profile.setInputVolume(mdvx);
    }
    ~InputVolumeLoan() { profile.setInputVolume(nullptr); }
  } loan(_modelProfile, &_inputMdv.mdvx);

  // temperature profile for identification

  _modelProfile.loadTemp(_inputMdv.mdvx.getMasterHeader().time_centroid,
                         _inputMdv.proj);

  // identify storms
  
  if (_identify.run(scan_num)) {
    _fatalError = false;
    return -1;
  }
    
  // perform tracking
  
  if (_params.perform_tracking) {
    int iret = 0;
    if (_dataset.nScans() == 1) {
      iret = tracking.PrepareNewFile(_stormsCommit());
    } else {
      iret = tracking.TrackLastScan(_stormsCommit());
    }
    if (iret) {
      _fatalError = tracking.fatalError();
      return -1;
    }
  }

  // clear memory

  _inputMdv.clear();

  return 0;
  
}
    
/////////////////////////////////////////////////////
// _loadStormParams()
//
// Load up storm file params

void StormIdent::_loadStormParams(titan_dp::StormParams &sparams)

{
  
  sparams = titan_dp::StormParams();

  // fill in the params used
  
  sparams.low_dbz_threshold = _params.low_dbz_threshold;

  sparams.high_dbz_threshold = _params.high_dbz_threshold;

  sparams.hail_dbz_threshold = _params.hail_dbz_threshold;

  sparams.dbz_hist_interval = _params.dbz_hist_interval;

  sparams.base_threshold = _params.base_threshold;

  sparams.top_threshold = _params.top_threshold;

  sparams.min_storm_size = _params.min_storm_size;
 
  sparams.max_storm_size = _params.max_storm_size;
  
  sparams.z_p_coeff = _params.ZR.coeff;
  
  sparams.z_p_exponent = _params.ZR.expon;
  
  sparams.z_m_coeff = _params.ZM.coeff;
  
  sparams.z_m_exponent = _params.ZM.expon;

  sparams.sectrip_vert_aspect = _params.sectrip_vert_aspect;

  sparams.sectrip_horiz_aspect = _params.sectrip_horiz_aspect;

  sparams.sectrip_orientation_error = _params.sectrip_orientation_error;

  sparams.n_poly_sides = titan_dp::kNPolySides;

  sparams.poly_start_az = 0.0;

  sparams.poly_delta_az = 360.0 / (double) titan_dp::kNPolySides;

  sparams.vel_available = _params.vel_available;

  sparams.hail_z_m_coeff = _params.hail_ZM.coeff;
  
  sparams.hail_z_m_exponent = _params.hail_ZM.expon;

  if (_params.set_dbz_threshold_for_tops) {
    sparams.tops_dbz_threshold = _params.tops_dbz_threshold;
  } else {
    sparams.tops_dbz_threshold = _params.low_dbz_threshold;
  }
  
  if (_params.precip_computation_mode ==
      Params::PRECIP_FROM_COLUMN_MAX) {
    sparams.precip_computation_mode = titan_dp::StormParams::kPrecipFromColumnMax;
    sparams.precip_plane_ht = -9999;
  } else if (_params.precip_computation_mode ==
             Params::PRECIP_AT_SPECIFIED_HT) {
    sparams.precip_computation_mode = titan_dp::StormParams::kPrecipAtSpecifiedHt;
    sparams.precip_plane_ht = _params.precip_plane_ht;
  } else if (_params.precip_computation_mode ==
             Params::PRECIP_AT_LOWEST_VALID_HT) {
    sparams.precip_computation_mode = titan_dp::StormParams::kPrecipAtLowestValidHt;
    sparams.precip_plane_ht = _params.base_threshold;
  } else if (_params.precip_computation_mode ==
             Params::PRECIP_FROM_LOWEST_AVAILABLE_REFL) {
    sparams.precip_computation_mode = titan_dp::StormParams::kPrecipFromLowestAvailableRefl;
    sparams.precip_plane_ht = _params.base_threshold;
  }

  sparams.low_convectivity_threshold = _params.low_convectivity_threshold;
  sparams.high_convectivity_threshold = _params.high_convectivity_threshold;

}

//////////////////////////////
// writeLdataInfo()
//
// Write latest data info, for the storms file, after the scan has
// been appended and tracked.

int StormIdent::_writeLdataInfo()

{
  
  if (_dataset.nScans() == 0) {
    return 0;
  }

  // the storms file name, YYYYMMDD.storms.nc, and its day

  Path path(_stormsPath);
  string day = titan_dp::dayString(_fileTime);

  // write info

  string outputDir = _params.storm_data_dir;
  if (outputDir[0] != '/' && outputDir[0] != '.') {
    outputDir = "./";
    outputDir += _params.storm_data_dir;
    cerr << "WARNING - _writeLdataInfo" << endl;
    cerr << "  storm_data_dir is not absolute path: "
         << _params.storm_data_dir << endl;
    cerr << "  Generally this should start with '.' or '/'" << endl;
    cerr << "  Writing _latest_data_info to: " << outputDir << endl;
  }
  DsLdataInfo ldata(outputDir,
		    _params.debug >= Params::DEBUG_EXTRA);
  
  ldata.setDataFileExt("nc");
  ldata.setWriter(_progName.c_str());
  ldata.setRelDataPath(path.getFile().c_str());
  ldata.setUserInfo1(day.c_str());

  time_t latestTime = _dataset.scan(_dataset.nScans() - 1).time;
  if (ldata.write(latestTime, "titan")) {
    cerr << "ERROR - " << _progName << "StormIdent::_writeLdataInfo" << endl;
    cerr << "Cannot write index file to dir: "
	 << outputDir << endl;
    return -1;
  }
  
  return 0;
  
}

/////////////////////////////////////////////////////////////////////
// _setFileTime()
//
// Set the time that names the day's storms and tracks files

void StormIdent::_setFileTime(time_t file_time)

{
  _fileTime = file_time;
  _stormsPath = titan_dp::stormsFilePath(_params.storm_data_dir, _fileTime);
  _dataset.setFileTime(_fileTime);
}

/////////////////////////////////////////////////////////////////////
// _prepareNew()
//
// Start new storms and tracks files for the day: as v5 Titan
// overwrites its files, any existing ones are removed.
//
// Returns 0 on success, -1 on failure

int StormIdent::_prepareNew(const titan_dp::StormParams &sparams)

{

  string tracksPath =
    titan_dp::tracksFilePath(_params.storm_data_dir, _fileTime);
  const string paths[2] = { _stormsPath, tracksPath };
  for (const string &path : paths) {
    if (unlink(path.c_str()) && errno != ENOENT) {
      int errNum = errno;
      cerr << "ERROR - " << _progName << "StormIdent::_prepareNew" << endl;
      cerr << "  Cannot remove existing file: " << path << endl;
      cerr << "  " << strerror(errNum) << endl;
      return -1;
    }
  }

  _dataset.clear();
  _dataset.setFileTime(_fileTime);
  _dataset.params() = sparams;
  _readCommit = titan_dp::CommitInfo();

  return 0;

}

/////////////////////////////////////////////////////////////////////
// _openAndCheck()
//
// Read the day's existing storms file, if any, into the dataset, and
// check its params against the current ones.
//
// Returns 0 if the file exists and can be continued, -1 otherwise
// (a new file is needed).

int StormIdent::_openAndCheck(const titan_dp::StormParams &expected)

{

  struct stat fileStat;
  if (stat(_stormsPath.c_str(), &fileStat)) {
    return -1;
  }

  titan_dp::StormsFileReader reader;
  titan_dp::StormsFileReader::Options options;
  options.details = titan_dp::StormsFileReader::Details::kWindow;
  if (reader.read(_stormsPath, _dataset, options)) {
    if (_params.debug) {
      cerr << "WARNING - " << _progName << ":StormIdent::_openAndCheck" << endl;
      cerr << "  Cannot read storms file: " << _stormsPath << endl;
      cerr << "  " << reader.errStr() << endl;
      cerr << "  New file will be started." << endl;
    }
    return -1;
  }
  _dataset.setFileTime(_fileTime);
  _readCommit = reader.commitInfo();

  // StormParams holds only 4-byte members, so it has no padding

  if (memcmp(&_dataset.params(), &expected, sizeof(expected))) {
    if (_params.debug >= Params::DEBUG_VERBOSE) {
      cerr << "WARNING - " << _progName << ":StormIdent::_openAndCheck" << endl;
      cerr << "  Parameters do not match." << endl;
      cerr << "  New file will be started." << endl;
    }
    return -1;
  }

  return 0;

}

/////////////////////////////////////////////////////////////////////
// _findCurrentScan()
//
// Find the current scan: the last scan in the dataset, read from the
// storms file, whose time, and the times of all scans before it,
// match the time list.
//
// Returns 0 on success, -1 if no scan matches.
// Sets current_scan and current_time on success.

int StormIdent::_findCurrentScan(const DsMdvxTimes &time_list,
                                   int &current_scan,
                                   time_t &current_time)

{

  current_scan = -1;
  current_time = 0;
  const vector<time_t> &times = time_list.getArchiveList();
  int nScans = _dataset.nScans();

  int nMatch = 0;
  while (nMatch < nScans && nMatch < (int) times.size() &&
         times[nMatch] == (time_t) _dataset.scan(nMatch).time) {
    nMatch++;
  }
  if (nMatch == 0) {
    return -1;
  }

  current_scan = nMatch - 1;
  current_time = times[current_scan];

  if (_params.debug) {
    cerr << "  Storms file already contains scans 0 through "
	 << current_scan << endl;
    cerr << "  First scan time: " << utimstr(times[0]) << endl;
    cerr << "  Last  scan time: " << utimstr(current_time) << endl;
  }

  return 0;

}

/////////////////////////////////////////////////////////////////////
// _stormsCommit()
//
// The commit state of the storms file: from the last append, or as
// read on restart if nothing has been appended since.

const titan_dp::CommitInfo &StormIdent::_stormsCommit() const

{
  if (_stormsWriter.commitInfo().nScansCommitted > 0) {
    return _stormsWriter.commitInfo();
  }
  return _readCommit;
}
