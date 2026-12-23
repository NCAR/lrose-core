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
// Dataset.cc
//
// In-memory storms data for one day. See titan/dp/Dataset.hh.
//
// Mike Dixon, EOL, NCAR, Boulder, CO, USA
// Dec 2026
//
////////////////////////////////////////////////////////////////

#include <algorithm>
#include <stdexcept>
#include <string>
#include <titan/dp/Dataset.hh>

namespace titan_dp {

Dataset::Dataset(int detailWindowScans) :
        _window(std::max(1, detailWindowScans))
{
}

int64_t Dataset::fileTime() const
{
  if (_fileTime != 0 || _scans.empty()) {
    return _fileTime;
  }
  return _scans.front().time;
}

void Dataset::clear()
{
  _scans.clear();
  _gprops.clear();
  _stormScan.clear();
  _gpropsExt.resize(0);
  _details.clear();
  _sumLayers = 0;
  _sumHist = 0;
  _sumRuns = 0;
  _sumProjRuns = 0;
  _inScan = false;
  _nScansCommitted = 0;
}

/////////////////////////////////////////////////////////////
// building a scan

void Dataset::beginScan(const ScanRow &hdr)
{
  if (_inScan) {
    throw std::logic_error("titan_dp::Dataset::beginScan: scan already in progress");
  }
  ScanRow scan = hdr;
  scan.scan_num = (int32_t) _scans.size();
  scan.gprops_offset = (int64_t) _gprops.size();
  scan.nstorms = 0;
  _scans.push_back(scan);

  ScanDetails det;
  det.scanNum = scan.scan_num;
  det.layersBase = _sumLayers;
  det.histBase = _sumHist;
  det.runsBase = _sumRuns;
  det.projRunsBase = _sumProjRuns;
  det.layersExt = _layersExtSchema;
  _details.push_back(std::move(det));

  _inScan = true;
}

int64_t Dataset::addStorm(const GpropsRow &gp,
                          const std::vector<LayerRow> &layers,
                          const std::vector<HistRow> &hist,
                          const std::vector<RunRow> &runs,
                          const std::vector<RunRow> &projRuns)
{
  if (!_inScan) {
    throw std::logic_error("titan_dp::Dataset::addStorm: no scan in progress");
  }
  ScanRow &scan = _scans.back();
  ScanDetails &det = _details.back();

  GpropsRow row = gp;
  row.storm_num = scan.nstorms;
  row.layer_props_offset = _sumLayers;
  row.n_layers = (int32_t) layers.size();
  row.dbz_hist_offset = _sumHist;
  row.n_dbz_intervals = (int32_t) hist.size();
  row.runs_offset = _sumRuns;
  row.n_runs = (int64_t) runs.size();
  row.proj_runs_offset = _sumProjRuns;
  row.n_proj_runs = (int64_t) projRuns.size();

  det.layers.insert(det.layers.end(), layers.begin(), layers.end());
  det.hist.insert(det.hist.end(), hist.begin(), hist.end());
  det.runs.insert(det.runs.end(), runs.begin(), runs.end());
  det.projRuns.insert(det.projRuns.end(), projRuns.begin(), projRuns.end());
  det.layersExt.resize(det.layers.size());

  _sumLayers += (int64_t) layers.size();
  _sumHist += (int64_t) hist.size();
  _sumRuns += (int64_t) runs.size();
  _sumProjRuns += (int64_t) projRuns.size();

  int64_t index = (int64_t) _gprops.size();
  _gprops.push_back(row);
  _stormScan.push_back(scan.scan_num);
  _gpropsExt.resize(_gprops.size());
  scan.nstorms++;

  return index;
}

void Dataset::endScan()
{
  if (!_inScan) {
    throw std::logic_error("titan_dp::Dataset::endScan: no scan in progress");
  }
  _inScan = false;
  _dropOldDetails();
}

int64_t Dataset::addScan(const ScanRow &hdr, const std::vector<GpropsRow> &storms)
{
  if (_inScan) {
    throw std::logic_error("titan_dp::Dataset::addScan: scan in progress");
  }
  ScanRow scan = hdr;
  scan.scan_num = (int32_t) _scans.size();
  scan.gprops_offset = (int64_t) _gprops.size();
  scan.nstorms = (int32_t) storms.size();
  int64_t first = scan.gprops_offset;
  for (size_t i = 0; i < storms.size(); i++) {
    const GpropsRow &in = storms[i];
    if (in.n_layers < 0 || in.n_dbz_intervals < 0 ||
        in.n_runs < 0 || in.n_proj_runs < 0) {
      throw std::logic_error("titan_dp::Dataset::addScan: negative detail count");
    }
    GpropsRow row = in;
    row.storm_num = (int32_t) i;
    row.layer_props_offset = _sumLayers;
    row.dbz_hist_offset = _sumHist;
    row.runs_offset = _sumRuns;
    row.proj_runs_offset = _sumProjRuns;
    _sumLayers += row.n_layers;
    _sumHist += row.n_dbz_intervals;
    _sumRuns += row.n_runs;
    _sumProjRuns += row.n_proj_runs;
    _gprops.push_back(row);
    _stormScan.push_back(scan.scan_num);
  }
  _scans.push_back(scan);
  _gpropsExt.resize(_gprops.size());
  return first;
}

int Dataset::nScans() const
{
  return (int) _scans.size() - (_inScan ? 1 : 0);
}

/////////////////////////////////////////////////////////////
// navigation

ScanRow &Dataset::scan(int iscan)
{
  _checkScan(iscan);
  return _scans[iscan];
}

const ScanRow &Dataset::scan(int iscan) const
{
  _checkScan(iscan);
  return _scans[iscan];
}

Span<GpropsRow> Dataset::storms(int iscan)
{
  _checkScan(iscan);
  const ScanRow &scan = _scans[iscan];
  return Span<GpropsRow>(_gprops.data() + scan.gprops_offset, scan.nstorms);
}

Span<const GpropsRow> Dataset::storms(int iscan) const
{
  _checkScan(iscan);
  const ScanRow &scan = _scans[iscan];
  return Span<const GpropsRow>(_gprops.data() + scan.gprops_offset, scan.nstorms);
}

GpropsRow &Dataset::storm(int64_t stormIndex)
{
  _checkStorm(stormIndex);
  return _gprops[stormIndex];
}

const GpropsRow &Dataset::storm(int64_t stormIndex) const
{
  _checkStorm(stormIndex);
  return _gprops[stormIndex];
}

int64_t Dataset::stormIndex(int iscan, int stormNum) const
{
  _checkScan(iscan);
  const ScanRow &scan = _scans[iscan];
  if (stormNum < 0 || stormNum >= scan.nstorms) {
    throw std::out_of_range("titan_dp::Dataset: storm " + std::to_string(stormNum) +
                            " not in scan " + std::to_string(iscan));
  }
  return scan.gprops_offset + stormNum;
}

int Dataset::scanOfStorm(int64_t stormIndex) const
{
  _checkStorm(stormIndex);
  return _stormScan[stormIndex];
}

bool Dataset::hasDetails(int iscan) const
{
  return _findDetails(iscan) != nullptr;
}

const ScanDetails *Dataset::details(int iscan) const
{
  return _findDetails(iscan);
}

// The detail accessors share one pattern: find the storm's scan
// details, then index them by the storm's global offset minus the
// global offset of the first row held for that scan.

namespace {

template <class T>
Span<const T> detailSpan(const std::vector<T> &rows, int64_t base,
                         int64_t offset, int64_t count)
{
  int64_t start = offset - base;
  if (start < 0 || count < 0 || start + count > (int64_t) rows.size()) {
    throw std::logic_error("titan_dp::Dataset: detail offsets do not match the rows held");
  }
  return Span<const T>(rows.data() + start, (size_t) count);
}

} // namespace

Span<const LayerRow> Dataset::layers(int64_t stormIndex) const
{
  const GpropsRow &gp = storm(stormIndex);
  const ScanDetails *det = _findDetails(_stormScan[stormIndex]);
  if (det == nullptr) {
    throw std::logic_error("titan_dp::Dataset::layers: details not held for storm's scan");
  }
  return detailSpan(det->layers, det->layersBase, gp.layer_props_offset, gp.n_layers);
}

Span<const HistRow> Dataset::hist(int64_t stormIndex) const
{
  const GpropsRow &gp = storm(stormIndex);
  const ScanDetails *det = _findDetails(_stormScan[stormIndex]);
  if (det == nullptr) {
    throw std::logic_error("titan_dp::Dataset::hist: details not held for storm's scan");
  }
  return detailSpan(det->hist, det->histBase, gp.dbz_hist_offset, gp.n_dbz_intervals);
}

Span<const RunRow> Dataset::runs(int64_t stormIndex) const
{
  const GpropsRow &gp = storm(stormIndex);
  const ScanDetails *det = _findDetails(_stormScan[stormIndex]);
  if (det == nullptr) {
    throw std::logic_error("titan_dp::Dataset::runs: details not held for storm's scan");
  }
  return detailSpan(det->runs, det->runsBase, gp.runs_offset, gp.n_runs);
}

Span<const RunRow> Dataset::projRuns(int64_t stormIndex) const
{
  const GpropsRow &gp = storm(stormIndex);
  const ScanDetails *det = _findDetails(_stormScan[stormIndex]);
  if (det == nullptr) {
    throw std::logic_error("titan_dp::Dataset::projRuns: details not held for storm's scan");
  }
  return detailSpan(det->projRuns, det->projRunsBase,
                    gp.proj_runs_offset, gp.n_proj_runs);
}

/////////////////////////////////////////////////////////////
// layer extension columns

size_t Dataset::addLayersExtColumn(const std::string &name,
                                   const std::string &units,
                                   const std::string &longName)
{
  ExtColumn col;
  col.name = name;
  col.units = units;
  col.longName = longName;
  return _addLayersExt(col);
}

size_t Dataset::addLayersExtColumn2D(const std::string &name, size_t width,
                                     const std::string &dimName,
                                     const std::string &units,
                                     const std::string &longName)
{
  ExtColumnSet check;   // validates the shape before the schema changes
  check.addColumn2D(name, width, dimName, units, longName);
  return _addLayersExt(check.column(0));
}

// Add a column to the schema and to every scan held, keeping one
// order everywhere: the schema is the only place columns are added,
// so a scan's index for a column is the schema's.

size_t Dataset::_addLayersExt(const ExtColumn &col)
{
  size_t icol = _layersExtSchema.addColumnLike(col);
  for (ScanDetails &det : _details) {
    det.layersExt.addColumnLike(col);
  }
  return icol;
}

// Make det.layersExt hold the schema's columns, in the schema's order,
// with one row per layer row. Columns det brings that the schema lacks
// (a reader found them in the file) are added to the schema first.

void Dataset::_conformLayersExt(ScanDetails &det)
{
  ExtColumnSet &in = det.layersExt;
  if (in.nColumns() > 0 && in.nRows() != det.layers.size()) {
    throw std::logic_error("titan_dp::Dataset::setScanDetails: layer extension "
                           "rows do not match the layer rows");
  }
  for (size_t c = 0; c < in.nColumns(); c++) {
    if (_layersExtSchema.findColumn(in.column(c).name) < 0) {
      _addLayersExt(in.column(c));
    }
  }
  ExtColumnSet out = _layersExtSchema;
  out.resize(det.layers.size());
  for (size_t c = 0; c < out.nColumns(); c++) {
    int ic = in.findColumn(out.column(c).name);
    if (ic < 0) {
      continue;
    }
    const ExtColumn &src = in.column(ic);
    if (src.width != out.column(c).width) {
      throw std::logic_error("titan_dp::Dataset: layer extension column " +
                             src.name + " has another width in the schema");
    }
    out.column(c).data = src.data;
  }
  det.layersExt = std::move(out);
}

size_t Dataset::_layerExtRow(int64_t stormIndex, int ilayer,
                             const ScanDetails *&det) const
{
  const GpropsRow &gp = storm(stormIndex);
  det = _findDetails(_stormScan[stormIndex]);
  if (det == nullptr) {
    throw std::logic_error("titan_dp::Dataset::layerExtValue: details not held for "
                           "storm's scan");
  }
  if (ilayer < 0 || ilayer >= gp.n_layers) {
    throw std::out_of_range("titan_dp::Dataset::layerExtValue: layer " +
                            std::to_string(ilayer) + " out of range");
  }
  return (size_t) (gp.layer_props_offset - det->layersBase + ilayer);
}

float &Dataset::layerExtValue(size_t icol, int64_t stormIndex, int ilayer, size_t k)
{
  const ScanDetails *det = nullptr;
  size_t row = _layerExtRow(stormIndex, ilayer, det);
  return const_cast<ScanDetails *>(det)->layersExt.value(icol, row, k);
}

float Dataset::layerExtValue(size_t icol, int64_t stormIndex, int ilayer, size_t k) const
{
  const ScanDetails *det = nullptr;
  size_t row = _layerExtRow(stormIndex, ilayer, det);
  return det->layersExt.value(icol, row, k);
}

/////////////////////////////////////////////////////////////
// commit state and the detail window

void Dataset::setScansCommitted(int nScans)
{
  if (nScans < 0 || nScans > this->nScans()) {
    throw std::out_of_range("titan_dp::Dataset::setScansCommitted: bad scan count");
  }
  _nScansCommitted = nScans;
  _dropOldDetails();
}

void Dataset::setScanDetails(ScanDetails &&details)
{
  int iscan = details.scanNum;
  _checkScan(iscan);
  if (_inScan && iscan == (int) _scans.size() - 1) {
    throw std::logic_error("titan_dp::Dataset::setScanDetails: scan is in progress");
  }

  // the rows must cover exactly the storms of the scan

  Span<const GpropsRow> gps = storms(iscan);
  if (!gps.empty()) {
    const GpropsRow &first = gps[0];
    const GpropsRow &last = gps[gps.size() - 1];
    bool ok =
      details.layersBase == first.layer_props_offset &&
      details.histBase == first.dbz_hist_offset &&
      details.runsBase == first.runs_offset &&
      details.projRunsBase == first.proj_runs_offset &&
      details.layersBase + (int64_t) details.layers.size() ==
      last.layer_props_offset + last.n_layers &&
      details.histBase + (int64_t) details.hist.size() ==
      last.dbz_hist_offset + last.n_dbz_intervals &&
      details.runsBase + (int64_t) details.runs.size() ==
      last.runs_offset + last.n_runs &&
      details.projRunsBase + (int64_t) details.projRuns.size() ==
      last.proj_runs_offset + last.n_proj_runs;
    if (!ok) {
      throw std::logic_error("titan_dp::Dataset::setScanDetails: rows do not match "
                             "the scan's gprops offsets and counts");
    }
  }

  _conformLayersExt(details);

  // replace, or insert in scan order

  auto it = std::lower_bound(_details.begin(), _details.end(), iscan,
                             [](const ScanDetails &d, int n) { return d.scanNum < n; });
  if (it != _details.end() && it->scanNum == iscan) {
    *it = std::move(details);
  } else {
    _details.insert(it, std::move(details));
  }

  // keep the window around the scan just loaded, so a reader walking
  // forward through the day holds the current and previous scans

  int keepFrom = iscan - _window + 1;
  while (!_details.empty() &&
         _details.front().scanNum < keepFrom &&
         _details.front().scanNum < _nScansCommitted) {
    _details.pop_front();
  }
}

void Dataset::truncateToScans(int nScans)
{
  if (_inScan) {
    throw std::logic_error("titan_dp::Dataset::truncateToScans: scan in progress");
  }
  if (nScans < 0 || nScans > (int) _scans.size()) {
    throw std::out_of_range("titan_dp::Dataset::truncateToScans: bad scan count");
  }
  if (nScans == (int) _scans.size()) {
    return;
  }

  // the storms to keep end where the first removed scan starts, and the
  // detail sums are the totals up to that point

  int64_t nStormsKeep = _scans[nScans].gprops_offset;
  if (nStormsKeep > 0) {
    const GpropsRow &last = _gprops[nStormsKeep - 1];
    _sumLayers = last.layer_props_offset + last.n_layers;
    _sumHist = last.dbz_hist_offset + last.n_dbz_intervals;
    _sumRuns = last.runs_offset + last.n_runs;
    _sumProjRuns = last.proj_runs_offset + last.n_proj_runs;
  } else {
    _sumLayers = _sumHist = _sumRuns = _sumProjRuns = 0;
  }

  _scans.resize(nScans);
  _gprops.resize(nStormsKeep);
  _stormScan.resize(nStormsKeep);
  _gpropsExt.resize(nStormsKeep);
  while (!_details.empty() && _details.back().scanNum >= nScans) {
    _details.pop_back();
  }
  _nScansCommitted = std::min(_nScansCommitted, nScans);
}

/////////////////////////////////////////////////////////////
// private

ScanDetails *Dataset::_findDetails(int iscan)
{
  for (ScanDetails &det : _details) {
    if (det.scanNum == iscan) {
      return &det;
    }
  }
  return nullptr;
}

const ScanDetails *Dataset::_findDetails(int iscan) const
{
  for (const ScanDetails &det : _details) {
    if (det.scanNum == iscan) {
      return &det;
    }
  }
  return nullptr;
}

// Keep details for the last _window completed scans, for a scan in
// progress, and for any scan not yet committed to the file. A linear
// scan of _details is fine: it holds only a few scans.

void Dataset::_dropOldDetails()
{
  int keepFrom = nScans() - _window;
  while (!_details.empty() &&
         _details.front().scanNum < keepFrom &&
         _details.front().scanNum < _nScansCommitted) {
    _details.pop_front();
  }
}

void Dataset::_checkScan(int iscan) const
{
  if (iscan < 0 || iscan >= (int) _scans.size()) {
    throw std::out_of_range("titan_dp::Dataset: scan index " + std::to_string(iscan) +
                            " out of range");
  }
}

void Dataset::_checkStorm(int64_t stormIndex) const
{
  if (stormIndex < 0 || stormIndex >= (int64_t) _gprops.size()) {
    throw std::out_of_range("titan_dp::Dataset: storm index " +
                            std::to_string(stormIndex) + " out of range");
  }
}

} // namespace titan_dp
