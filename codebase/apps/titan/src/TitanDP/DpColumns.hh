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
// DpColumns.hh
//
// The ZDR and KDP columns of a storm (compute_zdr_kdp_columns; storm
// properties plan §5.6), found by clumping within the storm.
//
// EOL, NCAR, Boulder CO
//
// Dec 2026
//
// Mike Dixon
//
/////////////////////////////////////////////////////////////
//
// As the dual-threshold identification finds sub-storms within a
// storm (ClumpingDualThresh), this finds the column within it: the
// storm's cells whose field value is at or above the threshold, and
// whose temperature is below max_temp_c (zdr_column, kdp_column), are
// clumped in 3-D with ClumpingMgr, as the storms are clumped, and the
// largest clump by volume is the column. Clumping in 3-D, rather than
// looking up each grid column, keeps a column that tilts with height
// (storm motion during a volume scan, or the updraft itself) in one
// clump (user, 2026-12-26).
//
// The overlap rule is ClumpingMgr's: runs of candidate cells join if
// they are in adjacent rows of a level, or in the same row of adjacent
// levels, and overlap by at least min_overlap cells. With 1, the
// default, cells join if they share a face, the same in x, y and
// height, so a tilted column stays in one clump if it has some width
// and does not shift by its full width per level. With 0, runs whose
// corners touch also join, but only along x: a run joins the level
// above only in the same row, so the rule is no longer symmetrical.
//
// Per storm, the work grid is the storm's x/y bounding box over the
// levels it occupies, with the candidate values in it and a value
// below any threshold elsewhere. The grid and the ClumpingMgr are kept
// from storm to storm, to save reallocating them.
//
// Not thread-safe: one per DpAccumulator, which is one per Props.
//
/////////////////////////////////////////////////////////////

#ifndef DpColumns_HH
#define DpColumns_HH

#include <titan/dp/Rows.hh>
#include <euclid/ClumpingMgr.hh>
#include <cstdint>
#include <vector>
#include "Params.hh"
#include "DpFields.hh"

class InputMdv;
class ClumpProps;

class DpColumns {

public:

  DpColumns(const Params &params, const InputMdv &inputMdv);

  // Set the ZDR and KDP column properties of the storm in dp. Each
  // field's properties are left missing if the scan has no such field,
  // or no temperature.
  void compute(const ClumpProps &cprops, titan_dp::DpProps &dp);

private:

  const Params &_params;
  const InputMdv &_inputMdv;

  ClumpingMgr _clumping;

  // the work grid, nx * ny * nz, and per-column flags for the largest
  // clump's grid columns, nx * ny (kept from storm to storm)
  std::vector<fl32> _work;
  std::vector<uint8_t> _colFlag;

  // one field's column
  struct Column {
    int n = 0;              // clumps of at least min_vol_km3
    double vol = 0.0;       // km3, largest clump
    double topHt = 0.0;     // km MSL
    bool haveDepth = false;
    double depth = 0.0;     // km, top above the freezing level
    double maxVal = 0.0;
  };

  // false if the field or the temperature is missing in this scan
  bool _computeColumn(const ClumpProps &cprops, DpFields::Role role,
                      const Params::dp_column_t &settings, Column &col);

};

#endif
