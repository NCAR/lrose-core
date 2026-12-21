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
// TrackSet.cc
//
// In-memory track state for one day. See titan/dp/TrackSet.hh.
//
// Mike Dixon, EOL, NCAR, Boulder, CO, USA
// Dec 2026
//
////////////////////////////////////////////////////////////////

#include <algorithm>
#include <stdexcept>
#include <string>
#include <utility>
#include <titan/dp/TrackSet.hh>

namespace titan_dp {

void TrackSet::clear()
{
  _simple.clear();
  _simpleEntries.clear();
  _parents.clear();
  _children.clear();
  _entries.clear();
  _entrySet.clear();
  _complex.clear();
  _complexInUse.clear();
  _simplesPerComplex.clear();
  _complexTrackNums.clear();
}

/////////////////////////////////////////////////////////////
// simple tracks

int TrackSet::addSimple()
{
  int simpleNum = (int) _simple.size();
  SimpleTrackRow row;
  row.simple_track_num = simpleNum;
  _simple.push_back(row);
  _simpleEntries.emplace_back();
  _parents.emplace_back();
  _children.emplace_back();

  // the sparse complex table is sized to the number of simple tracks,
  // since a complex track takes the number of a simple track

  _complex.emplace_back();
  _complexInUse.push_back(0);
  _simplesPerComplex.emplace_back();

  return simpleNum;
}

SimpleTrackRow &TrackSet::simple(int simpleNum)
{
  _checkSimple(simpleNum);
  return _simple[simpleNum];
}

const SimpleTrackRow &TrackSet::simple(int simpleNum) const
{
  _checkSimple(simpleNum);
  return _simple[simpleNum];
}

/////////////////////////////////////////////////////////////
// entries

void TrackSet::setEntry(int64_t stormIndex, const EntryRow &entry)
{
  if (stormIndex < 0) {
    throw std::out_of_range("titan_dp::TrackSet::setEntry: negative storm index");
  }
  int simpleNum = entry.simple_track_num;
  _checkSimple(simpleNum);

  if (stormIndex < (int64_t) _entries.size() && _entrySet[stormIndex]) {
    // replacing an entry: it must stay in the same simple track, so
    // the track's entry list is unchanged
    if (_entries[stormIndex].simple_track_num != simpleNum) {
      throw std::logic_error("titan_dp::TrackSet::setEntry: entry for storm " +
                             std::to_string(stormIndex) +
                             " already belongs to another simple track");
    }
    _entries[stormIndex] = entry;
    return;
  }

  // a new entry is appended to its track's list, which must stay in
  // scan order for the derived prev/next links to be right

  std::vector<int64_t> &list = _simpleEntries[simpleNum];
  if (!list.empty() && _entries[list.back()].scan_num >= entry.scan_num) {
    throw std::logic_error("titan_dp::TrackSet::setEntry: entries of simple track " +
                           std::to_string(simpleNum) + " must be set in scan order");
  }

  if (stormIndex >= (int64_t) _entries.size()) {
    _entries.resize(stormIndex + 1);
    _entrySet.resize(stormIndex + 1, 0);
  }
  _entries[stormIndex] = entry;
  _entrySet[stormIndex] = 1;
  list.push_back(stormIndex);
}

bool TrackSet::hasEntry(int64_t stormIndex) const
{
  return stormIndex >= 0 && stormIndex < (int64_t) _entries.size() &&
    _entrySet[stormIndex] != 0;
}

EntryRow &TrackSet::entry(int64_t stormIndex)
{
  _checkEntry(stormIndex);
  return _entries[stormIndex];
}

const EntryRow &TrackSet::entry(int64_t stormIndex) const
{
  _checkEntry(stormIndex);
  return _entries[stormIndex];
}

Span<const int64_t> TrackSet::stormsForSimple(int simpleNum) const
{
  _checkSimple(simpleNum);
  const std::vector<int64_t> &list = _simpleEntries[simpleNum];
  return Span<const int64_t>(list.data(), list.size());
}

/////////////////////////////////////////////////////////////
// parents and children

void TrackSet::addLink(int32_t parentSimple, int32_t childSimple)
{
  _checkSimple(parentSimple);
  _checkSimple(childSimple);
  if (parentSimple == childSimple) {
    throw std::logic_error("titan_dp::TrackSet::addLink: a track can't be its own parent");
  }
  std::vector<int32_t> &children = _children[parentSimple];
  if (std::find(children.begin(), children.end(), childSimple) == children.end()) {
    children.push_back(childSimple);
  }
  std::vector<int32_t> &parents = _parents[childSimple];
  if (std::find(parents.begin(), parents.end(), parentSimple) == parents.end()) {
    parents.push_back(parentSimple);
  }
}

Span<const int32_t> TrackSet::parentsOf(int simpleNum) const
{
  _checkSimple(simpleNum);
  const std::vector<int32_t> &list = _parents[simpleNum];
  return Span<const int32_t>(list.data(), list.size());
}

Span<const int32_t> TrackSet::childrenOf(int simpleNum) const
{
  _checkSimple(simpleNum);
  const std::vector<int32_t> &list = _children[simpleNum];
  return Span<const int32_t>(list.data(), list.size());
}

void TrackSet::setLinks(std::vector<std::vector<int32_t>> parents,
                        std::vector<std::vector<int32_t>> children)
{
  if (parents.size() != _simple.size() || children.size() != _simple.size()) {
    throw std::logic_error("titan_dp::TrackSet::setLinks: one list per simple track needed");
  }

  // Check that the two sides agree, the invariant addLink() keeps:
  // every (parent, child) pair listed once from each side. Sorting
  // the pairs from each side makes it one comparison.
  std::vector<std::pair<int32_t, int32_t>> fromParents, fromChildren;
  for (size_t t = 0; t < _simple.size(); t++) {
    for (int32_t p : parents[t]) {
      _checkSimple(p);
      fromParents.emplace_back(p, (int32_t) t);
    }
    for (int32_t c : children[t]) {
      _checkSimple(c);
      fromChildren.emplace_back((int32_t) t, c);
    }
  }
  std::sort(fromParents.begin(), fromParents.end());
  std::sort(fromChildren.begin(), fromChildren.end());
  if (fromParents != fromChildren ||
      std::adjacent_find(fromParents.begin(), fromParents.end()) != fromParents.end()) {
    throw std::logic_error("titan_dp::TrackSet::setLinks: parent and child lists "
                           "disagree, or repeat a link");
  }
  for (const auto &link : fromParents) {
    if (link.first == link.second) {
      throw std::logic_error("titan_dp::TrackSet::setLinks: a track can't be its own parent");
    }
  }

  _parents = std::move(parents);
  _children = std::move(children);
}

int64_t TrackSet::nParentLinks() const
{
  int64_t n = 0;
  for (const auto &list : _parents) {
    n += (int64_t) list.size();
  }
  return n;
}

int64_t TrackSet::nChildLinks() const
{
  int64_t n = 0;
  for (const auto &list : _children) {
    n += (int64_t) list.size();
  }
  return n;
}

/////////////////////////////////////////////////////////////
// complex tracks

bool TrackSet::isComplex(int complexNum) const
{
  return complexNum >= 0 && complexNum < (int) _complexInUse.size() &&
    _complexInUse[complexNum] != 0;
}

ComplexTrackRow &TrackSet::addComplex(int complexNum)
{
  _checkSimple(complexNum);
  if (_complexInUse[complexNum]) {
    throw std::logic_error("titan_dp::TrackSet::addComplex: complex track " +
                           std::to_string(complexNum) + " already exists");
  }
  ComplexTrackRow row;
  row.complex_track_num = complexNum;
  _complex[complexNum] = row;
  _complexInUse[complexNum] = 1;
  _simplesPerComplex[complexNum].clear();
  _complexTrackNums.push_back(complexNum);
  return _complex[complexNum];
}

ComplexTrackRow &TrackSet::complex(int complexNum)
{
  _checkComplex(complexNum);
  return _complex[complexNum];
}

const ComplexTrackRow &TrackSet::complex(int complexNum) const
{
  _checkComplex(complexNum);
  return _complex[complexNum];
}

void TrackSet::addSimpleToComplex(int simpleNum, int complexNum)
{
  _checkSimple(simpleNum);
  _checkComplex(complexNum);
  std::vector<int32_t> &list = _simplesPerComplex[complexNum];
  if (std::find(list.begin(), list.end(), simpleNum) == list.end()) {
    list.push_back(simpleNum);
  }
  _simple[simpleNum].complex_track_num = complexNum;
  _complex[complexNum].n_simple_tracks = (int32_t) list.size();
}

Span<const int32_t> TrackSet::simplesForComplex(int complexNum) const
{
  _checkComplex(complexNum);
  const std::vector<int32_t> &list = _simplesPerComplex[complexNum];
  return Span<const int32_t>(list.data(), list.size());
}

void TrackSet::sortSimplesForComplex(int complexNum)
{
  _checkComplex(complexNum);
  std::vector<int32_t> &list = _simplesPerComplex[complexNum];
  std::sort(list.begin(), list.end());
}

void TrackSet::removeComplex(int complexNum)
{
  _checkComplex(complexNum);
  _complex[complexNum] = ComplexTrackRow();
  _complexInUse[complexNum] = 0;
  _simplesPerComplex[complexNum].clear();
  _complexTrackNums.erase(std::remove(_complexTrackNums.begin(),
                                      _complexTrackNums.end(), complexNum),
                          _complexTrackNums.end());
}

/////////////////////////////////////////////////////////////
// private

void TrackSet::_checkSimple(int simpleNum) const
{
  if (simpleNum < 0 || simpleNum >= (int) _simple.size()) {
    throw std::out_of_range("titan_dp::TrackSet: simple track " +
                            std::to_string(simpleNum) + " out of range");
  }
}

void TrackSet::_checkComplex(int complexNum) const
{
  if (!isComplex(complexNum)) {
    throw std::out_of_range("titan_dp::TrackSet: complex track " +
                            std::to_string(complexNum) + " does not exist");
  }
}

void TrackSet::_checkEntry(int64_t stormIndex) const
{
  if (!hasEntry(stormIndex)) {
    throw std::out_of_range("titan_dp::TrackSet: no entry for storm " +
                            std::to_string(stormIndex));
  }
}

} // namespace titan_dp
