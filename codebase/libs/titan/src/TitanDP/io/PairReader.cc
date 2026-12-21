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
////////////////////////////////////////////////////////////////
// PairReader.cc
//
// Read a storms file and its tracks file as a consistent pair. See
// titan/dp/PairReader.hh.
//
// Mike Dixon, EOL, NCAR, Boulder, CO, USA
// Dec 2026
//
////////////////////////////////////////////////////////////////

#include <titan/dp/PairReader.hh>
#include <titan/dp/TracksFile.hh>

#include <algorithm>
#include <chrono>
#include <thread>

namespace titan_dp {

int PairReader::read(const std::string &stormsPath,
                     const std::string &tracksPath,
                     Dataset &ds, TrackSet &ts)
{

  _errStr.clear();
  int maxTries = std::max(1, _options.maxTries);

  for (int itry = 0; itry < maxTries; itry++) {

    if (itry > 0) {
      std::this_thread::sleep_for
        (std::chrono::duration<double>(_options.retryWaitSecs));
    }

    // Tracks first: the writer commits the storms file before it
    // rewrites the tracks file, so storms read after tracks are at
    // least as new as the storms the tracks were built from.

    TracksFileReader tracksReader;
    if (tracksReader.read(tracksPath, ts, _options.lockWaitSecs)) {
      _errStr = "PairReader: " + tracksReader.errStr();
      return -1;
    }
    _tracksCommit = tracksReader.commitInfo();
    const CommitInfo builtFrom = tracksReader.stormsCommitInfo();

    StormsFileReader stormsReader;
    StormsFileReader::Options sopt;
    sopt.lockWaitSecs = _options.lockWaitSecs;
    sopt.details = _options.details;
    if (stormsReader.read(stormsPath, ds, sopt)) {
      _errStr = "PairReader: " + stormsReader.errStr();
      return -1;
    }
    _stormsCommit = stormsReader.commitInfo();

    // A TitanFile file records no storms commit state (zero): there is
    // one file, so nothing can be out of step.

    bool titanFile = (builtFrom.nScansCommitted == 0 &&
                      builtFrom.modifyCode == 0);
    if (!titanFile) {
      bool stormsTruncated =
        builtFrom.nScansCommitted > _stormsCommit.nScansCommitted;
      bool stormsRewritten =
        builtFrom.nScansCommitted == _stormsCommit.nScansCommitted &&
        builtFrom.modifyCode != _stormsCommit.modifyCode;
      if (stormsTruncated || stormsRewritten) {
        _errStr = "PairReader: tracks file " + tracksPath +
          " was built from storms data no longer in " + stormsPath +
          " (restart in progress?)";
        continue;
      }
    }

    int nScans = std::min(_stormsCommit.nScansCommitted,
                          _tracksCommit.nScansCommitted);
    nScans = std::min(nScans, ds.nScans());
    if (ds.nScans() > nScans) {
      ds.truncateToScans(nScans);
    }
    _errStr.clear();
    return 0;

  } // itry

  return -1;

}

} // namespace titan_dp
