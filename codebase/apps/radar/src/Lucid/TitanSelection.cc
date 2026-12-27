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
// TitanSelection.cc
//
// EOL, NCAR, Boulder CO
//
// Dec 2026
//
/////////////////////////////////////////////////////////////

#include "TitanSelection.hh"
#include "TitanSnapshot.hh"

#include <algorithm>
#include <limits>
#include <numeric>

using titan_dp::EntryRow;
using titan_dp::TrackSet;
using TrackType = TitanDisplayOptions::TrackType;

TitanSelection TitanSelection::forStorm(const TitanSnapshot &snap, int iday,
                                        int64_t stormIndex)
{
  TitanSelection sel;
  if (iday < 0 || iday >= (int) snap.days().size()) {
    return sel;
  }
  const TitanDay &day = *snap.days()[iday];
  if (!day.ts.hasEntry(stormIndex)) {
    return sel;
  }
  const EntryRow &entry = day.ts.entry(stormIndex);
  sel.valid = true;
  sel.dayTime = day.dayTime;
  sel.complexNum = entry.complex_track_num;
  sel.simpleNum = entry.simple_track_num;
  return sel;
}

int TitanSelection::dayIndex(const TitanSnapshot &snap) const
{
  if (!valid) {
    return -1;
  }
  for (size_t ii = 0; ii < snap.days().size(); ii++) {
    const TitanDay &day = *snap.days()[ii];
    if (day.dayTime != dayTime) {
      continue;
    }
    const TrackSet &ts = day.ts;
    if (!ts.isComplex(complexNum) || simpleNum < 0 ||
        simpleNum >= ts.nSimple() ||
        ts.simple(simpleNum).complex_track_num != complexNum) {
      return -1;
    }
    return (int) ii;
  }
  return -1;
}

namespace {

// Rview's partial track (TitanPartialTrack), on a TrackSet: the simple
// tracks of the complex track that overlap [tStart, tEnd], joined
// through their parent and child links, and the part of that graph
// connected to the target. A simple track's links to its parents
// count only if it starts within the period, and to its children only
// if it ends within it, so a merger or split outside the period does
// not join tracks. Union-find over the simple track numbers.

std::vector<int> partialTrack(const TrackSet &ts, int complexNum,
                              int targetSimple, time_t tStart, time_t tEnd)
{
  std::vector<int> members;
  for (int32_t simpleNum : ts.simplesForComplex(complexNum)) {
    const titan_dp::SimpleTrackRow &st = ts.simple(simpleNum);
    if (st.start_time <= tEnd && st.end_time >= tStart) {
      members.push_back(simpleNum);
    }
  }
  std::sort(members.begin(), members.end());
  if (!std::binary_search(members.begin(), members.end(), targetSimple)) {
    return {};
  }
  auto slot = [&](int simpleNum) -> int {
    auto it = std::lower_bound(members.begin(), members.end(), simpleNum);
    return (it != members.end() && *it == simpleNum) ?
      (int) (it - members.begin()) : -1;
  };

  std::vector<int> parent(members.size());
  std::iota(parent.begin(), parent.end(), 0);
  auto root = [&](int ii) {
    while (parent[ii] != ii) {
      parent[ii] = parent[parent[ii]];
      ii = parent[ii];
    }
    return ii;
  };
  auto join = [&](int aa, int bb) {
    if (aa >= 0 && bb >= 0) {
      parent[root(aa)] = root(bb);
    }
  };

  for (size_t ii = 0; ii < members.size(); ii++) {
    const titan_dp::SimpleTrackRow &st = ts.simple(members[ii]);
    if (st.start_time >= tStart) {
      for (int32_t pp : ts.parentsOf(members[ii])) {
        join((int) ii, slot(pp));
      }
    }
    if (st.end_time <= tEnd) {
      for (int32_t cc : ts.childrenOf(members[ii])) {
        join((int) ii, slot(cc));
      }
    }
  }

  const int targetRoot = root(slot(targetSimple));
  std::vector<int> result;
  for (size_t ii = 0; ii < members.size(); ii++) {
    if (root((int) ii) == targetRoot) {
      result.push_back(members[ii]);
    }
  }
  return result;
}

} // namespace

TitanSelectedTracks TitanSelectedTracks::resolve(const TitanSnapshot &snap,
                                                 const TitanSelection &sel,
                                                 const TitanDisplayOptions &opts,
                                                 int scanIndex)
{
  TitanSelectedTracks out;
  const int iday = sel.dayIndex(snap);
  if (iday < 0) {
    return out;
  }
  out._active = true;
  out._iday = iday;
  out._tStart = std::numeric_limits<time_t>::min();
  out._tEnd = std::numeric_limits<time_t>::max();
  const TrackSet &ts = snap.days()[iday]->ts;

  switch (opts.trackType) {
    case TrackType::kComplex:
      for (int32_t simpleNum : ts.simplesForComplex(sel.complexNum)) {
        out._simples.push_back(simpleNum);
      }
      std::sort(out._simples.begin(), out._simples.end());
      break;
    case TrackType::kSimple:
      out._simples.push_back(sel.simpleNum);
      break;
    case TrackType::kPartial: {
      if (scanIndex < 0 || scanIndex >= snap.nScans()) {
        break;
      }
      const time_t tNow = snap.scan(scanIndex).time;
      out._tStart = tNow - opts.partialPastSecs;
      out._tEnd = tNow + opts.partialFutureSecs;
      out._simples = partialTrack(ts, sel.complexNum, sel.simpleNum,
                                  out._tStart, out._tEnd);
      break;
    }
  }
  return out;
}

bool TitanSelectedTracks::containsSimple(int iday, int simpleNum) const
{
  return _active && iday == _iday &&
    std::binary_search(_simples.begin(), _simples.end(), simpleNum);
}

bool TitanSelectedTracks::contains(int iday, const EntryRow &entry) const
{
  return containsSimple(iday, entry.simple_track_num) &&
    entry.time >= _tStart && entry.time <= _tEnd;
}
