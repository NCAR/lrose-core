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
// titan/dp/StormsFile.hh
//
// The TitanDP storms file, YYYYMMDD.titandp.storms.nc (design doc §4.2,
// §4.3): the root scalars, and the scans and storms groups of the
// TitanData model, for one day. Written by appending in place, one
// scan (or a few) at a time, under a commit protocol.
//
// Layout: as TitanData.pdf, plus the commit scalars
// (titan/dp/CommitInfo.hh), offsets and counts as int64, the
// identification params as scalars in the storms group, and CF
// sample_dimension attributes on the gprops count variables. Row
// dimensions are unlimited, and may be longer than the committed data.
//
// Concurrency: one writer per file. HDF5 locks the file while it is
// open, so a reader holding it open blocks the writer, and the
// reverse; both sides retry for a bounded time (plan D7, test T6).
// Readers should open, read and close.
//
// Mike Dixon, EOL, NCAR, Boulder, CO, USA
// Dec 2026
//
////////////////////////////////////////////////////////////////

#ifndef TITANDP_STORMSFILE_HH
#define TITANDP_STORMSFILE_HH

#include <cstdint>
#include <string>
#include <vector>
#include <titan/dp/CommitInfo.hh>
#include <titan/dp/Dataset.hh>

namespace titan_dp {

// The storms file name after YYYYMMDD: the "titandp" makes the format
// plain in a directory listing, and keeps the files apart from those
// of other programs.

inline constexpr const char *kStormsFileExt = "titandp.storms.nc";

// dir/YYYYMMDD.titandp.storms.nc, for the UTC day of time

std::string stormsFilePath(const std::string &dir, int64_t time);

/////////////////////////////////////////////////////////////
// Writer

class StormsFileWriter {

public:

  struct Options {
    // How long to retry opening a file that another process holds
    // (design doc §4.3 suggests about 25% of the scan interval).
    double lockWaitSecs = 30.0;
    int deflateLevel = 4;
  };

  explicit StormsFileWriter(const std::string &dir);
  StormsFileWriter(const std::string &dir, const Options &options);

  // Append the scans of ds that are not committed yet (from
  // ds.nScansCommitted()) to the day's storms file, creating the file
  // for the day's first scan. The commit protocol:
  //   1. set write_in_progress, sync
  //   2. write the new rows, one call per variable per table
  //   3. update the sum_* counts and n_scans_committed, set a new
  //      modify_code, clear write_in_progress
  //   4. sync and close
  // On success, marks the scans committed in ds (which lets ds drop
  // old details) and returns 0.
  //
  // On failure (for example the file stays locked for lockWaitSecs)
  // returns -1: the scans stay uncommitted in ds, keeping their
  // details, and the next call appends them.
  //
  // Restart: after ds.truncateToScans(), the next append writes from
  // the truncated scan count, overwriting the stale rows, and sets the
  // committed counts back (design doc §4.3).
  //
  // DP settings: ds.dpParams() is stored in the storms/dp_params group
  // of a new file. Appending to a file whose stored settings differ
  // fails (errStr says what differs), since they fix the file's class
  // and bin dimensions and the meaning of its columns; unless the
  // append starts from the file's first scan, when the file is made
  // again.
  //
  // The file is named from ds.fileTime(). If that is not set, all
  // scans of ds must be on one UTC day. No scan may be in progress.

  int append(Dataset &ds);

  // file of the last append, and its commit state after a successful
  // append
  const std::string &path() const { return _path; }
  const CommitInfo &commitInfo() const { return _commit; }

  // true if the last failure was a locked file
  bool lastFailureWasLock() const { return _lockFailure; }

  // true if the last failure was a refused append because the DP
  // settings differ from the file's: retrying cannot succeed
  bool lastFailureWasSettings() const { return _settingsFailure; }
  const std::string &errStr() const { return _errStr; }

private:

  std::string _dir;
  Options _options;
  std::string _path;
  CommitInfo _commit;
  bool _lockFailure = false;
  bool _settingsFailure = false;
  std::string _errStr;

};

/////////////////////////////////////////////////////////////
// Reader

class StormsFileReader {

public:

  enum class Details {
    kNone,     // no detail rows
    kWindow,   // the last ds.detailWindowScans() scans (restart)
    kAll       // every scan; use a Dataset with a large enough window
  };

  struct Options {
    double lockWaitSecs = 30.0;
    Details details = Details::kWindow;
  };

  // Read the committed scans of a storms file into ds, replacing its
  // contents, and mark them committed. Also reads files in the
  // TitanData layout written by TitanFile (Tstorms2NetCDF), whose
  // offsets are int32 and which have no commit scalars. Variables the
  // field tables don't have become gprops extension columns (design
  // doc §3.4). Detail rows are read through each storm's stored
  // offsets and counts, so a file need not be compact; in ds they are
  // compact. The DP settings and the layer extension columns (layer
  // variables the field tables don't have) are read too. Returns 0
  // on success, -1 on error.

  int read(const std::string &path, Dataset &ds);
  int read(const std::string &path, Dataset &ds, const Options &options);

  // Load the detail rows of scan iscan of a file already read into ds
  // (printing or retracking, walking forward through the day).

  int readScanDetails(const std::string &path, Dataset &ds, int iscan,
                      double lockWaitSecs = 30.0);

  // The same for several scans, with one open of the file (the
  // TitanServer reads the details of every scan its tracks cross).
  // A scan whose details are held already is read again.

  int readScanDetails(const std::string &path, Dataset &ds,
                      const std::vector<int> &scans,
                      double lockWaitSecs = 30.0);

  const CommitInfo &commitInfo() const { return _commit; }
  const std::string &errStr() const { return _errStr; }

private:

  CommitInfo _commit;
  std::string _errStr;

};

} // namespace titan_dp

#endif
