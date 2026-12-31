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
// TestSupport.cc
//
// Shared helpers for TitanDPTest. See TestSupport.hh.
//
// Mike Dixon, EOL, NCAR, Boulder, CO, USA
// Dec 2026
//
////////////////////////////////////////////////////////////////

#include "TestSupport.hh"

#include <fstream>
#include <stdexcept>
#include <vector>
#include <netcdf.h>
#include <sys/stat.h>
#include <toolsa/file_io.h>

namespace tdtest {

int nChecks = 0;
int nFailures = 0;

void reportFailure(const char *file, int line, const std::string &what)
{
  nFailures++;
  printf("    FAILED %s:%d: %s\n", file, line, what.c_str());
}

std::string testDir(const Options &opts, const std::string &name)
{
  std::string dir = opts.workDir + "/" + name;
  if (ta_makedir_recurse(dir.c_str())) {
    throw std::runtime_error("cannot make directory " + dir);
  }
  return dir;
}

void copyFile(const std::string &from, const std::string &to)
{
  std::ifstream in(from, std::ios::binary);
  std::ofstream out(to, std::ios::binary | std::ios::trunc);
  out << in.rdbuf();
  if (!in || !out) {
    throw std::runtime_error("cannot copy " + from + " to " + to);
  }
}

/////////////////////////////////////////////////////////////
// comparison

namespace {

template <class T>
int diffSpans(Span<const T> a, Span<const T> b, const std::string &label)
{
  if (a.size() != b.size()) {
    printf("    differs: %s count %zu vs %zu\n", label.c_str(), a.size(), b.size());
    return 1;
  }
  int nd = 0;
  for (size_t i = 0; i < a.size(); i++) {
    nd += diffRows(a[i], b[i], label);
  }
  return nd;
}

template <class T>
int diffLists(Span<const T> a, Span<const T> b, const std::string &label)
{
  bool same = a.size() == b.size();
  for (size_t i = 0; same && i < a.size(); i++) {
    same = a[i] == b[i];
  }
  if (!same) {
    printf("    differs: %s\n", label.c_str());
  }
  return same ? 0 : 1;
}

} // namespace

int compareStorms(const Dataset &a, const Dataset &b, bool details)
{
  int nd = diffRows(a.params(), b.params(), "storm params");
  if (a.nScans() != b.nScans() || a.nStorms() != b.nStorms()) {
    printf("    differs: %d vs %d scans, %ld vs %ld storms\n", a.nScans(), b.nScans(),
           (long) a.nStorms(), (long) b.nStorms());
    return nd + 1;
  }
  for (int i = 0; i < a.nScans(); i++) {
    nd += diffRows(a.scan(i), b.scan(i), "scan " + std::to_string(i));
  }
  for (int64_t i = 0; i < a.nStorms(); i++) {
    nd += diffRows(a.storm(i), b.storm(i), "gprops " + std::to_string(i));
  }
  if (a.sumLayers() != b.sumLayers() || a.sumHist() != b.sumHist() ||
      a.sumRuns() != b.sumRuns() || a.sumProjRuns() != b.sumProjRuns()) {
    printf("    differs: detail sums\n");
    nd++;
  }
  if (a.dpParams() != b.dpParams()) {
    printf("    differs: DP params: %s\n", a.dpParams().firstDifference(b.dpParams()).c_str());
    nd++;
  }
  const ExtColumnSet &ea = a.gpropsExt();
  const ExtColumnSet &eb = b.gpropsExt();
  if (ea.nColumns() != eb.nColumns()) {
    printf("    differs: %zu vs %zu extension columns\n", ea.nColumns(), eb.nColumns());
    nd++;
  }
  for (size_t c = 0; c < ea.nColumns(); c++) {
    const ExtColumn &ca = ea.column(c);
    int cb = eb.findColumn(ca.name);
    if (cb < 0) {
      printf("    differs: no extension column %s\n", ca.name.c_str());
      nd++;
      continue;
    }
    const ExtColumn &colb = eb.column(cb);
    if (ca.data != colb.data || ca.units != colb.units || ca.longName != colb.longName ||
        ca.width != colb.width || ca.dimName != colb.dimName) {
      printf("    differs: extension column %s\n", ca.name.c_str());
      nd++;
    }
  }
  const ExtColumnSet &la = a.layersExtSchema();
  const ExtColumnSet &lb = b.layersExtSchema();
  if (la.nColumns() != lb.nColumns()) {
    printf("    differs: %zu vs %zu layer extension columns\n",
           la.nColumns(), lb.nColumns());
    nd++;
  }
  for (size_t c = 0; c < la.nColumns(); c++) {
    const ExtColumn &ca = la.column(c);
    int cb = lb.findColumn(ca.name);
    if (cb < 0 || lb.column(cb).width != ca.width ||
        lb.column(cb).dimName != ca.dimName || lb.column(cb).units != ca.units ||
        lb.column(cb).longName != ca.longName) {
      printf("    differs: layer extension column %s\n", ca.name.c_str());
      nd++;
      continue;
    }
    if (!details) {
      continue;
    }
    for (int64_t i = 0; i < a.nStorms(); i++) {
      for (int il = 0; il < a.storm(i).n_layers; il++) {
        for (size_t k = 0; k < ca.width; k++) {
          if (a.layerExtValue(c, i, il, k) != b.layerExtValue(cb, i, il, k)) {
            printf("    differs: layer extension column %s, storm %ld layer %d\n",
                   ca.name.c_str(), (long) i, il);
            nd++;
            il = a.storm(i).n_layers;
            break;
          }
        }
      }
    }
  }
  if (details) {
    for (int64_t i = 0; i < a.nStorms(); i++) {
      std::string s = " of storm " + std::to_string(i);
      nd += diffSpans(a.layers(i), b.layers(i), "layers" + s);
      nd += diffSpans(a.hist(i), b.hist(i), "hist" + s);
      nd += diffSpans(a.runs(i), b.runs(i), "runs" + s);
      nd += diffSpans(a.projRuns(i), b.projRuns(i), "proj_runs" + s);
    }
  }
  return nd;
}

int compareTracks(const TrackSet &a, const TrackSet &b)
{
  int nd = diffRows(a.params(), b.params(), "tracking params");
  if (a.nSimple() != b.nSimple() || a.nComplex() != b.nComplex() ||
      a.nEntries() != b.nEntries()) {
    printf("    differs: track counts\n");
    return nd + 1;
  }
  for (int i = 0; i < a.nSimple(); i++) {
    std::string s = " of simple track " + std::to_string(i);
    nd += diffRows(a.simple(i), b.simple(i), "simple" + s);
    nd += diffLists(a.parentsOf(i), b.parentsOf(i), "parents" + s);
    nd += diffLists(a.childrenOf(i), b.childrenOf(i), "children" + s);
    nd += diffLists(a.stormsForSimple(i), b.stormsForSimple(i), "entries" + s);
  }
  if (a.complexTrackNums() != b.complexTrackNums()) {
    printf("    differs: complex track numbers\n");
    nd++;
  } else {
    for (int num : a.complexTrackNums()) {
      std::string s = " of complex track " + std::to_string(num);
      nd += diffRows(a.complex(num), b.complex(num), "complex" + s);
      nd += diffLists(a.simplesForComplex(num), b.simplesForComplex(num), "simples" + s);
    }
  }
  for (int64_t i = 0; i < a.nEntries(); i++) {
    if (a.hasEntry(i) != b.hasEntry(i)) {
      printf("    differs: entry %ld set in one only\n", (long) i);
      nd++;
    } else if (a.hasEntry(i)) {
      nd += diffRows(a.entry(i), b.entry(i), "entry " + std::to_string(i));
    }
  }
  return nd;
}

// Add to dst's layer schema a column shaped like col; returns its index.
static size_t addLayersExtLike(Dataset &dst, const ExtColumn &col)
{
  if (col.dimName.empty()) {
    return dst.addLayersExtColumn(col.name, col.units, col.longName);
  }
  return dst.addLayersExtColumn2D(col.name, col.width, col.dimName,
                                  col.units, col.longName);
}

void replay(const Dataset &src, Dataset &dst, int from, int to)
{
  dst.dpParams() = src.dpParams();
  const ExtColumnSet &se = src.gpropsExt();
  const ExtColumnSet &sl = src.layersExtSchema();
  for (int iscan = from; iscan < to; iscan++) {
    dst.beginScan(src.scan(iscan));
    for (const GpropsRow &gp : src.storms(iscan)) {
      int64_t is = src.stormIndex(iscan, gp.storm_num);
      Span<const LayerRow> lay = src.layers(is);
      Span<const HistRow> hist = src.hist(is);
      Span<const RunRow> runs = src.runs(is);
      Span<const RunRow> proj = src.projRuns(is);
      int64_t id = dst.addStorm(gp, {lay.begin(), lay.end()}, {hist.begin(), hist.end()},
                                {runs.begin(), runs.end()}, {proj.begin(), proj.end()});
      // a column reaches dst with the first storm that has a value in
      // it, as a column added part way through a day would
      for (size_t c = 0; c < se.nColumns(); c++) {
        const ExtColumn &col = se.column(c);
        bool any = false;
        for (size_t k = 0; k < col.width; k++) {
          any = any || se.value(c, is, k) != kMissingFloat;
        }
        if (!any) {
          continue;
        }
        size_t dc = dst.gpropsExt().addColumnLike(col);
        for (size_t k = 0; k < col.width; k++) {
          dst.gpropsExt().value(dc, id, k) = se.value(c, is, k);
        }
      }
      for (size_t c = 0; c < sl.nColumns(); c++) {
        const ExtColumn &col = sl.column(c);
        bool any = false;
        for (int il = 0; il < gp.n_layers; il++) {
          for (size_t k = 0; k < col.width; k++) {
            any = any || src.layerExtValue(c, is, il, k) != kMissingFloat;
          }
        }
        if (!any) {
          continue;
        }
        size_t dc = addLayersExtLike(dst, col);
        for (int il = 0; il < gp.n_layers; il++) {
          for (size_t k = 0; k < col.width; k++) {
            dst.layerExtValue(dc, id, il, k) = src.layerExtValue(c, is, il, k);
          }
        }
      }
    }
    dst.endScan();
  }
}

/////////////////////////////////////////////////////////////
// synthetic day

namespace {

template <class Row>
std::vector<Row> filledRows(size_t n, uint32_t seed)
{
  std::vector<Row> rows(n);
  for (size_t i = 0; i < n; i++) {
    fillRow(rows[i], seed + (uint32_t) i);
  }
  return rows;
}

} // namespace

void buildSynthetic(Dataset &ds, TrackSet &ts)
{
  ds.clear();
  ts.clear();
  fillRow(ds.params(), 1);
  fillRow(ts.params(), 2);

  // simple tracks, with complex tracks as at the end of the day
  for (int i = 0; i < 6; i++) {
    ts.addSimple();
    SimpleTrackRow row;
    fillRow(row, 100 + i);
    row.simple_track_num = i;
    ts.simple(i) = row;
  }
  auto addComplex = [&](int num) {
    ComplexTrackRow &row = ts.addComplex(num);
    fillRow(row, 200 + num);
    row.complex_track_num = num;
    row.n_simple_tracks = 0;
  };
  addComplex(0);
  for (int i : {0, 1, 2}) {
    ts.addSimpleToComplex(i, 0);
  }
  addComplex(3);
  ts.addSimpleToComplex(3, 3);
  // the merge at scan 3 absorbs complex track 3 into 0
  ts.addSimpleToComplex(3, 0);
  ts.addSimpleToComplex(4, 0);
  ts.removeComplex(3);
  addComplex(5);
  ts.addSimpleToComplex(5, 5);
  ts.addLink(0, 1);
  ts.addLink(0, 2);
  ts.addLink(1, 4);
  ts.addLink(3, 4);

  size_t zdr = ds.gpropsExt().addColumn("zdr_mean", "dB", "mean ZDR");
  size_t kdp = ds.gpropsExt().addColumn("kdp_max", "deg/km", "max KDP");
  size_t pid = ds.gpropsExt().addColumn2D("pid_vol_frac", 4, "n_pid_classes", "",
                                          "PID class volume fraction");
  size_t lzdr = ds.addLayersExtColumn("rhohv_mean", "", "layer mean RHOHV");
  size_t lpid = ds.addLayersExtColumn2D("pid_vol_frac", 4, "n_pid_classes", "",
                                        "layer PID class volume fraction");
  ds.dpParams().setInts("pid_class_code", "n_pid_classes", {3, 4, 6, 10}, "",
                        "PID class codes");
  ds.dpParams().setStrings("pid_class_label", "n_pid_classes",
                           {"light_rain", "moderate_rain", "hail", "dry_snow"});
  ds.dpParams().setInts("pid_class_is_hail", "n_pid_classes", {0, 0, 1, 0});
  ds.dpParams().setDouble("divergence_level_temp", -25.0, "C",
                          "divergence level temperature");
  ds.dpParams().setInt("zdr_col_threshold_set", 1);
  ds.dpParams().setString("zdr_field_name", "ZDR", "ZDR field in the input");

  const std::vector<std::vector<int>> tracksInScan = {
    {0, 3}, {1, 2, 3}, {1, 2, 3}, {2, 4}, {2, 4, 5}, {}
  };
  for (size_t iscan = 0; iscan < tracksInScan.size(); iscan++) {
    ScanRow hdr;
    fillRow(hdr, 300 + (uint32_t) iscan);
    hdr.time = kDayStart + 300 * (int64_t) iscan;
    ds.beginScan(hdr);
    const std::vector<int> &tracks = tracksInScan[iscan];
    for (size_t k = 0; k < tracks.size(); k++) {
      int64_t n = ds.nStorms();
      bool empty = (iscan == 4 && k == 0);
      uint32_t seed = 1000 * (uint32_t) (n + 1);
      GpropsRow gp;
      fillRow(gp, 400 + (uint32_t) n);
      int64_t idx = ds.addStorm(gp,
                                filledRows<LayerRow>(empty ? 0 : 1 + n % 4, seed),
                                filledRows<HistRow>(empty ? 0 : 1 + n % 3, seed + 100),
                                filledRows<RunRow>(empty ? 0 : 5 + 3 * n, seed + 200),
                                filledRows<RunRow>(empty ? 0 : 2 + n % 5, seed + 300));
      ds.gpropsExt().value(zdr, idx) = 0.5f * (float) idx;
      if (iscan >= 3) {
        ds.gpropsExt().value(kdp, idx) = 1.5f * (float) idx;
      }
      // the 2-D columns: none in scan 1, to leave some rows missing
      if (iscan != 1) {
        for (size_t k = 0; k < 4; k++) {
          ds.gpropsExt().value(pid, idx, k) = 0.01f * (float) idx + 0.1f * (float) k;
        }
        for (int il = 0; il < ds.storm(idx).n_layers; il++) {
          ds.layerExtValue(lzdr, idx, il) = 0.25f * (float) idx + (float) il;
          for (size_t k = 0; k < 4; k++) {
            ds.layerExtValue(lpid, idx, il, k) = 0.5f * (float) il + 0.01f * (float) k;
          }
        }
      }
      EntryRow entry;
      fillRow(entry, 500 + (uint32_t) idx);
      entry.time = hdr.time;
      entry.scan_num = (int32_t) iscan;
      entry.storm_num = (int32_t) k;
      entry.simple_track_num = tracks[k];
      entry.complex_track_num = ts.simple(tracks[k]).complex_track_num;
      ts.setEntry(idx, entry);
    }
    ds.endScan();
  }
}

/////////////////////////////////////////////////////////////
// netCDF edits

void ncCheck(int status, const std::string &what)
{
  if (status != NC_NOERR) {
    throw std::runtime_error("netCDF error " + what + ": " + nc_strerror(status));
  }
}

int groupByPath(int ncid, const std::string &path)
{
  int grp = ncid;
  size_t pos = 0;
  while (pos < path.size()) {
    size_t slash = path.find('/', pos);
    std::string name = path.substr(pos, slash == std::string::npos ? std::string::npos
                                   : slash - pos);
    ncCheck(nc_inq_ncid(grp, name.c_str(), &grp), "finding group " + path);
    if (slash == std::string::npos) {
      break;
    }
    pos = slash + 1;
  }
  return grp;
}

void relocateRows(int grp, const std::string &rowDim,
                  size_t start, size_t count, size_t newStart)
{
  int dimid = -1;
  ncCheck(nc_inq_dimid(grp, rowDim.c_str(), &dimid), "finding " + rowDim);
  int nvars = 0;
  ncCheck(nc_inq_varids(grp, &nvars, nullptr), "listing variables");
  std::vector<int> varids(nvars);
  ncCheck(nc_inq_varids(grp, &nvars, varids.data()), "listing variables");
  for (int varid : varids) {
    nc_type type;
    int ndims = 0;
    int dims[NC_MAX_VAR_DIMS];
    ncCheck(nc_inq_var(grp, varid, nullptr, &type, &ndims, dims, nullptr), "variable");
    if (ndims < 1 || dims[0] != dimid) {
      continue;
    }
    size_t elemSize = 0;
    ncCheck(nc_inq_type(grp, type, nullptr, &elemSize), "type size");
    std::vector<size_t> st(ndims, 0), ct(ndims);
    st[0] = start;
    ct[0] = count;
    size_t n = count;
    for (int d = 1; d < ndims; d++) {
      ncCheck(nc_inq_dimlen(grp, dims[d], &ct[d]), "dimension");
      n *= ct[d];
    }
    std::vector<char> buf(n * elemSize);
    ncCheck(nc_get_vara(grp, varid, st.data(), ct.data(), buf.data()), "reading rows");
    st[0] = newStart;
    ncCheck(nc_put_vara(grp, varid, st.data(), ct.data(), buf.data()), "writing rows");
  }
}

void putInt64(int grp, const std::string &var, size_t index, long long value)
{
  int varid = -1;
  ncCheck(nc_inq_varid(grp, var.c_str(), &varid), "finding " + var);
  ncCheck(nc_put_var1_longlong(grp, varid, &index, &value), "writing " + var);
}

long long getInt64(int grp, const std::string &var, size_t index)
{
  int varid = -1;
  ncCheck(nc_inq_varid(grp, var.c_str(), &varid), "finding " + var);
  long long value = 0;
  ncCheck(nc_get_var1_longlong(grp, varid, &index, &value), "reading " + var);
  return value;
}

} // namespace tdtest
