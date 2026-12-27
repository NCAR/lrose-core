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
// TitanReadThread.cc
//
// EOL, NCAR, Boulder CO
//
// Dec 2026
//
/////////////////////////////////////////////////////////////

#include "TitanReadThread.hh"

#include <QElapsedTimer>

#include <sys/stat.h>

#include <QMutexLocker>

#include <titan/dp/PairReader.hh>
#include <titan/dp/StormsFile.hh>
#include <titan/dp/TracksFile.hh>
#include <toolsa/DateTime.hh>

#include "NetcdfLock.hh"

using namespace std;

namespace {

// Bounded waits for a file the writer holds, as TitanServer uses for
// TitanDP days: a display must not stall for long on a busy file. A
// read that gives up is reported, and the next check tries again.
constexpr double kLockWaitSecs = 2.0;
constexpr int kMaxTries = 4;
constexpr double kRetryWaitSecs = 0.5;

bool fileExists(const string &path)
{
  struct stat st;
  return stat(path.c_str(), &st) == 0;
}

string dayLabel(time_t dayTime)
{
  return DateTime::strn(dayTime).substr(0, 10);
}

} // namespace

TitanReadThread::TitanReadThread(const TitanReadRequest &request,
                                 QObject *parent) :
        QThread(parent),
        _request(request)
{
}

/////////////////////////////////////////////////////////////
// For a check: true if any day's files differ from the state the
// current snapshot was read from (a file appeared or went away, or a
// commit changed). A file that cannot be checked now (locked) counts
// as unchanged; the next check tries again.

bool TitanReadThread::_changed(string &error) const
{
  if (_request.previous.size() != _request.dayTimes.size()) {
    return true;
  }
  for (size_t ii = 0; ii < _request.dayTimes.size(); ii++) {
    const TitanDayState &prev = _request.previous[ii];
    if (prev.dayTime != _request.dayTimes[ii]) {
      return true;
    }
    string stormsPath = titan_dp::stormsFilePath(_request.dataDir,
                                                 prev.dayTime);
    bool present = fileExists(stormsPath);
    if (present != prev.present) {
      return true;
    }
    if (!present) {
      continue;
    }
    string tracksPath = titan_dp::tracksFilePath(_request.dataDir,
                                                 prev.dayTime);
    titan_dp::CommitInfo storms, tracks;
    string err;
    QMutexLocker libraryLock(&netcdfLibraryMutex());
    if (titan_dp::readCommitInfo(stormsPath, storms, err, kLockWaitSecs) ||
        titan_dp::readCommitInfo(tracksPath, tracks, err, kLockWaitSecs)) {
      error = err;
      continue;
    }
    if (storms.modifyCode != prev.stormsCommit.modifyCode ||
        storms.nScansCommitted != prev.stormsCommit.nScansCommitted ||
        tracks.modifyCode != prev.tracksCommit.modifyCode ||
        tracks.nScansCommitted != prev.tracksCommit.nScansCommitted) {
      return true;
    }
  }
  return false;
}

void TitanReadThread::run()
{

  _result.reset(new TitanReadResult);
  TitanReadResult &result = *_result;
  result.generation = _request.generation;
  result.checkOnly = _request.checkOnly;

  if (_request.checkOnly && !_changed(result.error)) {
    result.unchanged = true;
    return;
  }

  // Read each day present. A day that cannot be read is left out and
  // reported; the others are still shown.

  auto snapshot = std::make_shared<TitanSnapshot>();
  titan_dp::PairReader::Options options;
  options.lockWaitSecs = kLockWaitSecs;
  options.maxTries = kMaxTries;
  options.retryWaitSecs = kRetryWaitSecs;
  // Every scan's details (layers, histograms, runs) are read with the
  // storms: the plan view draws runs, and the time histories need the
  // layers of a track's scans. A day reads in well under a second,
  // which is simpler than reading details per scan on demand.
  options.details = titan_dp::StormsFileReader::Details::kAll;
  titan_dp::PairReader reader(options);
  QElapsedTimer timer;
  timer.start();

  for (time_t dayTime : _request.dayTimes) {

    TitanDayState state;
    state.dayTime = dayTime;
    string stormsPath = titan_dp::stormsFilePath(_request.dataDir, dayTime);
    string tracksPath = titan_dp::tracksFilePath(_request.dataDir, dayTime);
    state.present = fileExists(stormsPath);
    if (!state.present) {
      result.states.push_back(state);
      continue;
    }

    auto day = std::make_unique<TitanDay>();
    day->dayTime = dayTime;
    day->stormsPath = stormsPath;
    day->tracksPath = tracksPath;
    // NetCDF/HDF5 are not thread safe: hold the shared lock for this
    // day's read only, so field reads can run between the days
    QMutexLocker libraryLock(&netcdfLibraryMutex());
    int iret = reader.read(stormsPath, tracksPath, day->ds, day->ts);
    libraryLock.unlock();
    if (iret) {
      if (!result.error.empty()) {
        result.error += "\n";
      }
      result.error += "Cannot read " + dayLabel(dayTime) + ": " +
        reader.errStr();
      // an unreadable day is treated as absent, so a later check
      // tries it again
      state.present = false;
      result.states.push_back(state);
      continue;
    }
    day->stormsCommit = reader.stormsCommitInfo();
    day->tracksCommit = reader.tracksCommitInfo();
    state.stormsCommit = day->stormsCommit;
    state.tracksCommit = day->tracksCommit;
    result.states.push_back(state);
    snapshot->addDay(std::move(day));

  }

  snapshot->finish();
  result.snapshot = snapshot;
  result.readSecs = timer.nsecsElapsed() * 1.0e-9;

}
