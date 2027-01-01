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
// NcfRadxFile_read.cc
//
// Read methods for NcfRadxFile object
//
// Mike Dixon, RAP, NCAR
// P.O.Box 3000, Boulder, CO, 80307-3000, USA
//
// Feb 2011
//
///////////////////////////////////////////////////////////////

#include <Radx/NcfRadxFile.hh>
#include <Radx/RadxTime.hh>
#include <Radx/RadxVol.hh>
#include <Radx/RadxField.hh>
#include <Radx/RadxRay.hh>
#include <Radx/RadxGeoref.hh>
#include <Radx/RadxSweep.hh>
#include <Radx/RadxRcalib.hh>
#include <Radx/RadxPath.hh>
#include <Radx/RadxArray.hh>
#include <Radx/RadxStr.hh>
#include <Radx/RadxFm301Str.hh>
#include <Ncxx/NcxxMtDecompress.hh>
#include <netcdf.h>
#include <cstring>
#include <cstdio>
#include <cmath>
#include <sys/stat.h>
#include <dirent.h>
#include <algorithm>
#include <set>
using namespace std;

//////////////////////////////////////////////////////////////
// Read field data with multi-threaded decompression, if enabled
// (NCXX_MT_DECOMPRESS) and applicable to this variable.
// n1 == 0 for a 1-D (n_points) variable, else (n0, n1).
// Returns true if the data was read, false if the caller must
// read it with Nc3Var::get().

static bool _readFieldMt(int ncid, Nc3Var *var, void *buf, int memType,
                         size_t n0, size_t n1)
{
  if (!NcxxMtDecompress::isEnabled()) {
    return false;
  }
  int ndims = var->num_dims();
  size_t start[2] = {0, 0};
  size_t count[2] = {n0, n1};
  if ((n1 == 0 && ndims != 1) || (n1 > 0 && ndims != 2)) {
    return false;
  }
  string reason;
  if (NcxxMtDecompress::readVara(ncid, var->id(), start, count,
                                 memType, buf, reason) == 0) {
    return true;
  }
  if (NcxxMtDecompress::getDebug()) {
    cerr << "NcxxMtDecompress: not used for " << var->name()
         << ": " << reason << endl;
  }
  return false;
}

////////////////////////////////////////////////////////////
// Read in data from specified path, load up volume object.
//
// Returns 0 on success, -1 on failure
//
// Use getErrStr() if error occurs

int NcfRadxFile::readFromPath(const string &path,
                              RadxVol &vol)
  
{

  _initForRead(path, vol);

  // If the flag is set to aggregate sweeps into a volume on read,
  // create a vector of paths.  Otherwise load just original path into
  // vector.

  vector<string> paths;
  if (_readAggregateSweeps) {
    int volNum = _getVolumePaths(path, paths);
    if (_debug) {
      cerr << "INFO - _readAggregatePaths" << endl;
      cerr << "  specified path: " << path << endl;
      cerr << "  volNum: " << volNum << endl;
      cerr << "  Found paths:" << endl;
      for (size_t ii = 0; ii < paths.size(); ii++) {
        cerr << "    " << paths[ii] << endl;
      }
    }
  } else {
    paths.push_back(path);
  }

  // load sweep information from files

  if (_loadSweepInfo(paths)) {
    _addErrStr("ERROR - NcfRadxFile::readFromPath");
    _addErrStr("  Loading sweep info");
    return -1;
  }

  // read from all paths

  for (size_t ii = 0; ii < paths.size(); ii++) {
    if (_readPath(paths[ii], ii)) {
      if (_verbose) {
        cerr << "ERROR reading file, path: " << path << endl;
        cerr << _errStr << endl;
      }
      return -1;
    }
  }

  // load the data into the read volume

  _loadReadVolume();

  // remove transitions if applicable

  if (_readIgnoreTransitions) {
    _readVol->removeTransitionRays(_readTransitionNraysMargin);
  }

  // compute fixed angles if not found

  if (!_fixedAnglesFound) {
    _computeFixedAngles();
  }

  // set format as read

  _fileFormat = FILE_FORMAT_CFRADIAL;

  return 0;

}

////////////////////////////////////////////////////////////
// Read in data from specified path, load up volume object.
// Returns 0 on success, -1 on failure

int NcfRadxFile::_readPath(const string &path, size_t pathNum)
  
{

  if (_verbose) {
    cerr << "Reading file num, path: "
         << pathNum << ", " << path << endl;
  }

  string errStr("ERROR - NcfRadxFile::readFromPath::_readPath");

  // clear tmp rays

  _nTimesInFile = 0;
  _raysFromFile.clear();
  _nRangeInFile = 0;

  // open file

  if (_file.openRead(path)) {
    _addErrStr(_file.getErrStr());
    return -1;
  }
  
  // read dimensions

  if (_readDimensions()) {
    _addErrStr(errStr);
    return -1;
  }

  if (_nTimesInFile < 1) {
    _addErrStr("ERROR - NcfRadxFile::_readPath");
    _addErrStr("  ==========>> No times in file <<==========");
    return -1;
  }
  if (_nRangeInFile < 1) {
    _addErrStr("ERROR - NcfRadxFile::_readPath");
    _addErrStr("  ==========>> No ranges in file <<==========");
    return -1;
  }

  // read time variable now if that is all that is needed
  
  if (_readTimesOnly) {
    if (_readTimes(pathNum)) {
      _addErrStr(errStr);
      return -1;
    }
    return 0;
  }
  
  // check if georeferences and/or corrections are active

  _checkGeorefsActiveOnRead();
  _checkCorrectionsActiveOnRead();

  // for first path in aggregated list, read in non-varying values

  if (pathNum == 0) {

    // read global attributes
    
    if (_readGlobalAttributes()) {
      _addErrStr(errStr);
      return -1;
    }

    // read in scalar variables
    
    _readScalarVariables();
    
    // read frequency variable
    
    if (_readFrequencyVariable()) {
      _addErrStr(errStr);
      return -1;
    }

    // read in correction variables
    
    if (_correctionsActive) {
      _readCorrectionVariables();
    }

  }

  // read time variable
  
  if (_readTimes(pathNum)) {
    _addErrStr(errStr);
    return -1;
  }

  // read range variable
  // the range array size will be the max of the arrays found in
  // the files
  
  if (_readRangeVariable()) {
    _addErrStr(errStr);
    return -1;
  }
  
  // read position variables - lat/lon/alt
  
  _readPositionVariables();

  // read in sweep variables

  if (_readSweepVariables()) {
    _addErrStr(errStr);
    return -1;
  }

  // read in ray variables

  if (_readRayVariables()) {
    _addErrStr(errStr);
    return -1;
  }

  // check that the sweep indices are valid

  if (_checkSweepIndices()) {
    _addErrStr("ERROR - bad sweep indices");
    _addErrStr(errStr);
    return -1;
  }
  
  // read in georef variables

  if (_georefsActive) {
    if (_readGeorefVariables()) {
      _addErrStr(errStr);
      return -1;
    }
  }

  if (_readMetadataOnly) {

    // read field variables
    
    if (_readNormalFields(true)) {
      _addErrStr(errStr);
      return -1;
    }
    
    if (_readQualifierFields(true)) {
      _addErrStr(errStr);
      return -1;
    }
    
    if (_nGatesVary) {
      // set the packing so that the number of gates varies
      // this will ensure that a call to getNGatesVary() on
      // the volume will return true
      _readVol->addToPacking(1);
      _readVol->addToPacking(2);
    }

  } else {

    // create the rays to be read in, filling out the metadata
    
    if (_createRays(path)) {
      _addErrStr(errStr);
      return -1;
    }
    
    // read the ray ngates and offset vectors for each ray
    
    if (_readRayNgatesAndOffsets()) {
      _addErrStr(errStr);
      return -1;
    }
    
    // add field variables to file rays
    
    if (_readNormalFields(false)) {
      _addErrStr(errStr);
      return -1;
    }

    if (_readQualifierFields(false)) {
      _addErrStr(errStr);
      return -1;
    }

  }

  // read in calibration variables
  
  _readCalibrationVariables();

  // close file

  _file.close();

  // add file rays to main rays

  for (size_t ii = 0; ii < _raysFromFile.size(); ii++) {

    RadxRay *ray = _raysFromFile[ii];

    // check if we should keep this ray or discard it

    bool keep = true;
    if (_readRemoveRaysAllMissing) {
      if (ray->checkDataAllMissing()) {
        keep = false;
      }
    }

    // add to main vector if we are keeping it

    if (keep) {
      _raysVol.push_back(ray);
    } else {
      delete ray;
    }

  }

  // append to read paths

  _readPaths.push_back(path);

  // clean up

  _raysToRead.clear();
  _raysFromFile.clear();
  _clearGeorefVariables();
  _clearRayVariables();
  _dTimes.clear();

  return 0;

}

//////////////////////////////////////////////////////////
// get list of paths for the volume for the specified path
// returns the volume number

int NcfRadxFile::_getVolumePaths(const string &path,
                                 vector<string> &paths)
  
{

  paths.clear();
  int volNum = -1;

  RadxPath rpath(path);
  string fileName = rpath.getFile();

  // find the volume number by searching for "_v"
  
  size_t vloc = fileName.find("_v");
  if (vloc == string::npos || vloc == 0) {
    // cannot find volume tag "_v"
    paths.push_back(path);
    return volNum;
  }

  // find trailing "_"

  size_t eloc = fileName.find("_", vloc + 2);
  if (eloc == string::npos || eloc == 0) {
    // cannot find trailing _
    paths.push_back(path);
    return volNum;
  }

  // is this a sweep file - i.e. not already a volume?
  
  size_t sloc = fileName.find("_s", vloc + 2);
  if (sloc == string::npos || sloc == 0) {
    // cannot find sweep tag "_s"
    paths.push_back(path);
    return volNum;
  }

  // set the vol str and numstr

  string volStr(fileName.substr(vloc, eloc - vloc + 1));
  string numStr(fileName.substr(vloc + 2, eloc - vloc - 2));

  // scan the volume number

  if (sscanf(numStr.c_str(), "%d", &volNum) != 1) {
    volNum = -1;
    return volNum;
  }

  // find all paths with this volume number in the same
  // directory as the specified path

  string dir = rpath.getDirectory();
  _addToPathList(dir, volStr, 0, 23, paths);
  
  RadxPath dpath(dir);
  string parentDir = dpath.getDirectory();

  // if time is close to start of day, search previous directory

  RadxTime rtime;
  if (getTimeFromPath(path, rtime)) {
    return volNum;
  }
  int rhour = rtime.getHour();

  if (rhour == 0) {
    RadxTime prevDate(rtime.utime() - RadxTime::RADX_SECS_IN_DAY);
    char prevDir[RadxPath::RADX_MAX_PATH_LEN];
    snprintf(prevDir, RadxPath::RADX_MAX_PATH_LEN, "%s%s%.4d%.2d%.2d",
             parentDir.c_str(), RadxPath::RADX_PATH_DELIM,
             prevDate.getYear(), prevDate.getMonth(), prevDate.getDay());
    _addToPathList(prevDir, volStr, 23, 23, paths);
  }

  // if time is close to end of day, search previous direectory

  if (rhour == 23) {
    RadxTime nextDate(rtime.utime() + RadxTime::RADX_SECS_IN_DAY);
    char nextDir[RadxPath::RADX_MAX_PATH_LEN];
    snprintf(nextDir, RadxPath::RADX_MAX_PATH_LEN, "%s%s%.4d%.2d%.2d",
             parentDir.c_str(), RadxPath::RADX_PATH_DELIM,
            nextDate.getYear(), nextDate.getMonth(), nextDate.getDay());
    _addToPathList(nextDir, volStr, 0, 0, paths);
  }

  // sort the path list

  sort(paths.begin(), paths.end());

  return volNum;

}

///////////////////////////////////////////////////////////
// add to the path list, given time constraints

void NcfRadxFile::_addToPathList(const string &dir,
                                 const string &volStr,
                                 int minHour, int maxHour,
                                 vector<string> &paths)
  
{

  // find all paths with this volume number
  
  DIR *dirp;
  if((dirp = opendir(dir.c_str())) == NULL) {
    return;
  }
  
  struct dirent *dp;
  for(dp = readdir(dirp); dp != NULL; dp = readdir(dirp)) {
    
    string fileName(dp->d_name);

    // exclude dir entries which cannot be valid
    if (fileName.find("cfrad.") != 0) {
      continue;
    }
    if (fileName.find("IDL") != string::npos) {
      continue;
    }
    if (fileName.size() < 20) {
      continue;
    }

    if (fileName.find(volStr) == string::npos) {
      continue;
    }

    RadxTime rtime;
    if (getTimeFromPath(fileName, rtime)) {
      continue;
    }
    int hour = rtime.getHour();
    if (hour >= minHour && hour <= maxHour) {
      string filePath = dir;
      filePath += RadxPath::RADX_PATH_DELIM;
      filePath += fileName;
      paths.push_back(filePath);
    }

  } // dp

  closedir(dirp);

}

////////////////////////////////////////////////////////////
// Load up sweep information from files
// Returns 0 on success, -1 on failure

int NcfRadxFile::_loadSweepInfo(const vector<string> &paths)
{

  // read in the sweep info

  for (size_t ii = 0; ii < paths.size(); ii++) {
    if (_appendSweepInfo(paths[ii])) {
      return -1;
    }
  }

  if (_verbose) {
    cerr << "====>> Sweeps as originally in files <<=======" << endl;
    for (size_t ii = 0; ii < _sweepsOrig.size(); ii++) {
      cerr << "sweep info path: " << _sweepsOrig[ii].path << endl;
      cerr << "  num: " << _sweepsOrig[ii].sweepNum << endl;
      cerr << "  angle: " << _sweepsOrig[ii].fixedAngle << endl;
      cerr << "  indexInFile: " << _sweepsOrig[ii].indexInFile << endl;
    }
    cerr << "==============================================" << endl;
  }
  
  // if no limits set, all sweeps are read

  if (!_readFixedAngleLimitsSet && !_readSweepNumLimitsSet) {
    _sweepsToRead = _sweepsOrig;
    return 0;
  }
  
  // find sweeps which lie within the fixedAngle limits

  _sweepsToRead.clear();
  for (size_t ii = 0; ii < _sweepsOrig.size(); ii++) {
    if (_readFixedAngleLimitsSet) {
      double angle = _sweepsOrig[ii].fixedAngle;
      if (angle > (_readMinFixedAngle - 0.01) && 
          angle < (_readMaxFixedAngle + 0.01)) {
        _sweepsToRead.push_back(_sweepsOrig[ii]);
      }
    } else if (_readSweepNumLimitsSet) {
      int sweepNum = _sweepsOrig[ii].sweepNum;
      if (sweepNum >= _readMinSweepNum &&
          sweepNum <= _readMaxSweepNum) {
        _sweepsToRead.push_back(_sweepsOrig[ii]);
      }
    }
  }

  // make sure we have at least one sweep number
  
  if (_sweepsToRead.size() == 0) {

    // strict checking?

    if (_readStrictAngleLimits) {
      _addErrStr("ERROR - NcfRadxFile::_loadSweepInfo");
      _addErrStr("  No sweeps found within limits:");
      if (_readFixedAngleLimitsSet) {
        _addErrDbl("    min fixed angle: ", _readMinFixedAngle, "%g");
        _addErrDbl("    max fixed angle: ", _readMaxFixedAngle, "%g");
      } else if (_readSweepNumLimitsSet) {
        _addErrInt("    min sweep num: ", _readMinSweepNum);
        _addErrInt("    max sweep num: ", _readMaxSweepNum);
      }
      return -1;
    }

    int bestIndex = 0;
    if (_readFixedAngleLimitsSet) {
      double minDiff = 1.0e99;
      double meanAngle = (_readMinFixedAngle + _readMaxFixedAngle) / 2.0;
      if (_readMaxFixedAngle - _readMinFixedAngle < 0) {
        meanAngle -= 180.0;
      }
      if (meanAngle < 0) {
        meanAngle += 360.0;
      }
      for (size_t ii = 0; ii < _sweepsOrig.size(); ii++) {
        double angle = _sweepsOrig[ii].fixedAngle;
        double diff = fabs(angle - meanAngle);
        if (diff < minDiff) {
          minDiff = diff;
          bestIndex = ii;
        }
      }
    } else if (_readSweepNumLimitsSet) {
      double minDiff = 1.0e99;
      double meanNum = (_readMinSweepNum + _readMaxSweepNum) / 2.0;
      for (size_t ii = 0; ii < _sweepsOrig.size(); ii++) {
        int sweepNum = _sweepsOrig[ii].sweepNum;
        double diff = fabs(sweepNum - meanNum);
        if (diff < minDiff) {
          minDiff = diff;
          bestIndex = ii;
        }
      }
    }
    _sweepsToRead.push_back(_sweepsOrig[bestIndex]);
  }

  if (_verbose) {
    cerr << "====>> Sweeps to be read <<=======" << endl;
    for (size_t ii = 0; ii < _sweepsToRead.size(); ii++) {
      cerr << "sweep info path: " << _sweepsToRead[ii].path << endl;
      cerr << "  num: " << _sweepsToRead[ii].sweepNum << endl;
      cerr << "  angle: " << _sweepsToRead[ii].fixedAngle << endl;
      cerr << "  indexInFile: " << _sweepsToRead[ii].indexInFile << endl;
    }
    cerr << "=================================" << endl;
  }

  return 0;

}

int NcfRadxFile::_appendSweepInfo(const string &path)
{

  // open file

  if (_file.openRead(path)) {
    _addErrStr("ERROR - NcfRadxFile::_appendSweepInfo");
    _addErrStr(_file.getErrStr());
    return -1;
  }

  // read dimensions
  
  if (_readDimensions()) {
    _addErrStr("ERROR - NcfRadxFile::_appendSweepInfo");
    return -1;
  }

  if (_readSweepVariables()) {
    _addErrStr("ERROR - NcfRadxFile::_appendSweepInfo");
    return -1;
  }
  
  // done with file

  _file.close();

  // add sweeps to list of file sweeps

  for (size_t ii = 0; ii < _sweepsInFile.size(); ii++) {
    RadxSweep *sweep = _sweepsInFile[ii];
    _readVol->addSweepAsInFile(sweep);
    SweepInfo info;
    info.path = path;
    info.sweepNum = sweep->getSweepNumber();
    info.fixedAngle = sweep->getFixedAngleDeg();
    info.indexInFile = ii;
    _sweepsOrig.push_back(info);
  }

  return 0;

}

/////////////////////////////////////////////////
// check if corrections are active on read

void NcfRadxFile::_checkGeorefsActiveOnRead()
{

  _georefsActive = false;

  // get latitude variable

  _latitudeVar = _file.getNc3File()->get_var(LATITUDE);
  if (_latitudeVar == NULL) {
    return;
  }

  // if the latitude has dimension of time, then latitude is a 
  // vector and georefs are active
  
  Nc3Dim *timeDim = _latitudeVar->get_dim(0);
  if (timeDim == _timeDim) {
    _georefsActive = true;
  }

}
  
/////////////////////////////////////////////////
// check if corrections are active on read

void NcfRadxFile::_checkCorrectionsActiveOnRead()
{

  _correctionsActive = false;
  if (_file.getNc3File()->get_var(AZIMUTH_CORRECTION) != NULL) {
    _correctionsActive = true;
  }

}
  
///////////////////////////////////
// read in the dimensions

int NcfRadxFile::_readDimensions()

{

  // read required dimensions

  int iret = 0;
  iret |= _file.readDim(TIME, _timeDim);
  if (iret == 0) {
    _nTimesInFile = _timeDim->size();
  }

  _nRangeInFile = 0;
  iret |= _file.readDim(RANGE, _rangeDim);
  if (iret == 0) {
    _nRangeInFile = _rangeDim->size();
  }

  _nPointsDim = _file.getNc3File()->get_dim(N_POINTS);
  if (_nPointsDim == NULL) {
    _nGatesVary = false;
    _nPoints = 0;
  } else {
    _nGatesVary = true;
    _nPoints = _nPointsDim->size();
  }

  iret |= _file.readDim(SWEEP, _sweepDim);

  if (iret) {
    _addErrStr("ERROR - NcfRadxFile::readDimensions");
    return -1;
  }

  // calibration dimension is optional

  _calDim = _file.getNc3File()->get_dim(R_CALIB);

  return 0;

}

///////////////////////////////////
// read the global attributes

int NcfRadxFile::_readGlobalAttributes()

{

  int iret = 0;
  Nc3Att *att;
  
  // check for conventions

  att = _file.getNc3File()->get_att(CONVENTIONS);
  if (att == NULL) {
    _addErrStr("ERROR - NcfRadxFile::_readGlobalAttributes");
    _addErrStr("  Cannot find conventions attribute");
    iret = -1;
  } else {
    _conventions = Nc3xFile::asString(att);
    if (_conventions.find(BaseConvention) == string::npos) {
      if (_conventions.find("CF") == string::npos &&
          _conventions.find("Radial") == string::npos) {
        _addErrStr("ERROR - NcfRadxFile::_readGlobalAttributes");
        _addErrStr("  Invalid Conventions attribute: ", _conventions);
        iret = -1;
      }
    }
    delete att;
  }

  // check for instrument name

  att = _file.getNc3File()->get_att(INSTRUMENT_NAME);
  if (att == NULL) {
    _addErrStr("ERROR - NcfRadxFile::_readGlobalAttributes");
    _addErrStr("  Cannot find instrument_name attribute");
    iret = -1;
  } else {
    _instrumentName = Nc3xFile::asString(att);
    if (_instrumentName.size() < 1) {
      _instrumentName = "unknown";
    }
    delete att;
  }

  // Loop through the global attributes, use the ones which make sense

  _origFormat = "CFRADIAL"; // default

  for (int ii = 0; ii < _file.getNc3File()->num_atts(); ii++) {
    
    Nc3Att* att = _file.getNc3File()->get_att(ii);
    
    if (att == NULL) {
      continue;
    }
    if (!strcmp(att->name(), VERSION)) {
      _version = Nc3xFile::asString(att);
    }
    if (!strcmp(att->name(), TITLE)) {
      _title = Nc3xFile::asString(att);
    }
    if (!strcmp(att->name(), SOURCE)) {
      _source = Nc3xFile::asString(att);
    }
    if (!strcmp(att->name(), HISTORY)) {
      _history = Nc3xFile::asString(att);
    }
    if (!strcmp(att->name(), INSTITUTION)) {
      _institution = Nc3xFile::asString(att);
    }
    if (!strcmp(att->name(), REFERENCES)) {
      _references = Nc3xFile::asString(att);
    }
    if (!strcmp(att->name(), COMMENT)) {
      _comment = Nc3xFile::asString(att);
    }
    if (!strcmp(att->name(), AUTHOR)) {
      _author = Nc3xFile::asString(att);
    }
    if (!strcmp(att->name(), ORIGINAL_FORMAT)) {
      _origFormat = Nc3xFile::asString(att);
    }
    if (!strcmp(att->name(), DRIVER)) {
      _driver = Nc3xFile::asString(att);
    }
    if (!strcmp(att->name(), CREATED)) {
      _created = Nc3xFile::asString(att);
    }
    if (!strcmp(att->name(), SITE_NAME)) {
      _siteName = Nc3xFile::asString(att);
    }
    if (!strcmp(att->name(), SCAN_NAME)) {
      _scanName = Nc3xFile::asString(att);
    }
    if (!strcmp(att->name(), SCAN_ID)) {
      _scanId = att->as_int(0);
    }
    
    if (!strcmp(att->name(), RAY_TIMES_INCREASE)) {
      string rayTimesIncrease = Nc3xFile::asString(att);
      if (rayTimesIncrease == "true") {
        _rayTimesIncrease = true;
      } else {
        _rayTimesIncrease = false;
      }
    }

    // Caller must delete attribute

    delete att;
    
  } // ii

  return iret;

}

///////////////////////////////////
// read the times

int NcfRadxFile::_readTimes(int pathNum)

{

  // read the time variable

  _timeVar = _file.getNc3File()->get_var(TIME);
  if (_timeVar == NULL) {
    _addErrStr("ERROR - NcfRadxFile::_readTimes");
    _addErrStr("  Cannot find time variable, name: ", TIME);
    _addErrStr(_file.getNc3Error()->get_errmsg());
    return -1;
  }
  if (_timeVar->num_dims() < 1) {
    _addErrStr("ERROR - NcfRadxFile::_readTimes");
    _addErrStr("  time variable has no dimensions");
    return -1;
  }
  Nc3Dim *timeDim = _timeVar->get_dim(0);
  if (timeDim != _timeDim) {
    _addErrStr("ERROR - NcfRadxFile::_readTimes");
    _addErrStr("  Time has incorrect dimension, name: ", timeDim->name());
    return -1;
  }

  // get units attribute
  
  Nc3Att* unitsAtt = _timeVar->get_att(UNITS);
  if (unitsAtt == NULL) {
    _addErrStr("ERROR - NcfRadxFile::_readTimes");
    _addErrStr("  Time has no units");
    return -1;
  }
  string units = Nc3xFile::asString(unitsAtt);
  delete unitsAtt;

#ifdef NOTNOW

  // check if this is a time variable, using udunits
  
  ut_unit *udUnit = ut_parse(_udunits.getSystem(), units.c_str(), UT_ASCII);
  if (udUnit == NULL) {
    _addErrStr("ERROR - NcfRadxFile::_readTimes");
    _addErrStr("  Cannot parse time units: ", units);
    _addErrInt("  udunits status: ", ut_get_status());
    return -1;
  }
    
  if (ut_are_convertible(udUnit, _udunits.getEpoch()) == 0) {
    // not a time variable
    _addErrStr("ERROR - NcfRadxFile::_readTimes");
    _addErrStr("  Time does not have convertible units: ", units);
    _addErrInt("  udunits status: ", ut_get_status());
    ut_free(udUnit);
    return -1;
  }
  
  // get ref time as unix time
  
  cv_converter *conv = ut_get_converter(udUnit, _udunits.getEpoch());
  double refTimeDouble = cv_convert_double(conv, 0);
  _refTimeSecsFile = (time_t) refTimeDouble;

#endif

  // parse the time units reference time

  RadxTime stime(units);
  if (stime.utime() == RadxTime::NEVER) {
    // units not good, try startTimeStr
    if (_startTimeStr.size() > 0) {
      stime.set(_startTimeStr);
    }
  }
  _refTimeSecsFile = stime.utime();
  
  // set the time array
  
  RadxArray<double> dtimes_;
  double *dtimes = dtimes_.alloc(_nTimesInFile);
  if (_timeVar->get(dtimes, _nTimesInFile) == 0) {
    _addErrStr("ERROR - NcfRadxFile::_readTimes");
    _addErrStr("  Cannot read times variable");
    return -1;
  }
  _dTimes.clear();
  for (size_t ii = 0; ii < _nTimesInFile; ii++) {
    _dTimes.push_back(dtimes[ii]);
  }

  double startTime = _dTimes[0];
  double endTime = _dTimes[_dTimes.size()-1];
  time_t startTimeSecs = _refTimeSecsFile + (int) startTime;
  time_t endTimeSecs = _refTimeSecsFile + (int) endTime;
  double startNanoSecs = (startTime - (int) startTime) * 1.0e9;
  double endNanoSecs = (endTime - (int) endTime) * 1.0e9;

  _readVol->setStartTime(startTimeSecs, startNanoSecs);
  _readVol->setEndTime(endTimeSecs, endNanoSecs);

  return 0;

}

///////////////////////////////////
// read the range variable

int NcfRadxFile::_readRangeVariable()

{

  _rangeVar = _file.getNc3File()->get_var(RANGE);
  if (_rangeVar == NULL || _rangeVar->num_vals() < 1) {
    _addErrStr("ERROR - NcfRadxFile::_readRangeVariable");
    _addErrStr("  Cannot read range");
    _addErrStr(_file.getNc3Error()->get_errmsg());
    return -1;
  }

  if (_rangeVar->num_vals() <= (int) _rangeKm.size()) {
    // use data from previously-read sweep file
    return 0;
  }

  _rangeKm.clear();
  _nRangeInFile = _rangeDim->size();

  if (_rangeVar->num_dims() == 1) {

    // 1-dimensional - range dim only
    // for gate geom that does not vary by ray

    Nc3Dim *rangeDim = _rangeVar->get_dim(0);
    if (rangeDim != _rangeDim) {
      _addErrStr("ERROR - NcfRadxFile::_readRangeVariable");
      _addErrStr("  Range has incorrect dimension, name: ", rangeDim->name());
      return -1;
    }

    double *rangeMeters = new double[_nRangeInFile];
    if (_rangeVar->get(rangeMeters, _nRangeInFile)) {
      double *rr = rangeMeters;
      for (size_t ii = 0; ii < _nRangeInFile; ii++, rr++) {
        _rangeKm.push_back(*rr / 1000.0);
      }
    }
    delete[] rangeMeters;

  } else {

    // 2-dimensional - (time dim x range dim)
    // for gate geom that does vary by ray
    
    // check that we have the correct dimensions
    Nc3Dim* timeDim = _rangeVar->get_dim(0);
    Nc3Dim* rangeDim = _rangeVar->get_dim(1);
    if (timeDim != _timeDim || rangeDim != _rangeDim) {
      _addErrStr("ERROR - NcfRadxFile::_readRangeVariable");
      _addErrStr("  Range has incorrect dimensions");
      _addErrStr("  dim0, name: ", timeDim->name());
      _addErrStr("  dim1, name: ", rangeDim->name());
      return -1;
    }

    double *rangeMeters = new double[_nTimesInFile * _nRangeInFile];
    if (_rangeVar->get(rangeMeters, _nTimesInFile, _nRangeInFile)) {
      double *rr = rangeMeters;
      for (size_t ii = 0; ii < _nRangeInFile; ii++, rr++) {
        _rangeKm.push_back(*rr / 1000.0);
      }
    }
    delete[] rangeMeters;

  }
  
  // set the geometry from the range vector

  if (_remap.computeRangeLookup(_rangeKm)) {
    return -1;
  }
  _gateSpacingIsConstant = _remap.getGateSpacingIsConstant();
  _geom.setRangeGeom(_remap.getStartRangeKm(), _remap.getGateSpacingKm());

  // get attributes and check for geometry

  double startRangeKm = Radx::missingMetaDouble;
  double gateSpacingKm = Radx::missingMetaDouble;

  for (int ii = 0; ii < _rangeVar->num_atts(); ii++) {
    
    Nc3Att* att = _rangeVar->get_att(ii);
    
    if (att == NULL) {
      continue;
    }
    
    if (!strcmp(att->name(), SPACING_IS_CONSTANT)) {
      string spacingIsConstant = Nc3xFile::asString(att);
      if (spacingIsConstant == "true") {
        _gateSpacingIsConstant = true;
      } else {
        _gateSpacingIsConstant = false;
      }
    }

    if (!strcmp(att->name(), METERS_TO_CENTER_OF_FIRST_GATE)) {
      if (att->type() == nc3Float || att->type() == nc3Double) {
        startRangeKm = att->as_double(0) / 1000.0;
      }
    }

    if (!strcmp(att->name(), METERS_BETWEEN_GATES)) {
      if (att->type() == nc3Float || att->type() == nc3Double) {
        gateSpacingKm = att->as_double(0) / 1000.0;
      }
    }
    
    // Caller must delete attribute

    delete att;
    
  } // ii

  if (startRangeKm != Radx::missingMetaDouble &&
      gateSpacingKm != Radx::missingMetaDouble) {
    _geom.setRangeGeom(startRangeKm, gateSpacingKm);
  }

  return 0;

}

///////////////////////////////////
// read the scalar variables

int NcfRadxFile::_readScalarVariables()

{
  
  int iret = 0;

  iret |= _file.readIntVar(_volumeNumberVar, VOLUME_NUMBER, 
                           _volumeNumber, Radx::missingMetaInt);

  string pstring;

  if (_file.readStringVar(_startTimeVar, START_TIME, pstring) == 0) {
    _startTimeStr = pstring;
  } else if (_file.readStringVar(_startTimeVar, TIME_COVERAGE_START, pstring) == 0) {
    _startTimeStr = pstring;
  }

  if (_file.readStringVar(_endTimeVar, END_TIME, pstring) == 0) {
    _endTimeStr = pstring;
  } else if (_file.readStringVar(_endTimeVar, TIME_COVERAGE_END, pstring) == 0) {
    _endTimeStr = pstring;
  }

  _instrumentType = Radx::INSTRUMENT_TYPE_RADAR;
  if (_file.readStringVar(_instrumentTypeVar, INSTRUMENT_TYPE, pstring) == 0) {
    _instrumentType = Radx::instrumentTypeFromStr(pstring);
  }

  if (_file.readStringVar(_platformTypeVar, PLATFORM_TYPE, pstring) == 0) {
    _platformType = Radx::platformTypeFromStr(pstring);
  }

  if (_file.readStringVar(_primaryAxisVar, PRIMARY_AXIS, pstring) == 0) {
    _primaryAxis = Radx::primaryAxisFromStr(pstring);
  }

  if (_file.getNc3File()->get_var(STATUS_XML) != NULL) {
    if (_file.readStringVar(_statusXmlVar, STATUS_XML, pstring) == 0) {
      _statusXml = pstring;
    }
  }

  if (_instrumentType == Radx::INSTRUMENT_TYPE_RADAR) {

    _file.readDoubleVar(_radarAntennaGainHVar,
                        RADAR_ANTENNA_GAIN_H, _radarAntennaGainDbH, false);
    _file.readDoubleVar(_radarAntennaGainVVar,
                        RADAR_ANTENNA_GAIN_V, _radarAntennaGainDbV, false);
    _file.readDoubleVar(_radarBeamWidthHVar,
                        RADAR_BEAM_WIDTH_H, _radarBeamWidthDegH, false);
    _file.readDoubleVar(_radarBeamWidthVVar,
                        RADAR_BEAM_WIDTH_V, _radarBeamWidthDegV, false);
    _file.readDoubleVar(_radarRxBandwidthVar,
                        RADAR_RX_BANDWIDTH, _radarRxBandwidthHz, false);
  } else {

    _file.readDoubleVar(_lidarConstantVar, 
                        LIDAR_CONSTANT, _lidarConstant, false);
    _file.readDoubleVar(_lidarPulseEnergyJVar, 
                        LIDAR_PULSE_ENERGY, _lidarPulseEnergyJ, false);
    _file.readDoubleVar(_lidarPeakPowerWVar, 
                        LIDAR_PEAK_POWER, _lidarPeakPowerW, false);
    _file.readDoubleVar(_lidarApertureDiamCmVar, 
                        LIDAR_APERTURE_DIAMETER,
                        _lidarApertureDiamCm, false);
    _file.readDoubleVar(_lidarApertureEfficiencyVar, 
                        LIDAR_APERTURE_EFFICIENCY,
                        _lidarApertureEfficiency, false);
    _file.readDoubleVar(_lidarFieldOfViewMradVar, 
                        LIDAR_FIELD_OF_VIEW,
                        _lidarFieldOfViewMrad, false);
    _file.readDoubleVar(_lidarBeamDivergenceMradVar, 
                        LIDAR_BEAM_DIVERGENCE,
                        _lidarBeamDivergenceMrad, false);
    
  }

  if (iret) {
    _addErrStr("ERROR - NcfRadxFile::_readScalarVariables");
    return -1;
  } else {
    return 0;
  }

}

///////////////////////////////////
// read the correction variables

int NcfRadxFile::_readCorrectionVariables()

{
  
  _cfactors.clear();
  double val;

  if (_file.readDoubleVar(_azimuthCorrVar, 
                          AZIMUTH_CORRECTION, val, 0) == 0) {
    _cfactors.setAzimuthCorr(val);
  }
  
  if (_file.readDoubleVar(_elevationCorrVar,
                          ELEVATION_CORRECTION, val, 0) == 0) {
    _cfactors.setElevationCorr(val);
  }

  if (_file.readDoubleVar(_rangeCorrVar,
                          RANGE_CORRECTION, val, 0) == 0) {
    _cfactors.setRangeCorr(val);
  }

  if (_file.readDoubleVar(_longitudeCorrVar,
                          LONGITUDE_CORRECTION, val, 0) == 0) {
    _cfactors.setLongitudeCorr(val);
  }

  if (_file.readDoubleVar(_latitudeCorrVar,
                          LATITUDE_CORRECTION, val, 0) == 0) {
    _cfactors.setLatitudeCorr(val);
  }

  if (_file.readDoubleVar(_pressureAltCorrVar,
                          PRESSURE_ALTITUDE_CORRECTION, val, 0) == 0) {
    _cfactors.setPressureAltCorr(val);
  }

  if (_file.readDoubleVar(_altitudeCorrVar,
                          ALTITUDE_CORRECTION, val, 0) == 0) {
    _cfactors.setAltitudeCorr(val);
  }

  if (_file.readDoubleVar(_ewVelCorrVar, 
                          EASTWARD_VELOCITY_CORRECTION, val, 0) == 0) {
    _cfactors.setEwVelCorr(val);
  }

  if (_file.readDoubleVar(_nsVelCorrVar, 
                          NORTHWARD_VELOCITY_CORRECTION, val, 0) == 0) {
    _cfactors.setNsVelCorr(val);
  }

  if (_file.readDoubleVar(_vertVelCorrVar,
                          VERTICAL_VELOCITY_CORRECTION, val, 0) == 0) {
    _cfactors.setVertVelCorr(val);
  }

  if (_file.readDoubleVar(_headingCorrVar, 
                          HEADING_CORRECTION, val, 0) == 0) {
    _cfactors.setHeadingCorr(val);
  }

  if (_file.readDoubleVar(_rollCorrVar, 
                          ROLL_CORRECTION, val, 0) == 0) {
    _cfactors.setRollCorr(val);
  }
  
  if (_file.readDoubleVar(_pitchCorrVar, PITCH_CORRECTION, val, 0) == 0) {
    _cfactors.setPitchCorr(val);
  }

  if (_file.readDoubleVar(_driftCorrVar, DRIFT_CORRECTION, val, 0) == 0) {
    _cfactors.setDriftCorr(val);
  }

  if (_file.readDoubleVar(_rotationCorrVar, ROTATION_CORRECTION, val, 0) == 0) {
    _cfactors.setRotationCorr(val);
  }

  if (_file.readDoubleVar(_tiltCorrVar, TILT_CORRECTION, val, 0) == 0) {
    _cfactors.setTiltCorr(val);
  }

  return 0;
  
}

////////////////////////////////////////////////////
// read the position variables
// read variables for latitude, longitude, altitude

void NcfRadxFile::_readPositionVariables()

{

  _latitudeVar = _file.getNc3File()->get_var(LATITUDE);
  if (_latitudeVar && _latitudeVar->num_vals() > 0) {
    if (_latitudeVar->type() != nc3Double) {
      cerr << "WARNING - NcfRadxFile::_readPositionVariables" << endl;
      cerr << " latitude should be type double" << endl;
    }
    for (int ii = 0; ii < _latitudeVar->num_vals(); ii++) {
      _latitude.push_back(_latitudeVar->as_double(ii));
    }
  } else {
    cerr << "WARNING - NcfRadxFile::_readPositionVariables" << endl;
    cerr << "  No latitude variable, setting latitude to 0" << endl;
    _latitude.push_back(0.0);
  }

  _longitudeVar = _file.getNc3File()->get_var(LONGITUDE);
  if (_longitudeVar && _longitudeVar->num_vals() > 0) {
    if (_longitudeVar->type() != nc3Double) {
      cerr << "WARNING - NcfRadxFile::_readPositionVariables" << endl;
      cerr << " longitude should be type double" << endl;
    }
    for (int ii = 0; ii < _longitudeVar->num_vals(); ii++) {
      _longitude.push_back(_longitudeVar->as_double(ii));
    }
  } else {
    cerr << "WARNING - NcfRadxFile::_readPositionVariables" << endl;
    cerr << "  No longitude variable, setting longitude to 0" << endl;
    _longitude.push_back(0.0);
  }

  _altitudeVar = _file.getNc3File()->get_var(ALTITUDE);
  if (_altitudeVar && _altitudeVar->num_vals() > 0) {
    if (_altitudeVar->type() != nc3Double) {
      cerr << "WARNING - NcfRadxFile::_readPositionVariables" << endl;
      cerr << " altitude should be type double" << endl;
    }
    for (int ii = 0; ii < _altitudeVar->num_vals(); ii++) {
      _altitude.push_back(_altitudeVar->as_double(ii));
    }
  } else {
    cerr << "WARNING - NcfRadxFile::_readPositionVariables" << endl;
    cerr << "  No altitude variable, setting altitude to 0" << endl;
    _altitude.push_back(0.0);
  }

  _altitudeAglVar = _file.getNc3File()->get_var(ALTITUDE_AGL);
  if (_altitudeAglVar && _altitudeAglVar->num_vals() > 0) {
    for (int ii = 0; ii < _altitudeAglVar->num_vals(); ii++) {
      _altitudeAgl.push_back(_altitudeAglVar->as_double(ii));
    }
  } else {
    _altitudeAgl.push_back(0.0);
  }

}

///////////////////////////////////
// read the sweep meta-data

int NcfRadxFile::_readSweepVariables()

{

  // create vector for the sweeps

  size_t nSweepsInFile = _sweepDim->size();

  // initialize
  
  vector<int> sweepNums, startRayIndexes, endRayIndexes;
  vector<double> fixedAngles, targetScanRates, rayAngleRes, intermedFreqHz;
  vector<string> sweepModes, polModes, prtModes, followModes, raysAreIndexed;

  int iret = 0;

  // sweep numbers
  
  _readSweepVar(_sweepNumberVar, SWEEP_NUMBER, sweepNums);
  if (sweepNums.size() < nSweepsInFile) {
    _addErrStr("ERROR - _readSweepVariables - sweepNums size incorrect.");
    _addErrInt("  sweepNums.size(): ", (int) sweepNums.size());
    _addErrInt("  nSweepsInFile: ", (int) nSweepsInFile);
    iret = -1;
  }

  // sweep ray indices
  
  if (_getSweepVar(SWEEP_START_RAY_INDEX, true) == NULL) {
    cerr << "WARNING - NcfRadxFile::_readSweepVariables" << endl;
    cerr << "  var: " << SWEEP_START_RAY_INDEX << " does not exist" << endl;
    cerr << "  trying to determine start indexes from angle list" << endl;
    for (size_t ii = 0; ii < nSweepsInFile; ii++) {
      startRayIndexes.push_back(0);
    }
  } else {
    _readSweepVar(_sweepStartRayIndexVar, SWEEP_START_RAY_INDEX, startRayIndexes);
    if (startRayIndexes.size() < nSweepsInFile) {
      _addErrStr("ERROR - _readSweepVariables - startRayIndex size incorrect.");
      _addErrInt("  startRayIndexes.size(): ", (int) startRayIndexes.size());
      _addErrInt("  nSweepsInFile: ", (int) nSweepsInFile);
      iret = -1;
    }
  }

  if (_getSweepVar(SWEEP_END_RAY_INDEX, true) == NULL) {
    cerr << "WARNING - NcfRadxFile::_readSweepVariables" << endl;
    cerr << "  var: " << SWEEP_END_RAY_INDEX << " does not exist" << endl;
    cerr << "  trying to determine end indexes from angle list" << endl;
    for (size_t ii = 0; ii < nSweepsInFile; ii++) {
      endRayIndexes.push_back(0);
    }
  } else {
    _readSweepVar(_sweepEndRayIndexVar, SWEEP_END_RAY_INDEX, endRayIndexes);
    if (endRayIndexes.size() < nSweepsInFile) {
      _addErrStr("ERROR - _readSweepVariables - endRayIndex size incorrect.");
      _addErrInt("  endRayIndexes.size(): ", (int) endRayIndexes.size());
      _addErrInt("  nSweepsInFile: ", (int) nSweepsInFile);
      iret = -1;
    }
  }

  for (size_t ii = 0; ii < nSweepsInFile; ii++) {
    int startIndex = startRayIndexes[ii];
    int endIndex = endRayIndexes[ii];
    if (startIndex < 0) {
      _addErrInt("ERROR - _readSweepVariables - sweep_start_ray_index negative: ", startIndex);
      _addErrStr("  This should be >= 0");
      iret = -1;
    }  
    if (endIndex < 0) {
      _addErrInt("ERROR - _readSweepVariables - sweep_end_ray_index negative: ", endIndex);
      _addErrStr("  This should be >= 0");
      iret = -1;
    }  
    if (startIndex > endIndex) {
      _addErrStr("ERROR - _readSweepVariables - sweep_start_ray_index > sweep_end_ray_index");
      _addErrStr("  The start index should always be <= end index");
      _addErrInt("  sweep_start_ray_index: ", startIndex);
      _addErrInt("  sweep_end_ray_index: ", endIndex);
      iret = -1;
    }
    if (startIndex >= (int) _nTimesInFile) {
      cerr << "WARNING: sweep start index exceeds nTimes in file" << endl;
      cerr << "  sweep index: " << ii << endl;
      cerr << "  sweep_start_ray_index: " << startIndex << endl;
      cerr << "  n_times: " << _nTimesInFile << endl;
      cerr << "  setting start index to: " << _nTimesInFile - 1 << endl;
      startRayIndexes[ii] = _nTimesInFile - 1;
    }
    if (endIndex >= (int) _nTimesInFile) {
      cerr << "WARNING: sweep end index exceeds nTimes in file" << endl;
      cerr << "  sweep index: " << ii << endl;
      cerr << "  sweep_end_ray_index: " << endIndex << endl;
      cerr << "  n_times: " << _nTimesInFile << endl;
      cerr << "  setting end index to: " << _nTimesInFile - 1 << endl;
      endRayIndexes[ii] = _nTimesInFile - 1;
    }
  }

  // fixed angle
  
  _sweepFixedAngleVar = NULL;
  _readSweepVar(_sweepFixedAngleVar, FIXED_ANGLE, fixedAngles, false);
  if (!_sweepFixedAngleVar) {
    // try old string
    _readSweepVar(_sweepFixedAngleVar, "sweep_fixed_angle", fixedAngles, false);
  }
  if (!_sweepFixedAngleVar) {
    _fixedAnglesFound = false;
  } else {
    _fixedAnglesFound = true;
  }

  _readSweepVar(_targetScanRateVar, TARGET_SCAN_RATE, targetScanRates, false);

  _readSweepVar(_sweepModeVar, SWEEP_MODE, sweepModes);
  if (sweepModes.size() < nSweepsInFile) {
    _addErrStr("ERROR - _readSweepVariables - sweepMode size incorrect.");
    _addErrInt("  sweepModes.size(): ", (int) sweepModes.size());
    _addErrInt("  nSweepsInFile: ", (int) nSweepsInFile);
    iret = -1;
  }

  _readSweepVar(_polModeVar, POLARIZATION_MODE, polModes, false);
  _readSweepVar(_prtModeVar, PRT_MODE, prtModes, false);
  _readSweepVar(_sweepFollowModeVar, FOLLOW_MODE, followModes, false);
  
  _readSweepVar(_raysAreIndexedVar, RAYS_ARE_INDEXED, raysAreIndexed, false);
  _readSweepVar(_rayAngleResVar, RAY_ANGLE_RES, rayAngleRes, false);
  _readSweepVar(_intermedFreqHzVar, INTERMED_FREQ_HZ, intermedFreqHz, false);

  if (iret) {
    _addErrStr("ERROR - NcfRadxFile::_readSweepVariables");
    return -1;
  }
  
  _sweepsInFile.clear();
  for (size_t ii = 0; ii < nSweepsInFile; ii++) {

    RadxSweep *sweep = new RadxSweep;
    sweep->setVolumeNumber(_volumeNumber);

    if (sweepNums.size() > ii) {
      sweep->setSweepNumber(sweepNums[ii]);
    }
    if (startRayIndexes.size() > ii) {
      sweep->setStartRayIndex(startRayIndexes[ii]);
    }
    if (endRayIndexes.size() > ii) {
      sweep->setEndRayIndex(endRayIndexes[ii]);
    }
    if (fixedAngles.size() > ii) {
      sweep->setFixedAngleDeg(fixedAngles[ii]);
    }
    if (targetScanRates.size() > ii) {
      sweep->setTargetScanRateDegPerSec(targetScanRates[ii]);
    }
    if (sweepModes.size() > ii) {
      sweep->setSweepMode(Radx::sweepModeFromStr(sweepModes[ii]));
    }
    if (polModes.size() > ii) {
      sweep->setPolarizationMode(Radx::polarizationModeFromStr(polModes[ii]));
    }
    if (prtModes.size() > ii) {
      sweep->setPrtMode(Radx::prtModeFromStr(prtModes[ii]));
    }
    if (followModes.size() > ii) {
      sweep->setFollowMode(Radx::followModeFromStr(followModes[ii]));
    }

    if (raysAreIndexed.size() > ii) {
      if (raysAreIndexed[ii] == "true") {
        sweep->setRaysAreIndexed(true);
      } else {
        sweep->setRaysAreIndexed(false);
      }
    }

    if (rayAngleRes.size() > ii) {
      sweep->setAngleResDeg(rayAngleRes[ii]);
    }

    if (intermedFreqHz.size() > ii) {
      sweep->setIntermedFreqHz(intermedFreqHz[ii]);
    }

    _sweepsInFile.push_back(sweep);
    _sweeps.push_back(sweep);

  } // ii

  return 0;

}

///////////////////////////////////
// clear the georeference vectors

void NcfRadxFile::_clearGeorefVariables()

{

  _geoTime.clear();
  _geoLatitude.clear();
  _geoUnitNum.clear();
  _geoUnitId.clear();
  _geoLongitude.clear();
  _geoAltitudeMsl.clear();
  _geoAltitudeAgl.clear();
  _geoEwVelocity.clear();
  _geoNsVelocity.clear();
  _geoVertVelocity.clear();
  _geoHeading.clear();
  _geoRoll.clear();
  _geoPitch.clear();
  _geoDrift.clear();
  _geoRotation.clear();
  _geoTilt.clear();
  _geoEwWind.clear();
  _geoNsWind.clear();
  _geoVertWind.clear();
  _geoHeadingRate.clear();
  _geoPitchRate.clear();
  _geoDriveAngle1.clear();
  _geoDriveAngle2.clear();
  _geoTrackRelRot.clear();
  _geoTrackRelTilt.clear();
  _geoTrackRelAz.clear();
  _geoTrackRelEl.clear();

}

///////////////////////////////////
// read the georeference meta-data

int NcfRadxFile::_readGeorefVariables()

{

  _clearGeorefVariables();
  int iret = 0;

  // georef time

  _readRayVar(_georefTimeVar, GEOREF_TIME, _geoTime, false);
  if (_geoTime.size() < _raysFromFile.size()) {
    // iret = -1;
  }

  _readRayVar(_latitudeVar, LATITUDE, _geoLatitude);
  if (_geoLatitude.size() < _raysFromFile.size()) {
    iret = -1;
  }

  _readRayVar(_longitudeVar, LONGITUDE, _geoLongitude);
  if (_geoLongitude.size() < _raysFromFile.size()) {
    iret = -1;
  }

  _readRayVar(_altitudeVar, ALTITUDE, _geoAltitudeMsl); // meters
  if (_geoAltitudeMsl.size() < _raysFromFile.size()) {
    iret = -1;
  }

  _readRayVar(_altitudeAglVar, ALTITUDE_AGL, _geoAltitudeAgl, false); // meters

  _readRayVar(GEOREF_UNIT_NUM, _geoUnitNum, false);
  _readRayVar(GEOREF_UNIT_ID, _geoUnitId, false);

  _readRayVar(EASTWARD_VELOCITY, _geoEwVelocity, false);
  _readRayVar(NORTHWARD_VELOCITY, _geoNsVelocity, false);
  _readRayVar(VERTICAL_VELOCITY, _geoVertVelocity, false);

  _readRayVar(HEADING, _geoHeading, false);
  _readRayVar(ROLL, _geoRoll, false);
  _readRayVar(PITCH, _geoPitch, false);

  _readRayVar(DRIFT, _geoDrift, false);
  _readRayVar(ROTATION, _geoRotation, false);
  _readRayVar(TILT, _geoTilt, false);

  _readRayVar(EASTWARD_WIND, _geoEwWind, false);
  _readRayVar(NORTHWARD_WIND, _geoNsWind, false);
  _readRayVar(VERTICAL_WIND, _geoVertWind, false);

  _readRayVar(HEADING_CHANGE_RATE, _geoHeadingRate, false);
  _readRayVar(PITCH_CHANGE_RATE, _geoPitchRate, false);
  _readRayVar(DRIVE_ANGLE_1, _geoDriveAngle1, false);
  _readRayVar(DRIVE_ANGLE_2, _geoDriveAngle2, false);

  _readRayVar(TRACK_REL_ROT, _geoTrackRelRot, false);
  _readRayVar(TRACK_REL_TILT, _geoTrackRelTilt, false);
  _readRayVar(TRACK_REL_AZ, _geoTrackRelAz, false);
  _readRayVar(TRACK_REL_EL, _geoTrackRelEl, false);

  if (iret) {
    _addErrStr("ERROR - NcfRadxFile::_readGeorefVariables");
    return -1;
  }

  return 0;

}

///////////////////////////////////
// clear the ray variables

void NcfRadxFile::_clearRayVariables()

{

  _rayAzimuths.clear();
  _rayElevations.clear();
  _rayPulseWidths.clear();
  _rayPrts.clear();
  _rayPrtRatios.clear();
  _rayNyquists.clear();
  _rayUnambigRanges.clear();
  _rayAntennaTransitions.clear();
  _rayGeorefsApplied.clear();
  _rayNSamples.clear();
  _rayCalNum.clear();
  _rayXmitPowerH.clear();
  _rayXmitPowerV.clear();
  _rayScanRate.clear();
  _rayEstNoiseDbmHc.clear();
  _rayEstNoiseDbmVc.clear();
  _rayEstNoiseDbmHx.clear();
  _rayEstNoiseDbmVx.clear();

}

///////////////////////////////////
// read in ray variables

int NcfRadxFile::_readRayVariables()

{

  _clearRayVariables();
  int iret = 0;

  // read azimuth and elevation
  // for HSRL, look for telescope_roll_angle_offset variable
  
  Nc3Var *rollAngleOffsetVar = _getRayVar(TELESCOPE_ROLL_ANGLE_OFFSET, false);
  if (rollAngleOffsetVar) {
    // is HSRL
    if (_readRayVar(_elevationVar, TELESCOPE_ROLL_ANGLE_OFFSET,
                    _rayElevations, true) == 0) {
      for (size_t ii = 0; ii < _rayElevations.size(); ii++) {
        _rayElevations[ii] *= -1.0;
      }
      for (size_t ii = 0; ii < _rayAzimuths.size(); ii++) {
        _rayAzimuths[ii] = 0.0;
      }
    } else {
      _addErrStr("ERROR - reading HSRL CfRadial file");
      _addErrStr("        telescope_roll_angle_offset required");
      iret = -1;
    }
  } else {
    // not HSRL
    clearErrStr();
    _readRayVar(_elevationVar, ELEVATION, _rayElevations);
    if (_rayElevations.size() < _raysFromFile.size()) {
      _addErrStr("ERROR - elevation variable required");
      iret = -1;
    }
    _readRayVar(_azimuthVar, AZIMUTH, _rayAzimuths);
    if (_rayAzimuths.size() < _raysFromFile.size()) {
      _addErrStr("ERROR - azimuth variable required");
      iret = -1;
    }
  }

  _readRayVar(_pulseWidthVar, PULSE_WIDTH, _rayPulseWidths, false);
  _readRayVar(_prtVar, PRT, _rayPrts, false);
  _readRayVar(_prtRatioVar, PRT_RATIO, _rayPrtRatios, false);
  _readRayVar(_nyquistVar, NYQUIST_VELOCITY, _rayNyquists, false);
  _readRayVar(_unambigRangeVar, UNAMBIGUOUS_RANGE, _rayUnambigRanges, false);
  _readRayVar(_antennaTransitionVar, ANTENNA_TRANSITION, 
              _rayAntennaTransitions, false);
  _readRayVar(_georefsAppliedVar, GEOREFS_APPLIED,
              _rayGeorefsApplied, false);
  _readRayVar(_nSamplesVar, N_SAMPLES, _rayNSamples, false);
  _readRayVar(_calIndexVar, R_CALIB_INDEX, _rayCalNum, false);
  _readRayVar(_xmitPowerHVar, RADAR_MEASURED_TRANSMIT_POWER_H, 
              _rayXmitPowerH, false);
  _readRayVar(_xmitPowerVVar, RADAR_MEASURED_TRANSMIT_POWER_V, 
              _rayXmitPowerV, false);
  _readRayVar(_scanRateVar, SCAN_RATE, _rayScanRate, false);
  _readRayVar(_estNoiseDbmHcVar, RADAR_ESTIMATED_NOISE_DBM_HC,
              _rayEstNoiseDbmHc, false);
  _readRayVar(_estNoiseDbmVcVar, RADAR_ESTIMATED_NOISE_DBM_VC,
              _rayEstNoiseDbmVc, false);
  _readRayVar(_estNoiseDbmHxVar, RADAR_ESTIMATED_NOISE_DBM_HX,
              _rayEstNoiseDbmHx, false);
  _readRayVar(_estNoiseDbmVxVar, RADAR_ESTIMATED_NOISE_DBM_VX,
              _rayEstNoiseDbmVx, false);
  
  if (iret) {
    _addErrStr("ERROR - NcfRadxFile::_readRayVariables");
    return -1;
  }

  return 0;

}

///////////////////////////////////
// check sweep indices
// try to fix problems with sweep indices

int NcfRadxFile::_checkSweepIndices()

{

  // check for bad indices
  
  set<int> startIndices, endIndices;
  bool indicesAreBad = false;
  int nRaysInSweeps = 0;
  for (size_t isweep = 0; isweep < _sweepsInFile.size(); isweep++) {

    RadxSweep *sweep = _sweepsInFile[isweep];

    if (startIndices.find(sweep->getStartRayIndex()) != startIndices.end()) {
      indicesAreBad = true;
      // break;
    }
    startIndices.insert(sweep->getStartRayIndex());

    if (endIndices.find(sweep->getEndRayIndex()) != endIndices.end()) {
      indicesAreBad = true;
      // break;
    }
    endIndices.insert(sweep->getEndRayIndex());

    int nRaysInSweep = (int) sweep->getEndRayIndex() - (int) sweep->getStartRayIndex() + 1;
    if (nRaysInSweep < 1) {
      indicesAreBad = true;
      // break;
    }
    nRaysInSweeps += nRaysInSweep;
    
  } // isweep

  int nRaysInFile = _rayAzimuths.size();
  if (!indicesAreBad) {
    if (nRaysInSweeps < nRaysInFile / 2) {
      indicesAreBad = true;
    }
  }

  if (!indicesAreBad) {
    // all good
    return 0;
  }

  if (_debug) {
    cerr << "WARNING - NcfRadxFile::_checkSweepIndices()" << endl;
    cerr << "Bad sweep indices found" << endl;
    cerr << "Trying to fix them from the sweep fixed angles" << endl;
    cerr << "Path: " << _pathInUse << endl;
  }

  // is this an RHI?

  RadxSweep *sweepFirst = _sweepsInFile[0];
  bool isRhi = false;
  if (sweepFirst->getSweepMode() == Radx::SWEEP_MODE_RHI  ||
      sweepFirst->getSweepMode() == Radx::SWEEP_MODE_ELEVATION_SURVEILLANCE ||
      sweepFirst->getSweepMode() == Radx::SWEEP_MODE_SUNSCAN_RHI ||
      sweepFirst->getSweepMode() == Radx::SWEEP_MODE_APAR_FORE_DOPPLER ||
      sweepFirst->getSweepMode() == Radx::SWEEP_MODE_APAR_AFT_DOPPLER ||
      sweepFirst->getSweepMode() == Radx::SWEEP_MODE_APAR_DUALPOL_RHI) {
    isRhi = true;
  }

  // try to set limits by comparing ray angles to fixed angles

  int currentIndex = 0;
  int maxIndex = nRaysInFile - 1;
  for (int isweep = 0; isweep < (int) _sweepsInFile.size() - 1; isweep++) {

    RadxSweep *sweepThis = _sweepsInFile[isweep];
    RadxSweep *sweepNext = _sweepsInFile[isweep + 1];

    double fixedAngleThis = sweepThis->getFixedAngleDeg();
    double fixedAngleNext = sweepNext->getFixedAngleDeg();

    int startIndex = currentIndex;
    int endIndex = startIndex;

    for (int iray = startIndex; iray < nRaysInFile; iray++) {

      double angle = _rayElevations[iray];
      if (isRhi) {
        angle = _rayAzimuths[iray];
      }

      double angleDiffThis = fabs(angle - fixedAngleThis);
      double angleDiffNext = fabs(angle - fixedAngleNext);

      endIndex = iray;
      currentIndex = iray + 1;
      
      if (angleDiffNext < angleDiffThis) {
        // change in sweep angle
        break;
      }
      
    } // iray

    sweepThis->setStartRayIndex(startIndex);
    sweepThis->setEndRayIndex(endIndex);
    
  } // isweep

  RadxSweep *sweepLast = _sweepsInFile[_sweepsInFile.size() - 1];
  sweepLast->setStartRayIndex(currentIndex);
  sweepLast->setEndRayIndex(maxIndex);

  if (currentIndex <= maxIndex) {
    if (_debug) {
      cerr << "SUCCESS - sweep indices fixed" << endl;
    }
    return 0;
  }

  _addErrStr("WARNING - NcfRadxFile::_checkSweepIndices, indices are invalid");
  _addErrInt("  nRaysInFile: ", nRaysInFile);
  _addErrInt("  nRaysInSweeps: ", nRaysInSweeps);
  
  return -1;
  
}

///////////////////////////////////
// create the rays to be read in
// and set meta data

int NcfRadxFile::_createRays(const string &path)

{

  // read in the ray gate geometry
  // or if not available, use global geometry
  
  _readRayGateGeom();

  // compile a list of the rays to be read in, using the list of
  // sweeps to read

  _raysToRead.clear();

  for (size_t isweep = 0; isweep < _sweepsToRead.size(); isweep++) {

    if (path != _sweepsToRead[isweep].path) {
      // the references sweep is not in this file
      continue;
    }

    RadxSweep *sweep = _sweepsInFile[_sweepsToRead[isweep].indexInFile];

    for (size_t ii = sweep->getStartRayIndex();
         ii <= sweep->getEndRayIndex(); ii++) {

      // add ray to list to be read

      RayInfo info;
      info.indexInFile = ii;
      info.sweep = sweep;
      _raysToRead.push_back(info);

    } // ii

  } // isweep

  // create the rays to be read
  
  for (size_t ii = 0; ii < _raysToRead.size(); ii++) {

    size_t rayIndex = _raysToRead[ii].indexInFile;
    const RadxSweep *sweep = _raysToRead[ii].sweep;

    // new ray

    RadxRay *ray = new RadxRay;
    ray->setRangeGeom(_rayStartRange[rayIndex] / 1000.0,
                      _rayGateSpacing[rayIndex] / 1000.0);
    
    // set time
    
    double rayTimeDouble = _dTimes[rayIndex];
    time_t rayUtimeSecs = _refTimeSecsFile + (time_t) rayTimeDouble;
    double rayIntSecs;
    double rayFracSecs = modf(rayTimeDouble, &rayIntSecs);
    int rayNanoSecs = (int) (rayFracSecs * 1.0e9);

    if (rayIntSecs < 0 || rayNanoSecs < 0) {
      rayUtimeSecs -= 1;
      rayNanoSecs = 1000000000 + rayNanoSecs;
    }
      
    ray->setTime(rayUtimeSecs, rayNanoSecs);

    // sweep info

    ray->setSweepNumber(sweep->getSweepNumber());
    ray->setSweepMode(sweep->getSweepMode());
    ray->setPolarizationMode(sweep->getPolarizationMode());
    ray->setPrtMode(sweep->getPrtMode());
    ray->setFollowMode(sweep->getFollowMode());
    ray->setFixedAngleDeg(sweep->getFixedAngleDeg());
    ray->setTargetScanRateDegPerSec(sweep->getTargetScanRateDegPerSec());
    ray->setIsIndexed(sweep->getRaysAreIndexed());
    ray->setAngleResDeg(sweep->getAngleResDeg());

    if (_rayAzimuths.size() > rayIndex) {
      ray->setAzimuthDeg(_rayAzimuths[rayIndex]);
    }
    if (_rayElevations.size() > rayIndex) {
      ray->setElevationDeg(_rayElevations[rayIndex]);
    }
    if (_rayPulseWidths.size() > rayIndex) {
      ray->setPulseWidthUsec(_rayPulseWidths[rayIndex] * 1.0e6);
    }
    if (_rayPrts.size() > rayIndex) {
      ray->setPrtSec(_rayPrts[rayIndex]);
    }
    if (_rayPrtRatios.size() > rayIndex) {
      ray->setPrtRatio(_rayPrtRatios[rayIndex]);
    }
    if (_rayNyquists.size() > rayIndex) {
      ray->setNyquistMps(_rayNyquists[rayIndex]);
    }
    if (_rayUnambigRanges.size() > rayIndex) {
      if (_rayUnambigRanges[rayIndex] > 0) {
        ray->setUnambigRangeKm(_rayUnambigRanges[rayIndex] / 1000.0);
      }
    }
    if (_rayAntennaTransitions.size() > rayIndex) {
      ray->setAntennaTransition(_rayAntennaTransitions[rayIndex]);
    }
    if (_rayGeorefsApplied.size() > rayIndex) {
      ray->setGeorefApplied(_rayGeorefsApplied[rayIndex]);
    }
    if (_rayNSamples.size() > rayIndex) {
      ray->setNSamples(_rayNSamples[rayIndex]);
    }
    if (_rayCalNum.size() > rayIndex) {
      ray->setCalibIndex(_rayCalNum[rayIndex]);
    }
    if (_rayXmitPowerH.size() > rayIndex) {
      ray->setMeasXmitPowerDbmH(_rayXmitPowerH[rayIndex]);
    }
    if (_rayXmitPowerV.size() > rayIndex) {
      ray->setMeasXmitPowerDbmV(_rayXmitPowerV[rayIndex]);
    }
    if (_rayScanRate.size() > rayIndex) {
      ray->setTrueScanRateDegPerSec(_rayScanRate[rayIndex]);
    }
    if (_rayEstNoiseDbmHc.size() > rayIndex) {
      ray->setEstimatedNoiseDbmHc(_rayEstNoiseDbmHc[rayIndex]);
    }
    if (_rayEstNoiseDbmVc.size() > rayIndex) {
      ray->setEstimatedNoiseDbmVc(_rayEstNoiseDbmVc[rayIndex]);
    }
    if (_rayEstNoiseDbmHx.size() > rayIndex) {
      ray->setEstimatedNoiseDbmHx(_rayEstNoiseDbmHx[rayIndex]);
    }
    if (_rayEstNoiseDbmVx.size() > rayIndex) {
      ray->setEstimatedNoiseDbmVx(_rayEstNoiseDbmVx[rayIndex]);
    }

    if (_georefsActive) {

      RadxGeoref geo;
      
      if (_geoTime.size() > rayIndex) {
        double geoTime = _geoTime[rayIndex];
        int secs = (int) geoTime;
        int nanoSecs = (int) ((geoTime - secs) * 1.0e9 + 0.5);
        time_t tSecs = _readVol->getStartTimeSecs() + secs;
        geo.setTimeSecs(tSecs);
        geo.setNanoSecs(nanoSecs);
      }

      if (_geoUnitNum.size() > rayIndex) {
        geo.setUnitNum(_geoUnitNum[rayIndex]);
      }
      if (_geoUnitId.size() > rayIndex) {
        geo.setUnitId(_geoUnitId[rayIndex]);
      }

      if (_geoLatitude.size() > rayIndex) {
        geo.setLatitude(_geoLatitude[rayIndex]);
      }
      if (_geoLongitude.size() > rayIndex) {
        geo.setLongitude(_geoLongitude[rayIndex]);
      }
      if (_geoAltitudeMsl.size() > rayIndex) {
        geo.setAltitudeKmMsl(_geoAltitudeMsl[rayIndex] / 1000.0);
      }
      if (_geoAltitudeAgl.size() > rayIndex) {
        geo.setAltitudeKmAgl(_geoAltitudeAgl[rayIndex] / 1000.0);
      }
      if (_geoEwVelocity.size() > rayIndex) {
        geo.setEwVelocity(_geoEwVelocity[rayIndex]);
      }
      if (_geoNsVelocity.size() > rayIndex) {
        geo.setNsVelocity(_geoNsVelocity[rayIndex]);
      }
      if (_geoVertVelocity.size() > rayIndex) {
        geo.setVertVelocity(_geoVertVelocity[rayIndex]);
      }
      if (_geoHeading.size() > rayIndex) {
        geo.setHeading(_geoHeading[rayIndex]);
      }
      if (_geoRoll.size() > rayIndex) {
        geo.setRoll(_geoRoll[rayIndex]);
      }
      if (_geoPitch.size() > rayIndex) {
        geo.setPitch(_geoPitch[rayIndex]);
      }
      if (_geoDrift.size() > rayIndex) {
        geo.setDrift(_geoDrift[rayIndex]);
      }
      if (_geoRotation.size() > rayIndex) {
        geo.setRotation(_geoRotation[rayIndex]);
      }
      if (_geoTilt.size() > rayIndex) {
        geo.setTilt(_geoTilt[rayIndex]);
      }
      if (_geoEwWind.size() > rayIndex) {
        geo.setEwWind(_geoEwWind[rayIndex]);
      }
      if (_geoNsWind.size() > rayIndex) {
        geo.setNsWind(_geoNsWind[rayIndex]);
      }
      if (_geoVertWind.size() > rayIndex) {
        geo.setVertWind(_geoVertWind[rayIndex]);
      }
      if (_geoHeadingRate.size() > rayIndex) {
        geo.setHeadingRate(_geoHeadingRate[rayIndex]);
      }
      if (_geoPitchRate.size() > rayIndex) {
        geo.setPitchRate(_geoPitchRate[rayIndex]);
      }
      if (_geoDriveAngle1.size() > rayIndex) {
        geo.setDriveAngle1(_geoDriveAngle1[rayIndex]);
      }
      if (_geoDriveAngle2.size() > rayIndex) {
        geo.setDriveAngle2(_geoDriveAngle2[rayIndex]);
      }
      if (_geoTrackRelRot.size() > rayIndex) {
        geo.setTrackRelRot(_geoTrackRelRot[rayIndex]);
      }
      if (_geoTrackRelTilt.size() > rayIndex) {
        geo.setTrackRelTilt(_geoTrackRelTilt[rayIndex]);
      }
      if (_geoTrackRelAz.size() > rayIndex) {
        geo.setTrackRelAz(_geoTrackRelAz[rayIndex]);
      }
      if (_geoTrackRelEl.size() > rayIndex) {
        geo.setTrackRelEl(_geoTrackRelEl[rayIndex]);
      }
      
      ray->setGeoref(geo);

    } // if (_georefsActive) 
  
    // add to ray vector

    _raysFromFile.push_back(ray);

  } // ii

  // free up

  _rayStartRange.clear();
  _rayGateSpacing.clear();

  return 0;

}

///////////////////////////////////
// read the frequency variable

int NcfRadxFile::_readFrequencyVariable()

{

  _frequency.clear();
  _frequencyVar = _file.getNc3File()->get_var(FREQUENCY);
  if (_frequencyVar == NULL) {
    return 0;
  }

  int nFreq = _frequencyVar->num_vals();
  double *freq = new double[nFreq];
  if (_frequencyVar->get(freq, nFreq)) {
    for (int ii = 0; ii < nFreq; ii++) {
      _frequency.push_back(freq[ii]);
    }
  }
  delete[] freq;

  return 0;

}

/////////////////////////////////////
// read the geometry, if available
// if not available, use main geometry for all rays

void NcfRadxFile::_readRayGateGeom()

{

  // clear

  _rayStartRange.clear();
  _rayGateSpacing.clear();
  _gateGeomVaries = false;

  // read start range and gate spacing if available

  bool rayGateGeomAvail = true;
  if (_readRayVar(_rayStartRangeVar, RAY_START_RANGE, _rayStartRange, false)) {
    rayGateGeomAvail = false;
  }
  if (_readRayVar(_rayGateSpacingVar, RAY_GATE_SPACING, _rayGateSpacing, false)) {
    rayGateGeomAvail = false;
  }
  
  if (rayGateGeomAvail) {
    // check if gate geometry varies between rays
    if (_nTimesInFile > 0) {
      for (size_t ii = 1; ii < _nTimesInFile; ii++) {
        if (_rayStartRange[ii] != _rayStartRange[0]) {
          _gateGeomVaries = true;
          break;
        }
        if (_rayGateSpacing[ii] != _rayGateSpacing[0]) {
          _gateGeomVaries = true;
          break;
        }
      }
      if (!_gateGeomVaries) {
        _geom.setRangeGeom(_rayStartRange[0] / 1000.0, _rayGateSpacing[0] / 1000.0);
      }
    }
  } else {
    // clear the arrays and set to constant geom
    _rayStartRange.clear();
    _rayGateSpacing.clear();
    for (size_t ii = 0; ii < _nTimesInFile; ii++) {
      // range geom not set on ray-by-ray basis
      // use global values instead
      _rayStartRange.push_back(_geom.getStartRangeKm() * 1000.0);
      _rayGateSpacing.push_back(_geom.getGateSpacingKm() * 1000.0);
    }
  }

}

/////////////////////////////////////
// read the ngates and offsets arrays

int NcfRadxFile::_readRayNgatesAndOffsets()

{

  // clear

  _rayNGates.clear();
  _rayStartIndex.clear();

  // for constant number of gates, compute start indices
  
  if (!_nGatesVary) {
    _nPoints = 0;
    for (size_t ii = 0; ii < _nTimesInFile; ii++) {
      _rayNGates.push_back(_nRangeInFile);
      _rayStartIndex.push_back(_nPoints);
      _nPoints += _nRangeInFile;
    }
    return 0;
  }

  // non-constant nGates - read in arrays

  int iret = 0;

  if (_readRayVar(_rayNGatesVar, RAY_N_GATES, _rayNGates)) {
    _addErrStr("ERROR - NcfRadxFile::_readRayNGatesAndOffsets");
    iret = -1;
  }
  
  if (_readRayVar(_rayStartIndexVar, RAY_START_INDEX, _rayStartIndex)) {
    _addErrStr("ERROR - NcfRadxFile::_readRayNGatesAndOffsets");
    iret = -1;
  }

  return iret;

}

///////////////////////////////////
// read the calibration variables

int NcfRadxFile::_readCalibrationVariables()

{

  if (_calDim == NULL) {
    // no cal available
    return 0;
  }
  
  int iret = 0;
  for (int ii = 0; ii < _calDim->size(); ii++) {
    RadxRcalib *cal = new RadxRcalib;
    if (_readCal(*cal, ii)) {
      _addErrStr("WARNING - NcfRadxFile::_readCalibrationVariables");
      _addErrStr("  calibration included, but error on read");
      iret = -1;
    } else {
      // check that this is not a duplicate
      bool alreadyAdded = false;
      for (size_t ii = 0; ii < _rCals.size(); ii++) {
        const RadxRcalib *rcal = _rCals[ii];
        if (fabs(rcal->getPulseWidthUsec()
                 - cal->getPulseWidthUsec()) < 0.0001) {
          alreadyAdded = true;
        }
      }
      if (!alreadyAdded) {
        _rCals.push_back(cal);
      }
    }
  } // ii

  return iret;

}
  
////////////////////////////////////////////////////////
// Read in cal
//
// The minimum required information for a cal is:
//
//   measured noise
//   receiver gain
//   dbz01km
//
// If these are not present, the cal cannot be used.

int NcfRadxFile::_readCal(RadxRcalib &cal, int index)

{

  int iret = 0;
  double val;
  time_t ctime;

  // time

  if (_readCalTime(R_CALIB_TIME, 
                   _rCalTimeVar, index, ctime) == 0) {
    cal.setCalibTime(ctime);
  }

  // pulse width

  if (_readCalVar(R_CALIB_PULSE_WIDTH, 
                  _rCalPulseWidthVar, index, val) == 0) {
    cal.setPulseWidthUsec(val * 1.0e6);
  }

  // xmit power

  if (_readCalVar(R_CALIB_XMIT_POWER_H, 
                  _rCalXmitPowerHVar, index, val) == 0) {
    cal.setXmitPowerDbmH(val);
  }

  if (_readCalVar(R_CALIB_XMIT_POWER_V, 
                  _rCalXmitPowerVVar, index, val) == 0) {
    cal.setXmitPowerDbmV(val);
  }

  // waveguide loss

  if (_readCalVar(R_CALIB_TWO_WAY_WAVEGUIDE_LOSS_H,
                  _rCalTwoWayWaveguideLossHVar, index, val) == 0) {
    cal.setTwoWayWaveguideLossDbH(val);
  }

  if (_readCalVar(R_CALIB_TWO_WAY_WAVEGUIDE_LOSS_V,
                  _rCalTwoWayWaveguideLossVVar, index, val) == 0) {
    cal.setTwoWayWaveguideLossDbV(val);
  }

  // radome loss

  if (_readCalVar(R_CALIB_TWO_WAY_RADOME_LOSS_H,
                  _rCalTwoWayRadomeLossHVar, index, val) == 0) {
    cal.setTwoWayRadomeLossDbH(val);
  }

  if (_readCalVar(R_CALIB_TWO_WAY_RADOME_LOSS_V,
                  _rCalTwoWayRadomeLossVVar, index, val) == 0) {
    cal.setTwoWayRadomeLossDbV(val);
  }

  // rx mismatch loss

  if (_readCalVar(R_CALIB_RECEIVER_MISMATCH_LOSS,
                  _rCalReceiverMismatchLossVar, index, val) == 0) {
    cal.setReceiverMismatchLossDb(val);
  }

  // k squared water

  if (_readCalVar(R_CALIB_K_SQUARED_WATER,
                  _rCalKSquaredWaterVar, index, val) == 0) {
    cal.setKSquaredWater(val);
  }

  // radar constant

  if (_readCalVar(R_CALIB_RADAR_CONSTANT_H, 
                  _rCalRadarConstHVar, index, val) == 0) {
    cal.setRadarConstantH(val);
  }

  if (_readCalVar(R_CALIB_RADAR_CONSTANT_V, 
                  _rCalRadarConstVVar, index, val) == 0) {
    cal.setRadarConstantV(val);
  }

  // antenna gain

  if (_readCalVar(R_CALIB_ANTENNA_GAIN_H, 
                  _rCalAntennaGainHVar, index, val) == 0) {
    cal.setAntennaGainDbH(val);
  }
  
  if (_readCalVar(R_CALIB_ANTENNA_GAIN_V, 
                  _rCalAntennaGainVVar, index, val) == 0) {
    cal.setAntennaGainDbV(val);
  }

  // noise dbm

  if (_readCalVar(R_CALIB_NOISE_HC, 
                  _rCalNoiseHcVar, index, val, true) == 0) {
    cal.setNoiseDbmHc(val);
  } else {
    iret = -1;
  }

  if (_readCalVar(R_CALIB_NOISE_HX, 
                  _rCalNoiseHxVar, index, val) == 0) {
    cal.setNoiseDbmHx(val);
  }

  if (_readCalVar(R_CALIB_NOISE_VC, 
                  _rCalNoiseVcVar, index, val) == 0) {
    cal.setNoiseDbmVc(val);
  }

  if (_readCalVar(R_CALIB_NOISE_VX, 
                  _rCalNoiseVxVar, index, val) == 0) {
    cal.setNoiseDbmVx(val);
  }

  // i0 dbm

  if (_readCalVar(R_CALIB_I0_DBM_HC, 
                  _rCalI0HcVar, index, val) == 0) {
    cal.setI0DbmHc(val);
  }

  if (_readCalVar(R_CALIB_I0_DBM_HX, 
                  _rCalI0HxVar, index, val) == 0) {
    cal.setI0DbmHx(val);
  }

  if (_readCalVar(R_CALIB_I0_DBM_VC, 
                  _rCalI0VcVar, index, val) == 0) {
    cal.setI0DbmVc(val);
  }

  if (_readCalVar(R_CALIB_I0_DBM_VX, 
                  _rCalI0VxVar, index, val) == 0) {
    cal.setI0DbmVx(val);
  }

  // receiver gain

  if (_readCalVar(R_CALIB_RECEIVER_GAIN_HC, 
                  _rCalReceiverGainHcVar, index, val, true) == 0) {
    cal.setReceiverGainDbHc(val);
  } else {
    iret = -1;
  }

  if (_readCalVar(R_CALIB_RECEIVER_GAIN_HX, 
                  _rCalReceiverGainHxVar, index, val) == 0) {
    cal.setReceiverGainDbHx(val);
  }

  if (_readCalVar(R_CALIB_RECEIVER_GAIN_VC, 
                  _rCalReceiverGainVcVar, index, val) == 0) {
    cal.setReceiverGainDbVc(val);
  }

  if (_readCalVar(R_CALIB_RECEIVER_GAIN_VX, 
                  _rCalReceiverGainVxVar, index, val) == 0) {
    cal.setReceiverGainDbVx(val);
  }
  
  // receiver slope

  if (_readCalVar(R_CALIB_RECEIVER_SLOPE_HC, 
                  _rCalReceiverSlopeHcVar, index, val) == 0) {
    cal.setReceiverSlopeDbHc(val);
  }

  if (_readCalVar(R_CALIB_RECEIVER_SLOPE_HX, 
                  _rCalReceiverSlopeHxVar, index, val) == 0) {
    cal.setReceiverSlopeDbHx(val);
  }

  if (_readCalVar(R_CALIB_RECEIVER_SLOPE_VC, 
                  _rCalReceiverSlopeVcVar, index, val) == 0) {
    cal.setReceiverSlopeDbVc(val);
  }

  if (_readCalVar(R_CALIB_RECEIVER_SLOPE_VX, 
                  _rCalReceiverSlopeVxVar, index, val) == 0) {
    cal.setReceiverSlopeDbVx(val);
  }

  // dynamic range

  if (_readCalVar(R_CALIB_DYNAMIC_RANGE_DB_HC, 
                  _rCalI0HcVar, index, val) == 0) {
    cal.setDynamicRangeDbHc(val);
  }

  if (_readCalVar(R_CALIB_DYNAMIC_RANGE_DB_HX, 
                  _rCalI0HxVar, index, val) == 0) {
    cal.setDynamicRangeDbHx(val);
  }

  if (_readCalVar(R_CALIB_DYNAMIC_RANGE_DB_VC, 
                  _rCalI0VcVar, index, val) == 0) {
    cal.setDynamicRangeDbVc(val);
  }

  if (_readCalVar(R_CALIB_DYNAMIC_RANGE_DB_VX, 
                  _rCalI0VxVar, index, val) == 0) {
    cal.setDynamicRangeDbVx(val);
  }

  // base dbz 1km
  
  if (_readCalVar(R_CALIB_BASE_DBZ_1KM_HC, 
                  _rCalBaseDbz1kmHcVar, index, val, true) == 0) {
    cal.setBaseDbz1kmHc(val);
  } else {
    iret = -1;
  }

  if (_readCalVar(R_CALIB_BASE_DBZ_1KM_HX, 
                  _rCalBaseDbz1kmHxVar, index, val) == 0) {
    cal.setBaseDbz1kmHx(val);
  }
  
  if (_readCalVar(R_CALIB_BASE_DBZ_1KM_VC, 
                  _rCalBaseDbz1kmVcVar, index, val) == 0) {
    cal.setBaseDbz1kmVc(val);
  }

  if (_readCalVar(R_CALIB_BASE_DBZ_1KM_VX, 
                  _rCalBaseDbz1kmVxVar, index, val) == 0) {
    cal.setBaseDbz1kmVx(val);
  }

  // sun power

  if (_readCalVar(R_CALIB_SUN_POWER_HC, 
                  _rCalSunPowerHcVar, index, val) == 0) {
    cal.setSunPowerDbmHc(val);
  }

  if (_readCalVar(R_CALIB_SUN_POWER_HX, 
                  _rCalSunPowerHxVar, index, val) == 0) {
    cal.setSunPowerDbmHx(val);
  }

  if (_readCalVar(R_CALIB_SUN_POWER_VC, 
                  _rCalSunPowerVcVar, index, val) == 0) {
    cal.setSunPowerDbmVc(val);
  }

  if (_readCalVar(R_CALIB_SUN_POWER_VX, 
                  _rCalSunPowerVxVar, index, val) == 0) {
    cal.setSunPowerDbmVx(val);
  }

  // noise source power

  if (_readCalVar(R_CALIB_NOISE_SOURCE_POWER_H, 
                  _rCalNoiseSourcePowerHVar, index, val) == 0) {
    cal.setNoiseSourcePowerDbmH(val);
  }

  if (_readCalVar(R_CALIB_NOISE_SOURCE_POWER_V, 
                  _rCalNoiseSourcePowerVVar, index, val) == 0) {
    cal.setNoiseSourcePowerDbmV(val);
  }

  // power measurement loss

  if (_readCalVar(R_CALIB_POWER_MEASURE_LOSS_H, 
                  _rCalPowerMeasLossHVar, index, val) == 0) {
    cal.setPowerMeasLossDbH(val);
  }
  
  if (_readCalVar(R_CALIB_POWER_MEASURE_LOSS_V, 
                  _rCalPowerMeasLossVVar, index, val) == 0) {
    cal.setPowerMeasLossDbV(val);
  }

  // coupler loss

  if (_readCalVar(R_CALIB_COUPLER_FORWARD_LOSS_H, 
                  _rCalCouplerForwardLossHVar, index, val) == 0) {
    cal.setCouplerForwardLossDbH(val);
  }

  if (_readCalVar(R_CALIB_COUPLER_FORWARD_LOSS_V, 
                  _rCalCouplerForwardLossVVar, index, val) == 0) {
    cal.setCouplerForwardLossDbV(val);
  }

  // corrections

  if (_readCalVar(R_CALIB_DBZ_CORRECTION, 
                  _rCalDbzCorrectionVar, index, val) == 0) {
    cal.setDbzCorrection(val);
  }

  if (_readCalVar(R_CALIB_ZDR_CORRECTION, 
                  _rCalZdrCorrectionVar, index, val) == 0) {
    cal.setZdrCorrectionDb(val);
  }

  if (_readCalVar(R_CALIB_LDR_CORRECTION_H, 
                  _rCalLdrCorrectionHVar, index, val) == 0) {
    cal.setLdrCorrectionDbH(val);
  }

  if (_readCalVar(R_CALIB_LDR_CORRECTION_V, 
                  _rCalLdrCorrectionVVar, index, val) == 0) {
    cal.setLdrCorrectionDbV(val);
  }

  if (_readCalVar(R_CALIB_SYSTEM_PHIDP, 
                  _rCalSystemPhidpVar, index, val) == 0) {
    cal.setSystemPhidpDeg(val);
  }

  // test power

  if (_readCalVar(R_CALIB_TEST_POWER_H, 
                  _rCalTestPowerHVar, index, val) == 0) {
    cal.setTestPowerDbmH(val);
  }

  if (_readCalVar(R_CALIB_TEST_POWER_V, 
                  _rCalTestPowerVVar, index, val) == 0) {
    cal.setTestPowerDbmV(val);
  }

  return iret;

}

////////////////////////////////////////////
// read the field variables

int NcfRadxFile::_readNormalFields(bool metaOnly)

{

  // loop through the variables, adding data fields as appropriate
  
  for (int ivar = 0; ivar < _file.getNc3File()->num_vars(); ivar++) {
    
    Nc3Var* var = _file.getNc3File()->get_var(ivar);
    if (var == NULL) {
      continue;
    }
    
    int numDims = var->num_dims();
    if (_nGatesVary) {
      // variable number of gates per ray
      // we need fields with 1 dimension
      if (numDims != 1) {
        continue;
      }
      Nc3Dim* nPointsDim = var->get_dim(0);
      if (nPointsDim != _nPointsDim) {
        continue;
      }
    } else {
      // constant number of gates per ray
      // we need fields with 2 dimensions
      if (numDims != 2) {
        continue;
      }
      // check that we have the correct dimensions
      Nc3Dim* timeDim = var->get_dim(0);
      Nc3Dim* rangeDim = var->get_dim(1);
      if (timeDim != _timeDim || rangeDim != _rangeDim) {
        continue;
      }
    }
    
    // check the type
    Nc3Type ftype = var->type();
    if (ftype != nc3Double && ftype != nc3Float && ftype != nc3Int &&
        ftype != nc3Short && ftype != nc3Byte && ftype != nc3Ushort) {
      // not a valid type
      continue;
    }

    // check that we need this field
    
    string fieldName = var->name();
    if (!isFieldRequiredOnRead(fieldName)) {
      if (_verbose) {
        cerr << "DEBUG - NcfRadxFile::_readNormalFields" << endl;
        cerr << "  -->> rejecting field: " << fieldName << endl;
      }
      continue;
    }
    if (fieldName == "range") {
      if (_verbose) {
        cerr << "DEBUG - NcfRadxFile::_readNormalFields" << endl;
        cerr << "  -->> ignoring dimension variable: " << fieldName << endl;
      }
      continue;
    }

    if (_verbose) {
      cerr << "DEBUG - NcfRadxFile::_readNormalFields" << endl;
      cerr << "  -->> adding field: " << fieldName << endl;
    }

    // set attributes

    _readFieldAttributes(var,
                         _fieldName, _fieldUnits,
                         _fieldStandardName, _fieldLongName,
                         _fieldWmoParameterName, _fieldWmoParameterUrl,
                         _fieldCommentStr,
                         _fieldAncillaryVariablesStr,
                         _fieldLegendXml, _fieldThresholdingXml,
                         _fieldSamplingRatio,
                         _fieldIsDiscrete,
                         _fieldFlagValues,
                         _fieldFlagMeanings,
                         _fieldFolds,
                         _fieldFoldLimitLower, _fieldFoldLimitUpper,
                         _fieldOffset, _fieldScale);
    
    // if metadata only, don't read in fields

    if (metaOnly) {
      if (!_readVol->fieldExists(_fieldName)) {
        RadxField *field = new RadxField(_fieldName, _fieldUnits);
        _setFieldAttributes(field, false);
        _readVol->addField(field);
      }
      continue;
    }

    int iret = 0;
    switch (var->type()) {
      case nc3Double: {
        if (_addFl64FieldToRays(var, _fieldName, _fieldUnits,
                                _fieldScale, _fieldOffset, false)) {
          iret = -1;
        }
        break;
      }
      case nc3Float: {
        if (_addFl32FieldToRays(var, _fieldName, _fieldUnits,
                                _fieldScale, _fieldOffset, false)) {
          iret = -1;
        }
        break;
      }
      case nc3Int: {
        if (_addSi32FieldToRays(var, _fieldName, _fieldUnits,
                                _fieldScale, _fieldOffset, false)) {
          iret = -1;
        }
        break;
      }
      case nc3Short: {
        if (_addSi16FieldToRays(var, _fieldName, _fieldUnits,
                                _fieldScale, _fieldOffset, false)) {
          iret = -1;
        }
        break;
      }
      case nc3Ushort: {
        if (_addUi16FieldToRays(var, _fieldName, _fieldUnits,
                                _fieldScale, _fieldOffset, false)) {
          iret = -1;
        }
        break;
      }
      case nc3Byte: {
        if (_addSi08FieldToRays(var, _fieldName, _fieldUnits,
                                _fieldScale, _fieldOffset, false)) {
          iret = -1;
        }
        break;
      }
      default: {
        iret = -1;
        // will not reach here because of earlier check on type
      }
    } // switch
    
    if (iret) {
      _addErrStr("ERROR - NcfRadxFile::_readNormalFields");
      _addErrStr("  cannot read field name: ", _fieldName);
      _addErrStr(_file.getNc3Error()->get_errmsg());
      return -1;
    }

  } // ivar

  return 0;

}

////////////////////////////////////////////
// read the qualifier fields variables

int NcfRadxFile::_readQualifierFields(bool metaOnly)

{

  // loop through the variables, adding data qualifiers as appropriate
  // these have time dimension
  
  for (int ivar = 0; ivar < _file.getNc3File()->num_vars(); ivar++) {
    
    Nc3Var* var = _file.getNc3File()->get_var(ivar);
    if (var == NULL) {
      continue;
    }
    
    // check that we have the correct dimension - time

    int numDims = var->num_dims();
    if (numDims != 1) {
      continue;
    }
    
    Nc3Dim* timeDim = var->get_dim(0);
    if (timeDim != _timeDim) {
      continue;
    }

    // check the type

    Nc3Type ftype = var->type();
    if (ftype != nc3Double && ftype != nc3Float && ftype != nc3Int &&
        ftype != nc3Short && ftype != nc3Byte) {
      // not a valid type
      continue;
    }

    // check that this is a qualifier rather than a metadata variable
    
    string fieldName = var->name();
    if (isRayMetaName(fieldName)) {
      // standard ray variable
      continue;
    }
    
    if (!isFieldRequiredOnRead(fieldName)) {
      if (_verbose) {
        cerr << "DEBUG - NcfRadxFile::_readQualifierFields" << endl;
        cerr << "  -->> rejecting field: " << fieldName << endl;
      }
      continue;
    }
    
    if (_verbose) {
      cerr << "DEBUG - NcfRadxFile::_readQualifierVariables" << endl;
      cerr << "  -->> adding field: " << fieldName << endl;
    }

    // set attributes
    
    _readFieldAttributes(var,
                         _fieldName, _fieldUnits,
                         _fieldStandardName, _fieldLongName,
                         _fieldWmoParameterName, _fieldWmoParameterUrl,
                         _fieldCommentStr,
                         _fieldAncillaryVariablesStr,
                         _fieldLegendXml, _fieldThresholdingXml,
                         _fieldSamplingRatio,
                         _fieldIsDiscrete,
                         _fieldFlagValues,
                         _fieldFlagMeanings,
                         _fieldFolds,
                         _fieldFoldLimitLower, _fieldFoldLimitUpper,
                         _fieldOffset, _fieldScale);
    
    // if metadata only, don't read in fields
    
    if (metaOnly) {
      if (!_readVol->fieldExists(_fieldName)) {
        RadxField *field = new RadxField(_fieldName, _fieldUnits);
        _setFieldAttributes(field, true);
        _readVol->addField(field);
      }
      continue;
    }

    int iret = 0;
    switch (var->type()) {
      case nc3Double: {
        if (_addFl64FieldToRays(var, _fieldName, _fieldUnits,
                                _fieldScale, _fieldOffset, true)) {
          iret = -1;
        }
        break;
      }
      case nc3Float: {
        if (_addFl32FieldToRays(var, _fieldName, _fieldUnits,
                                _fieldScale, _fieldOffset, true)) {
          iret = -1;
        }
        break;
      }
      case nc3Int: {
        if (_addSi32FieldToRays(var, _fieldName, _fieldUnits,
                                _fieldScale, _fieldOffset, true)) {
          iret = -1;
        }
        break;
      }
      case nc3Short: {
        if (_addSi16FieldToRays(var, _fieldName, _fieldUnits,
                                _fieldScale, _fieldOffset, true)) {
          iret = -1;
        }
        break;
      }
      case nc3Byte: {
        if (_addSi08FieldToRays(var, _fieldName, _fieldUnits,
                                _fieldScale, _fieldOffset, true)) {
          iret = -1;
        }
        break;
      }
      default: {
        iret = -1;
        // will not reach here because of earlier check on type
      }
    } // switch
    
    if (iret) {
      _addErrStr("ERROR - NcfRadxFile::_readQualifierFields");
      _addErrStr("  cannot read field name: ", _fieldName);
      _addErrStr(_file.getNc3Error()->get_errmsg());
      return -1;
    }

  } // ivar

  return 0;

}

//////////////////////////////////////////////////////////////
// Read var attributes for a field

void NcfRadxFile::_readFieldAttributes(Nc3Var *var,
                                       string &name,
                                       string &units,
                                       string &standardName,
                                       string &longName,
                                       string &wmoParameterName,
                                       string &wmoParameterUrl,
                                       string &commentStr,
                                       string &ancillaryVariablesStr,
                                       string &legendXml,
                                       string &thresholdingXml,
                                       double &samplingRatio,
                                       bool &isDiscrete,
                                       vector<int> &flagValues,
                                       vector<string> &flagMeanings,
                                       bool &fieldFolds,
                                       double &foldLimitLower,
                                       double &foldLimitUpper,
                                       double &offset,
                                       double &scale)

{

  // name
  
  name = var->name();
  
  // standard name

  standardName = name;
  Nc3Att *standardNameAtt = var->get_att(STANDARD_NAME);
  if (standardNameAtt != NULL) {
    standardName = Nc3xFile::asString(standardNameAtt);
    delete standardNameAtt;
  } else {
    // check also for 'proposed_standard_name'
    standardNameAtt = var->get_att(PROPOSED_STANDARD_NAME);
    if (standardNameAtt != NULL) {
      standardName = Nc3xFile::asString(standardNameAtt);
      delete standardNameAtt;
    }
  }
  
  // long name
  
  longName = name;
  Nc3Att *longNameAtt = var->get_att(LONG_NAME);
  if (longNameAtt != NULL) {
    longName = Nc3xFile::asString(longNameAtt);
    delete longNameAtt;
  }
  
  // wmo parameter name and uri
  
  wmoParameterName = "";
  Nc3Att *wmoParameterNameAtt = var->get_att(RadxFm301Str::WMO__PARAMETER_NAME);
  if (wmoParameterNameAtt != NULL) {
    wmoParameterName = Nc3xFile::asString(wmoParameterNameAtt);
    delete wmoParameterNameAtt;
  }
  
  wmoParameterUrl = "";
  Nc3Att *wmoParameterUrlAtt = var->get_att(RadxFm301Str::WMO__PARAMETER_URL);
  if (wmoParameterUrlAtt != NULL) {
    wmoParameterUrl = Nc3xFile::asString(wmoParameterUrlAtt);
    delete wmoParameterUrlAtt;
  }
  
  // units

  units.clear();
  Nc3Att *unitsAtt = var->get_att(UNITS);
  if (unitsAtt != NULL) {
    units = Nc3xFile::asString(unitsAtt);
    delete unitsAtt;
  }

  // comment

  commentStr.clear();
  Nc3Att *commentAtt = var->get_att(COMMENT);
  if (commentAtt != NULL) {
    commentStr = Nc3xFile::asString(commentAtt);
    delete commentAtt;
  }
  
  // ancillaryVariables

  ancillaryVariablesStr.clear();
  Nc3Att *ancillaryVariablesAtt = var->get_att(ANCILLARY_VARIABLES);
  if (ancillaryVariablesAtt != NULL) {
    ancillaryVariablesStr = Nc3xFile::asString(ancillaryVariablesAtt);
    delete ancillaryVariablesAtt;
  }
  
  // xml

  legendXml.clear();
  Nc3Att *legendXmlAtt = var->get_att(LEGEND_XML);
  if (legendXmlAtt != NULL) {
    legendXml = Nc3xFile::asString(legendXmlAtt);
    delete legendXmlAtt;
  }
  
  thresholdingXml.clear();
  Nc3Att *thresholdingXmlAtt = var->get_att(THRESHOLDING_XML);
  if (thresholdingXmlAtt != NULL) {
    thresholdingXml = Nc3xFile::asString(thresholdingXmlAtt);
    delete thresholdingXmlAtt;
  }
  
  // sampling ratio
  
  samplingRatio = 1.0;
  Nc3Att *samplingRatioAtt = var->get_att(SAMPLING_RATIO);
  if (samplingRatioAtt != NULL) {
    samplingRatio = samplingRatioAtt->as_double(0);
    delete samplingRatioAtt;
  }
  
  // folding
  
  fieldFolds = false;
  foldLimitLower = Radx::missingMetaFloat;
  foldLimitUpper = Radx::missingMetaFloat;
  Nc3Att *fieldFoldsAtt = var->get_att(FIELD_FOLDS);
  if (fieldFoldsAtt != NULL) {
    string fieldFoldsStr = Nc3xFile::asString(fieldFoldsAtt);
    if (fieldFoldsStr == "true"
        || fieldFoldsStr == "TRUE"
        || fieldFoldsStr == "True") {
      fieldFolds = true;
      Nc3Att *foldLimitLowerAtt = var->get_att(FOLD_LIMIT_LOWER);
      if (foldLimitLowerAtt != NULL) {
        foldLimitLower = foldLimitLowerAtt->as_double(0);
        delete foldLimitLowerAtt;
      }
      Nc3Att *foldLimitUpperAtt = var->get_att(FOLD_LIMIT_UPPER);
      if (foldLimitUpperAtt != NULL) {
        foldLimitUpper = foldLimitUpperAtt->as_double(0);
        delete foldLimitUpperAtt;
      }
    }
    delete fieldFoldsAtt;
  }
  
  // is this field discrete
  
  isDiscrete = false;
  Nc3Att *isDiscreteAtt = var->get_att(IS_DISCRETE);
  if (isDiscreteAtt != NULL) {
    string isDiscreteStr = Nc3xFile::asString(isDiscreteAtt);
    if (isDiscreteStr == "true"
        || isDiscreteStr == "TRUE"
        || isDiscreteStr == "True") {
      isDiscrete = true;
    }
    delete isDiscreteAtt;
  }

  // flag values and meanings

  flagValues.clear();
  Nc3Att *flagValuesAtt = var->get_att(FLAG_VALUES);
  if (flagValuesAtt != NULL) {
    for (long ii = 0; ii < flagValuesAtt->num_vals(); ii++) {
      int ival = flagValuesAtt->values()->as_int(ii);
      flagValues.push_back(ival);
    }
    delete flagValuesAtt;
    isDiscrete = true;
  }
  flagMeanings.clear();
  Nc3Att *flagMeaningsAtt = var->get_att(FLAG_MEANINGS);
  if (flagMeaningsAtt != NULL) {
    string flagMeaningsStr = Nc3xFile::asString(flagMeaningsAtt);
    RadxStr::tokenize(flagMeaningsStr, " ", flagMeanings);
    delete flagMeaningsAtt;
    isDiscrete = true;
  }
  
  // get offset and scale
  
  offset = 0.0;
  Nc3Att *offsetAtt = var->get_att(ADD_OFFSET);
  if (offsetAtt != NULL) {
    offset = offsetAtt->as_double(0);
    delete offsetAtt;
  }
  
  scale = 1.0;
  Nc3Att *scaleAtt = var->get_att(SCALE_FACTOR);
  if (scaleAtt != NULL) {
    scale = scaleAtt->as_double(0);
    delete scaleAtt;
  }
  
}

//////////////////////////////////////////////////////////////
// Set field attributes after the read

void NcfRadxFile::_setFieldAttributes(RadxField *field,
                                      bool isQualifier)

{

  field->setStandardName(_fieldStandardName);
  field->setWmoParameterName(_fieldWmoParameterName);
  field->setWmoParameterUrl(_fieldWmoParameterUrl);
  field->setLongName(_fieldLongName);
  if (_fieldCommentStr.size() > 0) {
    field->setComment(_fieldCommentStr);
  }
  if (_fieldAncillaryVariablesStr.size() > 0) {
    field->setAncillaryVariables(_fieldAncillaryVariablesStr);
  }
  if (_fieldLegendXml.size() > 0) {
    field->setLegendXml(_fieldLegendXml);
  }
  if (_fieldThresholdingXml.size() > 0) {
    field->setThresholdingXml(_fieldThresholdingXml);
  }
  field->setSamplingRatio(_fieldSamplingRatio);
  field->setIsRayQualifier(isQualifier);
  if (_fieldIsDiscrete) {
    field->setIsDiscrete(true);
    field->setFlagValues(_fieldFlagValues);
    field->setFlagMeanings(_fieldFlagMeanings);
  }
  if (_fieldFolds &&
      _fieldFoldLimitLower != Radx::missingMetaFloat &&
      _fieldFoldLimitUpper != Radx::missingMetaFloat) {
    field->setFieldFolds(_fieldFoldLimitLower, _fieldFoldLimitUpper);
  }

}

///////////////////////////////////
// read a ray variable - double
// side effects: set var, vals

int NcfRadxFile::_readRayVar(Nc3Var* &var, const string &name,
                             vector<double> &vals, bool required)

{

  vals.clear();

  // get var

  var = _getRayVar(name, required);
  if (var == NULL) {
    if (!required) {
      for (size_t ii = 0; ii < _nTimesInFile; ii++) {
        vals.push_back(Radx::missingMetaDouble);
      }
    } else {
      _addErrStr("ERROR - NcfRadxFile::_readRayVar");
    }
    return -1;
  }

  // load up data

  double *data = new double[_nTimesInFile];
  double *dd = data;
  int iret = 0;
  if (var->get(data, _nTimesInFile)) {
    for (size_t ii = 0; ii < _nTimesInFile; ii++, dd++) {
      vals.push_back(*dd);
    }
  } else {
    if (!required) {
      for (size_t ii = 0; ii < _nTimesInFile; ii++) {
        vals.push_back(Radx::missingMetaDouble);
      }
    } else {
      _addErrStr("ERROR - NcfRadxFile::_readRayVar");
      _addErrStr("  Cannot read variable: ", name);
      _addErrStr(_file.getNc3Error()->get_errmsg());
    }
    iret = -1;
  }
  delete[] data;
  return iret;

}

///////////////////////////////////
// read a ray variable - double
// side effects: set vals only

int NcfRadxFile::_readRayVar(const string &name,
                             vector<double> &vals, bool required)
{
  Nc3Var *var;
  return _readRayVar(var, name, vals, required);
}

///////////////////////////////////
// read a ray variable - integer
// side effects: set var, vals

int NcfRadxFile::_readRayVar(Nc3Var* &var, const string &name,
                             vector<int> &vals, bool required)

{

  vals.clear();

  // get var
  
  var = _getRayVar(name, required);
  if (var == NULL) {
    if (!required) {
      for (size_t ii = 0; ii < _nTimesInFile; ii++) {
        vals.push_back(Radx::missingMetaInt);
      }
    } else {
      _addErrStr("ERROR - NcfRadxFile::_readRayVar");
    }
    return -1;
  }

  // load up data

  int *data = new int[_nTimesInFile];
  int *dd = data;
  int iret = 0;
  if (var->get(data, _nTimesInFile)) {
    for (size_t ii = 0; ii < _nTimesInFile; ii++, dd++) {
      vals.push_back(*dd);
    }
  } else {
    if (!required) {
      for (size_t ii = 0; ii < _nTimesInFile; ii++) {
        vals.push_back(Radx::missingMetaInt);
      }
    } else {
      _addErrStr("ERROR - NcfRadxFile::_readRayVar");
      _addErrStr("  Cannot read variable: ", name);
      _addErrStr(_file.getNc3Error()->get_errmsg());
    }
    iret = -1;
  }
  delete[] data;
  return iret;

}

///////////////////////////////////
// read a ray variable - integer
// side effects: set vals only

int NcfRadxFile::_readRayVar(const string &name,
                             vector<int> &vals, bool required)
{
  Nc3Var *var;
  return _readRayVar(var, name, vals, required);
}

///////////////////////////////////////////
// read a ray variable - boolean
// side effects: set var, vals

int NcfRadxFile::_readRayVar(Nc3Var* &var, const string &name,
                             vector<bool> &vals, bool required)
  
{
  
  vals.clear();
  
  // get var
  
  var = _getRayVar(name, false);
  if (var == NULL) {
    if (!required) {
      for (size_t ii = 0; ii < _nTimesInFile; ii++) {
        vals.push_back(false);
      }
    } else {
      _addErrStr("ERROR - NcfRadxFile::_readRayVar");
    }
    return -1;
  }

  // load up data
  
  int *data = new int[_nTimesInFile];
  int *dd = data;
  int iret = 0;
  if (var->get(data, _nTimesInFile)) {
    for (size_t ii = 0; ii < _nTimesInFile; ii++, dd++) {
      if (*dd == 0) {
        vals.push_back(false);
      } else {
        vals.push_back(true);
      }
    }
  } else {
    for (size_t ii = 0; ii < _nTimesInFile; ii++) {
      vals.push_back(false);
    }
    iret = -1;
  }
  delete[] data;
  return iret;

}

///////////////////////////////////
// read a ray variable - boolean
// side effects: set vals only

int NcfRadxFile::_readRayVar(const string &name,
                             vector<bool> &vals, bool required)
{
  Nc3Var *var;
  return _readRayVar(var, name, vals, required);
}

///////////////////////////////////
// get a ray variable by name
// returns NULL on failure

Nc3Var* NcfRadxFile::_getRayVar(const string &name, bool required)

{

  // get var
  
  Nc3Var *var = _file.getNc3File()->get_var(name.c_str());
  if (var == NULL) {
    if (required) {
      _addErrStr("ERROR - NcfRadxFile::_getRayVar");
      _addErrStr("  Cannot read variable, name: ", name);
      _addErrStr(_file.getNc3Error()->get_errmsg());
    }
    return NULL;
  }

  // check time dimension
  
  if (var->num_dims() < 1) {
    if (required) {
      _addErrStr("ERROR - NcfRadxFile::_getRayVar");
      _addErrStr("  variable name: ", name);
      _addErrStr("  variable has no dimensions");
    }
    return NULL;
  }
  Nc3Dim *timeDim = var->get_dim(0);
  if (timeDim != _timeDim) {
    if (required) {
      _addErrStr("ERROR - NcfRadxFile::_getRayVar");
      _addErrStr("  variable name: ", name);
      _addErrStr("  variable has incorrect dimension, dim name: ", 
                 timeDim->name());
      _addErrStr("  should be: ", TIME);
    }
    return NULL;
  }

  return var;

}

///////////////////////////////////
// read a sweep variable - double

int NcfRadxFile::_readSweepVar(Nc3Var* &var, const string &name,
                               vector<double> &vals, bool required)

{

  vals.clear();

  // get var

  int nSweeps = _sweepDim->size();
  var = _getSweepVar(name, required);
  if (var == NULL) {
    if (!required) {
      for (int ii = 0; ii < nSweeps; ii++) {
        vals.push_back(Radx::missingMetaDouble);
      }
      // clearErrStr();
      return 0;
    } else {
      _addErrStr("ERROR - NcfRadxFile::_readSweepVar");
      return -1;
    }
  }

  // load up data

  double *data = new double[nSweeps];
  double *dd = data;
  int iret = 0;
  if (var->get(data, nSweeps)) {
    for (int ii = 0; ii < nSweeps; ii++, dd++) {
      vals.push_back(*dd);
    }
  } else {
    if (!required) {
      for (int ii = 0; ii < nSweeps; ii++) {
        vals.push_back(Radx::missingMetaDouble);
      }
      // clearErrStr();
    } else {
      _addErrStr("ERROR - NcfRadxFile::_readSweepVar");
      _addErrStr("  Cannot read variable: ", name);
      _addErrStr(_file.getNc3Error()->get_errmsg());
      iret = -1;
    }
  }
  delete[] data;
  return iret;

}

///////////////////////////////////
// read a sweep variable - integer

int NcfRadxFile::_readSweepVar(Nc3Var* &var, const string &name,
                               vector<int> &vals, bool required)

{

  vals.clear();

  // get var

  int nSweeps = _sweepDim->size();
  var = _getSweepVar(name, required);
  if (var == NULL) {
    if (!required) {
      for (int ii = 0; ii < nSweeps; ii++) {
        vals.push_back(Radx::missingMetaInt);
      }
      // clearErrStr();
      return 0;
    } else {
      _addErrStr("ERROR - NcfRadxFile::_readSweepVar");
      return -1;
    }
  }

  // load up data

  int *data = new int[nSweeps];
  int *dd = data;
  int iret = 0;
  if (var->get(data, nSweeps)) {
    for (int ii = 0; ii < nSweeps; ii++, dd++) {
      vals.push_back(*dd);
    }
  } else {
    if (!required) {
      for (int ii = 0; ii < nSweeps; ii++) {
        vals.push_back(Radx::missingMetaInt);
      }
      // clearErrStr();
    } else {
      _addErrStr("ERROR - NcfRadxFile::_readSweepVar");
      _addErrStr("  Cannot read variable: ", name);
      _addErrStr(_file.getNc3Error()->get_errmsg());
      iret = -1;
    }
  }
  delete[] data;
  return iret;

}

///////////////////////////////////
// read a sweep variable - string

int NcfRadxFile::_readSweepVar(Nc3Var* &var, const string &name,
                               vector<string> &vals, bool required)

{

  // get var
  
  int nSweeps = _sweepDim->size();
  var = _file.getNc3File()->get_var(name.c_str());
  if (var == NULL) {
    if (!required) {
      for (int ii = 0; ii < nSweeps; ii++) {
        vals.push_back("");
      }
      // clearErrStr();
      return 0;
    } else {
      _addErrStr("ERROR - NcfRadxFile::_readSweepVar");
      _addErrStr("  Cannot read variable, name: ", name);
      _addErrStr(_file.getNc3Error()->get_errmsg());
      return -1;
    }
  }

  // check sweep dimension

  if (var->num_dims() < 2) {
    _addErrStr("ERROR - NcfRadxFile::_readSweepVar");
    _addErrStr("  variable name: ", name);
    _addErrStr("  variable has fewer than 2 dimensions");
    return -1;
  }
  Nc3Dim *sweepDim = var->get_dim(0);
  if (sweepDim != _sweepDim) {
    _addErrStr("ERROR - NcfRadxFile::_readSweepVar");
    _addErrStr("  variable name: ", name);
    _addErrStr("  variable has incorrect first dimension, dim name: ",
               sweepDim->name());
    _addErrStr("  should be: ", SWEEP);
    return -1;
  }
  Nc3Dim *stringLenDim = var->get_dim(1);
  if (stringLenDim == NULL) {
    _addErrStr("ERROR - NcfRadxFile::_readSweepVar");
    _addErrStr("  variable name: ", name);
    _addErrStr("  variable has NULL second dimension");
    _addErrStr("  should be a string length dimension");
    return -1;
  }

  Nc3Type ntype = var->type();
  if (ntype != nc3Char) {
    _addErrStr("ERROR - NcfRadxFile::_readSweepVar");
    _addErrStr("  Incorrect variable type");
    _addErrStr("  Expecting char");
    _addErrStr("  Found: ", Nc3xFile::ncTypeToStr(ntype));
    return -1;
  }

  // load up data

  int stringLen = stringLenDim->size();
  int nChars = nSweeps * stringLen;
  char *cvalues = new char[nChars];
  if (var->get(cvalues, nSweeps, stringLen)) {
    // replace white space with nulls
    for (int ii = 0; ii < nChars; ii++) {
      if (isspace(cvalues[ii])) {
        cvalues[ii] = '\0';
      }
    }
    // ensure null termination
    char *cv = cvalues;
    char *cval = new char[stringLen+1];
    for (int ii = 0; ii < nSweeps; ii++, cv += stringLen) {
      memcpy(cval, cv, stringLen);
      cval[stringLen] = '\0';
      vals.push_back(string(cval));
    }
    delete[] cval;
  } else {
    _addErrStr("ERROR - NcfRadxFile::_readSweepVar");
    _addErrStr("  Cannot read variable: ", name);
    _addErrStr(_file.getNc3Error()->get_errmsg());
    return -1;
  }
  delete[] cvalues;

  return 0;

}

///////////////////////////////////
// get a sweep variable
// returns NULL on failure

Nc3Var* NcfRadxFile::_getSweepVar(const string &name, bool required)

{
  
  // get var
  
  Nc3Var *var = _file.getNc3File()->get_var(name.c_str());
  if (var == NULL) {
    if (required) {
      _addErrStr("ERROR - NcfRadxFile::_getSweepVar");
      _addErrStr("  Cannot read variable, name: ", name);
      _addErrStr(_file.getNc3Error()->get_errmsg());
    }
    return NULL;
  }

  // check sweep dimension

  if (var->num_dims() < 1) {
    if (required) {
      _addErrStr("ERROR - NcfRadxFile::_getSweepVar");
      _addErrStr("  variable name: ", name);
      _addErrStr("  variable has no dimensions");
    }
    return NULL;
  }
  Nc3Dim *sweepDim = var->get_dim(0);
  if (sweepDim != _sweepDim) {
    if (required) {
      _addErrStr("ERROR - NcfRadxFile::_getSweepVar");
      _addErrStr("  variable name: ", name);
      _addErrStr("  variable has incorrect dimension, dim name: ",
                 sweepDim->name());
      _addErrStr("  should be: ", SWEEP);
    }
    return NULL;
  }

  return var;

}

///////////////////////////////////
// get calibration time
// returns -1 on failure

int NcfRadxFile::_readCalTime(const string &name, Nc3Var* &var,
                              int index, time_t &val)

{

  var = _file.getNc3File()->get_var(name.c_str());

  if (var == NULL) {
    _addErrStr("ERROR - NcfRadxFile::_readCalTime");
    _addErrStr("  cal variable name: ", name);
    _addErrStr("  Cannot read calibration time");
    _addErrStr(_file.getNc3Error()->get_errmsg());
    return -1;
  }

  // check cal dimension

  if (var->num_dims() < 2) {
    _addErrStr("ERROR - NcfRadxFile::_readCalTime");
    _addErrStr("  variable name: ", name);
    _addErrStr("  variable has fewer than 2 dimensions");
    return -1;
  }

  Nc3Dim *rCalDim = var->get_dim(0);
  if (rCalDim != _calDim) {
    _addErrStr("ERROR - NcfRadxFile::_readCalTime");
    _addErrStr("  variable name: ", name);
    _addErrStr("  variable has incorrect first dimension, dim name: ", 
               rCalDim->name());
    _addErrStr("  should be: ", R_CALIB);
    return -1;
  }

  Nc3Dim *stringLenDim = var->get_dim(1);
  if (stringLenDim == NULL) {
    _addErrStr("ERROR - NcfRadxFile::_readCalTime");
    _addErrStr("  variable name: ", name);
    _addErrStr("  variable has NULL second dimension");
    _addErrStr("  should be a string length dimension");
    return -1;
  }
  
  Nc3Type ntype = var->type();
  if (ntype != nc3Char) {
    _addErrStr("ERROR - NcfRadxFile::_readCalTime");
    _addErrStr("  Incorrect variable type");
    _addErrStr("  Expecting char");
    _addErrStr("  Found: ", Nc3xFile::ncTypeToStr(ntype));
    return -1;
  }

  // load up data
  
  int nCals = _calDim->size();
  if (index > nCals - 1) {
    _addErrStr("ERROR - NcfRadxFile::_readCalTime");
    _addErrStr("  requested index too high");
    _addErrStr("  cal variable name: ", name);
    _addErrInt("  requested index: ", index);
    _addErrInt("  n cals available: ", nCals);
    return -1;
  }

  int stringLen = stringLenDim->size();
  int nChars = nCals * stringLen;
  char *cvalues = new char[nChars];
  vector<string> times;
  if (var->get(cvalues, nCals, stringLen)) {
    char *cv = cvalues;
    char *cval = new char[stringLen+1];
    for (int ii = 0; ii < nCals; ii++, cv += stringLen) {
      // ensure null termination
      memcpy(cval, cv, stringLen);
      cval[stringLen] = '\0';
      times.push_back(string(cval));
      cv[stringLen-1] = '\0';
    }
    delete[] cval;
  } else {
    _addErrStr("ERROR - NcfRadxFile::_readCalTime");
    _addErrStr("  Cannot read variable: ", name);
    _addErrStr(_file.getNc3Error()->get_errmsg());
    delete[] cvalues;
    return -1;
  }

  const char *timeStr = times[index].c_str();
  int year, month, day, hour, min, sec;
  if (sscanf(timeStr, "%4d-%2d-%2dT%2d:%2d:%2dZ",
             &year, &month, &day, &hour, &min, &sec) != 6) {
    _addErrStr("ERROR - NcfRadxFile::_readCalTime");
    _addErrStr("  Cannot parse cal time string: ", timeStr);
    delete[] cvalues;
    return -1;
  }
  delete[] cvalues;
  RadxTime ctime(year, month, day, hour, min, sec);
  val = ctime.utime();

  return 0;

}

///////////////////////////////////
// get calibration variable
// returns -1 on failure

int NcfRadxFile::_readCalVar(const string &name, Nc3Var* &var,
                             int index, double &val, bool required)
  
{

  val = Radx::missingMetaDouble;
  var = _file.getNc3File()->get_var(name.c_str());

  if (var == NULL) {
    if (required) {
      _addErrStr("WARNING - NcfRadxFile::_readCalVar");
      _addErrStr("  cal variable name: ", name);
      _addErrStr("  Cannot read calibration variable");
      _addErrStr(_file.getNc3Error()->get_errmsg());
    }
    return -1;
  }

  if (var->num_vals() < index-1) {
    _addErrStr("ERROR - NcfRadxFile::_readCalVar");
    _addErrStr("  requested index too high");
    _addErrStr("  cal variable name: ", name);
    _addErrInt("  requested index: ", index);
    _addErrInt("  n cals available: ", var->num_vals());
    return -1;
  }

  val = var->as_double(index);

  return 0;

}

//////////////////////////////////////////////////////////////
// Add fl64 fields to _raysFromFile
// The _raysFromFile array has previously been set up by _createRays()
// Returns 0 on success, -1 on failure

int NcfRadxFile::_addFl64FieldToRays(Nc3Var* var,
                                     const string &name,
                                     const string &units,
                                     double scale, double offset,
                                     bool isQualifier)
  
{

  // get data from array

  size_t nData = _nPoints;
  if (isQualifier) {
    nData = _nTimesInFile;
  }
  Radx::fl64 *data = new Radx::fl64[nData];
  int iret = 0;
  if (isQualifier) {
    iret = !var->get(data, _nTimesInFile);
  } else if (_readFieldMt(_file.getNc3File()->id(), var, data, NC_DOUBLE,
                          _nGatesVary ? _nPoints : _nTimesInFile,
                          _nGatesVary ? 0 : _nRangeInFile)) {
    iret = 0;
  } else if (_nGatesVary) {
    iret = !var->get(data, _nPoints);
  } else {
    iret = !var->get(data, _nTimesInFile, _nRangeInFile);
  }
  if (iret) {
    delete[] data;
    return -1;
  }

  // set missing value

  Radx::fl64 missingVal = Radx::missingFl64;
  Nc3Att *missingValueAtt = var->get_att(MISSING_VALUE);
  if (missingValueAtt != NULL) {
    missingVal = missingValueAtt->as_double(0);
    delete missingValueAtt;
  } else {
    missingValueAtt = var->get_att(FILL_VALUE);
    if (missingValueAtt != NULL) {
      missingVal = missingValueAtt->as_double(0);
      delete missingValueAtt;
    }
  }

  // reset nans to missing
  
  for (size_t ii = 0; ii < nData; ii++) {
    if (!std::isfinite(data[ii])) {
      data[ii] = missingVal;
    }
  }

  // apply scale and bias if needed

  if (scale != 0.0) {
    if (scale != 1.0 || offset != 0.0) {
      for (size_t ii = 0; ii < nData; ii++) {
        if (data[ii] != missingVal) {
          data[ii] = data[ii] * scale + offset;
        }
      } // ii
    }
  }

  // load field on rays

  for (size_t ii = 0; ii < _raysToRead.size(); ii++) {
    
    size_t rayIndex = _raysToRead[ii].indexInFile;

    if (rayIndex > _nTimesInFile - 1) {
      cerr << "WARNING - NcfRadxFile::_addFl64FieldToRays" << endl;
      cerr << "  Trying to access ray beyond data" << endl;
      cerr << "  Trying to read ray index: " << rayIndex << endl;
      cerr << "  nTimesInFile: " << _nTimesInFile << endl;
      cerr << "  skipping ...." << endl;
      continue;
    }
    
    RadxField *field = NULL;
    if (isQualifier) {
      field = _raysFromFile[ii]->addField(name, units, 1,
                                          missingVal,
                                          data + rayIndex,
                                          true, true);
    } else {
      int nGates = _nRangeInFile;
      int startIndex = rayIndex * _nRangeInFile;
      if (_nGatesVary) {
        nGates = _rayNGates[rayIndex];
        startIndex = _rayStartIndex[rayIndex];
      }
      field = _raysFromFile[ii]->addField(name, units, nGates,
                                          missingVal,
                                          data + startIndex,
                                          true, false);
    }

    _setFieldAttributes(field, isQualifier);
    field->copyRangeGeom(_geom);
    
  }
  
  delete[] data;
  return 0;
  
}

//////////////////////////////////////////////////////////////
// Add fl32 fields to _raysFromFile
// The _raysFromFile array has previously been set up by _createRays()
// Returns 0 on success, -1 on failure

int NcfRadxFile::_addFl32FieldToRays(Nc3Var* var,
                                     const string &name,
                                     const string &units,
                                     double scale, double offset,
                                     bool isQualifier)
  
{
 
  // get data from array

  size_t nData = _nPoints;
  if (isQualifier) {
    nData = _nTimesInFile;
  }
  Radx::fl32 *data = new Radx::fl32[nData];
  int iret = 0;
  if (isQualifier) {
    iret = !var->get(data, _nTimesInFile);
  } else if (_readFieldMt(_file.getNc3File()->id(), var, data, NC_FLOAT,
                          _nGatesVary ? _nPoints : _nTimesInFile,
                          _nGatesVary ? 0 : _nRangeInFile)) {
    iret = 0;
  } else if (_nGatesVary) {
    iret = !var->get(data, _nPoints);
  } else {
    iret = !var->get(data, _nTimesInFile, _nRangeInFile);
  }
  if (iret) {
    delete[] data;
    return -1;
  }

  // set missing value

  Radx::fl32 missingVal = Radx::missingFl32;
  Nc3Att *missingValueAtt = var->get_att(MISSING_VALUE);
  if (missingValueAtt != NULL) {
    missingVal = missingValueAtt->as_double(0);
    delete missingValueAtt;
  } else {
    missingValueAtt = var->get_att(FILL_VALUE);
    if (missingValueAtt != NULL) {
      missingVal = missingValueAtt->as_double(0);
      delete missingValueAtt;
    }
  }
  
  // reset nans to missing
  
  for (size_t ii = 0; ii < nData; ii++) {
    if (!std::isfinite(data[ii])) {
      data[ii] = missingVal;
    }
  }

  // apply scale and bias if needed

  if (scale != 0.0) {
    if (scale != 1.0 || offset != 0.0) {
      for (size_t ii = 0; ii < nData; ii++) {
        if (data[ii] != missingVal) {
          data[ii] = data[ii] * scale + offset;
        }
      } // ii
    }
  }

  // load field on rays

  for (size_t ii = 0; ii < _raysToRead.size(); ii++) {
    
    size_t rayIndex = _raysToRead[ii].indexInFile;

    if (rayIndex > _nTimesInFile - 1) {
      cerr << "WARNING - NcfRadxFile::_addFl32FieldToRays" << endl;
      cerr << "  Trying to access ray beyond data" << endl;
      cerr << "  Trying to read ray index: " << rayIndex << endl;
      cerr << "  nTimesInFile: " << _nTimesInFile << endl;
      cerr << "  skipping ...." << endl;
      continue;
    }
    
    RadxField *field = NULL;
    if (isQualifier) {
      field = _raysFromFile[ii]->addField(name, units, 1,
                                          missingVal,
                                          data + rayIndex,
                                          true, true);
    } else {
      int nGates = _nRangeInFile;
      int startIndex = rayIndex * _nRangeInFile;
      if (_nGatesVary) {
        nGates = _rayNGates[rayIndex];
        startIndex = _rayStartIndex[rayIndex];
      }
      field = _raysFromFile[ii]->addField(name, units, nGates,
                                          missingVal,
                                          data + startIndex,
                                          true, false);
    }

    _setFieldAttributes(field, isQualifier);
    field->copyRangeGeom(_geom);

  }
  
  delete[] data;
  return 0;
  
}

//////////////////////////////////////////////////////////////
// Add si32 fields to _raysFromFile
// The _raysFromFile array has previously been set up by _createRays()
// Returns 0 on success, -1 on failure

int NcfRadxFile::_addSi32FieldToRays(Nc3Var* var,
                                     const string &name,
                                     const string &units,
                                     double scale, double offset,
                                     bool isQualifier)
  
{

  // get data from array

  size_t nData = _nPoints;
  if (isQualifier) {
    nData = _nTimesInFile;
  }
  Radx::si32 *data = new Radx::si32[nData];
  int iret = 0;
  if (isQualifier) {
    iret = !var->get(data, _nTimesInFile);
  } else if (_readFieldMt(_file.getNc3File()->id(), var, data, NC_INT,
                          _nGatesVary ? _nPoints : _nTimesInFile,
                          _nGatesVary ? 0 : _nRangeInFile)) {
    iret = 0;
  } else if (_nGatesVary) {
    iret = !var->get(data, _nPoints);
  } else {
    iret = !var->get(data, _nTimesInFile, _nRangeInFile);
  }
  if (iret) {
    delete[] data;
    return -1;
  }

  // set missing value

  Radx::si32 missingVal = Radx::missingSi32;
  Nc3Att *missingValueAtt = var->get_att(MISSING_VALUE);
  if (missingValueAtt != NULL) {
    missingVal = missingValueAtt->as_int(0);
    delete missingValueAtt;
  } else {
    missingValueAtt = var->get_att(FILL_VALUE);
    if (missingValueAtt != NULL) {
      missingVal = missingValueAtt->as_int(0);
      delete missingValueAtt;
    }
  }
  
  // load field on rays

  for (size_t ii = 0; ii < _raysToRead.size(); ii++) {
    
    size_t rayIndex = _raysToRead[ii].indexInFile;

    if (rayIndex > _nTimesInFile - 1) {
      cerr << "WARNING - NcfRadxFile::_addSi32FieldToRays" << endl;
      cerr << "  Trying to access ray beyond data" << endl;
      cerr << "  Trying to read ray index: " << rayIndex << endl;
      cerr << "  nTimesInFile: " << _nTimesInFile << endl;
      cerr << "  skipping ...." << endl;
      continue;
    }
    
    RadxField *field = NULL;
    if (isQualifier) {
      field = _raysFromFile[ii]->addField(name, units, 1,
                                          missingVal,
                                          data + rayIndex,
                                          scale, offset,
                                          true, true);
    } else {
      int nGates = _nRangeInFile;
      int startIndex = rayIndex * _nRangeInFile;
      if (_nGatesVary) {
        nGates = _rayNGates[rayIndex];
        startIndex = _rayStartIndex[rayIndex];
      }
      field = _raysFromFile[ii]->addField(name, units, nGates,
                                          missingVal,
                                          data + startIndex,
                                          scale, offset,
                                          true, false);
    }

    
    _setFieldAttributes(field, isQualifier);
    field->copyRangeGeom(_geom);

  }
  
  delete[] data;
  return 0;
  
}

//////////////////////////////////////////////////////////////
// Add si16 fields to _raysFromFile
// The _raysFromFile array has previously been set up by _createRays()
// Returns 0 on success, -1 on failure

int NcfRadxFile::_addSi16FieldToRays(Nc3Var* var,
                                     const string &name,
                                     const string &units,
                                     double scale, double offset,
                                     bool isQualifier)
  
{

  // get data from array

  size_t nData = _nPoints;
  if (isQualifier) {
    nData = _nTimesInFile;
  }
  Radx::si16 *data = new Radx::si16[nData];
  int iret = 0;
  if (isQualifier) {
    iret = !var->get(data, _nTimesInFile);
  } else if (_readFieldMt(_file.getNc3File()->id(), var, data, NC_SHORT,
                          _nGatesVary ? _nPoints : _nTimesInFile,
                          _nGatesVary ? 0 : _nRangeInFile)) {
    iret = 0;
  } else if (_nGatesVary) {
    iret = !var->get(data, _nPoints);
  } else {
    iret = !var->get(data, _nTimesInFile, _nRangeInFile);
  }
  if (iret) {
    delete[] data;
    return -1;
  }

  // set missing value

  Radx::si16 missingVal = Radx::missingSi16;
  Nc3Att *missingValueAtt = var->get_att(MISSING_VALUE);
  if (missingValueAtt != NULL) {
    missingVal = missingValueAtt->as_short(0);
    delete missingValueAtt;
  } else {
    missingValueAtt = var->get_att(FILL_VALUE);
    if (missingValueAtt != NULL) {
      missingVal = missingValueAtt->as_short(0);
      delete missingValueAtt;
    }
  }
  
  // load field on rays

  for (size_t ii = 0; ii < _raysToRead.size(); ii++) {
    
    size_t rayIndex = _raysToRead[ii].indexInFile;

    if (rayIndex > _nTimesInFile - 1) {
      cerr << "WARNING - NcfRadxFile::_addSi16FieldToRays" << endl;
      cerr << "  Trying to access ray beyond data" << endl;
      cerr << "  Trying to read ray index: " << rayIndex << endl;
      cerr << "  nTimesInFile: " << _nTimesInFile << endl;
      cerr << "  skipping ...." << endl;
      continue;
    }
    
    RadxField *field = NULL;
    if (isQualifier) {
      field = _raysFromFile[ii]->addField(name, units, 1,
                                          missingVal,
                                          data + rayIndex,
                                          scale, offset,
                                          true, true);
    } else {
      int nGates = _nRangeInFile;
      int startIndex = rayIndex * _nRangeInFile;
      if (_nGatesVary) {
        nGates = _rayNGates[rayIndex];
        startIndex = _rayStartIndex[rayIndex];
      }
      field = _raysFromFile[ii]->addField(name, units, nGates,
                                          missingVal,
                                          data + startIndex,
                                          scale, offset,
                                          true, false);
    }

    _setFieldAttributes(field, isQualifier);
    field->copyRangeGeom(_geom);

  }
  
  delete[] data;
  return 0;
  
}

//////////////////////////////////////////////////////////////
// Add ui16 fields to _raysFromFile
// The _raysFromFile array has previously been set up by _createRays()
// The data will be converted to floats because unsigned shorts are
// not supported by Radx classes.
// Returns 0 on success, -1 on failure

int NcfRadxFile::_addUi16FieldToRays(Nc3Var* var,
                                     const string &name,
                                     const string &units,
                                     double scale, double offset,
                                     bool isQualifier)
  
{

  // get data from array

  size_t nData = _nPoints;
  if (isQualifier) {
    nData = _nTimesInFile;
  }
  Radx::ui16 *udata = new Radx::ui16[nData];
  int iret = 0;
  if (isQualifier) {
    iret = !var->get(udata, _nTimesInFile);
  } else if (_readFieldMt(_file.getNc3File()->id(), var, udata, NC_USHORT,
                          _nGatesVary ? _nPoints : _nTimesInFile,
                          _nGatesVary ? 0 : _nRangeInFile)) {
    iret = 0;
  } else if (_nGatesVary) {
    iret = !var->get(udata, _nPoints);
  } else {
    iret = !var->get(udata, _nTimesInFile, _nRangeInFile);
  }
  if (iret) {
    delete[] udata;
    return -1;
  }
  
  // set missing value

  int missingVal = 65535;
  Nc3Att *missingValAtt = var->get_att(MISSING_VALUE);
  if (missingValAtt != NULL) {
    missingVal = missingValAtt->as_int(0);
    delete missingValAtt;
  } else {
    missingValAtt = var->get_att(FILL_VALUE);
    if (missingValAtt != NULL) {
      missingVal = missingValAtt->as_int(0);
      delete missingValAtt;
    }
  }

  // convert unsigned shorts to floats
  
  Radx::fl32 *fdata = new Radx::fl32[nData];
  Radx::fl32 missingFloat = Radx::missingFl32;
  for (size_t ii = 0; ii < nData; ii++) {
    int uval = udata[ii];
    if (uval == missingVal) {
      fdata[ii] = missingFloat;
    } else {
      fdata[ii] = udata[ii] * scale + offset;
    }
  }
  delete[] udata;
  
  // load field on rays

  for (size_t ii = 0; ii < _raysToRead.size(); ii++) {
    
    size_t rayIndex = _raysToRead[ii].indexInFile;

    if (rayIndex > _nTimesInFile - 1) {
      cerr << "WARNING - NcfRadxFile::_addUi16FieldToRays" << endl;
      cerr << "  Trying to access ray beyond data" << endl;
      cerr << "  Trying to read ray index: " << rayIndex << endl;
      cerr << "  nTimesInFile: " << _nTimesInFile << endl;
      cerr << "  skipping ...." << endl;
      continue;
    }
    
    RadxField *field = NULL;
    if (isQualifier) {
      field = _raysFromFile[ii]->addField(name, units, 1,
                                          missingVal,
                                          fdata + rayIndex,
                                          true, true);
    } else {
      int nGates = _nRangeInFile;
      int startIndex = rayIndex * _nRangeInFile;
      if (_nGatesVary) {
        nGates = _rayNGates[rayIndex];
        startIndex = _rayStartIndex[rayIndex];
      }
      field = _raysFromFile[ii]->addField(name, units, nGates,
                                          missingVal,
                                          fdata + startIndex,
                                          true, false);
    }

    _setFieldAttributes(field, isQualifier);
    field->copyRangeGeom(_geom);
    
  }
  
  delete[] fdata;
  return 0;
  
}

//////////////////////////////////////////////////////////////
// Add si08 fields to _raysFromFile
// The _raysFromFile array has previously been set up by _createRays()
// Returns 0 on success, -1 on failure

int NcfRadxFile::_addSi08FieldToRays(Nc3Var* var,
                                     const string &name,
                                     const string &units,
                                     double scale, double offset,
                                     bool isQualifier)
  
{

  // get data from array

  size_t nData = _nPoints;
  if (isQualifier) {
    nData = _nTimesInFile;
  }
  Radx::si08 *data = new Radx::si08[nData];
  int iret = 0;
  if (isQualifier) {
    iret = !var->get((ncbyte *) data, _nTimesInFile);
  } else if (_readFieldMt(_file.getNc3File()->id(), var, data, NC_BYTE,
                          _nGatesVary ? _nPoints : _nTimesInFile,
                          _nGatesVary ? 0 : _nRangeInFile)) {
    iret = 0;
  } else if (_nGatesVary) {
    iret = !var->get((ncbyte *) data, _nPoints);
  } else {
    iret = !var->get((ncbyte *) data, _nTimesInFile, _nRangeInFile);
  }
  if (iret) {
    delete[] data;
    return -1;
  }

  // set missing value

  Radx::si08 missingVal = Radx::missingSi08;
  Nc3Att *missingValueAtt = var->get_att(MISSING_VALUE);
  if (missingValueAtt != NULL) {
    missingVal = missingValueAtt->as_ncbyte(0);
    delete missingValueAtt;
  } else {
    missingValueAtt = var->get_att(FILL_VALUE);
    if (missingValueAtt != NULL) {
      missingVal = missingValueAtt->as_ncbyte(0);
      delete missingValueAtt;
    }
  }
  
  // load field on rays

  for (size_t ii = 0; ii < _raysToRead.size(); ii++) {
    
    size_t rayIndex = _raysToRead[ii].indexInFile;

    if (rayIndex > _nTimesInFile - 1) {
      cerr << "WARNING - NcfRadxFile::_addSi08FieldToRays" << endl;
      cerr << "  Trying to access ray beyond data" << endl;
      cerr << "  Trying to read ray index: " << rayIndex << endl;
      cerr << "  nTimesInFile: " << _nTimesInFile << endl;
      cerr << "  skipping ...." << endl;
      continue;
    }
    
    RadxField *field = NULL;
    if (isQualifier) {
      field = _raysFromFile[ii]->addField(name, units, 1,
                                          missingVal,
                                          data + rayIndex,
                                          scale, offset,
                                          true, true);
    } else {
      int nGates = _nRangeInFile;
      int startIndex = rayIndex * _nRangeInFile;
      if (_nGatesVary) {
        nGates = _rayNGates[rayIndex];
        startIndex = _rayStartIndex[rayIndex];
      }
      field = _raysFromFile[ii]->addField(name, units, nGates,
                                          missingVal,
                                          data + startIndex,
                                          scale, offset,
                                          true, false);
    }

    _setFieldAttributes(field, isQualifier);
    field->copyRangeGeom(_geom);

  }
  
  delete[] data;
  return 0;
  
}

/////////////////////////////////////////////////////////
// load up the read volume with the data from this object

void NcfRadxFile::_loadReadVolume()
  
{

  _readVol->setOrigFormat("CFRADIAL");
  _readVol->setVolumeNumber(_volumeNumber);
  _readVol->setInstrumentType(_instrumentType);
  _readVol->setPlatformType(_platformType);
  _readVol->setPrimaryAxis(_primaryAxis);
  for (int ii = 0; ii < (int) _raysVol.size(); ii++) {
    _raysVol[ii]->setVolumeNumber(_volumeNumber);
  }

  for (size_t ii = 0; ii < _frequency.size(); ii++) {
    _readVol->addFrequencyHz(_frequency[ii]);
  }

  if (_instrumentType != Radx::INSTRUMENT_TYPE_LIDAR) {
    _readVol->setRadarAntennaGainDbH(_radarAntennaGainDbH);
    _readVol->setRadarAntennaGainDbV(_radarAntennaGainDbV);
    _readVol->setRadarBeamWidthDegH(_radarBeamWidthDegH);
    _readVol->setRadarBeamWidthDegV(_radarBeamWidthDegV);
    if (_radarRxBandwidthHz > 0) {
      _readVol->setRadarReceiverBandwidthMhz(_radarRxBandwidthHz / 1.0e6);
    } else {
      _readVol->setRadarReceiverBandwidthMhz(_radarRxBandwidthHz); // missing
    }
  }

  _readVol->setConvention(_conventions);
  _readVol->setVersion(_version);
  _readVol->setTitle(_title);
  _readVol->setSource(_source);
  _readVol->setHistory(_history);
  _readVol->setInstitution(_institution);
  _readVol->setReferences(_references);
  _readVol->setComment(_comment);
  _readVol->setOrigFormat(_origFormat);
  _readVol->setDriver(_driver);
  _readVol->setCreated(_created);
  _readVol->setStatusXml(_statusXml);
  _readVol->setSiteName(_siteName);
  _readVol->setScanName(_scanName);
  _readVol->setScanId(_scanId);
  _readVol->setInstrumentName(_instrumentName);

  if (_latitude.size() > 0) {
    for (size_t ii = 0; ii < _latitude.size(); ii++) {
      if (_latitude[ii] > -9990) {
        _readVol->setLatitudeDeg(_latitude[ii]);
        break;
      }
    }
  }
  if (_longitude.size() > 0) {
    for (size_t ii = 0; ii < _longitude.size(); ii++) {
      if (_longitude[ii] > -9990) {
        _readVol->setLongitudeDeg(_longitude[ii]);
        break;
      }
    }
  }
  if (_altitude.size() > 0) {
    for (size_t ii = 0; ii < _altitude.size(); ii++) {
      if (_altitude[ii] > -9990) {
        _readVol->setAltitudeKm(_altitude[ii] / 1000.0);
        break;
      }
    }
  }
  if (_altitudeAgl.size() > 0) {
    for (size_t ii = 0; ii < _altitudeAgl.size(); ii++) {
      if (_altitudeAgl[ii] > -9990) {
        _readVol->setSensorHtAglM(_altitudeAgl[ii]);
        break;
      }
    }
  }

  _readVol->copyRangeGeom(_geom);

  if (_correctionsActive) {
    _readVol->setCfactors(_cfactors);
  }

  for (size_t ii = 0; ii < _raysVol.size(); ii++) {
    _readVol->addRay(_raysVol[ii]);
  }

  for (size_t ii = 0; ii < _rCals.size(); ii++) {
    _readVol->addCalib(_rCals[ii]);
  }

  if (_readSetMaxRange) {
    _readVol->setMaxRangeKm(_readMaxRangeKm);
  }
  
  // memory responsibility has passed to the volume object, so clear
  // the vectors without deleting the objects to which they point

  _raysVol.clear();
  _rCals.clear();
  _fields.clear();

  // apply goeref info if applicable

  if (_readApplyGeorefs) {
    _readVol->applyGeorefs();
  }

  // set volume geometry to the predominant

  double predomStartRange, predomGateSpacing;
  _readVol->getPredomRayGeom(predomStartRange, predomGateSpacing);
  _readVol->setRangeGeom(predomStartRange, predomGateSpacing);
  
  // load the sweep information from the rays

  _readVol->loadSweepInfoFromRays();
  
  // load the volume information from the rays

  _readVol->loadVolumeInfoFromRays();
  
  // check for indexed rays, set info on rays

  _readVol->checkForIndexedRays();

}

/////////////////////////////////////////////////////////////
// Compute the fixed angles by averaging the elevation angles
// on the sweeps

void NcfRadxFile::_computeFixedAngles()
  
{

  for (size_t isweep = 0; isweep < _readVol->getNSweeps(); isweep++) {

    RadxSweep &sweep = *_readVol->getSweeps()[isweep];

    double sumElev = 0.0;
    double count = 0.0;

    for (size_t iray = sweep.getStartRayIndex();
         iray <= sweep.getEndRayIndex(); iray++) {
      const RadxRay &ray = *_readVol->getRays()[iray];
      sumElev += ray.getElevationDeg();
      count++;
    }

    double meanElev = sumElev / count;
    double fixedAngle = ((int) (meanElev * 100.0 + 0.5)) / 100.0;

    sweep.setFixedAngleDeg(fixedAngle);
      
    for (size_t iray = sweep.getStartRayIndex();
         iray <= sweep.getEndRayIndex(); iray++) {
      RadxRay &ray = *_readVol->getRays()[iray];
      ray.setFixedAngleDeg(fixedAngle);
    }

  } // isweep

  _readVol->loadFixedAnglesFromSweepsToRays();

}

