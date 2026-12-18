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
// titan/dp/TrackSet.hh
//
// The in-memory track state for one day (design doc §3.1, §5.1):
// track entries, simple tracks with their parents, children and
// entry lists, and complex tracks.
//
// This replaces the v5 track file and its cursor API. Titan's
// tracking reads, modifies and rewrites simple and complex params and
// entries in place; here that is assignment through references.
//
//  - Entries are indexed by storm index (the storm's gprops row), so
//    entry i and gprops row i are the same storm.
//  - Each simple track keeps the list of its entries' storm indexes,
//    in scan order. That replaces the v5 linked list
//    (prev/next_entry_offset), which the serializer derives on write.
//  - Parents and children are ragged lists, changed only through
//    addLink(), so the two sides can't disagree. There is no limit on
//    their number here; the tracking params set the algorithm's limits.
//  - Complex tracks are held as in TitanData: a sparse table indexed
//    by complex_track_num, which is the number of the first simple
//    track in the complex, sized to the number of simple tracks; plus
//    the list of complex track numbers in use (complexTrackNums()) and
//    the simple tracks in each (simplesForComplex()).
//
// Not thread safe. Spans are invalidated by calls that add rows or
// links. Misuse (bad track numbers or storm indexes) throws
// std::out_of_range or std::logic_error.
//
// Mike Dixon, EOL, NCAR, Boulder, CO, USA
// Dec 2026
//
////////////////////////////////////////////////////////////////

#ifndef TITANDP_TRACKSET_HH
#define TITANDP_TRACKSET_HH

#include <cstdint>
#include <vector>
#include <titan/dp/Rows.hh>
#include <titan/dp/Span.hh>

namespace titan_dp {

class TrackSet {

public:

  // Remove all tracks and entries, keeping the params.

  void clear();

  /////////////////////////////////////////////////////////
  // tracking params the tracks are produced with

  TrackingParams &params() { return _params; }
  const TrackingParams &params() const { return _params; }

  /////////////////////////////////////////////////////////
  // simple tracks

  int nSimple() const { return (int) _simple.size(); }

  // Add a simple track; its row is zeroed apart from simple_track_num.
  // Returns the new track's number.

  int addSimple();

  SimpleTrackRow &simple(int simpleNum);
  const SimpleTrackRow &simple(int simpleNum) const;

  /////////////////////////////////////////////////////////
  // entries

  // Set the entry for a storm, and append the storm to the entry
  // list of entry.simple_track_num. A track's entries must be set in
  // scan order. Setting the entry of a storm that already has one
  // replaces it, and must keep the same simple track.

  void setEntry(int64_t stormIndex, const EntryRow &entry);

  bool hasEntry(int64_t stormIndex) const;
  EntryRow &entry(int64_t stormIndex);
  const EntryRow &entry(int64_t stormIndex) const;

  // number of entry rows: one past the highest storm index set

  int64_t nEntries() const { return (int64_t) _entries.size(); }

  // storm indexes of a simple track's entries, in scan order

  Span<const int64_t> stormsForSimple(int simpleNum) const;

  /////////////////////////////////////////////////////////
  // parents and children

  // Record that child descends from parent (a split or merge). Adds
  // each to the other's list, once.

  void addLink(int32_t parentSimple, int32_t childSimple);

  Span<const int32_t> parentsOf(int simpleNum) const;
  Span<const int32_t> childrenOf(int simpleNum) const;

  // Replace all links (readers): parents[t] and children[t] are the
  // lists of simple track t, in order. Both must have nSimple()
  // entries, and agree with each other (p is a parent of c exactly
  // when c is a child of p), with no repeats; throws
  // std::logic_error if not.

  void setLinks(std::vector<std::vector<int32_t>> parents,
                std::vector<std::vector<int32_t>> children);

  // total links, for the ragged array sizes in the file

  int64_t nParentLinks() const;
  int64_t nChildLinks() const;

  /////////////////////////////////////////////////////////
  // complex tracks

  int nComplex() const { return (int) _complexTrackNums.size(); }

  // complex track numbers in use, in the order they were added

  const std::vector<int32_t> &complexTrackNums() const { return _complexTrackNums; }

  bool isComplex(int complexNum) const;

  // Start a complex track. complexNum must be an existing simple track
  // number, not already a complex track. Its row is zeroed apart from
  // complex_track_num.

  ComplexTrackRow &addComplex(int complexNum);

  ComplexTrackRow &complex(int complexNum);
  const ComplexTrackRow &complex(int complexNum) const;

  // Put a simple track into a complex track: appends it to the
  // complex's list, and sets the simple track's complex_track_num and
  // the complex's n_simple_tracks. It is not taken out of the list of
  // a complex track it was in before: at a merge, move the absorbed
  // complex's simple tracks with this, then removeComplex() it.

  void addSimpleToComplex(int simpleNum, int complexNum);

  Span<const int32_t> simplesForComplex(int complexNum) const;

  // Sort a complex track's list of simple tracks into ascending order
  // (as Titan does when it consolidates two complex tracks).

  void sortSimplesForComplex(int complexNum);

  // Remove a complex track (when a merge absorbs it): clears its row
  // and list and frees its number. The simple tracks it held, and
  // their entries, are left for the caller to reassign.

  void removeComplex(int complexNum);

private:

  TrackingParams _params;

  std::vector<SimpleTrackRow> _simple;
  std::vector<std::vector<int64_t>> _simpleEntries;  // per simple track
  std::vector<std::vector<int32_t>> _parents;        // per simple track
  std::vector<std::vector<int32_t>> _children;       // per simple track

  std::vector<EntryRow> _entries;                    // by storm index
  std::vector<uint8_t> _entrySet;                    // by storm index

  // complex tracks, sparse, sized to the number of simple tracks

  std::vector<ComplexTrackRow> _complex;
  std::vector<uint8_t> _complexInUse;
  std::vector<std::vector<int32_t>> _simplesPerComplex;
  std::vector<int32_t> _complexTrackNums;

  void _checkSimple(int simpleNum) const;
  void _checkComplex(int complexNum) const;
  void _checkEntry(int64_t stormIndex) const;

};

} // namespace titan_dp

#endif
