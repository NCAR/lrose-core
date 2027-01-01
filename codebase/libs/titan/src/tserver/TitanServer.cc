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
////////////////////////////////////////////////////////////////
// TitanServer.cc
//
// Track entry object for TitanServer
//
// Mike Dixon, RAP, NCAR
// P.O.Box 3000, Boulder, CO, 80307-3000, USA
//
// Jan 2001
//
////////////////////////////////////////////////////////////////

// #define DEBUG_PRINT

#include <titan/TitanServer.hh>
#include <titan/TitanStormFile.hh>
#include <titan/TitanTrackFile.hh>
#include <dataport/bigend.h>
#include <toolsa/TaStr.hh>
#include <toolsa/TaXml.hh>
#include <toolsa/ReadDir.hh>
#include <toolsa/DateTime.hh>
#include <didss/LdataInfo.hh>
#include <titan/TitanDPDay.hh>
#include <titan/dp/StormsFile.hh>
#include <algorithm>
#include <sys/stat.h>
#include <exception>
#include <set>
using namespace std;
 
////////////////////////////////////////////////////////////
// Constructor

TitanServer::TitanServer()

{

  _formatInUse = FORMAT_NONE;
  _formatMixed = false;
  clearRead();

}

////////////////////////////////////////////////////////////
// destructor

TitanServer::~TitanServer()

{

  clearArrays();

}

////////////////////////////////////////////////////////////
// clear arrays

void TitanServer::clearArrays()

{

  for (size_t ii = 0; ii < _currentEntries.size(); ii++) {
    delete _currentEntries[ii];
  }
  _currentEntries.clear();

  for (size_t ii = 0; ii < _complexTracks.size(); ii++) {
    delete _complexTracks[ii];
  }
  _complexTracks.clear();

}

////////////////////////////////////////////////////////////
// Clear the read flags, set defaults

void TitanServer::clearRead()

{

  _readTimeMode = TITAN_SERVER_READ_LATEST;
  _trackSet = TITAN_SERVER_ALL_AT_TIME;
  _readTimeMargin = 3600;

  _readLprops = false;
  _readDbzHist = false;
  _readRuns = false;
  _readProjRuns = false;

}

///////////////////////
// set up read request


void TitanServer::setReadLatestTime()

{
  _readTimeMode = TITAN_SERVER_READ_LATEST_TIME;
}

void TitanServer::setReadLatest()

{
  _readTimeMode = TITAN_SERVER_READ_LATEST;
}

void TitanServer::setReadClosest(time_t request_time,
				 int margin)

{
  _readTimeMode = TITAN_SERVER_READ_CLOSEST;
  _requestTime = request_time;
  _readTimeMargin = margin;
}

void TitanServer::setReadInterval(time_t start_time,
				  time_t end_time)

{
  _readTimeMode = TITAN_SERVER_READ_INTERVAL;
  _requestTime = end_time;
  _startTime = start_time;
  _endTime = end_time;
}

void TitanServer::setReadFirstBefore(time_t request_time,
				     int margin)

{
  _readTimeMode = TITAN_SERVER_READ_FIRST_BEFORE;
  _requestTime = request_time;
  _readTimeMargin = margin;
}

void TitanServer::setReadNext(time_t request_time,
			      int margin)
  
{
  _readTimeMode = TITAN_SERVER_READ_NEXT_SCAN;
  _requestTime = request_time;
  _readTimeMargin = margin;
}

void TitanServer::setReadPrev(time_t request_time,
			      int margin)
  
{
  _readTimeMode = TITAN_SERVER_READ_PREV_SCAN;
  _requestTime = request_time;
  _readTimeMargin = margin;
}

void TitanServer::setReadAllAtTime()

{
  _trackSet = TITAN_SERVER_ALL_AT_TIME;
}

void TitanServer::setReadAllInFile()

{
  _trackSet = TITAN_SERVER_ALL_IN_FILE;
}

void TitanServer::setReadSingleTrack(int complex_num)

{
  _trackSet = TITAN_SERVER_SINGLE_TRACK;
  _requestComplexNum = complex_num;
}

void TitanServer::setReadCurrentEntries()

{
  _trackSet = TITAN_SERVER_CURRENT_ENTRIES;
}

////////////////////////////////////////////////////////////
// Print read request

void TitanServer::printReadRequest(ostream &out)

{

  out << "TitanServer read request" << endl;
  out << "------------------------" << endl;

  switch (_readTimeMode) {
  case TITAN_SERVER_READ_LATEST_TIME:
    out << "  Read time mode: TITAN_SERVER_READ_LATEST_TIME" << endl;
    break;
  case TITAN_SERVER_READ_LATEST:
    out << "  Read time mode: TITAN_SERVER_READ_LATEST" << endl;
    break;
  case TITAN_SERVER_READ_CLOSEST:
    out << "  Read time mode: TITAN_SERVER_READ_CLOSEST" << endl;
    out << "  Request time: " << utimstr(_requestTime) << endl;
    out << "  Read time margin: " << _readTimeMargin << endl;
    break;
  case TITAN_SERVER_READ_INTERVAL:
    out << "  Read time mode: TITAN_SERVER_READ_INTERVAL" << endl;
    out << "  Start time: " << utimstr(_startTime) << endl;
    out << "  End   time: " << utimstr(_endTime) << endl;
    break;
  case TITAN_SERVER_READ_FIRST_BEFORE:
    out << "  Read time mode: TITAN_SERVER_READ_FIRST_BEFORE" << endl;
    out << "  Request time: " << utimstr(_requestTime) << endl;
    out << "  Read time margin: " << _readTimeMargin << endl;
    break;
  case TITAN_SERVER_READ_NEXT_SCAN:
    out << "  Read time mode: TITAN_SERVER_READ_NEXT_SCAN" << endl;
    out << "  Request time: " << utimstr(_requestTime) << endl;
    out << "  Read time margin: " << _readTimeMargin << endl;
    break;
  case TITAN_SERVER_READ_PREV_SCAN:
    out << "  Read time mode: TITAN_SERVER_READ_PREV_SCAN" << endl;
    out << "  Request time: " << utimstr(_requestTime) << endl;
    out << "  Read time margin: " << _readTimeMargin << endl;
    break;
  } // switch (_readTimeMode)

  switch (_trackSet) {
  case TITAN_SERVER_ALL_AT_TIME:
    out << "  Track set: TITAN_SERVER_ALL_AT_TIME" << endl;
    break;
  case TITAN_SERVER_ALL_IN_FILE:
    out << "  Track set: TITAN_SERVER_ALL_IN_FILE" << endl;
    break;
  case TITAN_SERVER_SINGLE_TRACK:
    out << "  Track set: TITAN_SERVER_SINGLE_TRACK" << endl;
    out << "    Requested complex track num: " << _requestComplexNum << endl;
    break;
  case TITAN_SERVER_CURRENT_ENTRIES:
    out << "  Track set: TITAN_SERVER_CURRENT_ENTRIES" << endl;
    break;
  } // switch (_trackSet)
  
  if (_readLprops) {
    out << "  Read layer props: true" << endl;
  } else {
    out << "  Read layer props: false" << endl;
  }

  if (_readDbzHist) {
    out << "  Read dbz hist: true" << endl;
  } else {
    out << "  Read dbz hist: false" << endl;
  }

  if (_readRuns) {
    out << "  Read storm runs: true" << endl;
  } else {
    out << "  Read storm runs: false" << endl;
  }

  if (_readProjRuns) {
    out << "  Read projected-area runs: true" << endl;
  } else {
    out << "  Read projected-area runs: false" << endl;
  }
  
}

////////////////////////////////////////////////////////////
// Print

void TitanServer::print(FILE *out)

{

  if (_complexTracks.size() > 0) {

    fprintf(out, "TitanServer - complex tracks\n");
    fprintf(out, "============================\n\n");
    
    fprintf(out, "N complex tracks: %d\n", (int) _complexTracks.size());
    
    for (size_t ii = 0; ii < _complexTracks.size(); ii++) {
      _complexTracks[ii]->print(out, _stormFileParams, _trackFileParams);
      
    }

  }
  
  if (_currentEntries.size() > 0) {

    fprintf(out, "TitanServer - current entries\n");
    fprintf(out, "=============================\n\n");
    
    fprintf(out, "N current entries: %d\n", (int) _currentEntries.size());
    
    for (size_t ii = 0; ii < _currentEntries.size(); ii++) {
      _currentEntries[ii]->print(out, ii, _stormFileParams, _trackFileParams);
    }

  }
  
}

////////////////////////////////////////////////////////////
// PrintXML

void TitanServer::printXML(FILE *out)

{

  fprintf(out, "<n_complex_tracks> %d </n_complex_tracks>\n",
          (int) _complexTracks.size());
  if (_complexTracks.size() > 0) {

    for (size_t ii = 0; ii < _complexTracks.size(); ii++) {
      _complexTracks[ii]->printXML(out, _stormFileParams, _trackFileParams);
      
    }
  }
  
  if (_currentEntries.size() > 0) {

    fprintf(out, "<num_track_entries> %d </num_track_entries>\n",
            (int) _currentEntries.size());
    for (size_t ii = 0; ii < _currentEntries.size(); ii++) {
      _currentEntries[ii]->printXML(out, ii, _stormFileParams, _trackFileParams);
    }
  }
  
}

////////////////////////////////////////////////////////////
// Convert to XML

string TitanServer::convertToXML() const

{

  string xml;
  string mainTag = "titan_server_data";
  xml += TaXml::writeStartTag(mainTag, 0);

  if (_complexTracks.size() > 0) {
    xml += TaXml::writeInt("n_complex_tracks", 1, _complexTracks.size());
    for (size_t ii = 0; ii < _complexTracks.size(); ii++) {
      xml += _complexTracks[ii]->convertToXML(1, _stormFileParams,
                                              _trackFileParams);
    }
  }
  
  if (_currentEntries.size() > 0) {
    xml += TaXml::writeInt("num_track_entries", 1, _currentEntries.size());
    for (size_t ii = 0; ii < _currentEntries.size(); ii++) {
      xml += _currentEntries[ii]->convertToXML(1, ii,
                                               _stormFileParams,
                                               _trackFileParams);
    }
  }

  xml += TaXml::writeEndTag(mainTag, 0);
  
  return xml;
  
}

/////////////////////////////////////////////////////
// perform the read
//
// Returns 0 on success, -1 on failure.
//
// On failure, use getErrStr() to get error string.

int TitanServer::read(const string &dir)

{

  _clearErrStr();
  clearArrays();
  _errStr = "ERROR - TitanServer::read\n";
  TaStr::AddStr(_errStr, "Dir: ", dir);

  _dirInUse = dir;
  _formatInUse = FORMAT_NONE;
  _formatMixed = false;
  _formatErr.clear();
  _dpDays.clear();

  // get latest time is special case

  if (_readTimeMode == TITAN_SERVER_READ_LATEST_TIME) {
    return _readLatestTime();
  }

  // find the file and scan number for the current request
  
  if (_readTimeMode == TITAN_SERVER_READ_LATEST) {
    if (_findLatestScan()) {
      return -1;
    }
  } else {
    size_t errLen = _errStr.size();
    int iret = _findScan();
    if (_formatMixed) {
      // the search failing is a result of the mix, so report the mix
      _errStr.resize(errLen);
      _errStr += _formatErr;
      return -1;
    }
    if (iret) {
      return -1;
    }
  }

  // TitanDP files: read them, converted to the v5 structs

  if (_formatInUse == FORMAT_DP) {
    return _readDP();
  }

  // initialize data time limits

  _dataStartTime = _timeInUse;
  _dataEndTime = _timeInUse;

  // compute file paths
  
  DateTime dtime(_idayInUse * SECS_IN_DAY);
  char stormPath[MAX_PATH_LEN];
  char trackPath[MAX_PATH_LEN];
  sprintf(stormPath, "%s%s%.4d%.2d%.2d.%s",
	  _dirInUse.c_str(), PATH_DELIM,
	  dtime.getYear(), dtime.getMonth(), dtime.getDay(),
	  STORM_HEADER_FILE_EXT);
  sprintf(trackPath, "%s%s%.4d%.2d%.2d.%s",
	  _dirInUse.c_str(), PATH_DELIM,
	  dtime.getYear(), dtime.getMonth(), dtime.getDay(),
	  TRACK_HEADER_FILE_EXT);
  _stormPathInUse = stormPath;
  _trackPathInUse = trackPath;
  
  // open the files and lock
  
  TitanStormFile sfile;
  if (sfile.OpenFiles("r", stormPath)) {
    TaStr::AddStr(_errStr, "Cannot open storm file: ", stormPath);
    _errStr += sfile.getErrStr();
    return -1;
  }
  if (sfile.LockHeaderFile("r")) {
    _errStr += sfile.getErrStr();
    return -1;
  }
  _dataStartTime = sfile.header().start_time;
  _dataEndTime = sfile.header().end_time;

  
  TitanTrackFile tfile;
  if (tfile.OpenFiles("r", trackPath)) {
    TaStr::AddStr(_errStr, "Cannot open track file: ", trackPath);
    _errStr += tfile.getErrStr();
    return -1;
  }
  if (tfile.LockHeaderFile("r")) {
    _errStr += tfile.getErrStr();
    return -1;
  }

  // read the headers

  if (sfile.ReadHeader()) {
    _errStr += sfile.getErrStr();
    return -1;
  }
  _stormFileParams = sfile.params();
  if (tfile.ReadHeader()) {
    _errStr += tfile.getErrStr();
    return -1;
  }
  _trackFileParams = tfile.params();

  if (_trackSet == TITAN_SERVER_CURRENT_ENTRIES) {
    return _readCurrentEntries(sfile, tfile);
  } else {
    return _readTracks(sfile, tfile);
  }

}

/////////////////////////////////////////////////////
// read latest time
//
// Returns 0 on success, -1 on failure.
//
// On failure, use getErrStr() to get error string.

int TitanServer::_readLatestTime()

{

  LdataInfo ldata(_dirInUse);
  if (ldata.readForced()) {
    TaStr::AddStr(_errStr, "  Cannot read latest data file, dir: ",
		  _dirInUse);
    return -1;
  }
  _timeInUse = ldata.getLatestValidTime();
  return 0;

}

/////////////////////////////////////////////////////
// read whole tracks
//
// Returns 0 on success, -1 on failure.

int TitanServer::_readTracks(TitanStormFile &sfile,
			     TitanTrackFile &tfile)

{

  // compile the track set for the request

  if (_compileTrackSet(tfile)) {
    return -1;
  }

  // read through complex tracks in set

  for (size_t icomplex = 0; icomplex < _trackSetNums.size(); icomplex++) {

    int complexNum = _trackSetNums[icomplex];

    // read in complex params

    if (tfile.ReadComplexParams(complexNum, true)) {
      _errStr += tfile.getErrStr();
      return -1;
    }

    // create new complex track, set complex params

    TitanComplexTrack *complexTrack = new TitanComplexTrack();
    _complexTracks.push_back(complexTrack);
    complexTrack->_complex_params = tfile.complex_params();

    // read in simple tracks for this complex track

    for (int isimple = 0;
	 isimple < complexTrack->_complex_params.n_simple_tracks; isimple++) {
      
      int simpleNum = tfile.simples_per_complex()[complexNum][isimple];

      // read simple params, go to start of track
      
      if (tfile.RewindSimple(simpleNum)) {
	_errStr += tfile.getErrStr();
	return -1;
      }
      
      // create new simple track, set simple params
      
      TitanSimpleTrack *simpleTrack = new TitanSimpleTrack();
      complexTrack->_simple_tracks.push_back(simpleTrack);
      simpleTrack->_simple_params = tfile.simple_params();

      // read in track entries

      for (int ientry = 0;
	   ientry < simpleTrack->_simple_params.duration_in_scans;
	   ientry++) {

	// read in next entry

	if (tfile.ReadEntry()) {
	  _errStr += tfile.getErrStr();
	  return -1;
	}

	time_t entryTime = tfile.entry().time;
	_dataStartTime = MIN(_dataStartTime, entryTime);
	_dataEndTime = MAX(_dataEndTime, entryTime);

	// create a new track entry, set header

	TitanTrackEntry *entry = new TitanTrackEntry;
	simpleTrack->_entries.push_back(entry);
	entry->_entry = tfile.entry();

	// read in storm file scan header and global props
	
	if (sfile.ReadScan(entry->_entry.scan_num, entry->_entry.storm_num)) {
	  _errStr += sfile.getErrStr();
	  return -1;
	}
	entry->_scan = sfile.scan();
	entry->_gprops = sfile.gprops()[entry->_entry.storm_num];

	// read in other props
	
	if (_readLprops || _readDbzHist || _readRuns || _readProjRuns) {
	  if (sfile.ReadProps(entry->_entry.storm_num)) {
	    _errStr += sfile.getErrStr();
	    return -1;
	  }
	}

	if (_readLprops) {
	  for (int i = 0; i < entry->_gprops.n_layers; i++) {
	    entry->_lprops.push_back(sfile.lprops()[i]);
	  }
	} else {
	  entry->_gprops.n_layers = 0;
	}

	if (_readDbzHist) {
	  for (int i = 0; i < entry->_gprops.n_dbz_intervals; i++) {
	    entry->_hist.push_back(sfile.hist()[i]);
	  }
	} else {
	  entry->_gprops.n_dbz_intervals = 0;
	}
      
	if (_readRuns) {
	  for (int i = 0; i < entry->_gprops.n_runs; i++) {
	    entry->_runs.push_back(sfile.runs()[i]);
	  }
	} else {
	  entry->_gprops.n_runs = 0;
	}
      
	if (_readProjRuns) {
	  for (int i = 0; i < entry->_gprops.n_proj_runs; i++) {
	    entry->_proj_runs.push_back(sfile.proj_runs()[i]);
	  }
	} else {
	  entry->_gprops.n_proj_runs = 0;
	}
      
      } // ientry

    } // isimple
    
  } // icomplex
  
  return 0;

}

/////////////////////////////////////////////////////
// read current entries
//
// Returns 0 on success, -1 on failure.

int TitanServer::_readCurrentEntries(TitanStormFile &sfile,
				     TitanTrackFile &tfile)

{

  // read in entries for current scan

  if (tfile.ReadScanEntries(_scanInUse)) {
    _errStr += sfile.getErrStr();
    return -1;
  }

  // read in storm file scan header and global props for current scan
  
  if (sfile.ReadScan(_scanInUse)) {
    _errStr += sfile.getErrStr();
    return -1;
  }

  // loop through the entries

  int nEntries = tfile.scan_index()[_scanInUse].n_entries;
  for (int ientry = 0; ientry < nEntries; ientry++) {
    
    // create a new TitanTrackEntry object, add to the vector

    TitanTrackEntry *entry = new TitanTrackEntry;
    _currentEntries.push_back(entry);

    // set members
    
    entry->_entry = tfile.scan_entries()[ientry];
    entry->_scan = sfile.scan();
    entry->_gprops = sfile.gprops()[entry->_entry.storm_num];

    // read in other props
    
    if (_readLprops || _readDbzHist || _readRuns || _readProjRuns) {
      if (sfile.ReadProps(entry->_entry.storm_num)) {
	_errStr += sfile.getErrStr();
	return -1;
      }
    }

    if (_readLprops) {
      for (int i = 0; i < entry->_gprops.n_layers; i++) {
	entry->_lprops.push_back(sfile.lprops()[i]);
      }
    } else {
      entry->_gprops.n_layers = 0;
    }
    
    if (_readDbzHist) {
      for (int i = 0; i < entry->_gprops.n_dbz_intervals; i++) {
	entry->_hist.push_back(sfile.hist()[i]);
      }
    } else {
      entry->_gprops.n_dbz_intervals = 0;
    }
    
    if (_readRuns) {
      for (int i = 0; i < entry->_gprops.n_runs; i++) {
	entry->_runs.push_back(sfile.runs()[i]);
      }
    } else {
      entry->_gprops.n_runs = 0;
    }
    
    if (_readProjRuns) {
      for (int i = 0; i < entry->_gprops.n_proj_runs; i++) {
	entry->_proj_runs.push_back(sfile.proj_runs()[i]);
      }
    } else {
      entry->_gprops.n_proj_runs = 0;
    }

  } // ientry

  return 0;

}


/////////////////////////////////////////////////////
// find the file path and scan number for the
// time requested
//
// Returns 0 on success, -1 on failure.

int TitanServer::_findScan()

{

  vector<_tserver_scan_t> scanList;
  int rday = _requestTime / SECS_IN_DAY;

  // load up vector of scan information for two previous days
  
  for (int iday = rday - 2; iday < rday; iday++) {
    _loadScanList(iday, scanList);
  }

  // if no scans yet, go back for up to a year until we get some

  if (scanList.size() == 0) {
    for (int iday = rday - 3; iday > rday - 365; iday--) {
      _loadScanList(iday, scanList);
      if (scanList.size() > 0) {
	break;
      }
    }
  }

  // load up scan information for current day and next day

  for (int iday = rday; iday <= rday + 1; iday++) {
    _loadScanList(iday, scanList);
  }

  // look through the list, finding the first scan before the
  // request time
  
  int scanNum = -1;
  if (scanList.size() > 0) {
    for (int ii = (int) scanList.size() - 1; ii >= 0; ii--) {
      if (scanList[ii].time <= _requestTime) {
	scanNum = ii;
	break;
      }
    } // ii
  }
    
#ifdef DEBUG_PRINT
  for (size_t ii = 0; ii < scanList.size(); ii++) {
    cerr << "iday, scan_num, time: "
  	 << scanList[ii].iday << ", "
  	 << scanList[ii].num << ", "
  	 << DateTime::str(scanList[ii].time) << endl;
  }
  
  cerr << "scanNum found: " << scanNum << endl;
#endif

  if (scanNum >= 0) {

    switch (_readTimeMode) {
      
    case TITAN_SERVER_READ_CLOSEST:
      {
	if (scanNum == (int) scanList.size() - 1) {
	  //
	  // Added code to cope with this case.
	  // Niles Oien August 2003.
	  //
	  // Calculate the backwards time difference only,
	  // it's all we need here. If it meets the read margin,
	  // then we're OK.
	  //
	  int diffBack = _requestTime - scanList[scanNum].time;
	  if (diffBack <= _readTimeMargin) {
	    _scanInUse = scanList[scanNum].num;
	    _timeInUse = scanList[scanNum].time;
	    _idayInUse = scanList[scanNum].iday;
	    return 0;
	  }
	}

	if (scanNum < (int) scanList.size() - 1) {
	  int diffBack = _requestTime - scanList[scanNum].time;
	  int diffFwd = scanList[scanNum + 1].time - _requestTime;
	  if (diffBack <= diffFwd) {
	    if (diffBack <= _readTimeMargin) {
	      _scanInUse = scanList[scanNum].num;
	      _timeInUse = scanList[scanNum].time;
	      _idayInUse = scanList[scanNum].iday;
	      return 0;
	    }
	  } else {
	    if (diffFwd <= _readTimeMargin) {
	      _scanInUse = scanList[scanNum + 1].num;
	      _timeInUse = scanList[scanNum + 1].time;
	      _idayInUse = scanList[scanNum + 1].iday;
	      return 0;
	    }
	  } // if (diffBack <= diffFwd)
	} // if (scanNum < scanList.size() - 1) 
      }
    break;

    case TITAN_SERVER_READ_FIRST_BEFORE:
      {
	int diffBack = _requestTime - scanList[scanNum].time;
	if (diffBack <= _readTimeMargin) {
	  _scanInUse = scanList[scanNum].num;
	  _timeInUse = scanList[scanNum].time;
	  _idayInUse = scanList[scanNum].iday;
	  return 0;
	}
      }
    break;

    case TITAN_SERVER_READ_NEXT_SCAN:
      {
	int diffBack = _requestTime - scanList[scanNum].time;
	if (diffBack <= _readTimeMargin) {
	  if (scanNum <  (int) scanList.size() - 1) {
	    _scanInUse = scanList[scanNum + 1].num;
	    _timeInUse = scanList[scanNum + 1].time;
	    _idayInUse = scanList[scanNum + 1].iday;
	  } else {
	    _scanInUse = scanList[scanNum].num;
	    _timeInUse = scanList[scanNum].time;
	    _idayInUse = scanList[scanNum].iday;
	  }
	  return 0;
	}
      }
      break;

    case TITAN_SERVER_READ_PREV_SCAN:
      {
	int diffBack = _requestTime - scanList[scanNum].time;
	if (diffBack <= _readTimeMargin) {
	  if (scanNum > 0) {
	    _scanInUse = scanList[scanNum - 1].num;
	    _timeInUse = scanList[scanNum - 1].time;
	    _idayInUse = scanList[scanNum - 1].iday;
	  } else {
	    _scanInUse = scanList[scanNum].num;
	    _timeInUse = scanList[scanNum].time;
	    _idayInUse = scanList[scanNum].iday;
	  }
	  return 0;
	}
      }
      break;

    case TITAN_SERVER_READ_INTERVAL:
      {
	_scanInUse = scanList[scanNum].num;
	_timeInUse = scanList[scanNum].time;
	_idayInUse = scanList[scanNum].iday;
	return 0;
      }
      break;

    default: {}

    } // switch

  } // if (scanNum >= 0)
  
  // failed to find suitable scan
  
  TaStr::AddStr(_errStr, "Cannot find suitable data scan for time: ",
		DateTime::str(_requestTime));
  
  switch (_readTimeMode) {
  case TITAN_SERVER_READ_LATEST:
    TaStr::AddStr(_errStr, "Time search mode: ",
		  "TITAN_SERVER_READ_LATEST");
    break;
  case TITAN_SERVER_READ_CLOSEST:
    TaStr::AddStr(_errStr, "Time search mode: ",
		  "TITAN_SERVER_READ_CLOSEST");
    break;
  case TITAN_SERVER_READ_FIRST_BEFORE:
    TaStr::AddStr(_errStr, "Time search mode: ",
		  "TITAN_SERVER_READ_FIRST_BEFORE");
    break;
  case TITAN_SERVER_READ_NEXT_SCAN:
    TaStr::AddStr(_errStr, "Time search mode: ",
		  "TITAN_SERVER_READ_NEXT_SCAN");
    break;
  case TITAN_SERVER_READ_PREV_SCAN:
    TaStr::AddStr(_errStr, "Time search mode: ",
		  "TITAN_SERVER_READ_PREV_SCAN");
    break;
  default: {}
  } // switch
  
  TaStr::AddInt(_errStr, "Search margin: ", _readTimeMargin);
  
  return -1;
  
}

/////////////////////////////////////////////////////////
// look for requested time in the file for the given day
//
// Sets scan_found true if suitable time found.
//
// Returns 0 on success, -1 on error

void TitanServer::_loadScanList(int iday,
				vector<_tserver_scan_t> &scanList)
  
{

  // TitanDP day, or a mix of formats (which fails the read)

  _tserver_format_t format = _dayFormat(iday);
  if (_formatMixed) {
    return;
  }
  if (format == FORMAT_DP) {
    _loadScanListDP(iday, scanList);
    return;
  }

  // compute track file path
  
  DateTime dtime(iday * SECS_IN_DAY);
  char trackPath[MAX_PATH_LEN];
  sprintf(trackPath, "%s%s%.4d%.2d%.2d.%s",
	  _dirInUse.c_str(), PATH_DELIM,
	  dtime.getYear(), dtime.getMonth(), dtime.getDay(),
	  TRACK_HEADER_FILE_EXT);
  
  // open the track file and lock
  
  TitanTrackFile tfile;
  if (tfile.OpenFiles("r", trackPath)) {
    // no file available
    return;
  }
  if (tfile.LockHeaderFile("r")) {
    TaStr::AddStr(_errStr, "ERROR - ", "TitanServer::_loadScanList");
    _errStr += tfile.getErrStr();
    tfile.CloseFiles();
    return;
  }
  
  // read in the scan index
  
  if (tfile.ReadScanIndex()) {
    TaStr::AddStr(_errStr, "ERROR - ", "TitanServer::_loadScanList");
    _errStr += tfile.getErrStr();
    tfile.CloseFiles();
    return;
  }

  // add to scan list

  time_t latestTime = 0;
  if (scanList.size() > 0) {
    latestTime = scanList[scanList.size() - 1].time;
  }

  for (int iscan = 0; iscan < tfile.header().n_scans; iscan++) {
    const track_file_scan_index_t &sindex = tfile.scan_index()[iscan];
    if (sindex.utime > latestTime) {
      _tserver_scan_t scan;
      scan.iday = iday;
      scan.num = iscan;
      scan.time = sindex.utime;
      scanList.push_back(scan);
      latestTime = sindex.utime;
    }
  } // iscan

  // close track file

  tfile.CloseFiles();

}

/////////////////////////////////////////////////////
// find the file path and scan number for the
// latest scan
//
// Returns 0 on success, -1 on failure.

int TitanServer::_findLatestScan()

{

  // TitanDP files in the directory? Both formats is an error.

  bool hasV5 = false, hasDP = false;
  _dirFormats(hasV5, hasDP);
  if (hasV5 && hasDP) {
    _errStr += "TitanServer::_findLatestScan()\n";
    TaStr::AddStr(_errStr, "  Both v5 and TitanDP storm files in dir: ",
                  _dirInUse);
    return -1;
  }
  if (hasDP) {
    return _findLatestScanDP();
  }
  _formatInUse = FORMAT_V5;

  // try to read latest data info. If that fails get the
  // last time in the files

  time_t latestTime;
  LdataInfo ldata;
  if (ldata.read() == 0) {
    latestTime = ldata.getLatestTime();
  } else {
    if (_findLastDay(latestTime)) {
      _errStr += "TitanServer::_findLatestScan()\n";
      TaStr::AddStr(_errStr, "Cannot find last day in dir: ", _dirInUse);
      return -1;
    }
  }

  // compute file path

  DateTime dtime(latestTime);
  char stormPath[MAX_PATH_LEN];
  sprintf(stormPath, "%s%s%.4d%.2d%.2d.%s",
	  _dirInUse.c_str(), PATH_DELIM,
	  dtime.getYear(), dtime.getMonth(), dtime.getDay(),
	  STORM_HEADER_FILE_EXT);

  // open the storm file and lock
  
  TitanStormFile sfile;
  if (sfile.OpenFiles("r", stormPath)) {
    _errStr += "TitanServer::_findLatestScan()\n";
    _errStr += sfile.getErrStr();
    return -1;
  }
  if (sfile.LockHeaderFile("r")) {
    _errStr += "TitanServer::_findLatestScan()\n";
    _errStr += sfile.getErrStr();
    sfile.CloseFiles();
    return -1;
  }
  
  // read in the header
  
  if (sfile.ReadHeader()) {
    _errStr += "TitanServer::_findLatestScan()\n";
    _errStr += sfile.getErrStr();
    sfile.CloseFiles();
    return -1;
  }
  
  // read the last scan
  
  if (sfile.ReadScan(sfile.header().n_scans - 1)) {
    _errStr += "TitanServer::_findLatestScan()\n";
    _errStr += sfile.getErrStr();
    sfile.CloseFiles();
    return -1;
  }
  const storm_file_scan_header_t &scanHdr = sfile.scan();
  _scanInUse = scanHdr.scan_num;
  _timeInUse = scanHdr.time;
  _idayInUse = latestTime / SECS_IN_DAY;

  sfile.CloseFiles();

  return 0;

}

/////////////////////////////////////////////////////
// find the last day in the files
//
// Returns 0 on success, -1 on failure.

int TitanServer::_findLastDay(time_t &last_day, const char *ext)

{

  ReadDir rdir;
  if (rdir.open(_dirInUse.c_str())) {
    _errStr += "TitanServer::_findLastTime()\n";
    TaStr::AddStr(_errStr, "Cannot open dir: ", _dirInUse);
    return -1;
  }

  // Loop thru directory looking for subdir names which represent dates
  // Set last day

  time_t lastDay = -1;
  struct dirent *dp;
  for (dp = rdir.read(); dp != NULL; dp = rdir.read()) {
    // exclude dir entries and files beginning with '.'
    if (dp->d_name[0] == '.') {
      continue;
    }
    // check that subdir name is in the correct format
    int year, month, day;
    char fileExt[64];
    if (sscanf(dp->d_name, "%4d%2d%2d.%63s", &year, &month, &day, fileExt) != 4) {
      continue;
    }
    if (year < 1900 || year > 9999 || month < 1 || month > 12 ||
	day < 1 || day > 31) {
      continue;
    }
    // check extension
    if (strcmp(fileExt, ext)) {
      continue;
    }
    // accept
    DateTime dtime(year, month, day);
    if (dtime.utime() > lastDay) {
      lastDay = dtime.utime();
    }
  } // for (dp ...
  rdir.close();
  
  if (lastDay == -1) {
    _errStr += "TitanServer::_findLastTime()\n";
    TaStr::AddStr(_errStr, "No data files in dir: ", _dirInUse);
    return -1;
  }

  last_day = lastDay;
  return 0;

}

/////////////////////////////////////////////////////
// compile the track set for the request
//
// Returns 0 on success, -1 on failure.

int TitanServer::_compileTrackSet(TitanTrackFile &tfile)

{

  _trackSetNums.clear();

  if (tfile.ReadUtime()) {
    _errStr += "ERROR - TitanServer::_compileTrackSet\n";
    _errStr += tfile.getErrStr();
    return -1;
  }

  switch (_trackSet) {

  case TITAN_SERVER_ALL_AT_TIME:
    {
      time_t startTimeInUse = _timeInUse;
      if (_readTimeMode == TITAN_SERVER_READ_INTERVAL) {
	int interval = _endTime - _startTime;
	startTimeInUse = _timeInUse - interval;
      }
#ifdef DEBUG_PRINT
      cerr << "startTimeInUse: " << utimstr(startTimeInUse) << endl;
      cerr << "_timeInUse: " << utimstr(_timeInUse) << endl;
#endif
      for (int icomplex = 0; icomplex < tfile.header().n_complex_tracks;
	   icomplex++) {
	int complexNum = tfile.complex_track_nums()[icomplex];
	const track_utime_t &utime = tfile.track_utime()[complexNum];
	if (utime.start_complex <= _timeInUse &&
	    utime.end_complex >= startTimeInUse) {
#ifdef DEBUG_PRINT
	  cerr << "  Including complex num, start, end: "
	       << complexNum << " "
	       << utimstr(utime.start_complex) << " "
	       << utimstr(utime.end_complex) << endl;
#endif
	  _trackSetNums.push_back(complexNum);
	}
      } // icomplex
    }
    break;

  case TITAN_SERVER_ALL_IN_FILE:
    {
      for (int icomplex = 0; icomplex < tfile.header().n_complex_tracks;
	   icomplex++) {
	int complexNum = tfile.complex_track_nums()[icomplex];
	_trackSetNums.push_back(complexNum);
      }
    }
    break;

  case TITAN_SERVER_SINGLE_TRACK:
    {
      // Only numbers in the complex track list are valid: the file's
      // offset arrays are indexed by track number and not checked on
      // read, so an unknown number would read out of bounds.
      const si32 *nums = tfile.complex_track_nums();
      const si32 *end = nums + tfile.header().n_complex_tracks;
      if (std::find(nums, end, _requestComplexNum) == end) {
        _errStr += "ERROR - TitanServer::_compileTrackSet\n";
        TaStr::AddInt(_errStr, "  No such complex track: ",
                      _requestComplexNum);
        TaStr::AddStr(_errStr, "  File: ", tfile.data_file_path());
        return -1;
      }
      _trackSetNums.push_back(_requestComplexNum);
    }
    break;
    
  default: {}
    
  } // switch (_trackSet)

#ifdef DEBUG_PRINT
  cerr << "Track set:";
  for (size_t ii = 0; ii < _trackSetNums.size(); ii++) {
    cerr << " " << _trackSetNums[ii];
  }
  cerr << endl;
#endif
  
  return 0;

}


/////////////////////////////////////////////////////////////////////
// TitanDP files (docs/titan/TitanDP_v5_server_design.md)
//
// A TitanDP day is read with TitanDPDay and converted to the same
// TitanComplexTrack / TitanSimpleTrack / TitanTrackEntry objects as a
// v5 day, so the clients cannot tell the formats apart. The search
// for the requested scan (_findScan) and its time rules are shared
// with v5; only the scan list, the latest scan and the read differ.

// TitanDP storms file extension, after YYYYMMDD.
static const char *kDpStormsExt = titan_dp::kStormsFileExt;

/////////////////////////////////////////////////////////////////////
// Format of the files for a day, or FORMAT_NONE if there are none.
// Notes the format in _formatInUse; both formats for the day, or a
// day whose format differs from the days already seen, sets
// _formatMixed, since mixing formats in a directory is a mistake.

TitanServer::_tserver_format_t TitanServer::_dayFormat(int iday)

{

  DateTime dtime(iday * SECS_IN_DAY);
  char v5Path[MAX_PATH_LEN];
  snprintf(v5Path, MAX_PATH_LEN, "%s%s%.4d%.2d%.2d.%s",
           _dirInUse.c_str(), PATH_DELIM,
           dtime.getYear(), dtime.getMonth(), dtime.getDay(),
           STORM_HEADER_FILE_EXT);
  string dpPath = TitanDPDay::stormsPath(_dirInUse, iday);

  struct stat fileStat;
  bool isV5 = (stat(v5Path, &fileStat) == 0);
  bool isDP = (stat(dpPath.c_str(), &fileStat) == 0);

  if (isV5 && isDP) {
    _formatMixed = true;
    _formatErr += "  Both v5 and TitanDP storm files for one day:\n";
    TaStr::AddStr(_formatErr, "    ", v5Path);
    TaStr::AddStr(_formatErr, "    ", dpPath);
    return FORMAT_NONE;
  }

  _tserver_format_t format = isDP ? FORMAT_DP : (isV5 ? FORMAT_V5 : FORMAT_NONE);
  if (format == FORMAT_NONE) {
    return FORMAT_NONE;
  }

  if (_formatInUse != FORMAT_NONE && format != _formatInUse) {
    _formatMixed = true;
    _formatErr += "  Both v5 and TitanDP storm files among the days read:\n";
    TaStr::AddStr(_formatErr, "    ", isDP ? dpPath : string(v5Path));
    TaStr::AddStr(_formatErr, "    and another day in the other format, in: ",
                  _dirInUse);
    return FORMAT_NONE;
  }

  _formatInUse = format;
  return format;

}

/////////////////////////////////////////////////////////////////////
// Which formats of day files the directory holds.

void TitanServer::_dirFormats(bool &hasV5, bool &hasDP)

{

  hasV5 = false;
  hasDP = false;

  ReadDir rdir;
  if (rdir.open(_dirInUse.c_str())) {
    return;
  }
  struct dirent *dp;
  for (dp = rdir.read(); dp != NULL; dp = rdir.read()) {
    int year, month, day;
    char fileExt[64];
    if (dp->d_name[0] == '.' ||
        sscanf(dp->d_name, "%4d%2d%2d.%63s", &year, &month, &day, fileExt) != 4) {
      continue;
    }
    if (!strcmp(fileExt, STORM_HEADER_FILE_EXT)) {
      hasV5 = true;
    } else if (!strcmp(fileExt, kDpStormsExt)) {
      hasDP = true;
    }
  }
  rdir.close();

}

/////////////////////////////////////////////////////////////////////
// The TitanDP day iday, read on first use during this read().
// Returns NULL on error, with the reason added to _errStr.

TitanDPDay *TitanServer::_getDpDay(int iday)

{

  auto it = _dpDays.find(iday);
  if (it != _dpDays.end()) {
    return it->second.get();
  }

  unique_ptr<TitanDPDay> day(new TitanDPDay);
  if (day->read(_dirInUse, iday)) {
    _errStr += day->errStr();
    _errStr += "\n";
    return NULL;
  }

  TitanDPDay *dayPtr = day.get();
  _dpDays[iday] = std::move(day);
  return dayPtr;

}

/////////////////////////////////////////////////////////////////////
// Add a TitanDP day's scans to the scan list, as _loadScanList does
// for v5: only scans later than the last in the list, so that the
// overlap at the start of a day (the restart, which repeats the end
// of the previous day) is skipped.

void TitanServer::_loadScanListDP(int iday,
                                  vector<_tserver_scan_t> &scanList)

{

  TitanDPDay *day = _getDpDay(iday);
  if (day == NULL) {
    return;
  }

  time_t latestTime = 0;
  if (scanList.size() > 0) {
    latestTime = scanList[scanList.size() - 1].time;
  }

  for (int iscan = 0; iscan < day->nScans(); iscan++) {
    time_t scanTime = day->scanTime(iscan);
    if (scanTime > latestTime) {
      _tserver_scan_t scan;
      scan.iday = iday;
      scan.num = iscan;
      scan.time = scanTime;
      scanList.push_back(scan);
      latestTime = scanTime;
    }
  }

}

/////////////////////////////////////////////////////////////////////
// The latest TitanDP scan: the last scan of the day named by the
// latest data info that TitanDP writes in the directory, or of the
// last day with a storms file.

int TitanServer::_findLatestScanDP()

{

  _formatInUse = FORMAT_DP;

  int iday = -1;
  LdataInfo ldata(_dirInUse);
  if (ldata.readForced() == 0) {
    int latestDay = (int) (ldata.getLatestTime() / SECS_IN_DAY);
    struct stat fileStat;
    if (stat(TitanDPDay::stormsPath(_dirInUse, latestDay).c_str(),
             &fileStat) == 0) {
      iday = latestDay;
    }
  }
  if (iday < 0) {
    time_t lastDay;
    if (_findLastDay(lastDay, kDpStormsExt)) {
      _errStr += "TitanServer::_findLatestScanDP()\n";
      return -1;
    }
    iday = (int) (lastDay / SECS_IN_DAY);
  }

  TitanDPDay *day = _getDpDay(iday);
  if (day == NULL) {
    _errStr += "TitanServer::_findLatestScanDP()\n";
    return -1;
  }
  if (day->nScans() == 0) {
    _errStr += "TitanServer::_findLatestScanDP()\n";
    TaStr::AddStr(_errStr, "  No scans in: ", day->stormsPath());
    return -1;
  }

  _scanInUse = day->nScans() - 1;
  _timeInUse = day->scanTime(_scanInUse);
  _idayInUse = iday;

  return 0;

}

/////////////////////////////////////////////////////////////////////
// Read the TitanDP day and scan found by the search.

int TitanServer::_readDP()

{

  TitanDPDay *day = _getDpDay(_idayInUse);
  if (day == NULL) {
    return -1;
  }
  _stormPathInUse = day->stormsPath();
  _trackPathInUse = day->tracksPath();

  if (_scanInUse < 0 || _scanInUse >= day->nScans()) {
    TaStr::AddInt(_errStr, "  Scan not in the TitanDP files: ", _scanInUse);
    TaStr::AddStr(_errStr, "  File: ", _stormPathInUse);
    return -1;
  }

  // The dataset and track set throw on misuse or bad data; turn that
  // into a failed read rather than ending the client or the server.

  try {

    const TitanDPToV5 &conv = day->conv();
    TitanData::StormHeader stormHeader = conv.stormHeader();
    _dataStartTime = stormHeader.start_time;
    _dataEndTime = stormHeader.end_time;
    _stormFileParams = conv.stormParams().convertToLegacy();
    _trackFileParams = conv.trackHeader().params.convertToLegacy();

    if (_trackSet == TITAN_SERVER_CURRENT_ENTRIES) {
      return _readCurrentEntriesDP(*day);
    } else {
      return _readTracksDP(*day);
    }

  } catch (const std::exception &e) {
    TaStr::AddStr(_errStr, "  Bad TitanDP data: ", e.what());
    TaStr::AddStr(_errStr, "  File: ", _stormPathInUse);
    return -1;
  }

}

/////////////////////////////////////////////////////////////////////
// The complex tracks for the request, as _compileTrackSet. The track
// start and end times are those of the complex track params, which
// is what v5 holds in track_utime.

int TitanServer::_compileTrackSetDP(const TitanDPDay &day)

{

  _trackSetNums.clear();
  const titan_dp::TrackSet &ts = day.trackSet();

  switch (_trackSet) {

    case TITAN_SERVER_ALL_AT_TIME: {
      time_t startTimeInUse = _timeInUse;
      if (_readTimeMode == TITAN_SERVER_READ_INTERVAL) {
        int interval = _endTime - _startTime;
        startTimeInUse = _timeInUse - interval;
      }
      for (int complexNum : ts.complexTrackNums()) {
        const titan_dp::ComplexTrackRow &ct = ts.complex(complexNum);
        if ((time_t) ct.start_time <= _timeInUse &&
            (time_t) ct.end_time >= startTimeInUse) {
          _trackSetNums.push_back(complexNum);
        }
      }
      break;
    }

    case TITAN_SERVER_ALL_IN_FILE: {
      for (int complexNum : ts.complexTrackNums()) {
        _trackSetNums.push_back(complexNum);
      }
      break;
    }

    case TITAN_SERVER_SINGLE_TRACK: {
      if (!ts.isComplex(_requestComplexNum)) {
        TaStr::AddInt(_errStr, "  No such complex track: ", _requestComplexNum);
        TaStr::AddStr(_errStr, "  File: ", day.tracksPath());
        return -1;
      }
      _trackSetNums.push_back(_requestComplexNum);
      break;
    }

    default: {}

  }

  return 0;

}

/////////////////////////////////////////////////////////////////////
// Whole tracks, as _readTracks.

int TitanServer::_readTracksDP(TitanDPDay &day)

{

  if (_compileTrackSetDP(day)) {
    return -1;
  }

  const titan_dp::TrackSet &ts = day.trackSet();
  const TitanDPToV5 &conv = day.conv();

  // Load the details of every scan the tracks cross in one go: one
  // open of the storms file, rather than one per scan.

  if (_readLprops || _readDbzHist || _readRuns || _readProjRuns) {
    const titan_dp::Dataset &ds = day.dataset();
    set<int> scans;
    for (int complexNum : _trackSetNums) {
      for (int32_t simpleNum : ts.simplesForComplex(complexNum)) {
        for (int64_t stormIndex : ts.stormsForSimple(simpleNum)) {
          scans.insert(ds.scanOfStorm(stormIndex));
        }
      }
    }
    if (day.loadDetails(vector<int>(scans.begin(), scans.end()))) {
      _errStr += day.errStr();
      _errStr += "\n";
      return -1;
    }
  }

  for (size_t icomplex = 0; icomplex < _trackSetNums.size(); icomplex++) {

    int complexNum = _trackSetNums[icomplex];
    TitanComplexTrack *complexTrack = new TitanComplexTrack();
    _complexTracks.push_back(complexTrack);
    complexTrack->_complex_params = conv.complex(complexNum).convertToLegacy();

    for (int32_t simpleNum : ts.simplesForComplex(complexNum)) {

      TitanSimpleTrack *simpleTrack = new TitanSimpleTrack();
      complexTrack->_simple_tracks.push_back(simpleTrack);
      simpleTrack->_simple_params = conv.simple(simpleNum).convertToLegacy();

      // Loading details adds rows to the dataset only, so this span
      // into the track set stays valid through the loop (Span.hh).
      titan_dp::Span<const int64_t> entries = ts.stormsForSimple(simpleNum);
      for (int64_t stormIndex : entries) {
        TitanTrackEntry *entry = new TitanTrackEntry;
        simpleTrack->_entries.push_back(entry);
        if (_fillEntryDP(day, stormIndex, *entry)) {
          return -1;
        }
        time_t entryTime = entry->_entry.time;
        _dataStartTime = MIN(_dataStartTime, entryTime);
        _dataEndTime = MAX(_dataEndTime, entryTime);
      }

    }

  }

  return 0;

}

/////////////////////////////////////////////////////////////////////
// The entries of the scan in use, as _readCurrentEntries: one per
// storm of the scan that has a track entry, in storm order.

int TitanServer::_readCurrentEntriesDP(TitanDPDay &day)

{

  const titan_dp::Dataset &ds = day.dataset();
  const titan_dp::TrackSet &ts = day.trackSet();
  int nStorms = (int) ds.storms(_scanInUse).size();

  for (int istorm = 0; istorm < nStorms; istorm++) {
    int64_t stormIndex = ds.stormIndex(_scanInUse, istorm);
    if (!ts.hasEntry(stormIndex)) {
      continue;
    }
    TitanTrackEntry *entry = new TitanTrackEntry;
    _currentEntries.push_back(entry);
    if (_fillEntryDP(day, stormIndex, *entry)) {
      return -1;
    }
  }

  return 0;

}

/////////////////////////////////////////////////////////////////////
// One track entry with its scan header and storm properties, and the
// layers, histogram and runs asked for. As in v5, the counts in the
// gprops are set to zero for the arrays not read.

int TitanServer::_fillEntryDP(TitanDPDay &day, int64_t stormIndex,
                              TitanTrackEntry &entry)

{

  const titan_dp::Dataset &ds = day.dataset();
  const TitanDPToV5 &conv = day.conv();
  int iscan = ds.scanOfStorm(stormIndex);

  entry._entry = conv.entry(stormIndex).convertToLegacy();
  entry._scan = conv.scanHeader(iscan).convertToLegacy();

  // The size of the grid unit strings, as v5 files have it; TitanData
  // does not hold it, so convertToLegacy() leaves it zero.
  entry._scan.nbytes_char = TITAN_N_GRID_LABELS * TITAN_GRID_UNITS_LEN;
  entry._scan.grid.nbytes_char = TITAN_N_GRID_LABELS * TITAN_GRID_UNITS_LEN;
  // the hail set by the union type: TitanDP holds both sets, so the
  // value-based guess would put the HDA set in the union of a storm
  // whose Titan hail metrics are all zero
  entry._gprops = conv.gprops(stormIndex).convertToLegacy(
      conv.stormParams().gprops_union_type);

  if (_readLprops || _readDbzHist || _readRuns || _readProjRuns) {
    if (day.loadDetails(iscan)) {
      _errStr += day.errStr();
      _errStr += "\n";
      return -1;
    }
  }

  if (_readLprops) {
    for (const TitanData::StormLprops &lprops : conv.lprops(stormIndex)) {
      entry._lprops.push_back(lprops.convertToLegacy());
    }
  } else {
    entry._gprops.n_layers = 0;
  }

  if (_readDbzHist) {
    for (const TitanData::StormDbzHist &hist : conv.hist(stormIndex)) {
      entry._hist.push_back(hist.convertToLegacy());
    }
  } else {
    entry._gprops.n_dbz_intervals = 0;
  }

  if (_readRuns) {
    for (const TitanData::StormRun &run : TitanDPToV5::runs(ds.runs(stormIndex))) {
      entry._runs.push_back(run.convertToLegacy());
    }
  } else {
    entry._gprops.n_runs = 0;
  }

  if (_readProjRuns) {
    for (const TitanData::StormRun &run :
           TitanDPToV5::runs(ds.projRuns(stormIndex))) {
      entry._proj_runs.push_back(run.convertToLegacy());
    }
  } else {
    entry._gprops.n_proj_runs = 0;
  }

  return 0;

}
