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
// TestModel.cc
//
// TitanDPTest T0 (in-memory model), T3 (field coverage) and T9
// (extension columns and DP settings).
//
// This file includes v5 headers on purpose: they define macros
// (N_POLY_SIDES, MAX_PARENTS, FORECAST_BY_TREND, ...) that once broke
// the TitanDP headers when both were included. Compiling this file is
// part of the test.
//
// Mike Dixon, EOL, NCAR, Boulder, CO, USA
// Dec 2026
//
////////////////////////////////////////////////////////////////

#include <titan/storm.h>
#include <titan/track.h>

#include "TestSupport.hh"
#include "Tests.hh"

#include <algorithm>
#include <cstring>
#include <stdexcept>

namespace tdtest {

/////////////////////////////////////////////////////////////
// T3. Row sizes and field coverage (design doc §3.2, plan R7)

// The sizes are recorded so that a change to a row is noticed: when
// one fails, check the field table has the new member, then update
// the size here.
static_assert(sizeof(StormParams) == 132, "StormParams size changed");
static_assert(sizeof(ScanRow) == 208, "ScanRow size changed");
static_assert(sizeof(DpProps) == 260, "DpProps size changed");
static_assert(sizeof(GpropsRow) == 824, "GpropsRow size changed");
static_assert(sizeof(LayerRow) == 116, "LayerRow size changed");
static_assert(sizeof(HistRow) == 8, "HistRow size changed");
static_assert(sizeof(RunRow) == 16, "RunRow size changed");
static_assert(sizeof(TrackingParams) == 116, "TrackingParams size changed");
static_assert(sizeof(EntryRow) == 112, "EntryRow size changed");
static_assert(sizeof(SimpleTrackRow) == 80, "SimpleTrackRow size changed");
static_assert(sizeof(ComplexTrackRow) == 208, "ComplexTrackRow size changed");

namespace {

// Every byte of a row must belong to exactly one field, apart from
// tail padding shorter than the row's alignment. Fill the row with
// 0xAB, clear each field through the table, and look at what is left;
// count how often each byte is claimed, to catch a member listed twice.
template <class Row>
void checkCoverage(const char *label, bool verbose)
{
  alignas(Row) unsigned char buf[sizeof(Row)];
  std::memset(buf, 0xAB, sizeof(Row));
  Row &row = *reinterpret_cast<Row *>(buf);
  std::vector<int> claims(sizeof(Row), 0);
  int nFields = 0;
  forEachField<Row>([&](const FieldInfo &, auto acc) {
    using V = typename decltype(acc)::value_type;
    unsigned char *p = reinterpret_cast<unsigned char *>(&acc(row));
    std::memset(p, 0, sizeof(V));
    for (size_t i = 0; i < sizeof(V); i++) {
      claims[(p - buf) + i]++;
    }
    nFields++;
  });
  size_t covered = 0;
  for (size_t i = 0; i < sizeof(Row); i++) {
    if (claims[i] > 0) {
      covered = i + 1;
    }
  }
  int gaps = 0, doubles = 0;
  for (size_t i = 0; i < covered; i++) {
    gaps += (claims[i] == 0);
    doubles += (claims[i] > 1);
  }
  size_t tail = sizeof(Row) - covered;
  if (verbose) {
    printf("    %-16s size %4zu, %3d fields, tail padding %zu\n",
           label, sizeof(Row), nFields, tail);
  }
  TDPT_CHECK_MSG(gaps == 0, std::string(label) + ": bytes not in the field table");
  TDPT_CHECK_MSG(doubles == 0, std::string(label) + ": bytes claimed twice");
  TDPT_CHECK_MSG(tail < alignof(Row), std::string(label) + ": tail padding too long");
}

} // namespace

void testFieldCoverage(const Options &opts)
{
  checkCoverage<StormParams>("StormParams", opts.verbose);
  checkCoverage<ScanRow>("ScanRow", opts.verbose);
  checkCoverage<GpropsRow>("GpropsRow", opts.verbose);
  checkCoverage<LayerRow>("LayerRow", opts.verbose);
  checkCoverage<HistRow>("HistRow", opts.verbose);
  checkCoverage<RunRow>("RunRow", opts.verbose);
  checkCoverage<TrackingParams>("TrackingParams", opts.verbose);
  checkCoverage<EntryRow>("EntryRow", opts.verbose);
  checkCoverage<SimpleTrackRow>("SimpleTrackRow", opts.verbose);
  checkCoverage<ComplexTrackRow>("ComplexTrackRow", opts.verbose);

  // the v5 macros and the TitanDP constants agree
  TDPT_CHECK(N_POLY_SIDES == kNPolySides);
  TDPT_CHECK(MAX_PARENTS == kMaxParentsDefault);
  TDPT_CHECK(MAX_CHILDREN == kMaxChildrenDefault);
  TDPT_CHECK(FORECAST_BY_TREND == TrackingParams::kForecastByTrend);
  TDPT_CHECK(FORECAST_BY_REGRESSION == TrackingParams::kForecastByRegression);

  // names and units of embedded fields
  Grid latlon;
  latlon.proj_type = Grid::kProjLatLon;
  Grid flat;
  int nEntryFields = 0;
  forEachField<EntryRow>([&](const FieldInfo &info, auto) {
    nEntryFields++;
    if (info.name == "entry_dval_dt_smoothed_speed") {
      // the smoothed speed is a value, not a rate, in km/hr for
      // every projection
      TDPT_CHECK(resolveUnits(info.units, flat) == "km/hr");
      TDPT_CHECK(resolveUnits(info.units, latlon) == "km/hr");
    }
    if (info.name == "entry_dval_dt_precip_flux") {
      TDPT_CHECK(info.units == "(m3/s)/hr");
    }
  });
  TDPT_CHECK(nEntryFields == 12 + (int) fcastPropsFields().size());
  int nGrid = 0;
  forEachField<ScanRow>([&](const FieldInfo &info, auto) {
    if (info.name.rfind("grid_", 0) == 0 || info.name.rfind("proj_", 0) == 0) {
      nGrid++;
    }
  });
  TDPT_CHECK(nGrid == (int) gridFields().size());

  // field names are unique within each table (they are variable names)
  auto uniqueNames = [](auto tag) {
    using Row = typename decltype(tag)::type;
    std::vector<std::string> names;
    forEachField<Row>([&](const FieldInfo &info, auto) { names.push_back(info.name); });
    std::sort(names.begin(), names.end());
    return std::adjacent_find(names.begin(), names.end()) == names.end();
  };
  TDPT_CHECK(uniqueNames(std::common_type<GpropsRow>()));
  TDPT_CHECK(uniqueNames(std::common_type<ScanRow>()));
  TDPT_CHECK(uniqueNames(std::common_type<EntryRow>()));
  TDPT_CHECK(uniqueNames(std::common_type<ComplexTrackRow>()));
}

/////////////////////////////////////////////////////////////
// T0. In-memory model: Dataset window and navigation, TrackSet
// links, complex tracks and entries

void testModel(const Options &)
{
  // Dataset: 4 scans, window 2
  Dataset ds(2);
  ds.gpropsExt().addColumn("zdr_mean", "dB", "mean ZDR");
  for (int iscan = 0; iscan < 4; iscan++) {
    ScanRow hdr;
    hdr.time = kDayStart + iscan * 300;
    ds.beginScan(hdr);
    for (int is = 0; is < iscan + 1; is++) {
      GpropsRow gp;
      gp.volume = 10.0f * iscan + is;
      std::vector<LayerRow> lay(3);
      lay[1].area = (float) iscan;
      int64_t idx = ds.addStorm(gp, lay, std::vector<HistRow>(2),
                                std::vector<RunRow>(5), std::vector<RunRow>(4));
      ds.gpropsExt().value(0, idx) = 0.1f * idx;
    }
    ds.endScan();
  }
  TDPT_CHECK(ds.nScans() == 4 && ds.nStorms() == 10);
  TDPT_CHECK(ds.sumLayers() == 30 && ds.sumRuns() == 50);
  TDPT_CHECK(ds.stormIndex(2, 1) == 4 && ds.scanOfStorm(4) == 2);
  TDPT_CHECK(ds.storms(3).size() == 4 && ds.storms(3)[2].volume == 32.0f);
  TDPT_CHECK(ds.storm(4).runs_offset == 20 && ds.storm(4).n_runs == 5);

  // nothing committed: every scan keeps its details
  TDPT_CHECK(ds.hasDetails(0) && ds.hasDetails(3));
  ds.setScansCommitted(4);
  TDPT_CHECK(!ds.hasDetails(0) && !ds.hasDetails(1) &&
             ds.hasDetails(2) && ds.hasDetails(3));
  TDPT_CHECK(ds.layers(ds.stormIndex(3, 2)).size() == 3);
  TDPT_CHECK(ds.layers(ds.stormIndex(3, 2))[1].area == 3.0f);
  bool threw = false;
  try {
    ds.layers(0);
  } catch (const std::logic_error &) {
    threw = true;
  }
  TDPT_CHECK(threw);

  // addScan(): a scan from a file, offsets made compact
  std::vector<GpropsRow> fromFile(2);
  fromFile[0].n_layers = 2;
  fromFile[0].n_runs = 7;
  fromFile[0].layer_props_offset = 999;   // file offsets are not kept
  fromFile[1].n_layers = 1;
  ScanRow hdr;
  hdr.time = kDayStart + 4 * 300;
  int64_t first = ds.addScan(hdr, fromFile);
  TDPT_CHECK(first == 10 && ds.nScans() == 5 && !ds.hasDetails(4));
  TDPT_CHECK(ds.storm(10).layer_props_offset == 30 && ds.storm(11).layer_props_offset == 32);
  TDPT_CHECK(ds.storm(11).storm_num == 1 && ds.sumRuns() == 57);
  TDPT_CHECK(ds.gpropsExt().nRows() == 12 && ds.gpropsExt().value(0, 11) == kMissingFloat);
  ScanDetails det;
  det.scanNum = 4;
  det.layersBase = 30;
  det.histBase = ds.storm(10).dbz_hist_offset;
  det.runsBase = 50;
  det.projRunsBase = ds.storm(10).proj_runs_offset;
  det.layers.resize(3);
  det.runs.resize(7);
  ds.setScanDetails(std::move(det));
  TDPT_CHECK(ds.hasDetails(4) && ds.runs(10).size() == 7);
  ScanDetails bad;
  bad.scanNum = 4;
  bad.layers.resize(2);
  threw = false;
  try {
    ds.setScanDetails(std::move(bad));
  } catch (const std::logic_error &) {
    threw = true;
  }
  TDPT_CHECK(threw);

  // restart truncation
  ds.setScansCommitted(5);
  ds.truncateToScans(2);
  TDPT_CHECK(ds.nScans() == 2 && ds.nStorms() == 3 && ds.sumLayers() == 9);
  TDPT_CHECK(ds.nScansCommitted() == 2 && ds.gpropsExt().nRows() == 3);

  // TrackSet: design doc §5.1 example
  TrackSet ts;
  for (int i = 0; i < 5; i++) {
    ts.addSimple();
  }
  ts.addLink(0, 1);
  ts.addLink(0, 2);
  ts.addLink(1, 4);
  ts.addLink(3, 4);
  ts.addLink(0, 1);   // repeated: ignored
  TDPT_CHECK(ts.childrenOf(0).size() == 2);
  TDPT_CHECK(ts.parentsOf(4).size() == 2 && ts.parentsOf(4)[1] == 3);
  TDPT_CHECK(ts.nParentLinks() == 4 && ts.nChildLinks() == 4);

  // setLinks(): accepts agreeing lists in any order, rejects others
  TrackSet ts2;
  for (int i = 0; i < 5; i++) {
    ts2.addSimple();
  }
  ts2.setLinks({{}, {0}, {0}, {}, {3, 1}}, {{2, 1}, {4}, {}, {4}, {}});
  TDPT_CHECK(ts2.parentsOf(4)[0] == 3 && ts2.childrenOf(0)[0] == 2);
  threw = false;
  try {
    ts2.setLinks({{}, {0}, {}, {}, {}}, {{1, 2}, {}, {}, {}, {}});
  } catch (const std::logic_error &) {
    threw = true;
  }
  TDPT_CHECK(threw);
  TDPT_CHECK(ts2.parentsOf(4).size() == 2);   // unchanged after a rejected call

  // complex tracks, and a merge
  ts.addComplex(0);
  for (int i : {0, 1, 2}) {
    ts.addSimpleToComplex(i, 0);
  }
  ts.addComplex(3);
  ts.addSimpleToComplex(3, 3);
  TDPT_CHECK(ts.nComplex() == 2 && ts.complex(0).n_simple_tracks == 3);
  ts.addSimpleToComplex(3, 0);
  ts.removeComplex(3);
  TDPT_CHECK(ts.nComplex() == 1 && !ts.isComplex(3) && ts.simple(3).complex_track_num == 0);

  // entries in scan order
  EntryRow entry;
  entry.simple_track_num = 1;
  entry.scan_num = 0;
  ts.setEntry(0, entry);
  entry.scan_num = 1;
  ts.setEntry(2, entry);
  TDPT_CHECK(ts.stormsForSimple(1).size() == 2 && ts.stormsForSimple(1)[1] == 2);
  entry.scan_num = 0;
  threw = false;
  try {
    ts.setEntry(5, entry);
  } catch (const std::logic_error &) {
    threw = true;
  }
  TDPT_CHECK(threw);
  TDPT_CHECK(!ts.hasEntry(1) && ts.hasEntry(2) && ts.nEntries() == 3);

  // the synthetic day builds without breaking an invariant
  Dataset syn(1000);
  TrackSet synTs;
  buildSynthetic(syn, synTs);
  TDPT_CHECK(syn.nScans() == 6 && syn.nStorms() == 13 && synTs.nSimple() == 6);
  TDPT_CHECK(synTs.nComplex() == 2 && synTs.simplesForComplex(0).size() == 5);
  TDPT_CHECK(syn.storms(5).empty() && syn.runs(syn.stormIndex(4, 0)).empty());
}

/////////////////////////////////////////////////////////////
// T9. Extension columns (2-D, and on the layers table) and the DP
// settings, in memory (storm properties plan §4.2).

namespace {

// true if f() throws an exception of type E
template <class E, class F>
bool throwsT(F &&f)
{
  try {
    f();
  } catch (const E &) {
    return true;
  }
  return false;
}

} // namespace

void testExtAndDpParams(const Options &)
{
  // 2-D columns in an ExtColumnSet

  ExtColumnSet ext;
  size_t a = ext.addColumn("zdr_mean", "dB");
  size_t b = ext.addColumn2D("pid_vol_frac", 3, "n_pid_classes");
  ext.resize(2);
  TDPT_CHECK(ext.column(b).data.size() == 6 && ext.value(b, 1, 2) == kMissingFloat);
  ext.value(b, 1, 2) = 0.5f;
  TDPT_CHECK(ext.column(b).data[5] == 0.5f);
  TDPT_CHECK(ext.addColumn2D("pid_vol_frac", 3, "n_pid_classes") == b);
  TDPT_CHECK(ext.addColumn("zdr_mean") == a);
  TDPT_CHECK(throwsT<std::out_of_range>([&] { ext.value(b, 0, 3); }));
  TDPT_CHECK(throwsT<std::out_of_range>([&] { ext.value(a, 0, 1); }));
  TDPT_CHECK(throwsT<std::logic_error>([&] { ext.addColumn("pid_vol_frac"); }));
  TDPT_CHECK(throwsT<std::logic_error>([&] { ext.addColumn2D("zdr_mean", 3, "n_pid_classes"); }));
  TDPT_CHECK(throwsT<std::logic_error>([&] { ext.addColumn2D("other", 4, "n_pid_classes"); }));
  TDPT_CHECK(throwsT<std::logic_error>([&] { ext.addColumn2D("bad", 0, "n_x"); }));
  TDPT_CHECK(throwsT<std::logic_error>([&] { ext.addColumn2D("bad", 2, ""); }));
  ext.resize(3);
  TDPT_CHECK(ext.column(b).data.size() == 9 && ext.value(b, 1, 2) == 0.5f &&
             ext.value(b, 2, 0) == kMissingFloat);

  // layer extension columns follow the layers through the window

  Dataset ds(2);
  size_t lz = ds.addLayersExtColumn("zdr_mean", "dB", "layer mean ZDR");
  auto addScan = [&](int nLayers) {
    ScanRow hdr;
    ds.beginScan(hdr);
    int64_t idx = ds.addStorm(GpropsRow(), std::vector<LayerRow>(nLayers),
                              {}, {}, {});
    for (int il = 0; il < nLayers; il++) {
      ds.layerExtValue(lz, idx, il) = (float) (10 * idx + il);
    }
    ds.endScan();
    return idx;
  };
  int64_t s0 = addScan(2);
  int64_t s1 = addScan(3);
  // a column added part way through goes, missing, to the scans held
  size_t lp = ds.addLayersExtColumn2D("pid_vol_frac", 4, "n_pid_classes");
  TDPT_CHECK(ds.layerExtValue(lp, s1, 2, 3) == kMissingFloat);
  TDPT_CHECK(ds.layerExtValue(lz, s0, 1) == 1.0f && ds.layerExtValue(lz, s1, 2) == 12.0f);
  ds.layerExtValue(lp, s1, 0, 3) = 0.25f;
  TDPT_CHECK(ds.details(1)->layersExt.nRows() == 3 &&
             ds.details(1)->layersExt.nColumns() == 2);
  TDPT_CHECK(throwsT<std::out_of_range>([&] { ds.layerExtValue(lz, s0, 2); }));
  TDPT_CHECK(throwsT<std::out_of_range>([&] { ds.layerExtValue(lp, s1, 0, 4); }));
  int64_t s2 = addScan(1);
  TDPT_CHECK(ds.details(2)->layersExt.nColumns() == 2 &&
             ds.layerExtValue(lp, s2, 0, 0) == kMissingFloat);
  // committed scans leave the window with their layer columns
  ds.setScansCommitted(3);
  TDPT_CHECK(!ds.hasDetails(0) &&
             throwsT<std::logic_error>([&] { ds.layerExtValue(lz, s0, 0); }));

  // setScanDetails puts a reader's columns into the schema's order,
  // and adds the ones the schema lacks
  ScanDetails det;
  det.scanNum = 0;
  det.layers.resize(2);
  det.layersExt.addColumn("kdp_mean", "deg/km");
  det.layersExt.addColumn("zdr_mean", "dB");
  det.layersExt.resize(2);
  det.layersExt.value(1, 1) = 7.0f;
  det.layersExt.value(0, 0) = 3.0f;
  ds.setScanDetails(std::move(det));
  int lk = ds.layersExtSchema().findColumn("kdp_mean");
  TDPT_CHECK(lk == 2 && ds.layersExtSchema().nColumns() == 3);
  TDPT_CHECK(ds.layerExtValue(lz, s0, 1) == 7.0f &&
             ds.layerExtValue((size_t) lk, s0, 0) == 3.0f &&
             ds.layerExtValue(lp, s0, 0, 0) == kMissingFloat);
  TDPT_CHECK(ds.details(2)->layersExt.nColumns() == 3);
  ScanDetails bad;
  bad.scanNum = 1;
  bad.layersBase = ds.storm(s1).layer_props_offset;
  bad.layers.resize(3);
  bad.layersExt.addColumn("zdr_mean");
  bad.layersExt.resize(2);
  TDPT_CHECK(throwsT<std::logic_error>([&] { ds.setScanDetails(std::move(bad)); }));

  // truncation keeps the schema; clear keeps it too
  ds.truncateToScans(1);
  TDPT_CHECK(ds.layersExtSchema().nColumns() == 3);
  ds.clear();
  TDPT_CHECK(ds.layersExtSchema().nColumns() == 3 && ds.nScans() == 0);

  // DP settings

  DpParams p1, p2;
  p1.setDouble("divergence_level_temp", -25.0, "C");
  p1.setInts("pid_class_code", "n_pid_classes", {3, 6});
  p1.setStrings("pid_class_label", "n_pid_classes", {"light_rain", "hail"});
  p2.setStrings("pid_class_label", "n_pid_classes", {"light_rain", "hail"});
  p2.setInts("pid_class_code", "n_pid_classes", {3, 6});
  p2.setDouble("divergence_level_temp", -25.0, "C");
  TDPT_CHECK(p1 == p2 && p1.firstDifference(p2).empty());
  TDPT_CHECK(p1.dimLen("n_pid_classes") == 2 && p1.find("pid_class_code")->size() == 2);
  p2.setDouble("divergence_level_temp", -12.0, "C");
  TDPT_CHECK(p1 != p2 &&
             p1.firstDifference(p2) == "divergence_level_temp: values differ");
  p2.setDouble("divergence_level_temp", -25.0);
  TDPT_CHECK(p1.firstDifference(p2) == "divergence_level_temp: units or long name differ");
  p2.setDouble("divergence_level_temp", -25.0, "C");
  p2.setString("extra", "x");
  TDPT_CHECK(p1.firstDifference(p2) == "extra is set in one only");
  TDPT_CHECK(throwsT<std::logic_error>([&] {
    p1.setInts("pid_class_is_hail", "n_pid_classes", {0, 1, 0}); }));
  TDPT_CHECK(throwsT<std::logic_error>([&] { p1.setInts("empty", "n_e", {}); }));
  TDPT_CHECK(throwsT<std::logic_error>([&] { p1.setInt("", 1); }));
  // setting an entry again replaces it
  p1.setInts("pid_class_code", "n_pid_classes", {4, 6});
  TDPT_CHECK(p1.size() == 3 && p1.find("pid_class_code")->ints[0] == 4);

  // DpProps start missing, so a property not computed is not zero
  GpropsRow gp;
  TDPT_CHECK(gp.dp.ltg_count == kMissingInt32 && gp.dp.freezing_level_ht == kMissingFloat &&
             gp.dp.zdr_col_n == kMissingInt32 && gp.vol_centroid_x == 0.0f);
}

} // namespace tdtest
