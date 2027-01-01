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
////////////////////////////////////////////////////////////////
// titan/dp/TracksFile.hh
//
// The TitanDP tracks file, YYYYMMDD.titandp.tracks.nc, or
// YYYYMMDD.titandp.tracks.<tag>.nc from retracking (design doc §4.2, §4.4,
// plan D8): the tracks group of the TitanData model (tracking params,
// simple and complex tracks, track entries), for one day.
//
// Written whole after each scan, to a temporary file that is then
// renamed into place, so readers always see a complete file and the
// writer never holds the live file open. Arrays are written compact.
//
// Differences from the TitanData layout (design doc §5, §5.1):
//  - parents and children are ragged arrays (nparents, parents_offset,
//    parents; nchildren, children_offset, children) instead of
//    parent[8] and child[8]
//  - the track entry offsets (prev/this/next/next_scan_entry_offset)
//    and first_entry_offset are int64 values derived from the
//    in-memory entry lists; -1 means none. The reader ignores them.
//  - the commit scalars, as in the storms file, plus
//    storms_n_scans_committed and storms_modify_code: the commit state
//    of the storms file the tracks were built from (design doc §4.5)
//  - entry rows of storms without an entry have simple_track_num -1,
//    and complex rows not in use have complex_track_num -1
//
// Mike Dixon, EOL, NCAR, Boulder, CO, USA
// Dec 2026
//
////////////////////////////////////////////////////////////////

#ifndef TITANDP_TRACKSFILE_HH
#define TITANDP_TRACKSFILE_HH

#include <cstdint>
#include <string>
#include <titan/dp/CommitInfo.hh>
#include <titan/dp/Dataset.hh>
#include <titan/dp/TrackSet.hh>

namespace titan_dp {

// The tracks file name after YYYYMMDD, untagged; a tag goes before
// the ".nc".

inline constexpr const char *kTracksFileExt = "titandp.tracks.nc";

// dir/YYYYMMDD.titandp.tracks.nc, or dir/YYYYMMDD.titandp.tracks.<tag>.nc,
// for the UTC day of time

std::string tracksFilePath(const std::string &dir, int64_t time,
                           const std::string &tag = "");

/////////////////////////////////////////////////////////////
// Writer

class TracksFileWriter {

public:

  struct Options {
    int deflateLevel = 4;
  };

  explicit TracksFileWriter(const std::string &dir, const std::string &tag = "");
  TracksFileWriter(const std::string &dir, const std::string &tag,
                   const Options &options);

  // Write the whole track state ts, built from the scans of ds, to the
  // day's tracks file. storms is the commit state of the storms file
  // after the last scan was appended. n_scans_committed of the tracks
  // file is ds.nScans(). Returns 0 on success, -1 on error, in which
  // case the previous tracks file is left in place.

  int write(const TrackSet &ts, const Dataset &ds, const CommitInfo &storms);

  const std::string &path() const { return _path; }
  const std::string &errStr() const { return _errStr; }

private:

  std::string _dir;
  std::string _tag;
  Options _options;
  std::string _path;
  int64_t _modifyCode = 0;
  std::string _errStr;

};

/////////////////////////////////////////////////////////////
// Reader

class TracksFileReader {

public:

  // Read a tracks file into ts, replacing its contents. Also reads
  // the tracks group of a file in the TitanData layout written by
  // TitanFile (fixed parent/child arrays). Returns 0 on success, -1 on
  // error.

  int read(const std::string &path, TrackSet &ts, double lockWaitSecs = 30.0);

  // commit state of the tracks file, and of the storms file it was
  // built from (zero for a TitanFile file)

  const CommitInfo &commitInfo() const { return _commit; }
  const CommitInfo &stormsCommitInfo() const { return _stormsCommit; }
  const std::string &errStr() const { return _errStr; }

private:

  CommitInfo _commit;
  CommitInfo _stormsCommit;
  std::string _errStr;

};

} // namespace titan_dp

#endif
