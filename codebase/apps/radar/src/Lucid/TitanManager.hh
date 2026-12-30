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
// TitanManager.hh
//
// The TITAN data for the display (docs/titan/TitanDP_plan.md §4.3):
// which TitanDP days to read, the reads in a worker thread, and the
// current snapshot. Owned by GuiManager; the Titan settings and
// summary windows, the plan-view layer and the time-history window
// read the snapshot from it and follow its signals.
//
// Reads follow ProductMgr's rules: one read in flight, plus the latest
// request pending; a generation number drops the result of a request
// that has been superseded; a new snapshot replaces the old one whole,
// and a failed read keeps the old one. A timer checks the files for
// new data (cheaply, by their commit state) and reads them again when
// they change, so the display follows TitanDP in real time.
//
// EOL, NCAR, Boulder CO
//
// Dec 2026
//
/////////////////////////////////////////////////////////////

#ifndef TitanManager_HH
#define TitanManager_HH

#include <ctime>
#include <memory>
#include <string>
#include <vector>

#include <QObject>
#include <QSet>
#include <QString>

#include "Params.hh"
#include "TitanOptions.hh"
#include "TitanReadThread.hh"
#include "TitanSelection.hh"
#include "TitanSnapshot.hh"

class QTimer;

class TitanManager : public QObject {

  Q_OBJECT

public:

  TitanManager(const Params &params, QObject *parent);
  ~TitanManager() override;

  // the directory of the TitanDP day files; empty: no TITAN data
  const std::string &dataDir() const { return _dataDir; }
  void setDataDir(const std::string &dir);

  // The time span to cover, normally the time controller's timeline.
  // The days read are those it touches, from a little before its
  // start (for the overlap at a day change), at most titan_max_days.
  void setTimeRange(time_t startTime, time_t endTime);
  time_t startTime() const { return _startTime; }
  time_t endTime() const { return _endTime; }

  // read the days again
  void reload();

  // the current snapshot; may be null before the first read
  std::shared_ptr<const TitanSnapshot> snapshot() const { return _snapshot; }

  // the days the current request covers
  const std::vector<time_t> &dayTimes() const { return _dayTimes; }

  // How the storms and tracks are drawn: from the params at the
  // start, then as the dialog sets them.
  const TitanDisplayOptions &options() const { return _options; }
  void setOptions(const TitanDisplayOptions &options);

  // The selected track (§4.5.2). It is kept across new snapshots, and
  // cleared when its day or track is no longer loaded.
  const TitanSelection &selection() const { return _selection; }
  void setSelection(const TitanSelection &selection);
  void clearSelection() { setSelection(TitanSelection()); }

  // Select the track of storm stormIndex of day iday of the current
  // snapshot (a click in the plan view, a row of the track table).
  void selectStorm(int iday, int64_t stormIndex);

  // The scan the plan view shows, as an index in the current
  // snapshot; -1 for none. Set by the plan view as it draws a frame,
  // and reset to -1 when a new snapshot is installed, until the view
  // draws again.
  int currentScan() const { return _currentScan; }
  void setCurrentScan(int scanIndex);

  // the selection resolved at the current scan
  TitanSelectedTracks selectedTracks() const;

  // True when no read is in flight or waiting, so the snapshot is the
  // one the display should show (movie frames and automatic images
  // wait for this). Always true without a data directory.
  bool settled() const;

  bool readInFlight() const { return _inFlight; }
  const QString &status() const { return _status; }
  bool statusIsError() const { return _statusIsError; }

signals:

  // a new snapshot was installed
  void dataChanged();

  // the time span to cover changed (the days read may not have)
  void timeRangeChanged();

  // the display options changed
  void optionsChanged();

  // the selected track changed (or was cleared)
  void selectionChanged();

  // the scan the plan view shows changed
  void currentScanChanged();

  // A read finished, whatever its outcome (emitted after dataChanged):
  // settled() may now be true.
  void readFinished();

  // a read started, finished or failed
  void statusChanged(const QString &message, bool isError);

private:

  const Params &_params;
  std::string _dataDir;
  TitanDisplayOptions _options;
  TitanSelection _selection;
  int _currentScan = -1;
  time_t _startTime = 0;
  time_t _endTime = 0;
  std::vector<time_t> _dayTimes;

  std::shared_ptr<const TitanSnapshot> _snapshot;
  std::vector<TitanDayState> _states;   // what the snapshot was read from

  uint64_t _generation = 0;
  bool _inFlight = false;
  bool _pendingValid = false;
  TitanReadRequest _pending;
  QSet<TitanReadThread *> _threads;
  bool _shuttingDown = false;

  QTimer *_checkTimer = nullptr;

  QString _status;
  bool _statusIsError = false;

  std::vector<time_t> _daysFor(time_t startTime, time_t endTime) const;
  void _request(bool checkOnly);
  void _startRead(const TitanReadRequest &request);
  void _handleResult(TitanReadResult *rawResult);
  void _installResult(const TitanReadResult &result);
  void _setStatus(const QString &message, bool isError);

};

#endif
