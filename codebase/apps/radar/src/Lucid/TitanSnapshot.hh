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
// TitanSnapshot.hh
//
// The TITAN storms and tracks for the days Lucid's timeline covers,
// read from TitanDP day files (docs/titan/TitanDP_plan.md §4.3).
//
// A snapshot is built in a worker thread (TitanReadThread), then
// handed to the GUI thread whole, as a shared_ptr<const TitanSnapshot>,
// and never changed after that: readers on the GUI thread need no
// locking, and a new read replaces the whole snapshot. The titan_dp
// classes are not thread safe, so nothing here is shared with a
// worker once built.
//
// Beyond the titan_dp Dataset and TrackSet of each day, it holds what
// the display needs and the library does not provide:
//
//  - one scan list across the days, in time order, with the overlap
//    scans at the start of a day file dropped when the previous day
//    is loaded (until the day boundary work links the days, a day
//    file repeats the end of the previous day, with its tracks
//    started again); and lookup of a scan by time;
//
//  - one catalog of the storm columns by name: compiled gprops
//    columns, gprops extension columns (1-D and 2-D), track entry
//    columns, and layer columns (compiled and extension), with their
//    units, long names and, for a 2-D column, the labels from
//    dp_params; so a new column needs no change to the display.
//
// EOL, NCAR, Boulder CO
//
// Dec 2026
//
/////////////////////////////////////////////////////////////

#ifndef TitanSnapshot_HH
#define TitanSnapshot_HH

#include <ctime>
#include <functional>
#include <iosfwd>
#include <memory>
#include <string>
#include <vector>

#include <titan/dp/CommitInfo.hh>
#include <titan/dp/Dataset.hh>
#include <titan/dp/TrackSet.hh>

// One day pair, as read

struct TitanDay {

  TitanDay();

  time_t dayTime = 0;          // 00 UTC of the day
  std::string stormsPath;
  std::string tracksPath;

  // Details are kept for every scan once read: the default window of
  // 2 scans suits a writer walking forward, not a display.
  titan_dp::Dataset ds;
  titan_dp::TrackSet ts;

  titan_dp::CommitInfo stormsCommit;
  titan_dp::CommitInfo tracksCommit;

  // the first scan of this day used in the snapshot's scan list (scans
  // before it are overlap scans, covered by the previous day)
  int firstScan = 0;

};

// A scan in the snapshot's scan list

struct TitanScanRef {
  int iday = 0;     // index in TitanSnapshot::days()
  int iscan = 0;    // scan index in that day's Dataset
  time_t time = 0;
};

// A column in the catalog

struct TitanColumn {

  enum class Source {
    kGprops,      // compiled storm column (GpropsRow, dp_ prefixed incl.)
    kGpropsExt,   // gprops extension column
    kEntry,       // compiled track entry column (EntryRow)
    kLayer,       // compiled layer column (LayerRow)
    kLayerExt     // layers extension column
  };

  std::string name;
  std::string units;      // resolved for the grid (km or deg)
  std::string longName;
  Source source = Source::kGprops;
  size_t width = 1;       // values per storm (or per layer); > 1 for 2-D
  std::string dimName;    // dimension of a 2-D column
  std::vector<std::string> labels;   // one per index of a 2-D column,
                                     // from dp_params; may be empty

  // a column of category codes (the layers' pid_dominant and
  // pid_dominant_group): each code with its label, from the tables in
  // dp_params (pid_class_code/label, pid_group_code/label); empty for
  // a column of values
  struct Category {
    int code = 0;
    std::string label;
  };
  std::vector<Category> categories;
  // what the codes are: PID classes (pid_dominant, and the classes of
  // pid_vol_frac, one per index) or PID groups (pid_dominant_group)
  enum class CategoryKind { kNone, kPidClass, kPidGroup };
  CategoryKind categoryKind = CategoryKind::kNone;
  // a column of codes (not a 2-D column of fractions per class)
  bool isCategorical() const { return !categories.empty() && !is2D(); }

  // compiled columns: the value from the row (missing as NaN)
  std::function<double(const titan_dp::GpropsRow &)> gpropsValue;
  std::function<double(const titan_dp::EntryRow &)> entryValue;
  std::function<double(const titan_dp::LayerRow &)> layerValue;

  // extension columns: the column index in the day's column set,
  // which may differ from day to day, so it is looked up by name per
  // day (TitanSnapshot::value)

  bool is2D() const { return width > 1; }
  static const char *sourceLabel(Source source);

};

class TitanSnapshot {

public:

  TitanSnapshot() = default;
  TitanSnapshot(const TitanSnapshot &) = delete;
  TitanSnapshot &operator=(const TitanSnapshot &) = delete;

  // Building, in the worker: add the days in time order, then finish()
  // once, which builds the scan list and the catalog.

  void addDay(std::unique_ptr<TitanDay> day);
  void finish();

  // the days loaded, in time order

  const std::vector<std::unique_ptr<TitanDay>> &days() const { return _days; }
  bool empty() const { return _scans.empty(); }

  // the scans, in time order across the days

  int nScans() const { return (int) _scans.size(); }
  const TitanScanRef &scan(int index) const { return _scans.at(index); }

  // The scan nearest to time t, within maxDiffSecs; -1 if none.
  int scanNear(time_t t, int maxDiffSecs) const;

  // The last scan at or before t; -1 if none.
  int scanAtOrBefore(time_t t) const;

  // The scan shown for a display frame [start, end] centred on mid:
  // the scan nearest mid within the frame; else the latest scan
  // before the frame end, if no more than searchSecs before the
  // frame start; else -1.
  int scanForFrame(time_t start, time_t mid, time_t end,
                   int searchSecs) const;

  // the column catalogs

  const std::vector<TitanColumn> &stormColumns() const { return _stormColumns; }
  const std::vector<TitanColumn> &layerColumns() const { return _layerColumns; }

  // a storm column by name; nullptr if absent
  const TitanColumn *stormColumn(const std::string &name) const;

  // The value of a storm column (not a layer column) for storm
  // stormIndex of day iday, index k of a 2-D column; NaN if missing,
  // if the storm has no track entry (for an entry column), or if the
  // day lacks the column.
  double value(const TitanColumn &col, int iday, int64_t stormIndex,
               size_t k = 0) const;

  // a layer column by name; nullptr if absent
  const TitanColumn *layerColumn(const std::string &name) const;

  // The value of a layer column for layer ilayer (0 is the storm's
  // base layer) of storm stormIndex of day iday, index k of a 2-D
  // column; NaN if missing, out of range, or the day lacks the column.
  double layerValue(const TitanColumn &col, int iday, int64_t stormIndex,
                    int ilayer, size_t k = 0) const;

  // The height (km MSL) of the centre of layer ilayer of a storm: the
  // scan's lowest layer height plus (base_layer + ilayer) layers.
  double layerHeight(int iday, int64_t stormIndex, int ilayer) const;

  // A summary of the days, scans and columns, for the debug output.
  void print(std::ostream &out, bool listColumns) const;

private:

  std::vector<std::unique_ptr<TitanDay>> _days;
  std::vector<TitanScanRef> _scans;
  std::vector<TitanColumn> _stormColumns;
  std::vector<TitanColumn> _layerColumns;

  void _buildScans();
  void _buildCatalog();
  static void _setCategories(TitanColumn &col,
                             const titan_dp::DpParams &dpp);
  std::vector<std::string> _labelsFor(const std::string &dimName) const;

};

#endif
