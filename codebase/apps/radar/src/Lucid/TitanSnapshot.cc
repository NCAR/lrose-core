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
// TitanSnapshot.cc
//
// EOL, NCAR, Boulder CO
//
// Dec 2026
//
/////////////////////////////////////////////////////////////

#include "TitanSnapshot.hh"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <limits>
#include <ostream>
#include <set>
#include <type_traits>

#include <titan/dp/Constants.hh>
#include <titan/dp/Fields.hh>
#include <toolsa/DateTime.hh>

using namespace std;

namespace {

constexpr double kNaN = std::numeric_limits<double>::quiet_NaN();

// A scalar row value as a double, missing as NaN.

template <class T>
double scalarValue(const T &val)
{
  if constexpr (std::is_same_v<T, float>) {
    return (val == titan_dp::kMissingFloat) ? kNaN : (double) val;
  } else if constexpr (std::is_same_v<T, double>) {
    return (val == titan_dp::kMissingDouble) ? kNaN : val;
  } else if constexpr (std::is_same_v<T, int32_t>) {
    return (val == titan_dp::kMissingInt32) ? kNaN : (double) val;
  } else {
    return (val == titan_dp::kMissingInt64) ? kNaN : (double) val;
  }
}

// The compiled columns of a row type, scalar members only (the polygon
// and forecast-weight arrays are not properties to show).

template <class Row>
void addCompiled(vector<TitanColumn> &cols, TitanColumn::Source source,
                 const titan_dp::Grid &grid,
                 std::function<double(const Row &)> TitanColumn::*slot)
{
  titan_dp::forEachField<Row>([&](const titan_dp::FieldInfo &info, auto acc) {
    using V = typename decltype(acc)::value_type;
    if constexpr (std::is_arithmetic_v<V>) {
      TitanColumn col;
      col.name = info.name;
      col.units = titan_dp::resolveUnits(info.units, grid);
      col.longName = info.longName;
      col.source = source;
      col.*slot = [acc](const Row &row) { return scalarValue(acc(row)); };
      cols.push_back(std::move(col));
    }
  });
}

} // namespace

TitanDay::TitanDay() :
        ds(std::numeric_limits<int>::max())
{
}

const char *TitanColumn::sourceLabel(Source source)
{
  switch (source) {
    case Source::kGprops: return "storm";
    case Source::kGpropsExt: return "storm ext";
    case Source::kEntry: return "track entry";
    case Source::kLayer: return "layer";
    case Source::kLayerExt: return "layer ext";
  }
  return "";
}

void TitanSnapshot::addDay(std::unique_ptr<TitanDay> day)
{
  _days.push_back(std::move(day));
}

void TitanSnapshot::finish()
{
  _buildScans();
  _buildCatalog();
}

/////////////////////////////////////////////////////////////
// The scan list. A day file starts with the overlap scans, the end of
// the previous day identified again with its tracks restarted (the v5
// restart). Where the previous day is loaded, its own scans are used
// and the overlap scans of the next day are dropped; otherwise they
// are kept, as the only data for those times. To be replaced by
// following the day links (day boundary design, stage 4).

void TitanSnapshot::_buildScans()
{
  _scans.clear();
  time_t lastTime = 0;
  bool havePrevDay = false;
  time_t prevDayTime = 0;
  for (size_t iday = 0; iday < _days.size(); iday++) {
    TitanDay &day = *_days[iday];
    int nScans = day.ds.nScans();
    day.firstScan = 0;
    bool consecutive = havePrevDay && (day.dayTime - prevDayTime == 86400);
    if (consecutive) {
      while (day.firstScan < nScans &&
             (time_t) day.ds.scan(day.firstScan).time <= lastTime) {
        day.firstScan++;
      }
    }
    for (int iscan = day.firstScan; iscan < nScans; iscan++) {
      TitanScanRef ref;
      ref.iday = (int) iday;
      ref.iscan = iscan;
      ref.time = (time_t) day.ds.scan(iscan).time;
      _scans.push_back(ref);
    }
    if (nScans > 0) {
      lastTime = std::max(lastTime, (time_t) day.ds.scan(nScans - 1).time);
      havePrevDay = true;
      prevDayTime = day.dayTime;
    } else {
      havePrevDay = false;
    }
  }
}

int TitanSnapshot::scanAtOrBefore(time_t t) const
{
  auto it = std::upper_bound(_scans.begin(), _scans.end(), t,
                             [](time_t tt, const TitanScanRef &ref) {
                               return tt < ref.time;
                             });
  if (it == _scans.begin()) {
    return -1;
  }
  return (int) (it - _scans.begin()) - 1;
}

int TitanSnapshot::scanNear(time_t t, int maxDiffSecs) const
{
  int before = scanAtOrBefore(t);
  int best = -1;
  long bestDiff = std::numeric_limits<long>::max();
  for (int ii : { before, before + 1 }) {
    if (ii < 0 || ii >= (int) _scans.size()) {
      continue;
    }
    long diff = std::labs((long) (_scans[ii].time - t));
    if (diff < bestDiff) {
      best = ii;
      bestDiff = diff;
    }
  }
  if (best < 0 || bestDiff > maxDiffSecs) {
    return -1;
  }
  return best;
}

int TitanSnapshot::scanForFrame(time_t start, time_t mid, time_t end,
                                int searchSecs) const
{
  int last = scanAtOrBefore(end);
  if (last < 0) {
    return -1;
  }
  // the scans within the frame run back from last; take the nearest
  // to mid
  int best = -1;
  long bestDiff = std::numeric_limits<long>::max();
  for (int ii = last; ii >= 0 && _scans[ii].time >= start; ii--) {
    long diff = std::labs((long) (_scans[ii].time - mid));
    if (diff < bestDiff) {
      best = ii;
      bestDiff = diff;
    }
  }
  if (best >= 0) {
    return best;
  }
  // none in the frame (frames shorter than the scan interval): the
  // scan before it, if recent enough
  if (_scans[last].time >= start - searchSecs) {
    return last;
  }
  return -1;
}

/////////////////////////////////////////////////////////////
// The column catalogs. The compiled columns are the same in every
// file. The extension columns are those of the files, and may differ
// between days (the settings can change at a day boundary), so the
// catalog is their union, by name, the first day with a column giving
// its width and labels.

void TitanSnapshot::_buildCatalog()
{

  _stormColumns.clear();
  _layerColumns.clear();

  // the grid for resolving units: that of the first scan
  titan_dp::Grid grid;
  for (const auto &day : _days) {
    if (day->ds.nScans() > 0) {
      grid = day->ds.scan(0).grid;
      break;
    }
  }

  addCompiled<titan_dp::GpropsRow>(_stormColumns, TitanColumn::Source::kGprops,
                                   grid, &TitanColumn::gpropsValue);
  addCompiled<titan_dp::EntryRow>(_stormColumns, TitanColumn::Source::kEntry,
                                  grid, &TitanColumn::entryValue);
  addCompiled<titan_dp::LayerRow>(_layerColumns, TitanColumn::Source::kLayer,
                                  grid, &TitanColumn::layerValue);

  set<string> stormNames, layerNames;
  for (const TitanColumn &col : _stormColumns) {
    stormNames.insert(col.name);
  }
  for (const TitanColumn &col : _layerColumns) {
    layerNames.insert(col.name);
  }

  for (size_t iday = 0; iday < _days.size(); iday++) {
    const TitanDay &day = *_days[iday];
    const titan_dp::Grid &dayGrid =
      day.ds.nScans() > 0 ? day.ds.scan(0).grid : grid;
    struct {
      const titan_dp::ExtColumnSet &set;
      TitanColumn::Source source;
      vector<TitanColumn> &cols;
      std::set<string> &names;
    } sets[] = {
      { day.ds.gpropsExt(), TitanColumn::Source::kGpropsExt,
        _stormColumns, stormNames },
      { day.ds.layersExtSchema(), TitanColumn::Source::kLayerExt,
        _layerColumns, layerNames },
    };
    for (auto &ss : sets) {
      for (size_t icol = 0; icol < ss.set.nColumns(); icol++) {
        const titan_dp::ExtColumn &ext = ss.set.column(icol);
        if (!ss.names.insert(ext.name).second) {
          continue;
        }
        TitanColumn col;
        col.name = ext.name;
        col.units = titan_dp::resolveUnits(ext.units, dayGrid);
        col.longName = ext.longName;
        col.source = ss.source;
        col.width = ext.width;
        col.dimName = ext.dimName;
        if (!ext.dimName.empty()) {
          // labels from this day's dp_params
          const titan_dp::DpParams &dpp = day.ds.dpParams();
          for (const auto &entry : dpp.entries()) {
            const titan_dp::DpParam &par = entry.second;
            if (par.dimName != ext.dimName || par.size() != ext.width) {
              continue;
            }
            if (par.type == titan_dp::DpParam::Type::kString) {
              col.labels = par.strings;
              break;
            }
            if (par.type == titan_dp::DpParam::Type::kDouble &&
                col.labels.empty()) {
              // numeric labels (histogram bin edges); a string array
              // for the same dimension is preferred
              for (double val : par.doubles) {
                char text[32];
                snprintf(text, sizeof(text), "%g", val);
                col.labels.push_back(text);
              }
            }
          }
        }
        _setCategories(col, day.ds.dpParams());
        ss.cols.push_back(std::move(col));
      }
    }
  }

  // the compiled category columns (the layers' pid_dominant and
  // pid_dominant_group): codes and labels from the first day whose
  // dp_params has their tables
  for (TitanColumn &col : _layerColumns) {
    if (col.source != TitanColumn::Source::kLayer) {
      continue;
    }
    for (const auto &day : _days) {
      _setCategories(col, day->ds.dpParams());
      if (col.categoryKind != TitanColumn::CategoryKind::kNone) {
        break;
      }
    }
  }

}

// The category columns, by name, with the dp_params tables of their
// codes and labels. A column whose tables are missing, or of unequal
// length, is left as a column of values.

void TitanSnapshot::_setCategories(TitanColumn &col,
                                   const titan_dp::DpParams &dpp)
{
  using Kind = TitanColumn::CategoryKind;
  static const struct {
    const char *column;   // the column, or for a 2-D column its dimension
    const char *codes;
    const char *labels;
    Kind kind;
  } kTables[] = {
    { "pid_dominant", "pid_class_code", "pid_class_label", Kind::kPidClass },
    { "pid_dominant_group", "pid_group_code", "pid_group_label",
      Kind::kPidGroup },
    { "n_pid_classes", "pid_class_code", "pid_class_label", Kind::kPidClass },
  };
  for (const auto &table : kTables) {
    if (col.name != table.column &&
        !(col.is2D() && col.dimName == table.column)) {
      continue;
    }
    auto codes = dpp.entries().find(table.codes);
    auto labels = dpp.entries().find(table.labels);
    if (codes == dpp.entries().end() || labels == dpp.entries().end() ||
        codes->second.type != titan_dp::DpParam::Type::kInt ||
        labels->second.type != titan_dp::DpParam::Type::kString ||
        codes->second.ints.size() != labels->second.strings.size()) {
      return;
    }
    if (col.is2D() && codes->second.ints.size() != col.width) {
      return;
    }
    for (size_t ii = 0; ii < codes->second.ints.size(); ii++) {
      col.categories.push_back({ codes->second.ints[ii],
                                 labels->second.strings[ii] });
    }
    col.categoryKind = table.kind;
    return;
  }
}

const TitanColumn *TitanSnapshot::stormColumn(const std::string &name) const
{
  for (const TitanColumn &col : _stormColumns) {
    if (col.name == name) {
      return &col;
    }
  }
  return nullptr;
}

double TitanSnapshot::value(const TitanColumn &col, int iday,
                            int64_t stormIndex, size_t k) const
{
  if (iday < 0 || iday >= (int) _days.size()) {
    return kNaN;
  }
  const TitanDay &day = *_days[iday];
  if (stormIndex < 0 || stormIndex >= day.ds.nStorms()) {
    return kNaN;
  }
  switch (col.source) {
    case TitanColumn::Source::kGprops:
      return col.gpropsValue(day.ds.storm(stormIndex));
    case TitanColumn::Source::kEntry:
      if (!day.ts.hasEntry(stormIndex)) {
        return kNaN;
      }
      return col.entryValue(day.ts.entry(stormIndex));
    case TitanColumn::Source::kGpropsExt: {
      int icol = day.ds.gpropsExt().findColumn(col.name);
      if (icol < 0 ||
          k >= day.ds.gpropsExt().column((size_t) icol).width) {
        return kNaN;
      }
      float val = day.ds.gpropsExt().value((size_t) icol,
                                           (size_t) stormIndex, k);
      return (val == titan_dp::kMissingFloat) ? kNaN : (double) val;
    }
    default:
      // layer columns have a value per layer
      return kNaN;
  }
}

const TitanColumn *TitanSnapshot::layerColumn(const std::string &name) const
{
  for (const TitanColumn &col : _layerColumns) {
    if (col.name == name) {
      return &col;
    }
  }
  return nullptr;
}

double TitanSnapshot::layerValue(const TitanColumn &col, int iday,
                                 int64_t stormIndex, int ilayer,
                                 size_t k) const
{
  if (iday < 0 || iday >= (int) _days.size()) {
    return kNaN;
  }
  const titan_dp::Dataset &ds = _days[iday]->ds;
  if (stormIndex < 0 || stormIndex >= ds.nStorms() ||
      !ds.hasDetails(ds.scanOfStorm(stormIndex))) {
    return kNaN;
  }
  const auto layers = ds.layers(stormIndex);
  if (ilayer < 0 || ilayer >= (int) layers.size()) {
    return kNaN;
  }
  switch (col.source) {
    case TitanColumn::Source::kLayer:
      return col.layerValue(layers[ilayer]);
    case TitanColumn::Source::kLayerExt: {
      int icol = ds.layersExtSchema().findColumn(col.name);
      if (icol < 0 || k >= ds.layersExtSchema().column((size_t) icol).width) {
        return kNaN;
      }
      float val = ds.layerExtValue((size_t) icol, stormIndex, ilayer, k);
      return (val == titan_dp::kMissingFloat) ? kNaN : (double) val;
    }
    default:
      return kNaN;
  }
}

double TitanSnapshot::layerHeight(int iday, int64_t stormIndex,
                                  int ilayer) const
{
  const titan_dp::Dataset &ds = _days[iday]->ds;
  const titan_dp::ScanRow &scan = ds.scan(ds.scanOfStorm(stormIndex));
  return scan.min_z +
    (ds.storm(stormIndex).base_layer + ilayer) * scan.delta_z;
}

/////////////////////////////////////////////////////////////
// Debug summary.

void TitanSnapshot::print(std::ostream &out, bool listColumns) const
{
  out << "TitanSnapshot: " << _days.size() << " day(s), "
      << _scans.size() << " scans" << endl;
  for (const auto &day : _days) {
    int nScans = day->ds.nScans();
    out << "  day " << DateTime::strn(day->dayTime).substr(0, 10)
        << ": scans " << nScans
        << " (first used " << day->firstScan << ")"
        << ", storms " << day->ds.nStorms()
        << ", simple tracks " << day->ts.nSimple()
        << ", complex tracks " << day->ts.nComplex()
        << ", extension columns " << day->ds.gpropsExt().nColumns()
        << " storm, " << day->ds.layersExtSchema().nColumns() << " layer"
        << endl;
    if (nScans > 0) {
      out << "    " << DateTime::strn(day->ds.scan(0).time) << " to "
          << DateTime::strn(day->ds.scan(nScans - 1).time) << endl;
    }
    out << "    " << day->stormsPath << endl;
  }
  if (!_scans.empty()) {
    out << "  scan list: " << DateTime::strn(_scans.front().time)
        << " to " << DateTime::strn(_scans.back().time) << endl;
  }
  out << "  columns: " << _stormColumns.size() << " storm, "
      << _layerColumns.size() << " layer" << endl;
  if (!listColumns) {
    return;
  }
  auto printCols = [&out](const vector<TitanColumn> &cols) {
    for (const TitanColumn &col : cols) {
      out << "    " << col.name << " [" << col.units << "] "
          << TitanColumn::sourceLabel(col.source);
      if (col.is2D()) {
        out << ", " << col.width << " x " << col.dimName;
        if (!col.labels.empty()) {
          out << " (" << col.labels.front() << " ... "
              << col.labels.back() << ")";
        }
      }
      out << ": " << col.longName << endl;
    }
  };
  out << "  storm columns:" << endl;
  printCols(_stormColumns);
  out << "  layer columns:" << endl;
  printCols(_layerColumns);
}
