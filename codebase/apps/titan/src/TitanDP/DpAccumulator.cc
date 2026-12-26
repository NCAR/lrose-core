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
        _nCells(0)
{
  for (int ii = 0; ii < DpFields::kNRoles; ii++) {
    _nValid[ii] = 0;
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
  if ((int64_t) _colFlag.size() != nCols) {
    _colFlag.assign(nCols, 0);
  } else {
    for (int64_t col : _cols) {
      _colFlag[col] = 0;
    }
  }
  _cols.clear();

  _vol = 0.0;
  _volWarm = 0.0;
  _volCold = 0.0;
  _volMixedPhase = 0.0;
  _volAboveDiv = 0.0;
  _volTempMissing = 0.0;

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

  if (_params.compute_temp_props) {
    _addColumns(planeOffset, len);
    _addTemp(iz, planeOffset, len, dVol);
  }

  if (_params.debug >= Params::DEBUG_EXTRA) {
    _countValid(iz, planeOffset, len);
  }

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

void DpAccumulator::finish(int stormNum, titan_dp::GpropsRow &gprops) const

{

  if (_params.compute_temp_props) {
    _finishTemp(gprops);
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
