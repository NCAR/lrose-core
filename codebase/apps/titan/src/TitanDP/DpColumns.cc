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
// DpColumns.cc
//
// The ZDR and KDP columns of a storm. See DpColumns.hh.
//
// EOL, NCAR, Boulder CO
//
// Dec 2026
//
// Mike Dixon
//
/////////////////////////////////////////////////////////////

#include "DpColumns.hh"
#include "InputMdv.hh"
#include "TempGrid.hh"
#include <euclid/ClumpProps.hh>
#include <algorithm>
using namespace std;

using titan_dp::kMissingFloat;

// the value of a work grid cell that is not a candidate: below any
// threshold
static const fl32 kNotCandidate = -1.0e30f;

DpColumns::DpColumns(const Params &params, const InputMdv &inputMdv) :
        _params(params),
        _inputMdv(inputMdv)
{
}

void DpColumns::compute(const ClumpProps &cprops, titan_dp::DpProps &dp)
{

  Column col;
  if (_computeColumn(cprops, DpFields::kZdr, _params.zdr_column, col)) {
    dp.zdr_col_n = col.n;
    dp.zdr_col_vol = (float) col.vol;
    if (col.n > 0) {
      dp.zdr_col_ht = (float) col.topHt;
      dp.zdr_col_max = (float) col.maxVal;
      if (col.haveDepth) {
        dp.zdr_col_depth = (float) col.depth;
      }
    }
  }

  col = Column();
  if (_computeColumn(cprops, DpFields::kKdp, _params.kdp_column, col)) {
    dp.kdp_col_n = col.n;
    dp.kdp_col_vol = (float) col.vol;
    if (col.n > 0) {
      dp.kdp_col_ht = (float) col.topHt;
      dp.kdp_col_max = (float) col.maxVal;
      if (col.haveDepth) {
        dp.kdp_col_depth = (float) col.depth;
      }
    }
  }

}

/////////////////////////////////////////////////////////////
// One field's column.
//
// Volumes are weighted as for the storm volume: each cell by the cell
// volume at the storm centroid for its layer (dVolAtCentroid), so
// the column volume is comparable with the storm's. The clumps are
// ranked by that volume. A clump smaller than min_vol_km3 is not
// counted; if the largest is smaller, there is no column (n 0, vol 0).
//
// The depth is the column top minus the freezing level, the mean of
// the freezing level over the column's grid columns where it is on
// the grid (TempGrid kFound), as for the storm's freezing_level_ht;
// missing if it is off the grid in all of them.

bool DpColumns::_computeColumn(const ClumpProps &cprops, DpFields::Role role,
                               const Params::dp_column_t &settings,
                               Column &col)

{

  const InputMdv &mdv = _inputMdv;
  const DpFields::Data &field = mdv.dpFields.data(role);
  const DpFields::Data &temp = mdv.dpFields.data(DpFields::kModelTemp);
  if (field.vol == nullptr || temp.vol == nullptr) {
    return false;
  }

  const vector<Interval> &intvs = cprops.intvLocal();
  if (intvs.empty()) {
    return true;
  }

  // the work grid: the storm's bounding box in x and y, over the
  // levels it occupies (planes counted from minValidLayer, as in the
  // storm's intervals)
  int minPlane = intvs[0].plane, maxPlane = intvs[0].plane;
  for (const Interval &intvl : intvs) {
    minPlane = min(minPlane, intvl.plane);
    maxPlane = max(maxPlane, intvl.plane);
  }
  int nxw = cprops.nXLocal();
  int nyw = cprops.nYLocal();
  int nzw = maxPlane - minPlane + 1;
  int64_t nPlaneWork = (int64_t) nxw * nyw;
  _work.assign(nPlaneWork * nzw, kNotCandidate);

  // fill it with the candidates
  int64_t nxGrid = mdv.grid.nx;
  int64_t nptsPlane = nxGrid * mdv.grid.ny;
  for (const Interval &intvl : intvs) {
    int jz = intvl.plane + mdv.minValidLayer;
    int64_t offset = jz * nptsPlane +
      (int64_t) (intvl.row_in_plane + cprops.minIy()) * nxGrid +
      intvl.begin + cprops.minIx();
    fl32 *work = _work.data() + (intvl.plane - minPlane) * nPlaneWork +
      (int64_t) intvl.row_in_plane * nxw + intvl.begin;
    for (int ix = 0; ix < intvl.len; ix++) {
      fl32 val = field.vol[offset + ix];
      fl32 tt = temp.vol[offset + ix];
      if (field.valid(val) && temp.valid(tt) &&
          tt * temp.scale + temp.offset < settings.max_temp_c) {
        work[ix] = val;
      }
    }
  }

  int nClumps = _clumping.performClumping(nxw, nyw, nzw, _work.data(),
                                          settings.min_overlap,
                                          (fl32) settings.threshold);

  // the volume of each clump; the largest
  const vector<double> &dVols = cprops.dVolAtCentroid();
  auto layerVol = [&](int workPlane) {
    int layer = workPlane + minPlane;
    return (layer >= 0 && layer < (int) dVols.size()) ? dVols[layer] : 0.0;
  };
  const Clump_order *clumps = _clumping.getClumps();
  int largest = -1;
  double largestVol = 0.0;
  for (int ic = 0; ic < nClumps; ic++) {
    const Clump_order &clump = clumps[ic];
    double vol = 0.0;
    for (int ii = 0; ii < clump.size; ii++) {
      const Interval *intvl = clump.ptr[ii];
      vol += intvl->len * layerVol(intvl->plane);
    }
    if (vol >= settings.min_vol_km3) {
      col.n++;
    }
    if (largest < 0 || vol > largestVol) {
      largest = ic;
      largestVol = vol;
    }
  }
  if (col.n == 0) {
    return true;
  }

  // the largest clump's top, max value and grid columns
  const Clump_order &clump = clumps[largest];
  col.vol = largestVol;
  _colFlag.assign(nPlaneWork, 0);
  int topPlane = -1;
  bool haveMax = false;
  for (int ii = 0; ii < clump.size; ii++) {
    const Interval *intvl = clump.ptr[ii];
    topPlane = max(topPlane, intvl->plane);
    const fl32 *work = _work.data() + intvl->plane * nPlaneWork +
      (int64_t) intvl->row_in_plane * nxw + intvl->begin;
    for (int ix = 0; ix < intvl->len; ix++) {
      if (!haveMax || work[ix] > col.maxVal) {
        col.maxVal = work[ix];
        haveMax = true;
      }
      _colFlag[(int64_t) intvl->row_in_plane * nxw + intvl->begin + ix] = 1;
    }
  }
  col.topHt = mdv.grid.minz + (topPlane + minPlane + mdv.minValidLayer) * mdv.grid.dz;

  const TempGrid &tempGrid = mdv.tempGrid;
  if (tempGrid.valid()) {
    double sum = 0.0;
    int64_t nn = 0;
    for (int iy = 0; iy < nyw; iy++) {
      for (int ix = 0; ix < nxw; ix++) {
        if (!_colFlag[(int64_t) iy * nxw + ix]) {
          continue;
        }
        int64_t gcol = (int64_t) (iy + cprops.minIy()) * nxGrid +
          ix + cprops.minIx();
        if (tempGrid.state(TempGrid::kFreezing, gcol) == TempGrid::kFound) {
          sum += tempGrid.height(TempGrid::kFreezing, gcol);
          nn++;
        }
      }
    }
    if (nn > 0) {
      col.haveDepth = true;
      col.depth = col.topHt - sum / nn;
    }
  }

  return true;

}
