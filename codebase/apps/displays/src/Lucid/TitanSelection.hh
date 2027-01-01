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
// TitanSelection.hh
//
// The selected TITAN track (docs/titan/TitanDP_plan.md §4.5.2, §4.5.3).
//
// TitanSelection names the track picked: its day and its complex and
// simple track numbers. Track numbers are those of one day's tracks
// file (they restart each day), so the day is part of the name. It is
// a plain value, held by TitanManager, and survives a new snapshot
// (a real-time re-read) as long as the day and track are still there.
//
// TitanSelectedTracks is the selection resolved against a snapshot at
// the scan shown: the simple tracks it includes, over which period.
// For a complex or simple track that does not change with time; a
// partial track follows the current scan, as in Rview.
//
// EOL, NCAR, Boulder CO
//
// Dec 2026
//
/////////////////////////////////////////////////////////////

#ifndef TitanSelection_HH
#define TitanSelection_HH

#include <cstdint>
#include <ctime>
#include <vector>

#include "TitanOptions.hh"

class TitanSnapshot;
namespace titan_dp { struct EntryRow; }

struct TitanSelection {

  bool valid = false;
  time_t dayTime = 0;    // 00 UTC of the day whose tracks file holds it
  int complexNum = -1;
  int simpleNum = -1;    // the simple track of the storm picked

  // The selection of the track of storm stormIndex of day iday; not
  // valid if the storm has no track entry.
  static TitanSelection forStorm(const TitanSnapshot &snap, int iday,
                                 int64_t stormIndex);

  // The index of the selection's day in the snapshot; -1 if the day is
  // not loaded, or the track is not in it.
  int dayIndex(const TitanSnapshot &snap) const;

  bool operator==(const TitanSelection &other) const {
    return valid == other.valid && dayTime == other.dayTime &&
      complexNum == other.complexNum && simpleNum == other.simpleNum;
  }
  bool operator!=(const TitanSelection &other) const {
    return !(*this == other);
  }

};

class TitanSelectedTracks {

public:

  // Resolve a selection, of the type in the options, at scan
  // scanIndex of the snapshot (the partial track's reference time).
  static TitanSelectedTracks resolve(const TitanSnapshot &snap,
                                     const TitanSelection &sel,
                                     const TitanDisplayOptions &opts,
                                     int scanIndex);

  // True when a selection is in force: valid, and its day loaded. The
  // tracks it includes may still be none at this scan (a partial
  // track away from the scan), and then nothing is highlighted.
  bool active() const { return _active; }

  int iday() const { return _iday; }

  // the simple track numbers included, ascending
  const std::vector<int> &simples() const { return _simples; }

  bool containsSimple(int iday, int simpleNum) const;

  // Is this track entry (of a storm of day iday) in the selection:
  // its simple track included, and its time within the period.
  bool contains(int iday, const titan_dp::EntryRow &entry) const;

private:

  bool _active = false;
  int _iday = -1;
  std::vector<int> _simples;
  time_t _tStart = 0;
  time_t _tEnd = 0;

};

#endif
