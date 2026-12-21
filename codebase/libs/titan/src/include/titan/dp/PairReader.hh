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
// titan/dp/PairReader.hh
//
// Read a storms file and its tracks file as a consistent pair
// (design doc §4.5).
//
// The two files are written separately: the storms file is appended
// first, then the tracks file is rewritten, so for a moment the
// storms file may hold one scan more than the tracks were built from.
// A reader that wants both uses only the scans up to the smaller
// n_scans_committed of the two.
//
// The tracks file records the commit state of the storms file it was
// built from (storms_n_scans_committed, storms_modify_code). During a
// restart the storms file is truncated and appended again, so for a
// while the tracks file can describe storms data that is no longer
// there: it then records more scans than the storms file holds, or
// the same number with a different modify_code. The reader waits
// briefly and reads both again, since the writer will replace the
// tracks file shortly, and gives up with an error after a few tries.
//
// A file in the TitanData layout written by TitanFile
// (Tstorms2NetCDF) holds both groups in one file and has no commit
// scalars: pass the same path twice.
//
// Mike Dixon, EOL, NCAR, Boulder, CO, USA
// Dec 2026
//
////////////////////////////////////////////////////////////////

#ifndef TITANDP_PAIRREADER_HH
#define TITANDP_PAIRREADER_HH

#include <string>
#include <titan/dp/CommitInfo.hh>
#include <titan/dp/Dataset.hh>
#include <titan/dp/StormsFile.hh>
#include <titan/dp/TrackSet.hh>

namespace titan_dp {

class PairReader {

public:

  struct Options {
    // how long each file open retries while another process holds
    // the file (StormsFile.hh)
    double lockWaitSecs = 30.0;
    // detail rows to load with the storms (StormsFileReader)
    StormsFileReader::Details details = StormsFileReader::Details::kNone;
    // reads of the pair before giving up on an inconsistent pair, and
    // the wait between them
    int maxTries = 5;
    double retryWaitSecs = 0.5;
  };

  PairReader() = default;
  explicit PairReader(const Options &options) : _options(options) {}

  // Read the tracks file into ts and the storms file into ds, and
  // truncate ds to the scans both files cover. The storms of every
  // track entry in ts are then in ds. Returns 0 on success, -1 on
  // error (in errStr()).

  int read(const std::string &stormsPath, const std::string &tracksPath,
           Dataset &ds, TrackSet &ts);

  // commit state of each file, as read

  const CommitInfo &stormsCommitInfo() const { return _stormsCommit; }
  const CommitInfo &tracksCommitInfo() const { return _tracksCommit; }

  // number of scans the storms file holds; ds may hold fewer, if the
  // tracks file is behind

  int nScansInStormsFile() const { return _stormsCommit.nScansCommitted; }

  const std::string &errStr() const { return _errStr; }

private:

  Options _options;
  CommitInfo _stormsCommit;
  CommitInfo _tracksCommit;
  std::string _errStr;

};

} // namespace titan_dp

#endif
