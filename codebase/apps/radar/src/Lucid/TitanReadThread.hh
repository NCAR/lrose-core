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
/////////////////////////////////////////////////////////////
// TitanReadThread.hh
//
// Reads TitanDP day pairs into a TitanSnapshot, in a worker thread
// (docs/titan/TitanDP_plan.md §4.3), as SymprodReadThread does for the
// symbolic products.
//
// The thread works only on its request and its own snapshot; it never
// touches a GUI object. TitanManager takes the result on the GUI
// thread once the thread has finished, and owns the thread.
//
// A check request (checkOnly) first compares the commit state of the
// day files with the state the current snapshot was read from, and
// reads nothing if no file has changed: the cheap test for new data in
// real time. The files are opened, read and closed, never kept open,
// as the TitanDP writer requires; a file locked by the writer is
// waited for, within bounded waits. NetCDF and HDF5 are not thread
// safe, so each file access holds the lock the field reads share
// (NetcdfLock.hh).
//
// EOL, NCAR, Boulder CO
//
// Dec 2026
//
/////////////////////////////////////////////////////////////

#ifndef TitanReadThread_HH
#define TitanReadThread_HH

#include <ctime>
#include <memory>
#include <string>
#include <vector>

#include <QThread>

#include <titan/dp/CommitInfo.hh>

#include "TitanSnapshot.hh"

// the commit state of a day pair, as last read

struct TitanDayState {
  time_t dayTime = 0;
  bool present = false;     // the storms file existed
  titan_dp::CommitInfo stormsCommit;
  titan_dp::CommitInfo tracksCommit;
};

struct TitanReadRequest {
  std::string dataDir;
  std::vector<time_t> dayTimes;   // 00 UTC of each day, in time order
  uint64_t generation = 0;
  // check first: read only if a day's commit state differs from this
  bool checkOnly = false;
  std::vector<TitanDayState> previous;
};

struct TitanReadResult {
  uint64_t generation = 0;
  bool checkOnly = false;
  bool unchanged = false;       // a check found no change; no snapshot
  std::shared_ptr<TitanSnapshot> snapshot;
  std::vector<TitanDayState> states;
  std::string error;            // empty if every present day was read
  double readSecs = 0.0;        // time taken by the day reads
};

class TitanReadThread : public QThread {

  Q_OBJECT

public:

  TitanReadThread(const TitanReadRequest &request, QObject *parent);

  // the result, once the thread has finished; the caller takes it
  TitanReadResult *takeResult() { return _result.release(); }

protected:

  void run() override;

private:

  TitanReadRequest _request;
  std::unique_ptr<TitanReadResult> _result;

  bool _changed(std::string &error) const;

};

#endif
