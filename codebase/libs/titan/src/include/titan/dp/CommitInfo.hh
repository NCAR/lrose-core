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
// titan/dp/CommitInfo.hh
//
// The commit state of a TitanDP storms or tracks file (design doc
// §4.3, §4.5): root scalars n_scans_committed, write_in_progress and
// modify_code.
//
// Readers use only the committed scans. A file whose
// write_in_progress is still set was left by an interrupted write; its
// committed counts are still consistent, and the rows beyond them are
// ignored.
//
// Mike Dixon, EOL, NCAR, Boulder, CO, USA
// Dec 2026
//
////////////////////////////////////////////////////////////////

#ifndef TITANDP_COMMITINFO_HH
#define TITANDP_COMMITINFO_HH

#include <cstdint>
#include <string>

namespace titan_dp {

struct CommitInfo {
  int32_t nScansCommitted = 0;
  int32_t writeInProgress = 0;
  int64_t modifyCode = 0;    // changes at every commit
};

// Read the commit scalars of a file, retrying for up to lockWaitSecs
// while the file is locked by a writer. A file without the scalars
// (the TitanData layout written by TitanFile) gives its n_scans as
// nScansCommitted. Returns 0 on success, -1 on error (in errStr).

int readCommitInfo(const std::string &path, CommitInfo &info,
                   std::string &errStr, double lockWaitSecs = 30.0);

// The UTC day of a time, as YYYYMMDD: the day part of the file names
// (plan D8).

std::string dayString(int64_t time);

// the time of 00:00 UTC on a day given as YYYYMMDD; 0 if text is not
// a valid day

int64_t dayStartTime(const std::string &text);

} // namespace titan_dp

#endif
