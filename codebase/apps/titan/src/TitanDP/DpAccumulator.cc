// *=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=* 
// ** Copyright UCAR (c) 1990 - 2016                                         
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
// DpAccumulator.cc
//
// Accumulates the enhanced storm properties over a storm's grid
// cells. See DpAccumulator.hh.
//
// EOL, NCAR, Boulder CO
//
// Dec 2026
//
// Mike Dixon
//
/////////////////////////////////////////////////////////////

#include "DpAccumulator.hh"
#include "InputMdv.hh"
#include "TempGrid.hh"
#include <euclid/ClumpProps.hh>
#include <algorithm>
#include <cmath>
#include <iostream>
using namespace std;

using titan_dp::kMissingFloat;

DpAccumulator::DpAccumulator(const string &progName, const Params &params,
                             const InputMdv &inputMdv) :
        _progName(progName),
        _params(params),
        _inputMdv(inputMdv),
        _cprops(nullptr),
        _vol(0.0),
        _volWarm(0.0),
        _volCold(0.0),
        _volMixedPhase(0.0),
        _volAboveDiv(0.0),
        _volTempMissing(0.0),
        _volCovered(0.0),
        _volBlocked(0.0),
        _volPidNonWeather(0.0),
        _volPidMissing(0.0),
        _volGraupelHailMixed(0.0),
        _pidTempKnown(false),
        _hailTopIz(-1),
        _volEchoMissing(0.0),
        _columns(params, inputMdv),
        _nCells(0)
{
  for (int ii = 0; ii < DpFields::kNRoles; ii++) {
    _nValid[ii] = 0;
  }
  _setPidClasses();
  // the echo types are checked once in DpFields, which also stores
  // them in dp_params, so the columns and the table agree
  _echoTypeOfCode.assign(256, -1);
  const vector<DpFields::EchoType> &types = _inputMdv.dpFields.echoTypes();
  for (size_t ii = 0; ii < types.size(); ii++) {
    _echoTypeOfCode[types[ii].code] = (int) ii;
  }
}

/////////////////////////////////////////////////////////////
// The PID weather classes from pid_classes, in its order, which is
// the order of the pid_vol_frac column and of the table in dp_params
// (DpFields::_loadPidClasses). A code listed twice keeps its first
// entry, with a warning; a code outside 1 to 255 is ignored.

void DpAccumulator::_setPidClasses()
{
  _pidClassOfCode.assign(256, -1);
  for (int ii = 0; ii < _params.pid_classes_n; ii++) {
    const Params::pid_class_t &pc = _params._pid_classes[ii];
    if (pc.pid_code < 1 || pc.pid_code > 255) {
      cerr << "WARNING - " << _progName << ": DpAccumulator" << endl;
      cerr << "  pid_classes: code " << pc.pid_code
           << " is outside 1 to 255; ignored" << endl;
      continue;
    }
    if (!pc.is_weather) {
      continue;
    }
    if (_pidClassOfCode[pc.pid_code] >= 0) {
      cerr << "WARNING - " << _progName << ": DpAccumulator" << endl;
      cerr << "  pid_classes: code " << pc.pid_code
           << " is listed more than once; using the first" << endl;
      continue;
    }
    _pidClassOfCode[pc.pid_code] = (int) _pidClasses.size();
    PidClass cls;
    cls.code = pc.pid_code;
    cls.liquid = pc.is_liquid;
    cls.ice = pc.is_ice;
    cls.mixed = pc.is_mixed;
    cls.graupel = pc.is_graupel;
    cls.hail = pc.is_hail;
    _pidClasses.push_back(cls);
  }
}

bool DpAccumulator::active() const
{
  return _inputMdv.dpFields.anyNeeded();
}

void DpAccumulator::initStorm(const ClumpProps &cprops)
{

  _cprops = &cprops;

  // clear the previous storm's column flags; a new grid size (a new
  // scan on another grid) starts the flags again
  int64_t nCols = (int64_t) _inputMdv.grid.nx * _inputMdv.grid.ny;
  bool echoCols = _params.compute_echo_type_props;
  if ((int64_t) _colFlag.size() != nCols) {
    _colFlag.assign(nCols, 0);
    if (echoCols) {
      _colEchoMax.assign(nCols, 0);
    }
  } else {
    for (int64_t col : _cols) {
      _colFlag[col] = 0;
      if (echoCols) {
        _colEchoMax[col] = 0;
      }
    }
  }
  _cols.clear();

  _vol = 0.0;
  _volWarm = 0.0;
  _volCold = 0.0;
  _volMixedPhase = 0.0;
  _volAboveDiv = 0.0;
  _volTempMissing = 0.0;
  _volCovered = 0.0;
  _volBlocked = 0.0;

  _volPidClass.assign(_pidClasses.size(), 0.0);
  _volPidNonWeather = 0.0;
  _volPidMissing = 0.0;
  _volGraupelHailMixed = 0.0;
  _pidTempKnown = _inputMdv.tempGrid.valid();
  _hailTopIz = -1;

  _volEchoType.assign(_inputMdv.dpFields.echoTypes().size(), 0.0);
  _volEchoMissing = 0.0;

  if (_params.compute_layer_props) {
    _layerSums.assign(_inputMdv.grid.nz, LayerSums());
    _layerPidClass.assign((size_t) _inputMdv.grid.nz * _pidClasses.size(), 0);
  }

  const vector<DpFields::Hist> &hists = _inputMdv.dpFields.histograms();
  _histVol.resize(hists.size());
  for (size_t ih = 0; ih < hists.size(); ih++) {
    _histVol[ih].assign(hists[ih].nBins, 0.0);
  }
  _histMissing.assign(hists.size(), 0.0);

  // keep the vectors' capacity from storm to storm
  _statValues.resize(_inputMdv.dpFields.stormStats().size());
  for (auto &vals : _statValues) {
    vals.clear();
  }

  _nCells = 0;
  for (int ii = 0; ii < DpFields::kNRoles; ii++) {
    _nValid[ii] = 0;
  }

}

void DpAccumulator::addInterval(int iz, int64_t planeOffset, int len)

{

  // cell volume for this layer, as v5 weights the storm volume
  int layer = iz - _inputMdv.minValidLayer;
  const vector<double> &dVols = _cprops->dVolAtCentroid();
  double dVol = (layer >= 0 && layer < (int) dVols.size()) ? dVols[layer] : 0.0;
  _vol += len * dVol;

  if (_needColumns()) {
    _addColumns(planeOffset, len);
  }
  if (_params.compute_temp_props) {
    _addTemp(iz, planeOffset, len, dVol);
  }
  if (_params.compute_terrain_props) {
    _addQuality(iz, planeOffset, len, dVol);
  }
  if (_params.compute_pid_props) {
    _addPid(iz, planeOffset, len, dVol);
  }
  if (_params.compute_echo_type_props) {
    _addEcho(iz, planeOffset, len, dVol);
  }
  if (_params.compute_layer_props && layer >= 0 &&
      layer < (int) _layerSums.size()) {
    _addLayer(iz, planeOffset, len);
  }
  if (!_histVol.empty()) {
    _addHist(iz, planeOffset, len, dVol);
  }
  if (!_statValues.empty()) {
    _addStats(iz, planeOffset, len, dVol);
  }

  if (_params.debug >= Params::DEBUG_EXTRA) {
    _countValid(iz, planeOffset, len);
  }

}

bool DpAccumulator::_needColumns() const
{
  const DpFields &fields = _inputMdv.dpFields;
  return (_params.compute_temp_props || _params.compute_terrain_props ||
          _params.compute_echo_type_props ||
          fields.data(fields.dpPrecipFluxRole()).vol != nullptr);
}

/////////////////////////////////////////////////////////////
// Note the storm's projected-area columns: each grid column the storm
// has a cell in, at any level.

void DpAccumulator::_addColumns(int64_t planeOffset, int len)
{
  for (int ix = 0; ix < len; ix++) {
    int64_t col = planeOffset + ix;
    if (!_colFlag[col]) {
      _colFlag[col] = 1;
      _cols.push_back(col);
    }
  }
}

/////////////////////////////////////////////////////////////
// Temperature regions, by the cell's height against its column's
// levels (plan §5.3).

void DpAccumulator::_addTemp(int iz, int64_t planeOffset, int len, double dVol)
{

  const TempGrid &tempGrid = _inputMdv.tempGrid;
  if (!tempGrid.valid()) {
    return;
  }

  double zKm = _inputMdv.grid.minz + iz * _inputMdv.grid.dz;

  for (int ix = 0; ix < len; ix++) {
    int64_t col = planeOffset + ix;
    // all three levels come from the same column values, so a column
    // with no data has no data for any of them
    if (tempGrid.state(TempGrid::kFreezing, col) == TempGrid::kNoData) {
      _volTempMissing += dVol;
    } else if (!tempGrid.atOrAbove(TempGrid::kFreezing, col, zKm)) {
      _volWarm += dVol;
    } else {
      _volCold += dVol;
      if (tempGrid.atOrAbove(TempGrid::kDivergence, col, zKm)) {
        _volAboveDiv += dVol;
      } else {
        _volMixedPhase += dVol;
      }
    }
  }

}

/////////////////////////////////////////////////////////////
// Data quality, cell by cell (plan §5.11): a cell is covered if its
// coverage flag is set, and blocked if its extinction exceeds
// blockage_extinction_threshold. A missing value counts as not
// covered, and as not blocked.

void DpAccumulator::_addQuality(int iz, int64_t planeOffset, int len,
                                double dVol)
{

  const DpFields &fields = _inputMdv.dpFields;
  int64_t offset = iz * (int64_t) _inputMdv.grid.nx * _inputMdv.grid.ny +
    planeOffset;

  const DpFields::Data &cov = fields.data(DpFields::kCoverage);
  if (cov.vol != nullptr) {
    const fl32 *val = cov.vol + offset;
    for (int ix = 0; ix < len; ix++) {
      if (cov.valid(val[ix]) && val[ix] != 0) {
        _volCovered += dVol;
      }
    }
  }

  const DpFields::Data &ext = fields.data(DpFields::kExtinction);
  if (ext.vol != nullptr) {
    const fl32 *val = ext.vol + offset;
    for (int ix = 0; ix < len; ix++) {
      if (ext.valid(val[ix]) &&
          val[ix] > _params.blockage_extinction_threshold) {
        _volBlocked += dVol;
      }
    }
  }

}

/////////////////////////////////////////////////////////////
// PID, cell by cell (plan §5.4). A cell with no value, or code 0 (no
// PID: low SNR or interest), counts as missing; a weather class in
// its class; any other code as non-weather. The charging-region
// volume counts the graupel and hail cells from the freezing level up
// to (not including) the divergence level, as the temperature regions
// define them (§5.3); a cell in a column with no temperature is not
// counted, and the volume is missing if the scan has no temperature.

void DpAccumulator::_addPid(int iz, int64_t planeOffset, int len, double dVol)
{

  const DpFields::Data &pid = _inputMdv.dpFields.data(DpFields::kPid);
  if (pid.vol == nullptr) {
    return;
  }
  const TempGrid &tempGrid = _inputMdv.tempGrid;
  double zKm = _inputMdv.grid.minz + iz * _inputMdv.grid.dz;
  const fl32 *val = pid.vol +
    iz * (int64_t) _inputMdv.grid.nx * _inputMdv.grid.ny + planeOffset;

  // the layer's counts, for compute_layer_props
  int layer = iz - _inputMdv.minValidLayer;
  LayerSums *ls = nullptr;
  if (_params.compute_layer_props && layer >= 0 &&
      layer < (int) _layerSums.size()) {
    ls = &_layerSums[layer];
  }

  for (int ix = 0; ix < len; ix++) {

    if (!pid.valid(val[ix])) {
      _volPidMissing += dVol;
      if (ls) ls->pidMissing++;
      continue;
    }
    int code = (int) lround(val[ix]);
    if (code == 0) {
      _volPidMissing += dVol;
      if (ls) ls->pidMissing++;
      continue;
    }
    int icls = (code > 0 && code < 256) ? _pidClassOfCode[code] : -1;
    if (icls < 0) {
      _volPidNonWeather += dVol;
      if (ls) ls->pidNonWeather++;
      continue;
    }
    _volPidClass[icls] += dVol;

    const PidClass &cls = _pidClasses[icls];
    if (ls) {
      ls->pidWeather++;
      _layerPidClass[(size_t) layer * _pidClasses.size() + icls]++;
      if (cls.liquid) ls->pidGroup[kLiquid]++;
      if (cls.ice) ls->pidGroup[kIce]++;
      if (cls.mixed) ls->pidGroup[kMixed]++;
      if (cls.graupel) ls->pidGroup[kGraupel]++;
      if (cls.hail) ls->pidGroup[kHail]++;
    }
    if (cls.hail && iz > _hailTopIz) {
      _hailTopIz = iz;
    }
    if ((cls.graupel || cls.hail) && _pidTempKnown) {
      int64_t col = planeOffset + ix;
      if (tempGrid.state(TempGrid::kFreezing, col) != TempGrid::kNoData &&
          tempGrid.atOrAbove(TempGrid::kFreezing, col, zKm) &&
          !tempGrid.atOrAbove(TempGrid::kDivergence, col, zKm)) {
        _volGraupelHailMixed += dVol;
      }
    }

  }

}

/////////////////////////////////////////////////////////////
// Per-layer sums (plan §5.9): the cell count, and the sums for the
// means, over the cells with a valid value, of the groups that are on.
// The PID counts are kept in _addPid.

/////////////////////////////////////////////////////////////
// Echo type, cell by cell (plan §5.5): the volume in each type and
// with no type, the layer counts for compute_layer_props, and the
// largest code in each grid column, for the area fractions. The ECCO
// codes rise from stratiform through mixed to convective, so the
// largest code in a column is its most convective type. A code not in
// echo_types counts in no type, but is still a code for the column
// maximum.

int DpAccumulator::_echoTypeIndex(const DpFields::Data &echo, fl32 val) const
{
  if (!echo.valid(val)) {
    return -2;
  }
  long code = lround(val);
  if (code == 0) {
    return -2;
  }
  return (code > 0 && code < 256) ? _echoTypeOfCode[code] : -1;
}

void DpAccumulator::_addEcho(int iz, int64_t planeOffset, int len, double dVol)
{

  const DpFields::Data &echo = _inputMdv.dpFields.data(DpFields::kEchoType3D);
  if (echo.vol == nullptr) {
    return;
  }
  const vector<DpFields::EchoType> &types = _inputMdv.dpFields.echoTypes();
  const fl32 *val = echo.vol +
    iz * (int64_t) _inputMdv.grid.nx * _inputMdv.grid.ny + planeOffset;

  int layer = iz - _inputMdv.minValidLayer;
  LayerSums *ls = nullptr;
  if (_params.compute_layer_props && layer >= 0 &&
      layer < (int) _layerSums.size()) {
    ls = &_layerSums[layer];
  }

  for (int ix = 0; ix < len; ix++) {
    int itype = _echoTypeIndex(echo, val[ix]);
    if (itype == -2) {
      _volEchoMissing += dVol;
      if (ls) ls->echoMissing++;
      continue;
    }
    long code = lround(val[ix]);
    int64_t col = planeOffset + ix;
    if (code > _colEchoMax[col]) {
      _colEchoMax[col] = (int16_t) std::min(code, 32767L);
    }
    if (itype < 0) {
      continue;
    }
    _volEchoType[itype] += dVol;
    if (ls) {
      if (types[itype].convective) ls->echoConv++;
      if (types[itype].stratiform) ls->echoStrat++;
    }
  }

}

void DpAccumulator::_addLayer(int iz, int64_t planeOffset, int len)
{

  LayerSums &ls = _layerSums[iz - _inputMdv.minValidLayer];
  ls.n += len;

  const DpFields &fields = _inputMdv.dpFields;
  int64_t offset = iz * (int64_t) _inputMdv.grid.nx * _inputMdv.grid.ny +
    planeOffset;

  if (_params.compute_temp_props) {
    const DpFields::Data &temp = fields.data(DpFields::kModelTemp);
    if (temp.vol != nullptr) {
      const fl32 *val = temp.vol + offset;
      for (int ix = 0; ix < len; ix++) {
        if (temp.valid(val[ix])) {
          ls.tempSum += val[ix] * temp.scale + temp.offset;
          ls.tempN++;
        }
      }
    }
  }

  if (_params.compute_zdr_kdp_columns) {
    const DpFields::Data &zdr = fields.data(DpFields::kZdr);
    if (zdr.vol != nullptr) {
      const fl32 *val = zdr.vol + offset;
      for (int ix = 0; ix < len; ix++) {
        if (zdr.valid(val[ix])) {
          ls.zdrSum += val[ix];
          ls.zdrN++;
        }
      }
    }
    const DpFields::Data &kdp = fields.data(DpFields::kKdp);
    if (kdp.vol != nullptr) {
      const fl32 *val = kdp.vol + offset;
      for (int ix = 0; ix < len; ix++) {
        if (kdp.valid(val[ix])) {
          ls.kdpSum += val[ix];
          ls.kdpN++;
        }
      }
    }
  }

}

/////////////////////////////////////////////////////////////
// Histograms (plan §5.10), cell by cell: each valid value, in the
// field's canonical units, adds the cell volume to its bin; a value
// below the first bin goes in the first, above the last in the last.
// A missing value adds to the missing volume.

void DpAccumulator::_addHist(int iz, int64_t planeOffset, int len, double dVol)
{

  const DpFields &fields = _inputMdv.dpFields;
  const vector<DpFields::Hist> &hists = fields.histograms();
  int64_t offset = iz * (int64_t) _inputMdv.grid.nx * _inputMdv.grid.ny +
    planeOffset;

  for (size_t ih = 0; ih < hists.size(); ih++) {
    const DpFields::Hist &hist = hists[ih];
    const DpFields::Data &data = fields.data(hist.role);
    if (data.vol == nullptr) {
      continue;
    }
    vector<double> &bins = _histVol[ih];
    const fl32 *val = data.vol + offset;
    for (int ix = 0; ix < len; ix++) {
      if (!data.valid(val[ix])) {
        _histMissing[ih] += dVol;
        continue;
      }
      double vv = val[ix] * data.scale + data.offset;
      int ib = (int) floor((vv - hist.start) / hist.width);
      ib = max(0, min(hist.nBins - 1, ib));
      bins[ib] += dVol;
    }
  }

}

/////////////////////////////////////////////////////////////
// Field statistics (plan §5.6), cell by cell: each valid value in the
// entry's region is kept with its cell volume. The regions are those
// of the temperature properties (§5.3), by the cell's height against
// its column's levels; a cell in a column with no temperature is in no
// region but ALL.

void DpAccumulator::_addStats(int iz, int64_t planeOffset, int len, double dVol)
{

  const DpFields &fields = _inputMdv.dpFields;
  const vector<DpFields::StatEntry> &entries = fields.stormStats();
  const TempGrid &tempGrid = _inputMdv.tempGrid;
  double zKm = _inputMdv.grid.minz + iz * _inputMdv.grid.dz;
  int64_t offset = iz * (int64_t) _inputMdv.grid.nx * _inputMdv.grid.ny +
    planeOffset;

  for (size_t ie = 0; ie < entries.size(); ie++) {

    const DpFields::StatEntry &entry = entries[ie];
    const DpFields::Data &data = fields.data(entry.role);
    if (data.vol == nullptr) {
      continue;
    }
    bool needEcho = (entry.region == Params::REGION_CONVECTIVE ||
                     entry.region == Params::REGION_STRATIFORM);
    bool needTemp = (entry.region != Params::REGION_ALL && !needEcho);
    if (needTemp && !tempGrid.valid()) {
      continue;
    }
    const DpFields::Data &echo = fields.data(DpFields::kEchoType3D);
    if (needEcho && echo.vol == nullptr) {
      continue;
    }
    vector<WeightedValue> &vals = _statValues[ie];
    const fl32 *val = data.vol + offset;

    for (int ix = 0; ix < len; ix++) {
      if (!data.valid(val[ix])) {
        continue;
      }
      if (needEcho) {
        int itype = _echoTypeIndex(echo, echo.vol[offset + ix]);
        if (itype < 0) {
          continue;
        }
        const DpFields::EchoType &et = fields.echoTypes()[itype];
        if (entry.region == Params::REGION_CONVECTIVE ? !et.convective
                                                      : !et.stratiform) {
          continue;
        }
      } else if (needTemp) {
        int64_t col = planeOffset + ix;
        if (tempGrid.state(TempGrid::kFreezing, col) == TempGrid::kNoData) {
          continue;
        }
        bool cold = tempGrid.atOrAbove(TempGrid::kFreezing, col, zKm);
        bool inRegion;
        switch (entry.region) {
          case Params::REGION_BELOW_FREEZING:
            inRegion = !cold;
            break;
          case Params::REGION_ABOVE_FREEZING:
            inRegion = cold;
            break;
          case Params::REGION_MIXED_PHASE_LAYER:
          default:
            inRegion = cold &&
              !tempGrid.atOrAbove(TempGrid::kDivergence, col, zKm);
            break;
        }
        if (!inRegion) {
          continue;
        }
      }
      vals.push_back({ (float) (val[ix] * data.scale + data.offset),
                       (float) dVol });
    }

  }

}

/////////////////////////////////////////////////////////////
// S2 skeleton: count each needed field's valid values (debug only).

void DpAccumulator::_countValid(int iz, int64_t planeOffset, int len)
{

  const DpFields &fields = _inputMdv.dpFields;
  int64_t nptsPlane = (int64_t) _inputMdv.grid.nx * _inputMdv.grid.ny;
  _nCells += len;

  for (int ii = 0; ii < DpFields::kNRoles; ii++) {
    const DpFields::Data &data = fields.data((DpFields::Role) ii);
    if (data.vol == nullptr) {
      continue;
    }
    // a 2-D field is visited at every level of the column
    const fl32 *val = data.vol + planeOffset;
    if (!data.is2D) {
      val += iz * nptsPlane;
    }
    int64_t nValid = 0;
    for (int ix = 0; ix < len; ix++) {
      if (data.valid(val[ix])) {
        nValid++;
      }
    }
    _nValid[ii] += nValid;
  }

}

void DpAccumulator::finish(int stormNum, titan_dp::GpropsRow &gprops,
                           std::vector<GpropsExtValues> &ext)

{

  if (_params.compute_temp_props) {
    _finishTemp(gprops);
  }
  if (_params.compute_pid_props) {
    _finishPid(gprops, ext);
  }
  if (_params.compute_echo_type_props) {
    _finishEcho(ext);
  }
  _finishPrecip(gprops);
  if (_params.compute_terrain_props) {
    _finishTerrain(gprops);
  }
  if (_params.compute_zdr_kdp_columns) {
    _columns.compute(*_cprops, gprops.dp);
  }
  if (!_histVol.empty()) {
    _finishHist(ext);
  }
  if (!_statValues.empty()) {
    _finishStats(ext);
  }

  if (_params.debug >= Params::DEBUG_EXTRA) {
    cerr << "DpAccumulator: storm " << stormNum
         << ", cells " << _nCells << ", columns " << _cols.size()
         << ", valid values:";
    const DpFields &fields = _inputMdv.dpFields;
    for (int ii = 0; ii < DpFields::kNRoles; ii++) {
      if (fields.data((DpFields::Role) ii).vol != nullptr) {
        cerr << " " << DpFields::roleLabel((DpFields::Role) ii)
             << " " << _nValid[ii];
      }
    }
    cerr << endl;
  }

}

/////////////////////////////////////////////////////////////
// Temperature properties (plan §5.2, §5.3).
//
// The levels are means over the projected-area columns whose crossing
// is on the grid (kFound); a level that is off the grid in every
// column stays missing. The fractions are of the whole storm volume,
// so the regions and _volTempMissing add up to it.

void DpAccumulator::_finishTemp(titan_dp::GpropsRow &gprops) const

{

  titan_dp::DpProps &dp = gprops.dp;
  const TempGrid &tempGrid = _inputMdv.tempGrid;

  if (!tempGrid.valid()) {
    // the group is on, but this scan has no temperature
    dp.temp_source = titan_dp::DpProps::kTempNone;
    return;
  }
  dp.temp_source = titan_dp::DpProps::kTempFromInputVolume;

  float meanHt[TempGrid::kNLevels];
  for (int il = 0; il < TempGrid::kNLevels; il++) {
    TempGrid::Level level = (TempGrid::Level) il;
    double sum = 0.0;
    int64_t nn = 0;
    for (int64_t col : _cols) {
      if (tempGrid.state(level, col) == TempGrid::kFound) {
        sum += tempGrid.height(level, col);
        nn++;
      }
    }
    meanHt[il] = (nn > 0) ? (float) (sum / nn) : kMissingFloat;
  }

  dp.freezing_level_ht = meanHt[TempGrid::kFreezing];
  dp.ht_minus20 = meanHt[TempGrid::kMinus20];
  dp.divergence_level_ht = meanHt[TempGrid::kDivergence];

  if (dp.freezing_level_ht != kMissingFloat) {
    dp.top_above_frz = gprops.top - dp.freezing_level_ht;
    dp.base_below_frz = dp.freezing_level_ht - gprops.base;
    dp.ht_of_dbz_max_above_frz = gprops.ht_of_dbz_max - dp.freezing_level_ht;
  }

  if (_vol > 0.0) {
    dp.vol_frac_temp_above_0c = (float) (_volWarm / _vol);
    dp.vol_frac_temp_below_0c = (float) (_volCold / _vol);
    dp.vol_frac_mixed_phase_layer = (float) (_volMixedPhase / _vol);
    dp.vol_frac_above_div_level = (float) (_volAboveDiv / _vol);
    dp.vol_frac_temp_missing = (float) (_volTempMissing / _vol);
  }
  dp.vol_above_frz = (float) _volCold;
  dp.vol_mixed_phase_layer = (float) _volMixedPhase;

}

/////////////////////////////////////////////////////////////
// DP precip flux (plan §5.1): the sum, over the projected-area columns
// with a valid rate, of rate x cell area; with the mean and max rate
// over the same columns. Missing if the source field is not present in
// this scan, or no column has a valid rate.
//
// rate (mm/hr) x area (km2) is 1000 m3/hr, so dividing by 3.6 gives
// m3/s, as for the v5 Z-R precip_flux. The cell area is v5's, at the
// storm centroid, so the two fluxes are comparable.

void DpAccumulator::_finishPrecip(titan_dp::GpropsRow &gprops) const

{

  const DpFields &fields = _inputMdv.dpFields;
  const DpFields::Data &data = fields.data(fields.dpPrecipFluxRole());
  if (data.vol == nullptr) {
    return;
  }

  double sum = 0.0;
  double maxRate = 0.0;
  int64_t nn = 0;
  for (int64_t col : _cols) {
    double rate;
    if (_columnRate(data, col, rate)) {
      sum += rate;
      if (nn == 0 || rate > maxRate) {
        maxRate = rate;
      }
      nn++;
    }
  }
  if (nn == 0) {
    return;
  }

  titan_dp::DpProps &dp = gprops.dp;
  dp.precip_flux = (float) (sum * _cprops->dAreaAtCentroid() / 3.6);
  dp.precip_rate_mean = (float) (sum / nn);
  dp.precip_rate_max = (float) maxRate;

}

/////////////////////////////////////////////////////////////
// The rate for one column. The 2-D QPE is the column's value. The 3-D
// rate is taken from the levels as v5 takes the reflectivity for
// precip_flux (Area::_computePrecip), by precip_computation_mode:
//
//   PRECIP_FROM_COLUMN_MAX             the max over the precip layers
//   PRECIP_FROM_LOWEST_AVAILABLE_REFL  the lowest valid value in them
//   PRECIP_AT_SPECIFIED_HT,
//   PRECIP_AT_LOWEST_VALID_HT          the value at the precip plane
//
// The precip layers are those between precip_min_ht and precip_max_ht,
// as the param help describes. v5 uses those limits only to choose its
// columns, and then searches the full column; here the columns are the
// projected area, so the limits apply to the levels searched.

bool DpAccumulator::_columnRate(const DpFields::Data &data, int64_t col,
                                double &rate) const

{

  if (data.is2D) {
    if (!data.valid(data.vol[col])) {
      return false;
    }
    rate = data.vol[col] * data.scale;
    return true;
  }

  const InputMdv &mdv = _inputMdv;
  int64_t nptsPlane = (int64_t) mdv.grid.nx * mdv.grid.ny;
  Params::precip_mode_t mode = _params.precip_computation_mode;

  if (mode == Params::PRECIP_FROM_COLUMN_MAX ||
      mode == Params::PRECIP_FROM_LOWEST_AVAILABLE_REFL) {
    bool found = false;
    for (int iz = mdv.minPrecipLayer; iz <= mdv.maxPrecipLayer; iz++) {
      fl32 val = data.vol[iz * nptsPlane + col];
      if (!data.valid(val)) {
        continue;
      }
      if (mode == Params::PRECIP_FROM_LOWEST_AVAILABLE_REFL) {
        rate = val * data.scale;
        return true;
      }
      if (!found || val * data.scale > rate) {
        rate = val * data.scale;
        found = true;
      }
    }
    return found;
  }

  fl32 val = data.vol[mdv.specifiedPrecipLayer * nptsPlane + col];
  if (!data.valid(val)) {
    return false;
  }
  rate = val * data.scale;
  return true;

}

/////////////////////////////////////////////////////////////
// Terrain and data quality (plan §5.11). Each property is missing if
// its field is not present in this scan.
//
// terrain_ht_mean and lowest_beam_ht_mean are means over the
// projected-area columns with a valid value; the lowest beam height of
// a column is its lowest valid BeamHt at any level, so it says how low
// the radar sees under the storm, not only within it. The fractions
// are of the whole storm volume.

void DpAccumulator::_finishTerrain(titan_dp::GpropsRow &gprops) const

{

  const DpFields &fields = _inputMdv.dpFields;
  titan_dp::DpProps &dp = gprops.dp;

  const DpFields::Data &terrain = fields.data(DpFields::kTerrainHt);
  if (terrain.vol != nullptr) {
    // a 2-D field: one value per column
    double sum = 0.0;
    int64_t nn = 0;
    for (int64_t col : _cols) {
      if (terrain.valid(terrain.vol[col])) {
        sum += terrain.vol[col] * terrain.scale;
        nn++;
      }
    }
    if (nn > 0) {
      dp.terrain_ht_mean = (float) (sum / nn);
      dp.base_agl = gprops.base - dp.terrain_ht_mean;
      dp.top_agl = gprops.top - dp.terrain_ht_mean;
    }
  }

  const DpFields::Data &beam = fields.data(DpFields::kBeamHt);
  if (beam.vol != nullptr) {
    int64_t nptsPlane = (int64_t) _inputMdv.grid.nx * _inputMdv.grid.ny;
    int nz = _inputMdv.grid.nz;
    double sum = 0.0;
    int64_t nn = 0;
    for (int64_t col : _cols) {
      bool found = false;
      double minHt = 0.0;
      for (int iz = 0; iz < nz; iz++) {
        fl32 val = beam.vol[iz * nptsPlane + col];
        if (beam.valid(val) && (!found || val * beam.scale < minHt)) {
          minHt = val * beam.scale;
          found = true;
        }
      }
      if (found) {
        sum += minHt;
        nn++;
      }
    }
    if (nn > 0) {
      dp.lowest_beam_ht_mean = (float) (sum / nn);
    }
  }

  if (_vol > 0.0) {
    if (fields.data(DpFields::kCoverage).vol != nullptr) {
      dp.coverage_frac = (float) (_volCovered / _vol);
    }
    if (fields.data(DpFields::kExtinction).vol != nullptr) {
      dp.blocked_frac = (float) (_volBlocked / _vol);
    }
  }

}

/////////////////////////////////////////////////////////////
// Model winds (plan §5.2), from the model U and V in the input volume,
// which DpFields reads on the reflectivity grid.
//
// The column is the grid column nearest the storm's projected-area
// centroid, as for the model wind that tracking uses
// (ModelProfile::getLayerMeanWind, TrForecast); and the mean is taken
// as there: over the levels between model_winds_min_altitude_km and
// model_winds_max_altitude_km, or if none, the level nearest the
// middle of that layer, counting a level only if U and V are both
// valid. So model_u_mean and model_v_mean are the steering wind that
// tracking uses when its winds also come from the input volume.
//
// The shear, 0-6 km above ground as nearly as the grid allows (user,
// 2026-12-26; plan §5.2). The grid does not reach the ground (the KFTG
// grid starts at 2 km MSL, over terrain from 1 to 4.3 km), and the
// model winds have values below the ground, filled in by the model or
// the remap, so the lowest valid wind may be underground. With the
// terrain height of the column (FIELD_TERRAIN_HT):
//
//   base  the lowest level at or above the terrain with a valid wind
//   top   the terrain height + kShearDepthKm
//
// Without it, the base is the lowest level with a valid wind, and the
// top kShearDepthKm above the base. The top is interpolated linearly
// between the valid levels around it, and the shear is missing if it
// is above the highest valid level. model_wind_terrain_ht and
// shear_base_ht record which layer was used.
//
// The profiles hold U and V at every grid level (D7), missing where
// either is missing; the level heights are those of the scan's grid
// (grid_minz, grid_dz in the scans table). A storm with no column (no
// winds, or a centroid off the grid) still gets the profile columns,
// all missing, so every storm has the same columns.

void DpAccumulator::finishWinds(titan_dp::GpropsRow &gprops,
                                std::vector<GpropsExtValues> &ext) const

{

  if (!_params.store_model_winds) {
    return;
  }

  const InputMdv &mdv = _inputMdv;
  int nz = mdv.grid.nz;
  vector<float> uProf(nz, kMissingFloat);
  vector<float> vProf(nz, kMissingFloat);

  const DpFields &fields = mdv.dpFields;
  const DpFields::Data &uData = fields.data(DpFields::kModelU);
  const DpFields::Data &vData = fields.data(DpFields::kModelV);

  // the column nearest the projected-area centroid
  int ix = (int) floor((gprops.proj_area_centroid_x - mdv.grid.minx) /
                       mdv.grid.dx + 0.5);
  int iy = (int) floor((gprops.proj_area_centroid_y - mdv.grid.miny) /
                       mdv.grid.dy + 0.5);
  bool haveColumn = (uData.vol != nullptr && vData.vol != nullptr &&
                     ix >= 0 && ix < mdv.grid.nx &&
                     iy >= 0 && iy < mdv.grid.ny);

  if (haveColumn) {

    int64_t nptsPlane = (int64_t) mdv.grid.nx * mdv.grid.ny;
    int64_t col = (int64_t) iy * mdv.grid.nx + ix;
    vector<double> zz(nz);
    vector<bool> valid(nz, false);
    for (int iz = 0; iz < nz; iz++) {
      zz[iz] = mdv.grid.minz + iz * mdv.grid.dz;
      fl32 uu = uData.vol[iz * nptsPlane + col];
      fl32 vv = vData.vol[iz * nptsPlane + col];
      if (uData.valid(uu) && vData.valid(vv)) {
        uProf[iz] = uu;
        vProf[iz] = vv;
        valid[iz] = true;
      }
    }

    // steering-layer mean
    double minHt = _params.model_winds_min_altitude_km;
    double maxHt = _params.model_winds_max_altitude_km;
    vector<int> layer;
    for (int iz = 0; iz < nz; iz++) {
      if (zz[iz] >= minHt && zz[iz] <= maxHt) {
        layer.push_back(iz);
      }
    }
    if (layer.empty()) {
      double midHt = (minHt + maxHt) / 2.0;
      int closest = 0;
      for (int iz = 1; iz < nz; iz++) {
        if (fabs(zz[iz] - midHt) < fabs(zz[closest] - midHt)) {
          closest = iz;
        }
      }
      layer.push_back(closest);
    }
    double sumU = 0.0, sumV = 0.0;
    int count = 0;
    for (int iz : layer) {
      if (valid[iz]) {
        sumU += uProf[iz];
        sumV += vProf[iz];
        count++;
      }
    }
    if (count > 0) {
      gprops.dp.model_u_mean = (float) (sumU / count);
      gprops.dp.model_v_mean = (float) (sumV / count);
    }

    // the column's terrain height, if known
    const DpFields::Data &terrain = fields.data(DpFields::kTerrainHt);
    bool haveTerrain = false;
    double terrainHt = 0.0;
    if (terrain.vol != nullptr && terrain.valid(terrain.vol[col])) {
      terrainHt = terrain.vol[col] * terrain.scale;
      haveTerrain = true;
      gprops.dp.model_wind_terrain_ht = (float) terrainHt;
    }

    // shear: base, then top kShearDepthKm above the terrain or base
    int bot = -1;
    for (int iz = 0; iz < nz; iz++) {
      if (valid[iz] && (!haveTerrain || zz[iz] >= terrainHt)) {
        bot = iz;
        break;
      }
    }
    if (bot >= 0) {
      gprops.dp.shear_base_ht = (float) zz[bot];
      double topHt = (haveTerrain ? terrainHt : zz[bot]) + kShearDepthKm;
      // the valid levels at or below topHt and above it
      int below = -1, above = -1;
      for (int iz = bot; iz < nz; iz++) {
        if (!valid[iz]) {
          continue;
        }
        if (zz[iz] <= topHt + 1.0e-6) {
          below = iz;
        } else {
          above = iz;
          break;
        }
      }
      double uTop = 0.0, vTop = 0.0;
      bool haveTop = false;
      if (below >= 0 && fabs(zz[below] - topHt) <= 1.0e-6) {
        uTop = uProf[below];
        vTop = vProf[below];
        haveTop = true;
      } else if (below >= 0 && above >= 0) {
        double wt = (topHt - zz[below]) / (zz[above] - zz[below]);
        uTop = uProf[below] + wt * (uProf[above] - uProf[below]);
        vTop = vProf[below] + wt * (vProf[above] - vProf[below]);
        haveTop = true;
      }
      if (haveTop) {
        gprops.dp.shear_0_6km_u = (float) (uTop - uProf[bot]);
        gprops.dp.shear_0_6km_v = (float) (vTop - vProf[bot]);
      }
    }

  }

  GpropsExtValues uExt;
  uExt.name = "model_u_profile";
  uExt.dimName = "n_grid_levels";
  uExt.units = "m/s";
  uExt.longName = "model U wind at each grid level, at the projected area centroid";
  uExt.values = uProf;
  ext.push_back(uExt);

  GpropsExtValues vExt = uExt;
  vExt.name = "model_v_profile";
  vExt.longName = "model V wind at each grid level, at the projected area centroid";
  vExt.values = vProf;
  ext.push_back(vExt);

}

/////////////////////////////////////////////////////////////
// PID properties (plan §5.4). Every fraction is of the whole storm
// volume; the weather, non-weather and missing fractions add to 1,
// and a group is the sum of its classes. All are missing for a scan
// without the PID field. The extension columns are added for every
// storm, missing where not computed, so every storm has them:
// pid_vol_frac (one value per weather class; not added if the table
// has no weather class), graupel_hail_vol_mixed_phase and
// hail_top_ht.

void DpAccumulator::_finishPid(titan_dp::GpropsRow &gprops,
                               std::vector<GpropsExtValues> &ext) const

{

  bool havePid = (_inputMdv.dpFields.data(DpFields::kPid).vol != nullptr &&
                  _vol > 0.0);
  size_t nClasses = _pidClasses.size();
  vector<float> classFrac(nClasses, kMissingFloat);
  float graupelHailMixed = kMissingFloat;
  float hailTop = kMissingFloat;

  if (havePid) {

    titan_dp::DpProps &dp = gprops.dp;
    double volWeather = 0.0;
    double volLiquid = 0.0, volIce = 0.0, volMixed = 0.0;
    double volGraupel = 0.0, volHail = 0.0;
    for (size_t ii = 0; ii < nClasses; ii++) {
      double vv = _volPidClass[ii];
      const PidClass &cls = _pidClasses[ii];
      classFrac[ii] = (float) (vv / _vol);
      volWeather += vv;
      if (cls.liquid) volLiquid += vv;
      if (cls.ice) volIce += vv;
      if (cls.mixed) volMixed += vv;
      if (cls.graupel) volGraupel += vv;
      if (cls.hail) volHail += vv;
    }
    dp.pid_weather_frac = (float) (volWeather / _vol);
    dp.pid_nonweather_frac = (float) (_volPidNonWeather / _vol);
    dp.pid_missing_frac = (float) (_volPidMissing / _vol);
    dp.pid_vol_frac_liquid = (float) (volLiquid / _vol);
    dp.pid_vol_frac_ice = (float) (volIce / _vol);
    dp.pid_vol_frac_mixed = (float) (volMixed / _vol);
    dp.pid_vol_frac_graupel = (float) (volGraupel / _vol);
    dp.pid_vol_frac_hail = (float) (volHail / _vol);

    if (_pidTempKnown) {
      graupelHailMixed = (float) _volGraupelHailMixed;
    }
    if (_hailTopIz >= 0) {
      hailTop = (float) (_inputMdv.grid.minz + _hailTopIz * _inputMdv.grid.dz);
    }

  }

  if (nClasses > 0) {
    GpropsExtValues frac;
    frac.name = "pid_vol_frac";
    frac.dimName = "n_pid_classes";
    frac.longName = "volume fraction in each PID weather class";
    frac.values = classFrac;
    ext.push_back(frac);
  }

  GpropsExtValues ghm;
  ghm.name = "graupel_hail_vol_mixed_phase";
  ghm.units = "km3";
  ghm.longName = "graupel and hail volume between the freezing and divergence levels";
  ghm.values.assign(1, graupelHailMixed);
  ext.push_back(ghm);

  GpropsExtValues top;
  top.name = "hail_top_ht";
  top.units = "km";
  top.longName = "height of the highest cell with a hail PID class";
  top.values.assign(1, hailTop);
  ext.push_back(top);

}

/////////////////////////////////////////////////////////////
// Echo type columns (plan §5.5), all gprops extension columns. The
// volume fractions are of the whole storm volume; the area fractions
// of the projected area, counted in grid columns (every column of a
// storm has the same area, dAreaAtCentroid). All are missing for a
// scan without the echo type, and added for every storm, so every
// storm has the same columns.

void DpAccumulator::_finishEcho(std::vector<GpropsExtValues> &ext) const

{

  const vector<DpFields::EchoType> &types = _inputMdv.dpFields.echoTypes();
  size_t nTypes = types.size();
  bool haveEcho =
    (_inputMdv.dpFields.data(DpFields::kEchoType3D).vol != nullptr &&
     _vol > 0.0 && !_cols.empty());

  float convVol = kMissingFloat, stratVol = kMissingFloat;
  float missVol = kMissingFloat;
  float convArea = kMissingFloat, stratArea = kMissingFloat;
  float missArea = kMissingFloat;
  vector<float> typeVol(nTypes, kMissingFloat);
  vector<float> typeArea(nTypes, kMissingFloat);

  if (haveEcho) {

    double cv = 0.0, sv = 0.0;
    for (size_t ii = 0; ii < nTypes; ii++) {
      typeVol[ii] = (float) (_volEchoType[ii] / _vol);
      if (types[ii].convective) cv += _volEchoType[ii];
      if (types[ii].stratiform) sv += _volEchoType[ii];
    }
    convVol = (float) (cv / _vol);
    stratVol = (float) (sv / _vol);
    missVol = (float) (_volEchoMissing / _vol);

    vector<int64_t> nType(nTypes, 0);
    int64_t nConv = 0, nStrat = 0, nMiss = 0;
    for (int64_t col : _cols) {
      int code = _colEchoMax[col];
      if (code <= 0) {
        nMiss++;
        continue;
      }
      int itype = (code < 256) ? _echoTypeOfCode[code] : -1;
      if (itype < 0) {
        continue;
      }
      nType[itype]++;
      if (types[itype].convective) nConv++;
      if (types[itype].stratiform) nStrat++;
    }
    double nCols = (double) _cols.size();
    for (size_t ii = 0; ii < nTypes; ii++) {
      typeArea[ii] = (float) (nType[ii] / nCols);
    }
    convArea = (float) (nConv / nCols);
    stratArea = (float) (nStrat / nCols);
    missArea = (float) (nMiss / nCols);

  }

  auto add1 = [&](const char *name, const char *longName, float value) {
    GpropsExtValues ev;
    ev.name = name;
    ev.longName = longName;
    ev.values.assign(1, value);
    ext.push_back(ev);
  };
  add1("convective_vol_frac", "volume fraction with a convective echo type", convVol);
  add1("stratiform_vol_frac", "volume fraction with a stratiform echo type", stratVol);
  add1("echo_type_missing_frac", "volume fraction with no echo type", missVol);
  add1("convective_area_frac",
       "projected area fraction whose column echo type is convective", convArea);
  add1("stratiform_area_frac",
       "projected area fraction whose column echo type is stratiform", stratArea);
  add1("echo_type_missing_area_frac",
       "projected area fraction with no echo type in the column", missArea);

  // a dimension of length 0 cannot be written
  if (nTypes > 0) {
    GpropsExtValues vol;
    vol.name = "echo_type_vol_frac";
    vol.dimName = "n_echo_types";
    vol.longName = "volume fraction in each echo type";
    vol.values = typeVol;
    ext.push_back(vol);
    GpropsExtValues area;
    area.name = "echo_type_area_frac";
    area.dimName = "n_echo_types";
    area.longName = "projected area fraction by the largest echo type in each column";
    area.values = typeArea;
    ext.push_back(area);
  }

}

/////////////////////////////////////////////////////////////
// Per-layer properties (plan §5.9), for the layers table. Every
// column of a group that is on is added for every storm, missing
// where not computed, so every storm has the same columns: a layer
// with no storm cells, a mean with no valid value, or a scan without
// the field. The fractions are of the storm volume in the layer (user,
// 2026-12-26); the weather, non-weather and missing fractions add to
// 1 in each layer with cells.

void DpAccumulator::finishLayers(int baseLayer, int topLayer,
                                 std::vector<GpropsExtValues> &layersExt) const

{

  if (!_params.compute_layer_props || topLayer < baseLayer) {
    return;
  }
  int nLayers = topLayer - baseLayer + 1;
  const DpFields &fields = _inputMdv.dpFields;

  // a new column, all missing; returns its index in layersExt (an
  // index, since a later push_back may move the values)
  auto addColumn = [&](const char *name, const char *units,
                       const char *longName) -> size_t {
    GpropsExtValues ev;
    ev.name = name;
    ev.units = units;
    ev.longName = longName;
    ev.values.assign(nLayers, kMissingFloat);
    layersExt.push_back(ev);
    return layersExt.size() - 1;
  };
  auto sums = [&](int il) -> const LayerSums * {
    int layer = baseLayer + il;
    if (layer < 0 || layer >= (int) _layerSums.size() ||
        _layerSums[layer].n == 0) {
      return nullptr;
    }
    return &_layerSums[layer];
  };

  if (_params.compute_temp_props) {
    vector<float> &tempMean = layersExt[
      addColumn("temp_mean", "C", "mean temperature of the storm cells in the layer")].values;
    for (int il = 0; il < nLayers; il++) {
      const LayerSums *ls = sums(il);
      if (ls && ls->tempN > 0) {
        tempMean[il] = (float) (ls->tempSum / ls->tempN);
      }
    }
  }

  if (_params.compute_pid_props) {
    bool havePid = (fields.data(DpFields::kPid).vol != nullptr);
    struct {
      const char *name;
      const char *longName;
      int group;         // -1: weather, -2: non-weather, -3: missing
    } cols[] = {
      { "pid_weather_frac", "layer volume fraction with a weather PID class", -1 },
      { "pid_nonweather_frac", "layer volume fraction with another PID code", -2 },
      { "pid_missing_frac", "layer volume fraction with no PID", -3 },
      { "pid_vol_frac_liquid", "layer volume fraction in the liquid PID classes", kLiquid },
      { "pid_vol_frac_ice", "layer volume fraction in the ice PID classes", kIce },
      { "pid_vol_frac_mixed", "layer volume fraction in the mixed-phase PID classes", kMixed },
      { "pid_vol_frac_graupel", "layer volume fraction in the graupel PID classes", kGraupel },
      { "pid_vol_frac_hail", "layer volume fraction in the hail PID classes", kHail },
    };
    for (const auto &cc : cols) {
      vector<float> &frac = layersExt[addColumn(cc.name, "", cc.longName)].values;
      if (!havePid) {
        continue;
      }
      for (int il = 0; il < nLayers; il++) {
        const LayerSums *ls = sums(il);
        if (!ls) {
          continue;
        }
        int64_t count = (cc.group == -1 ? ls->pidWeather :
                         cc.group == -2 ? ls->pidNonWeather :
                         cc.group == -3 ? ls->pidMissing :
                         ls->pidGroup[cc.group]);
        frac[il] = (float) ((double) count / ls->n);
      }
    }

    // The dominant weather class and group of each layer: the most
    // cells (every cell of a layer has the same volume), ties to the
    // first in pid_classes, or in the group order liquid, ice, mixed,
    // graupel, hail. pid_dominant is the class's PID code;
    // pid_dominant_group the group's number, 1 to 5 in that order (the
    // pid_group_code and pid_group_label tables in dp_params);
    // pid_dominant_frac the class's fraction of the storm volume in the
    // layer. Missing for a layer with no weather class. A class may be
    // in more than one group, so the group counts may add to more than
    // the weather cells.
    vector<float> &domClass = layersExt[addColumn(
      "pid_dominant", "",
      "PID code of the weather class with the most volume in the layer")].values;
    vector<float> &domFrac = layersExt[addColumn(
      "pid_dominant_frac", "",
      "layer volume fraction in the dominant PID class")].values;
    vector<float> &domGroup = layersExt[addColumn(
      "pid_dominant_group", "",
      "PID group with the most volume in the layer: 1 liquid, 2 ice,"
      " 3 mixed, 4 graupel, 5 hail")].values;
    const size_t nClasses = _pidClasses.size();
    if (havePid && nClasses > 0) {
      for (int il = 0; il < nLayers; il++) {
        const LayerSums *ls = sums(il);
        if (!ls || ls->pidWeather == 0) {
          continue;
        }
        const int64_t *counts =
          &_layerPidClass[(size_t) (baseLayer + il) * nClasses];
        size_t best = 0;
        for (size_t ic = 1; ic < nClasses; ic++) {
          if (counts[ic] > counts[best]) {
            best = ic;
          }
        }
        domClass[il] = (float) _pidClasses[best].code;
        domFrac[il] = (float) ((double) counts[best] / ls->n);
        int bestGroup = -1;
        for (int ig = 0; ig < kNPidGroups; ig++) {
          if (ls->pidGroup[ig] > 0 &&
              (bestGroup < 0 || ls->pidGroup[ig] > ls->pidGroup[bestGroup])) {
            bestGroup = ig;
          }
        }
        if (bestGroup >= 0) {
          domGroup[il] = (float) (bestGroup + 1);
        }
      }
    }
  }

  if (_params.compute_echo_type_props) {
    bool haveEcho = (fields.data(DpFields::kEchoType3D).vol != nullptr);
    struct {
      const char *name;
      const char *longName;
      int64_t LayerSums::*count;
    } cols[] = {
      { "convective_frac", "layer volume fraction with a convective echo type",
        &LayerSums::echoConv },
      { "stratiform_frac", "layer volume fraction with a stratiform echo type",
        &LayerSums::echoStrat },
      { "echo_type_missing_frac", "layer volume fraction with no echo type",
        &LayerSums::echoMissing },
    };
    for (const auto &cc : cols) {
      vector<float> &frac = layersExt[addColumn(cc.name, "", cc.longName)].values;
      if (!haveEcho) {
        continue;
      }
      for (int il = 0; il < nLayers; il++) {
        const LayerSums *ls = sums(il);
        if (ls) {
          frac[il] = (float) ((double) (ls->*cc.count) / ls->n);
        }
      }
    }
  }

  if (_params.compute_zdr_kdp_columns) {
    size_t izdr =
      addColumn("zdr_mean", "dB", "mean ZDR of the storm cells in the layer");
    size_t ikdp =
      addColumn("kdp_mean", "deg/km", "mean KDP of the storm cells in the layer");
    vector<float> &zdrMean = layersExt[izdr].values;
    vector<float> &kdpMean = layersExt[ikdp].values;
    for (int il = 0; il < nLayers; il++) {
      const LayerSums *ls = sums(il);
      if (ls && ls->zdrN > 0) {
        zdrMean[il] = (float) (ls->zdrSum / ls->zdrN);
      }
      if (ls && ls->kdpN > 0) {
        kdpMean[il] = (float) (ls->kdpSum / ls->kdpN);
      }
    }
  }

}

/////////////////////////////////////////////////////////////
// Histogram columns (plan §5.10): for each histogram, <prefix>_hist_vol
// (one value per bin) and <prefix>_hist_missing_frac, fractions of the
// whole storm volume, so the bins and the missing fraction add to 1.
// Added for every storm, missing for a scan without the field, so
// every storm has the same columns.

void DpAccumulator::_finishHist(std::vector<GpropsExtValues> &ext) const
{

  const DpFields &fields = _inputMdv.dpFields;
  const vector<DpFields::Hist> &hists = fields.histograms();

  for (size_t ih = 0; ih < hists.size(); ih++) {

    const DpFields::Hist &hist = hists[ih];
    bool have = (fields.data(hist.role).vol != nullptr && _vol > 0.0);

    GpropsExtValues bins;
    bins.name = hist.prefix + "_hist_vol";
    bins.dimName = "n_" + hist.prefix + "_hist_bins";
    bins.longName = "fraction of the storm volume in each " + hist.prefix + " bin";
    bins.values.assign(hist.nBins, kMissingFloat);

    GpropsExtValues missing;
    missing.name = hist.prefix + "_hist_missing_frac";
    missing.longName = "fraction of the storm volume with no " + hist.prefix + " value";
    missing.values.assign(1, kMissingFloat);

    if (have) {
      for (int ib = 0; ib < hist.nBins; ib++) {
        bins.values[ib] = (float) (_histVol[ih][ib] / _vol);
      }
      missing.values[0] = (float) (_histMissing[ih] / _vol);
    }

    ext.push_back(bins);
    ext.push_back(missing);

  }

}

/////////////////////////////////////////////////////////////
// Field statistic columns (plan §5.6): one gprops column per
// statistic, volume-weighted over the values kept in _addStats.
//
// SD is the population standard deviation, weighted. A percentile p is
// the first value, in increasing order, at which the cumulative volume
// reaches p of the total (weighted nearest rank): it is always one of
// the storm's values, and is reproducible exactly. The comparison
// allows a relative 1e-9, so that equal weights summed in floating
// point reach an exact fraction (e.g. 9 of 10 cells for P90).
//
// Every column is added for every storm, missing when the region has
// no valid value or the scan lacks the field or the temperature.

void DpAccumulator::_finishStats(std::vector<GpropsExtValues> &ext)
{

  const vector<DpFields::StatEntry> &entries = _inputMdv.dpFields.stormStats();

  for (size_t ie = 0; ie < entries.size(); ie++) {

    const DpFields::StatEntry &entry = entries[ie];
    vector<WeightedValue> &vals = _statValues[ie];

    // sorted by value, for the min, max and percentiles
    sort(vals.begin(), vals.end(),
         [](const WeightedValue &a, const WeightedValue &b) {
           return a.value < b.value;
         });
    double sumW = 0.0, sumWV = 0.0;
    for (const WeightedValue &wv : vals) {
      sumW += wv.weight;
      sumWV += (double) wv.weight * wv.value;
    }
    bool have = (!vals.empty() && sumW > 0.0);
    double mean = have ? sumWV / sumW : 0.0;

    auto percentile = [&](double pp) -> double {
      double target = pp * sumW * (1.0 - 1.0e-9);
      double cum = 0.0;
      for (const WeightedValue &wv : vals) {
        cum += wv.weight;
        if (cum >= target) {
          return wv.value;
        }
      }
      return vals.back().value;
    };

    for (size_t is = 0; is < entry.stats.size(); is++) {

      float result = kMissingFloat;
      if (have) {
        switch (entry.stats[is]) {
          case DpFields::kMean:
            result = (float) mean;
            break;
          case DpFields::kSd: {
            double sumSq = 0.0;
            for (const WeightedValue &wv : vals) {
              double dd = wv.value - mean;
              sumSq += wv.weight * dd * dd;
            }
            result = (float) sqrt(sumSq / sumW);
            break;
          }
          case DpFields::kMin:
            result = vals.front().value;
            break;
          case DpFields::kMax:
            result = vals.back().value;
            break;
          case DpFields::kP10:
            result = (float) percentile(0.10);
            break;
          case DpFields::kP50:
            result = (float) percentile(0.50);
            break;
          case DpFields::kP90:
            result = (float) percentile(0.90);
            break;
        }
      }

      GpropsExtValues ev;
      ev.name = entry.columns[is];
      ev.units = entry.units;
      static const char *kStatText[] = {
        "mean", "standard deviation", "minimum", "maximum",
        "10th percentile", "median", "90th percentile" };
      static const char *kRegionText[] = {
        "", ", below the freezing level", ", at or above the freezing level",
        ", freezing level to divergence level" };
      ev.longName = string("volume-weighted ") + kStatText[entry.stats[is]] +
        " of " + entry.prefix + kRegionText[entry.region];
      ev.values.assign(1, result);
      ext.push_back(ev);

    }

  }

}
