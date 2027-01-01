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
// TitanHistory.hh
//
// The time history of the selected TITAN track
// (docs/titan/TitanDP_plan.md §4.7): for any storm column, one trace per
// simple track, and one for the family combined, over the track's
// scans; with a forecast from the current scan for the columns that
// have a rate of change in dval_dt.
//
// Combining the family (D5): at each scan, the values of the family's
// storms are combined by a rule per column -- extensive quantities
// (volume, area, mass, flux) summed; maxima (max dBZ, top, hail
// metrics) maxed; minima minned; everything else (fractions, means,
// centroids) volume weighted. The rule comes from a small table by
// column name pattern (titanCombineRule), volume weighted by default.
//
// Built on the GUI thread from the immutable snapshot, for each change
// of data, selection or scan. It keeps a pointer to the snapshot, to
// make the series on demand: whoever holds it must hold the snapshot's
// shared_ptr as long (the time-history canvas holds both).
//
// EOL, NCAR, Boulder CO
//
// Dec 2026
//
/////////////////////////////////////////////////////////////

#ifndef TitanHistory_HH
#define TitanHistory_HH

#include <cstdint>
#include <ctime>
#include <map>
#include <string>
#include <vector>

#include "TitanSnapshot.hh"

class TitanSnapshot;
class TitanSelectedTracks;
struct TitanColumn;

// kLargest: the value of the storm with the most volume (time series)
// or layer area (time-height); for category codes, which cannot be
// averaged
enum class TitanCombine { kSum, kMax, kMin, kVolumeWeighted, kLargest };

// the rule for combining a column over a family's storms
TitanCombine titanCombineRule(const std::string &columnName);
const char *titanCombineLabel(TitanCombine rule);

// One trace: a simple track, or the family combined. Values are NaN
// where missing. The forecast, if any, starts at the current scan.
struct TitanTrace {
  int simpleNum = -1;               // -1 for the family combined
  std::vector<time_t> times;
  std::vector<double> values;
  std::vector<time_t> fcastTimes;
  std::vector<double> fcastValues;
};

// One column's traces
struct TitanHistorySeries {
  std::string spec;       // as asked for: "name" or "name[k]"
  std::string label;      // name, with "[k] label" for a 2-D column
  std::string units;
  bool found = false;     // the column is in the files
  TitanCombine combine = TitanCombine::kVolumeWeighted;
  std::vector<TitanTrace> simples;   // by simple track number
  TitanTrace family;                 // the family combined
};

// A layer column of the family over time and height (a time-height
// panel): at each scan, the family's storms combined layer by layer
// on one height grid. Layer centres are at zMin + iz * dz.
struct TitanTimeHeight {
  std::string spec;
  std::string label;
  std::string units;
  bool found = false;
  TitanCombine combine = TitanCombine::kVolumeWeighted;
  std::vector<time_t> times;
  double zMin = 0.0;
  double dz = 1.0;
  int nLevels = 0;
  std::vector<double> values;   // times.size() x nLevels, NaN if none
  // a column of category codes: its codes and labels, and what they
  // are; else empty
  std::vector<TitanColumn::Category> categories;
  TitanColumn::CategoryKind categoryKind = TitanColumn::CategoryKind::kNone;
  double at(size_t itime, int iz) const {
    return values[itime * nLevels + iz];
  }
};

// A distribution of the family over time (a stacked-distribution
// panel): at each scan, the fraction of the family's volume in each
// bin or class of a 2-D column, or of the dBZ histogram.
struct TitanDistribution {
  std::string spec;
  std::string label;
  bool found = false;
  // the bins: numeric (histogram lower edges, in order) or classes
  std::vector<std::string> binLabels;
  bool ordered = false;
  std::string binUnits;
  // classes with codes (pid_vol_frac): one per bin, and what they are;
  // else empty
  std::vector<TitanColumn::Category> binCategories;
  TitanColumn::CategoryKind categoryKind = TitanColumn::CategoryKind::kNone;
  // dbz_hist: the bin width, for a colour at each bin's centre
  double binWidth = 0.0;
  std::vector<time_t> times;
  std::vector<std::vector<double>> fractions;   // [time][bin], NaN missing
};

class TitanTrackHistory {

public:

  // Build the history of the selected tracks (resolved at the current
  // scan), with forecasts of nSteps steps of stepSecs from the current
  // scan when it falls in the track. Empty if no selection is active.
  static TitanTrackHistory build(const TitanSnapshot &snap,
                                 const TitanSelectedTracks &selected,
                                 int currentScan, int nSteps, int stepSecs);

  bool empty() const { return _simpleStorms.empty(); }
  int iday() const { return _iday; }
  time_t startTime() const { return _tStart; }
  time_t endTime() const { return _tEnd; }
  // the current scan's time, if it falls in the track; else 0
  time_t currentTime() const { return _tNow; }
  int nSimples() const { return (int) _simpleStorms.size(); }
  std::vector<int> simpleNums() const;

  // the scan times of the track, ascending
  std::vector<time_t> scanTimes() const;

  // The traces of a column: spec is "name", or "name[k]" for element
  // k of a 2-D column. Storm columns only (not layer columns).
  TitanHistorySeries series(const std::string &spec) const;

  // The time-height of a layer column ("name" or "name[k]"): the
  // family combined per layer, the means weighted by layer area.
  TitanTimeHeight timeHeight(const std::string &spec) const;

  // The distribution of a 2-D storm column, or of kDbzHist, the
  // reflectivity histogram of the hist table: volume-weighted over
  // the family. Histogram percentages become fractions.
  TitanDistribution distribution(const std::string &spec) const;
  static constexpr const char *kDbzHist = "dbz_hist";

  // parse "name[k]"
  static void parseSpec(const std::string &spec, std::string &name,
                        size_t &index);

private:

  const TitanSnapshot *_snap = nullptr;
  int _iday = -1;
  time_t _tStart = 0, _tEnd = 0, _tNow = 0;
  int _nSteps = 0, _stepSecs = 0;
  // the storms of each simple track in the selection, in time order
  std::map<int, std::vector<int64_t>> _simpleStorms;
  // the family's storms at each scan time
  std::map<time_t, std::vector<int64_t>> _byTime;

  double _combine(const std::vector<double> &values,
                  const std::vector<int64_t> &storms,
                  TitanCombine rule) const;
  static double _combineWeighted(const std::vector<double> &values,
                                 const std::vector<double> &weights,
                                 TitanCombine rule);
  std::vector<double> _volumes(const std::vector<int64_t> &storms) const;
  bool _forecast(const TitanColumn &col, int64_t stormIndex,
                 std::vector<double> &values) const;

};

#endif
