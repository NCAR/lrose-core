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
// CommitInfo.cc
//
// Commit scalars and file-level attributes shared by the storms and
// tracks files. See titan/dp/CommitInfo.hh and FileLayout.hh.
//
// Mike Dixon, EOL, NCAR, Boulder, CO, USA
// Dec 2026
//
////////////////////////////////////////////////////////////////

#include <titan/dp/CommitInfo.hh>
#include <titan/dp/Constants.hh>
#include "FileLayout.hh"
#include "NcSchemaIo.hh"

#include <cstdio>
#include <cstring>
#include <ctime>

namespace titan_dp {

int readCommitInfo(const std::string &path, CommitInfo &info,
                   std::string &errStr, double lockWaitSecs)
{
  try {
    nc::File file;
    int status = nc::openWithRetry(file, path, false, lockWaitSecs);
    nc::check(status, "opening " + path);
    info = layout::getCommitScalars(file.id());
    file.close();
  } catch (const nc::Error &e) {
    errStr = std::string("titan_dp::readCommitInfo: ") + e.what();
    return -1;
  }
  return 0;
}

std::string dayString(int64_t time)
{
  time_t t = (time_t) time;
  struct tm tms;
  gmtime_r(&t, &tms);
  char text[32];
  snprintf(text, sizeof(text), "%.4d%.2d%.2d",
           tms.tm_year + 1900, tms.tm_mon + 1, tms.tm_mday);
  return text;
}

int64_t dayStartTime(const std::string &text)
{
  int year, month, day;
  char extra;
  if (text.size() != 8 ||
      sscanf(text.c_str(), "%4d%2d%2d%c", &year, &month, &day, &extra) != 3 ||
      month < 1 || month > 12 || day < 1 || day > 31) {
    return 0;
  }
  struct tm tms;
  memset(&tms, 0, sizeof(tms));
  tms.tm_year = year - 1900;
  tms.tm_mon = month - 1;
  tms.tm_mday = day;
  return (int64_t) timegm(&tms);
}

namespace layout {

void putFileAtts(int ncid, const std::string &fileType, int64_t dayTime)
{
  nc::putAtt(ncid, NC_GLOBAL, "Conventions", std::string("TitanStormTracking"));
  nc::putAtt(ncid, NC_GLOBAL, "titan_data_model_version", kDataModelVersion);
  nc::putAtt(ncid, NC_GLOBAL, "file_type", fileType);
  nc::putAtt(ncid, NC_GLOBAL, "file_state", std::string("live"));
  nc::putAtt(ncid, NC_GLOBAL, "day", dayString(dayTime));
  nc::putAtt(ncid, NC_GLOBAL, "source", std::string("TitanDP"));
}

void defCommitScalars(int ncid)
{
  nc::Table t;
  t.grp = ncid;
  nc::defSimpleVar<int32_t>(t, kNScansCommitted, "",
                            "number of scans committed: readers use only these");
  nc::defSimpleVar<int32_t>(t, kWriteInProgress, "",
                            "1 while a write is in progress");
  nc::defSimpleVar<int64_t>(t, kModifyCode, "",
                            "changes at every commit");
}

CommitInfo getCommitScalars(int ncid)
{
  CommitInfo info;
  if (nc::findVar(ncid, kNScansCommitted) >= 0) {
    info.nScansCommitted = nc::getScalar<int32_t>(ncid, kNScansCommitted, 0);
  } else {
    info.nScansCommitted = nc::getScalar<int32_t>(ncid, kNScans, 0);
  }
  info.writeInProgress = nc::getScalar<int32_t>(ncid, kWriteInProgress, 0);
  info.modifyCode = nc::getScalar<int64_t>(ncid, kModifyCode, 0);
  return info;
}

void putCommitScalars(int ncid, const CommitInfo &info)
{
  nc::putScalar<int32_t>(ncid, kNScansCommitted, info.nScansCommitted);
  nc::putScalar<int32_t>(ncid, kWriteInProgress, info.writeInProgress);
  nc::putScalar<int64_t>(ncid, kModifyCode, info.modifyCode);
}

int64_t timeNow()
{
  return (int64_t) time(nullptr);
}

} // namespace layout
} // namespace titan_dp
