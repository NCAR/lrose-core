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
// TitanDPDay.cc
//
// Mike Dixon, EOL, NCAR, P.O.Box 3000, Boulder, CO, 80307-3000, USA
//
// Dec 2026
//
/////////////////////////////////////////////////////////////
//
// One day of TitanDP files, read for TitanServer. See TitanDPDay.hh.
//
/////////////////////////////////////////////////////////////

#include <titan/TitanDPDay.hh>
#include <titan/dp/PairReader.hh>
#include <titan/dp/StormsFile.hh>
#include <titan/dp/TracksFile.hh>
#include <exception>

using namespace std;
using namespace titan_dp;

namespace {

// Details are kept for every scan a request touches, so the window
// must hold a whole day (Dataset.hh). Far more scans than a day has.
constexpr int kDayWindowScans = 1000000;

// A display waits on the read: short lock waits, and a few retries
// while the writer is between the storms append and the tracks
// rewrite (PairReader.hh). About 5 s at most in all.
constexpr double kLockWaitSecs = 2.0;
constexpr int kMaxTries = 4;
constexpr double kRetryWaitSecs = 0.5;

}

TitanDPDay::TitanDPDay() :
        _ds(kDayWindowScans)
{
}

TitanDPDay::~TitanDPDay() = default;

string TitanDPDay::stormsPath(const string &dir, int iday)
{
  return stormsFilePath(dir, (int64_t) iday * 86400);
}

int TitanDPDay::read(const string &dir, int iday)
{

  _errStr.clear();
  _conv.reset();
  _stormsPath = stormsFilePath(dir, (int64_t) iday * 86400);
  _tracksPath = tracksFilePath(dir, (int64_t) iday * 86400);

  PairReader::Options opt;
  opt.lockWaitSecs = kLockWaitSecs;
  opt.details = StormsFileReader::Details::kNone;
  opt.maxTries = kMaxTries;
  opt.retryWaitSecs = kRetryWaitSecs;
  PairReader reader(opt);
  if (reader.read(_stormsPath, _tracksPath, _ds, _ts)) {
    _errStr = "TitanDPDay::read: " + reader.errStr();
    return -1;
  }

  _conv.reset(new TitanDPToV5(_ds, _ts));
  return 0;

}

int TitanDPDay::loadDetails(int iscan)
{
  return loadDetails(vector<int>(1, iscan));
}

int TitanDPDay::loadDetails(const vector<int> &scans)
{
  vector<int> toLoad;
  for (int iscan : scans) {
    if (!_ds.hasDetails(iscan)) {
      toLoad.push_back(iscan);
    }
  }
  if (toLoad.empty()) {
    return 0;
  }
  StormsFileReader reader;
  if (reader.readScanDetails(_stormsPath, _ds, toLoad, kLockWaitSecs)) {
    _errStr = "TitanDPDay::loadDetails: " + reader.errStr();
    return -1;
  }
  return 0;
}
