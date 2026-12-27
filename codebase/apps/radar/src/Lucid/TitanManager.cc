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
// TitanManager.cc
//
// EOL, NCAR, Boulder CO
//
// Dec 2026
//
/////////////////////////////////////////////////////////////

#include "TitanManager.hh"

#include <algorithm>
#include <iostream>

#include <QTimer>

#include <toolsa/DateTime.hh>

using namespace std;

namespace {

// How far before the timeline's start the days are read from: a day
// file begins with about an hour of the previous day again (the v5
// restart overlap, restart_overlap_period, 1 h by default), so near
// 00 UTC the previous day is read too, for its own copy of those
// scans and their tracks (TitanSnapshot::_buildScans).
constexpr time_t kOverlapMarginSecs = 2 * 3600;

constexpr time_t kSecsPerDay = 86400;

} // namespace

TitanManager::TitanManager(const Params &params, QObject *parent) :
        QObject(parent),
        _params(params),
        _dataDir(params.titan_data_dir),
        _options(TitanDisplayOptions::fromParams(params))
{
  _checkTimer = new QTimer(this);
  int secs = std::max(1, _params.titan_check_interval_secs);
  _checkTimer->setInterval(secs * 1000);
  connect(_checkTimer, &QTimer::timeout, this, [this]() {
    // a check only after a first read, and never on top of a read
    if (!_inFlight && !_pendingValid && !_dayTimes.empty() &&
        !_dataDir.empty()) {
      _request(true);
    }
  });
  _checkTimer->start();
}

/////////////////////////////////////////////////////////////
// A read cannot be interrupted, and a running QThread must not be
// destroyed: wait for the threads (bounded by the read's lock waits),
// with their results dropped.

TitanManager::~TitanManager()
{
  _shuttingDown = true;
  _checkTimer->stop();
  for (TitanReadThread *thread : _threads) {
    thread->wait();
  }
}

void TitanManager::setDataDir(const std::string &dir)
{
  if (dir == _dataDir) {
    return;
  }
  _dataDir = dir;
  _snapshot.reset();
  _states.clear();
  _currentScan = -1;
  if (_selection.valid) {
    _selection = TitanSelection();
    emit selectionChanged();
  }
  emit dataChanged();
  reload();
}

/////////////////////////////////////////////////////////////
// The days for a time span: each 00 UTC from the day of
// (start - margin) to the day of end. A long span (a climatology
// timeline, say) is cut to the latest titan_max_days.

std::vector<time_t> TitanManager::_daysFor(time_t startTime,
                                           time_t endTime) const
{
  vector<time_t> days;
  if (endTime < startTime) {
    return days;
  }
  time_t first = ((startTime - kOverlapMarginSecs) / kSecsPerDay) * kSecsPerDay;
  time_t last = (endTime / kSecsPerDay) * kSecsPerDay;
  for (time_t day = first; day <= last; day += kSecsPerDay) {
    days.push_back(day);
  }
  size_t maxDays = (size_t) std::max(1, _params.titan_max_days);
  if (days.size() > maxDays) {
    days.erase(days.begin(), days.end() - (long) maxDays);
  }
  return days;
}

void TitanManager::setTimeRange(time_t startTime, time_t endTime)
{
  _startTime = startTime;
  _endTime = endTime;
  emit timeRangeChanged();
  vector<time_t> days = _daysFor(startTime, endTime);
  if (days == _dayTimes && _snapshot) {
    return;
  }
  _dayTimes = days;
  _request(false);
}

void TitanManager::reload()
{
  _request(false);
}

void TitanManager::_request(bool checkOnly)
{
  if (_dataDir.empty() || _dayTimes.empty()) {
    return;
  }
  TitanReadRequest request;
  request.dataDir = _dataDir;
  request.dayTimes = _dayTimes;
  if (!checkOnly) {
    // a new request supersedes any result still to come
    _generation++;
  }
  request.generation = _generation;
  request.checkOnly = checkOnly;
  request.previous = _states;
  if (_inFlight) {
    _pending = request;
    _pendingValid = true;
  } else {
    _startRead(request);
  }
}

void TitanManager::_startRead(const TitanReadRequest &request)
{
  TitanReadThread *thread = new TitanReadThread(request, this);
  _threads.insert(thread);
  _inFlight = true;
  if (!request.checkOnly) {
    _setStatus("Reading " + QString::number(request.dayTimes.size()) +
               " day(s)", false);
  }
  // This manager is the GUI-thread context for the result; its
  // destruction cancels the queued call.
  connect(thread, &QThread::finished, this, [this, thread]() {
    _threads.remove(thread);
    TitanReadResult *result = thread->takeResult();
    thread->deleteLater();
    _handleResult(result);
  });
  thread->start();
}

void TitanManager::_handleResult(TitanReadResult *rawResult)
{
  std::unique_ptr<TitanReadResult> result(rawResult);
  _inFlight = false;
  if (_shuttingDown) {
    return;
  }
  // start the pending request, if any; it is newer than this one
  if (_pendingValid) {
    _pendingValid = false;
    _startRead(_pending);
  }
  if (result) {
    _installResult(*result);
  }
  // last, once any new snapshot is installed and pushed to the views
  emit readFinished();
}

// Install a read's snapshot, unless it is stale (a newer request was
// made), a check found no change, or the read failed (the old
// snapshot is kept).

void TitanManager::_installResult(const TitanReadResult &result)
{
  if (result.generation != _generation) {
    return;
  }
  if (result.unchanged) {
    return;
  }

  if (!result.snapshot) {
    _setStatus(QString::fromStdString("TITAN read failed: " + result.error),
               true);
    return;
  }

  _snapshot = result.snapshot;
  _states = result.states;
  // scan indexes are those of the old snapshot; the view sets the
  // current scan again when it draws the new one
  _currentScan = -1;
  const bool selectionLost =
    _selection.valid && _selection.dayIndex(*_snapshot) < 0;
  if (selectionLost) {
    _selection = TitanSelection();
  }

  if (_params.titan_debug) {
    cerr << "TITAN read took " << result.readSecs << " secs" << endl;
    _snapshot->print(cerr, true);
  }

  QString msg;
  if (_snapshot->empty()) {
    msg = "No TITAN scans for the timeline";
  } else {
    msg = QString("%1 scans, %2 to %3")
      .arg(_snapshot->nScans())
      .arg(QString::fromStdString(DateTime::strn(_snapshot->scan(0).time)))
      .arg(QString::fromStdString(
             DateTime::strn(_snapshot->scan(_snapshot->nScans() - 1).time)));
  }
  if (!result.error.empty()) {
    msg += "\n" + QString::fromStdString(result.error);
    cerr << "WARNING - TitanManager: " << result.error << endl;
  }
  _setStatus(msg, !result.error.empty());
  if (selectionLost) {
    emit selectionChanged();
  }
  emit dataChanged();

}

void TitanManager::_setStatus(const QString &message, bool isError)
{
  _status = message;
  _statusIsError = isError;
  emit statusChanged(message, isError);
}

void TitanManager::setOptions(const TitanDisplayOptions &options)
{
  _options = options;
  emit optionsChanged();
}

bool TitanManager::settled() const
{
  if (_dataDir.empty()) {
    return true;
  }
  return !_inFlight && !_pendingValid;
}

void TitanManager::setSelection(const TitanSelection &selection)
{
  if (selection == _selection) {
    return;
  }
  _selection = selection;
  emit selectionChanged();
}

void TitanManager::selectStorm(int iday, int64_t stormIndex)
{
  if (!_snapshot) {
    return;
  }
  TitanSelection sel = TitanSelection::forStorm(*_snapshot, iday, stormIndex);
  if (sel.valid) {
    setSelection(sel);
  }
}

void TitanManager::setCurrentScan(int scanIndex)
{
  if (scanIndex == _currentScan) {
    return;
  }
  _currentScan = scanIndex;
  emit currentScanChanged();
}

TitanSelectedTracks TitanManager::selectedTracks() const
{
  if (!_snapshot) {
    return TitanSelectedTracks();
  }
  return TitanSelectedTracks::resolve(*_snapshot, _selection, _options,
                                      _currentScan);
}
