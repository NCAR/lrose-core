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
// TitanHistory.cc
//
// The time history of the selected TITAN track
//
// EOL, NCAR, Boulder CO
//
// Dec 2026
//
/////////////////////////////////////////////////////////////

#include "TitanHistory.hh"
#include "TitanSelection.hh"
#include "TitanSnapshot.hh"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <limits>
#include <set>

using titan_dp::EntryRow;
using titan_dp::FcastProps;
using titan_dp::TrackSet;

namespace {

const double kNan = std::numeric_limits<double>::quiet_NaN();

bool startsWith(const std::string &ss, const std::string &prefix)
{
  return ss.compare(0, prefix.size(), prefix) == 0;
}

bool endsWith(const std::string &ss, const std::string &suffix)
{
  return ss.size() >= suffix.size() &&
    ss.compare(ss.size() - suffix.size(), suffix.size(), suffix) == 0;
}

bool contains(const std::string &ss, const std::string &part)
{
  return ss.find(part) != std::string::npos;
}

// The rate of change of a column in an entry's dval_dt, per hour;
// nullptr if the column has none. Only the compiled gprops columns
// TITAN forecasts.
const float *rateOf(const FcastProps &rate, const std::string &name)
{
  if (name == "volume") return &rate.volume;
  if (name == "proj_area") return &rate.proj_area;
  if (name == "mass") return &rate.mass;
  if (name == "precip_flux") return &rate.precip_flux;
  if (name == "top") return &rate.top;
  if (name == "dbz_max") return &rate.dbz_max;
  return nullptr;
}

// extensive quantities do not forecast below zero
bool clampAtZero(const std::string &name)
{
  return name != "top" && name != "dbz_max";
}

} // namespace

/////////////////////////////////////////////////////////////
// Combining rules (plan §4.7, display D5). Extensive quantities sum: the
// storms of a family at one time are parts of one system, so its
// volume or mass is the sum. They are recognised by their units
// (volume, area, mass, flux), which spares a list of every *_vol
// column, and by name for the counts and the lightning rate, whose
// units do not say so. Fractions of the volume (the *_frac columns,
// the *_hist_vol bins) carry no units and fall to the default, the
// volume-weighted mean, which is right for them. Maxima and minima by
// name; the track entry rates follow their base column.

TitanCombine titanCombineRule(const std::string &columnName)
{
  const std::string kDvalDt = "entry_dval_dt_";
  if (startsWith(columnName, kDvalDt)) {
    return titanCombineRule(columnName.substr(kDvalDt.size()));
  }
  const std::string &nn = columnName;

  // category codes, and the fraction that goes with the dominant
  // class: the largest storm's
  if (nn == "pid_dominant" || nn == "pid_dominant_group" ||
      nn == "pid_dominant_frac") {
    return TitanCombine::kLargest;
  }

  // minima
  if (nn == "base" || nn == "dp_base_agl" || endsWith(nn, "_min")) {
    return TitanCombine::kMin;
  }

  // sums
  static const std::set<std::string> sums = {
    "volume", "area", "area_mean", "precip_flux", "mass", "precip_area",
    "proj_area", "hail_hailMassAloft", "dp_precip_flux",
    "dp_vol_above_frz", "dp_vol_mixed_phase_layer",
    "dp_zdr_col_vol", "dp_kdp_col_vol", "dp_graupel_hail_vol_mixed_phase",
    "dp_ltg_rate", "dp_ltg_count", "dp_ltg_count_cg", "dp_ltg_count_ic",
    "dp_zdr_col_n", "dp_kdp_col_n"
  };
  if (sums.count(nn)) {
    return TitanCombine::kSum;
  }

  // maxima (the height of the max dBZ is not itself a maximum)
  if (contains(nn, "ht_of_dbz_max")) {
    return TitanCombine::kVolumeWeighted;
  }
  if (nn == "top" || nn == "vil_from_maxz" || startsWith(nn, "hail_") ||
      contains(nn, "_max") || startsWith(nn, "top_") ||
      contains(nn, "_top") || endsWith(nn, "_col_ht") ||
      endsWith(nn, "_depth") || endsWith(nn, "_present") ||
      contains(nn, "_p90") || nn == "dbz_max" ||
      nn == "dbz_max_gradient") {
    return TitanCombine::kMax;
  }

  return TitanCombine::kVolumeWeighted;
}

const char *titanCombineLabel(TitanCombine rule)
{
  switch (rule) {
    case TitanCombine::kSum: return "sum";
    case TitanCombine::kMax: return "max";
    case TitanCombine::kMin: return "min";
    case TitanCombine::kLargest: return "the largest storm's";
    default: return "volume-weighted mean";
  }
}

/////////////////////////////////////////////////////////////
// TitanTrackHistory

TitanTrackHistory TitanTrackHistory::build(const TitanSnapshot &snap,
                                           const TitanSelectedTracks &selected,
                                           int currentScan, int nSteps,
                                           int stepSecs)
{
  TitanTrackHistory hist;
  if (!selected.active() || selected.simples().empty()) {
    return hist;
  }
  hist._snap = &snap;
  hist._iday = selected.iday();
  hist._nSteps = std::max(0, nSteps);
  hist._stepSecs = std::max(1, stepSecs);
  const TrackSet &ts = snap.days()[hist._iday]->ts;

  // The included entries of each simple track (a partial track takes
  // only those within its period), and the family's storms per time.
  for (int simpleNum : selected.simples()) {
    std::vector<int64_t> storms;
    for (int64_t stormIndex : ts.stormsForSimple(simpleNum)) {
      if (!ts.hasEntry(stormIndex)) {
        continue;
      }
      const EntryRow &entry = ts.entry(stormIndex);
      if (!selected.contains(hist._iday, entry)) {
        continue;
      }
      storms.push_back(stormIndex);
      hist._byTime[(time_t) entry.time].push_back(stormIndex);
    }
    std::sort(storms.begin(), storms.end(),
              [&ts](int64_t aa, int64_t bb) {
                return ts.entry(aa).time < ts.entry(bb).time;
              });
    if (!storms.empty()) {
      hist._simpleStorms[simpleNum] = std::move(storms);
    }
  }
  if (hist._byTime.empty()) {
    hist._snap = nullptr;
    return hist;
  }

  hist._tStart = hist._byTime.begin()->first;
  hist._tEnd = hist._byTime.rbegin()->first;
  if (currentScan >= 0 && currentScan < snap.nScans()) {
    const time_t tScan = snap.scan(currentScan).time;
    if (hist._byTime.count(tScan)) {
      hist._tNow = tScan;
      hist._tEnd = std::max(hist._tEnd,
                            tScan + (time_t) hist._nSteps * hist._stepSecs);
    }
  }
  return hist;
}

std::vector<int> TitanTrackHistory::simpleNums() const
{
  std::vector<int> nums;
  for (const auto &ss : _simpleStorms) {
    nums.push_back(ss.first);
  }
  return nums;
}

std::vector<time_t> TitanTrackHistory::scanTimes() const
{
  std::vector<time_t> times;
  for (const auto &bt : _byTime) {
    times.push_back(bt.first);
  }
  return times;
}

void TitanTrackHistory::parseSpec(const std::string &spec, std::string &name,
                                  size_t &index)
{
  name = spec;
  index = 0;
  size_t open = spec.find('[');
  if (open != std::string::npos && !spec.empty() && spec.back() == ']') {
    name = spec.substr(0, open);
    index = (size_t) std::max(0L, std::atol(spec.c_str() + open + 1));
  }
}

TitanHistorySeries TitanTrackHistory::series(const std::string &spec) const
{
  TitanHistorySeries out;
  out.spec = spec;
  std::string name;
  size_t index = 0;
  parseSpec(spec, name, index);
  out.label = name;
  out.combine = titanCombineRule(name);
  if (_snap == nullptr) {
    return out;
  }
  const TitanColumn *col = _snap->stormColumn(name);
  if (col == nullptr || index >= col->width) {
    return out;
  }
  out.found = true;
  out.units = col->units;
  if (col->is2D()) {
    out.label = name + "[" + std::to_string(index) + "]";
    if (index < col->labels.size() && !col->labels[index].empty()) {
      out.label += " " + col->labels[index];
    }
  }

  // one trace per simple track: one storm per scan, no combining
  for (const auto &ss : _simpleStorms) {
    TitanTrace trace;
    trace.simpleNum = ss.first;
    int64_t nowStorm = -1;
    for (int64_t stormIndex : ss.second) {
      const time_t tt = _snap->days()[_iday]->ts.entry(stormIndex).time;
      trace.times.push_back(tt);
      trace.values.push_back(_snap->value(*col, _iday, stormIndex, index));
      if (tt == _tNow) {
        nowStorm = stormIndex;
      }
    }
    if (nowStorm >= 0 && index == 0 &&
        _forecast(*col, nowStorm, trace.fcastValues)) {
      for (int step = 0; step <= _nSteps; step++) {
        trace.fcastTimes.push_back(_tNow + (time_t) step * _stepSecs);
      }
    }
    out.simples.push_back(std::move(trace));
  }

  // the family combined, at each scan
  out.family.simpleNum = -1;
  for (const auto &bt : _byTime) {
    std::vector<double> values;
    for (int64_t stormIndex : bt.second) {
      values.push_back(_snap->value(*col, _iday, stormIndex, index));
    }
    out.family.times.push_back(bt.first);
    out.family.values.push_back(_combine(values, bt.second, out.combine));
  }

  // The family forecast combines the storms' forecasts step by step,
  // only when every storm at the current scan has one: a sum that left
  // out the young storms would forecast a drop that is not there.
  auto nowIt = _byTime.find(_tNow);
  if (_tNow != 0 && index == 0 && nowIt != _byTime.end()) {
    std::vector<std::vector<double>> fcasts;
    for (int64_t stormIndex : nowIt->second) {
      std::vector<double> ff;
      if (!_forecast(*col, stormIndex, ff)) {
        fcasts.clear();
        break;
      }
      fcasts.push_back(std::move(ff));
    }
    if (!fcasts.empty()) {
      for (int step = 0; step <= _nSteps; step++) {
        std::vector<double> values;
        for (const auto &ff : fcasts) {
          values.push_back(ff[step]);
        }
        out.family.fcastTimes.push_back(_tNow + (time_t) step * _stepSecs);
        out.family.fcastValues.push_back(
                _combine(values, nowIt->second, out.combine));
      }
    }
  }

  return out;
}

// Combine the values of a family's storms at one time; missing values
// are left out, and NaN if all are missing. The weights of a mean are
// the storms' volumes (layer areas, for a layer); with no usable
// weight, a plain mean.

std::vector<double> TitanTrackHistory::_volumes(const std::vector<int64_t> &storms) const
{
  std::vector<double> weights;
  const TitanColumn *volCol = _snap->stormColumn("volume");
  for (int64_t stormIndex : storms) {
    weights.push_back(volCol ? _snap->value(*volCol, _iday, stormIndex) : kNan);
  }
  return weights;
}

double TitanTrackHistory::_combine(const std::vector<double> &values,
                                   const std::vector<int64_t> &storms,
                                   TitanCombine rule) const
{
  if (rule == TitanCombine::kVolumeWeighted ||
      rule == TitanCombine::kLargest) {
    return _combineWeighted(values, _volumes(storms), rule);
  }
  return _combineWeighted(values, {}, rule);
}

double TitanTrackHistory::_combineWeighted(const std::vector<double> &values,
                                           const std::vector<double> &weights,
                                           TitanCombine rule)
{
  double sum = 0.0, wsum = 0.0, wtotal = 0.0;
  double vmax = -std::numeric_limits<double>::infinity();
  double vmin = std::numeric_limits<double>::infinity();
  // kLargest: the value with the largest weight, else the first
  double vLargest = kNan, wLargest = -1.0;
  int nValid = 0;
  for (size_t ii = 0; ii < values.size(); ii++) {
    const double vv = values[ii];
    if (!std::isfinite(vv)) {
      continue;
    }
    nValid++;
    if (nValid == 1) {
      vLargest = vv;
    }
    sum += vv;
    vmax = std::max(vmax, vv);
    vmin = std::min(vmin, vv);
    if (ii < weights.size()) {
      const double ww = weights[ii];
      if (std::isfinite(ww) && ww > 0.0) {
        wsum += ww * vv;
        wtotal += ww;
        if (ww > wLargest) {
          wLargest = ww;
          vLargest = vv;
        }
      }
    }
  }
  if (nValid == 0) {
    return kNan;
  }
  switch (rule) {
    case TitanCombine::kSum: return sum;
    case TitanCombine::kMax: return vmax;
    case TitanCombine::kMin: return vmin;
    case TitanCombine::kLargest: return vLargest;
    default:
      return wtotal > 0.0 ? wsum / wtotal : sum / nValid;
  }
}

/////////////////////////////////////////////////////////////
// Time-height: one height grid for the whole history, from the lowest
// layer of any storm, in steps of the layer thickness (the same for
// every scan of a day's grid); each storm's layers placed on it by
// height. At each scan and level, the storms with that layer are
// combined by the column's rule, a mean weighted by layer area (the
// layer volume, as the thickness is common).

TitanTimeHeight TitanTrackHistory::timeHeight(const std::string &spec) const
{
  TitanTimeHeight out;
  out.spec = spec;
  std::string name;
  size_t index = 0;
  parseSpec(spec, name, index);
  out.label = name;
  out.combine = titanCombineRule(name);
  if (_snap == nullptr) {
    return out;
  }
  const TitanColumn *col = _snap->layerColumn(name);
  const TitanColumn *areaCol = _snap->layerColumn("area");
  if (col == nullptr || index >= col->width) {
    return out;
  }
  out.found = true;
  out.units = col->units;
  if (!col->is2D()) {
    out.categories = col->categories;
    out.categoryKind = col->categoryKind;
  }
  if (col->is2D()) {
    out.label = name + "[" + std::to_string(index) + "]";
    if (index < col->labels.size()) {
      out.label += " " + col->labels[index];
    }
  }

  const titan_dp::Dataset &ds = _snap->days()[_iday]->ds;
  double zMin = std::numeric_limits<double>::infinity();
  double zMax = -zMin;
  double dz = 0.0;
  for (const auto &bt : _byTime) {
    for (int64_t stormIndex : bt.second) {
      const int nLayers = ds.storm(stormIndex).n_layers;
      if (nLayers <= 0) {
        continue;
      }
      zMin = std::min(zMin, _snap->layerHeight(_iday, stormIndex, 0));
      zMax = std::max(zMax, _snap->layerHeight(_iday, stormIndex, nLayers - 1));
      if (dz <= 0.0) {
        dz = ds.scan(ds.scanOfStorm(stormIndex)).delta_z;
      }
    }
  }
  if (!std::isfinite(zMin) || dz <= 0.0) {
    return out;
  }
  out.zMin = zMin;
  out.dz = dz;
  out.nLevels = (int) std::lround((zMax - zMin) / dz) + 1;

  for (const auto &bt : _byTime) {
    std::vector<std::vector<double>> vals(out.nLevels), wts(out.nLevels);
    for (int64_t stormIndex : bt.second) {
      const int nLayers = ds.storm(stormIndex).n_layers;
      for (int il = 0; il < nLayers; il++) {
        int iz = (int) std::lround(
                (_snap->layerHeight(_iday, stormIndex, il) - zMin) / dz);
        if (iz < 0 || iz >= out.nLevels) {
          continue;
        }
        vals[iz].push_back(_snap->layerValue(*col, _iday, stormIndex, il, index));
        wts[iz].push_back(areaCol ?
                          _snap->layerValue(*areaCol, _iday, stormIndex, il) : kNan);
      }
    }
    out.times.push_back(bt.first);
    for (int iz = 0; iz < out.nLevels; iz++) {
      out.values.push_back(_combineWeighted(vals[iz], wts[iz], out.combine));
    }
  }
  return out;
}

/////////////////////////////////////////////////////////////
// Distribution: at each scan, each bin's fraction of the family's
// volume, the storms' fractions weighted by their volumes. The dBZ
// histogram's bins are those of the storm identification
// (low_dbz_threshold in steps of dbz_hist_interval); a storm has as
// many as its max dBZ needs, so the family has as many as its widest.

TitanDistribution TitanTrackHistory::distribution(const std::string &spec) const
{
  TitanDistribution out;
  out.spec = spec;
  out.label = spec;
  if (_snap == nullptr) {
    return out;
  }
  const titan_dp::Dataset &ds = _snap->days()[_iday]->ds;
  const bool dbzHist = (spec == kDbzHist);
  const TitanColumn *col = dbzHist ? nullptr : _snap->stormColumn(spec);
  if (!dbzHist && (col == nullptr || !col->is2D())) {
    return out;
  }
  out.found = true;

  size_t nBins = 0;
  if (dbzHist) {
    for (const auto &bt : _byTime) {
      for (int64_t stormIndex : bt.second) {
        nBins = std::max(nBins, (size_t) ds.storm(stormIndex).n_dbz_intervals);
      }
    }
    const double low = ds.params().low_dbz_threshold;
    const double step = ds.params().dbz_hist_interval;
    for (size_t ib = 0; ib < nBins; ib++) {
      char text[32];
      snprintf(text, sizeof(text), "%g", low + ib * step);
      out.binLabels.push_back(text);
    }
    out.ordered = true;
    out.binUnits = "dBZ";
    out.binWidth = step;
    out.label = "reflectivity histogram (dbz_hist)";
  } else {
    nBins = col->width;
    out.binLabels = col->labels;
    out.binLabels.resize(nBins);
    if (col->categories.size() == nBins) {
      out.binCategories = col->categories;
      out.categoryKind = col->categoryKind;
    }
    // numeric labels are histogram bin edges, in order
    out.ordered = !col->labels.empty() &&
      std::all_of(col->labels.begin(), col->labels.end(),
                  [](const std::string &ll) {
                    char *end = nullptr;
                    std::strtod(ll.c_str(), &end);
                    return !ll.empty() && end != nullptr && *end == '\0';
                  });
    for (size_t ib = 0; ib < nBins; ib++) {
      if (out.binLabels[ib].empty()) {
        out.binLabels[ib] = std::to_string(ib);
      }
    }
    // the units of the bins, from the field's histogram: zdr_hist_vol
    // is in the units of zdr_mean, and so on
    const std::string kHistVol = "_hist_vol";
    if (endsWith(spec, kHistVol)) {
      const std::string field = spec.substr(0, spec.size() - kHistVol.size());
      for (const std::string &cand : { field + "_mean", "dp_" + field + "_mean" }) {
        if (const TitanColumn *fc = _snap->stormColumn(cand)) {
          out.binUnits = fc->units;
          break;
        }
      }
    }
  }

  for (const auto &bt : _byTime) {
    const std::vector<double> weights = _volumes(bt.second);
    std::vector<double> fracs(nBins);
    for (size_t ib = 0; ib < nBins; ib++) {
      std::vector<double> values;
      for (int64_t stormIndex : bt.second) {
        double vv = kNan;
        if (dbzHist) {
          if (ds.hasDetails(ds.scanOfStorm(stormIndex))) {
            const auto hist = ds.hist(stormIndex);
            // a storm with fewer bins has none of its volume in the rest
            vv = ib < hist.size() ? hist[ib].percent_volume / 100.0 : 0.0;
          }
        } else {
          vv = _snap->value(*col, _iday, stormIndex, ib);
        }
        values.push_back(vv);
      }
      fracs[ib] = _combineWeighted(values, weights,
                                   TitanCombine::kVolumeWeighted);
    }
    out.times.push_back(bt.first);
    out.fractions.push_back(std::move(fracs));
  }
  return out;
}

// The forecast of a column for one storm, at steps 0 (the value now)
// to nSteps: the value plus the rate in dval_dt times the lead time,
// as TITAN forecasts (linear trend). False if the column has no rate,
// or the storm's forecast is not valid (too short a track).

bool TitanTrackHistory::_forecast(const TitanColumn &col, int64_t stormIndex,
                                  std::vector<double> &values) const
{
  values.clear();
  if (col.source != TitanColumn::Source::kGprops) {
    return false;
  }
  const TrackSet &ts = _snap->days()[_iday]->ts;
  if (!ts.hasEntry(stormIndex)) {
    return false;
  }
  const EntryRow &entry = ts.entry(stormIndex);
  const float *rate = rateOf(entry.dval_dt, col.name);
  if (rate == nullptr || !entry.forecast_valid) {
    return false;
  }
  const double now = _snap->value(col, _iday, stormIndex);
  if (!std::isfinite(now) || !std::isfinite(*rate)) {
    return false;
  }
  for (int step = 0; step <= _nSteps; step++) {
    double vv = now + *rate * (step * _stepSecs / 3600.0);
    if (clampAtZero(col.name)) {
      vv = std::max(0.0, vv);
    }
    values.push_back(vv);
  }
  return true;
}
