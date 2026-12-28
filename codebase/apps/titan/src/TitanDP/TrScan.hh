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
// TrScan.hh
//
// The scan being tracked, as the tracking classes see it: the
// Dataset that holds it, its index, and its time and grid.
//
// The grid is held as a titan_grid_t, as Titan's tracking read it
// from the storm file. Its values are floats, and some of the
// tracking arithmetic is done in float, so using the float grid keeps
// the results the same as Titan's (M8 parity). The Dataset grid holds
// the same values as doubles.
//
// Lifetime: a TrScan points into the Dataset, and is valid until the
// Dataset is changed (a scan added, truncated or cleared).
//
// Mike Dixon, EOL, NCAR, Boulder, CO, USA
//
// Dec 2026
//
///////////////////////////////////////////////////////////////

#ifndef TrScan_HH
#define TrScan_HH

#include <ctime>
#include <cstring>
#include <titan/dp/Dataset.hh>
#include <rapformats/titan_grid.h>

class TrScan {

public:

  TrScan(const titan_dp::Dataset &ds, int scanNum) :
          _ds(&ds), _scanNum(scanNum)
  {
    const titan_dp::ScanRow &row = ds.scan(scanNum);
    time = (time_t) row.time;
    nStorms = row.nstorms;
    grid = toTitanGrid(row.grid);
  }

  const titan_dp::Dataset &ds() const { return *_ds; }
  int scanNum() const { return _scanNum; }
  const titan_dp::ScanRow &row() const { return _ds->scan(_scanNum); }
  const titan_dp::StormParams &sparams() const { return _ds->params(); }

  const titan_dp::GpropsRow &gprops(int stormNum) const {
    return _ds->storms(_scanNum)[stormNum];
  }

  // The scan's detail rows, or nullptr if the Dataset does not hold
  // them (the tracking code loads them before use).

  const titan_dp::ScanDetails *details() const {
    return _ds->details(_scanNum);
  }

  // The grid as InputMdv fills a titan_grid_t from the input volume.

  static titan_grid_t toTitanGrid(const titan_dp::Grid &in) {
    titan_grid_t out;
    memset(&out, 0, sizeof(out));
    out.proj_origin_lat = in.proj_origin_lat;
    out.proj_origin_lon = in.proj_origin_lon;
    out.minx = in.minx;
    out.miny = in.miny;
    out.minz = in.minz;
    out.dx = in.dx;
    out.dy = in.dy;
    out.dz = in.dz;
    out.sensor_x = in.sensor_x;
    out.sensor_y = in.sensor_y;
    out.sensor_z = in.sensor_z;
    out.sensor_lat = in.sensor_lat;
    out.sensor_lon = in.sensor_lon;
    out.proj_type = in.proj_type;
    out.dz_constant = in.dz_constant;
    out.nx = in.nx;
    out.ny = in.ny;
    out.nz = in.nz;
    if (in.proj_type == TITAN_PROJ_FLAT) {
      out.proj_params.flat.rotation = in.proj_rotation;
    } else if (in.proj_type == TITAN_PROJ_LAMBERT_CONF) {
      out.proj_params.lc2.lat1 = in.proj_lat1;
      out.proj_params.lc2.lat2 = in.proj_lat2;
    }
    return out;
  }

  // public for the tracking code, as Titan's storm file scan header

  time_t time;
  int nStorms;
  titan_grid_t grid;

private:

  const titan_dp::Dataset *_ds;
  int _scanNum;

};

#endif
