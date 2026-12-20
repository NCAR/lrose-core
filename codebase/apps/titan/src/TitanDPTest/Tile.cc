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
// Tile.cc
//
// -tile: write a large day for measuring tracking (plan M9, design
// §4.8): each scan of a real storms file is repeated ntx x nty times,
// side by side on a grid ntx x nty times the size. Each copy is moved
// by whole grid widths, so the copies are far apart, and each one's
// storms track as the real ones did: the tracking problem grows
// in storms per scan, as over a mosaic, with realistic storm motion,
// splits and merges.
//
// Moved: the centroids (km or deg, by the grid spacing), the bounding
// box and the projected runs (grid cells). The polygon rays are
// relative to the centroid, and stay. The 3D runs are left out (each
// storm gets none), since tracking does not read them and they would
// make a mosaic-size file tens of GB; layers and histograms, which
// regression forecasts read, are kept.
/////////////////////////////////////////////////////////////

#include "TestSupport.hh"
#include "Tests.hh"

#include <titan/dp/StormsFile.hh>

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <vector>

namespace tdtest {

using namespace titan_dp;

int runTile(const Options &opts, const TileOptions &t)
{
  printf("Tile (plan M9): %s, %d x %d copies per scan\n",
         t.stormsPath.c_str(), t.ntx, t.nty);

  Dataset src(100000);
  StormsFileReader::Options ropts;
  ropts.details = StormsFileReader::Details::kAll;
  StormsFileReader sr;
  if (sr.read(t.stormsPath, src, ropts) != 0) {
    printf("  cannot read %s: %s\n", t.stormsPath.c_str(), sr.errStr().c_str());
    return 1;
  }

  Dataset ds;
  ds.params() = src.params();
  ds.setFileTime(src.fileTime());
  StormsFileWriter sw(opts.workDir);

  auto t0 = std::chrono::steady_clock::now();
  std::vector<LayerRow> layers;
  std::vector<HistRow> hist;
  std::vector<RunRow> noRuns, proj;
  for (int iscan = 0; iscan < src.nScans(); iscan++) {
    ScanRow hdr = src.scan(iscan);
    const Grid &g = hdr.grid;
    hdr.grid.nx = g.nx * t.ntx;
    hdr.grid.ny = g.ny * t.nty;
    ds.beginScan(hdr);
    int nStorms = src.scan(iscan).nstorms;
    int64_t first = nStorms > 0 ? src.stormIndex(iscan, 0) : 0;
    for (int ty = 0; ty < t.nty && nStorms > 0; ty++) {
      for (int tx = 0; tx < t.ntx; tx++) {
        int dix = tx * g.nx, diy = ty * g.ny;
        float dx = (float) (dix * g.dx), dy = (float) (diy * g.dy);
        for (int is = 0; is < nStorms; is++) {
          int64_t idx = first + is;
          GpropsRow gp = src.storm(idx);
          gp.vol_centroid_x += dx;
          gp.vol_centroid_y += dy;
          gp.refl_centroid_x += dx;
          gp.refl_centroid_y += dy;
          gp.precip_area_centroid_x += dx;
          gp.precip_area_centroid_y += dy;
          gp.proj_area_centroid_x += dx;
          gp.proj_area_centroid_y += dy;
          gp.bounding_min_ix += dix;
          gp.bounding_max_ix += dix;
          gp.bounding_min_iy += diy;
          gp.bounding_max_iy += diy;
          Span<const LayerRow> lay = src.layers(idx);
          Span<const HistRow> hst = src.hist(idx);
          Span<const RunRow> prj = src.projRuns(idx);
          layers.assign(lay.begin(), lay.end());
          hist.assign(hst.begin(), hst.end());
          proj.assign(prj.begin(), prj.end());
          for (RunRow &r : proj) {
            r.run_ix += dix;
            r.run_iy += diy;
          }
          ds.addStorm(gp, layers, hist, noRuns, proj);
        }
      }
    }
    ds.endScan();
    if (sw.append(ds) != 0) {
      printf("  append failed at scan %d: %s\n", iscan, sw.errStr().c_str());
      return 1;
    }
  }
  double secs = std::chrono::duration<double>
    (std::chrono::steady_clock::now() - t0).count();

  printf("  wrote %s: %d scans, %lld storms (%.1f per scan), %.1f s\n",
         sw.path().c_str(), ds.nScans(), (long long) ds.nStorms(),
         (double) ds.nStorms() / std::max(1, ds.nScans()), secs);
  return 0;
}

} // namespace tdtest
