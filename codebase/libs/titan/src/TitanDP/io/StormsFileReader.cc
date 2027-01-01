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
// StormsFileReader.cc
//
// Reads the committed scans of a TitanDP storms file, or of a file in
// the TitanData layout, into a Dataset. See titan/dp/StormsFile.hh.
//
// Mike Dixon, EOL, NCAR, Boulder, CO, USA
// Dec 2026
//
////////////////////////////////////////////////////////////////

#include <titan/dp/Fields.hh>
#include <titan/dp/StormsFile.hh>
#include "FileLayout.hh"
#include "NcSchemaIo.hh"

#include <algorithm>
#include <utility>

namespace titan_dp {

namespace {

// The tables of a storms file open for reading. Nothing is defined:
// a dimension missing from the file is an error, a variable missing
// from it reads as missing values.

struct StormsTables {
  nc::Table params, scans, gprops, layers, hist, runs, projRuns;
  int dpParamsGrp = -1;   // -1 if the file has none
};

nc::Table findTable(int grp, const char *dimName)
{
  nc::Table t;
  t.grp = grp;
  t.rowDim = nc::findDim(grp, dimName);
  if (t.rowDim < 0) {
    throw nc::Error(std::string("titan_dp: no dimension ") + dimName + " in file");
  }
  return t;
}

StormsTables findLayout(int ncid)
{
  using namespace layout;
  StormsTables t;
  int stormsGrp = nc::getGroup(ncid, kStormsGrp);
  t.params.grp = stormsGrp;
  t.scans = findTable(nc::getGroup(ncid, kScansGrp), kScansDim);
  t.gprops = findTable(nc::getSubGroup(ncid, stormsGrp, kGpropsGrp), kStormsDim);
  t.gprops.polyDim = nc::findDim(t.gprops.grp, kPolyDim);
  t.layers = findTable(nc::getSubGroup(ncid, stormsGrp, kLayersGrp), kLayersDim);
  t.hist = findTable(nc::getSubGroup(ncid, stormsGrp, kHistGrp), kHistDim);
  t.runs = findTable(nc::getSubGroup(ncid, stormsGrp, kRunsGrp), kRunsDim);
  t.projRuns = findTable(nc::getSubGroup(ncid, stormsGrp, kProjRunsGrp), kProjRunsDim);
  t.dpParamsGrp = nc::findGroup(stormsGrp, kDpParamsGrp);
  return t;
}

// A list of row ranges (start, count) in a file table, read with one
// call per run of adjacent ranges. Ranges are kept in the order given,
// which is the order of the rows in memory.

using Ranges = std::vector<std::pair<int64_t, int64_t>>;

void addRange(Ranges &ranges, int64_t start, int64_t count)
{
  if (count <= 0) {
    return;
  }
  if (!ranges.empty() &&
      ranges.back().first + ranges.back().second == start) {
    ranges.back().second += count;
  } else {
    ranges.emplace_back(start, count);
  }
}

template <class Row>
void readRanges(const nc::Table &t, const Ranges &ranges, std::vector<Row> &rows)
{
  for (const auto &r : ranges) {
    size_t base = rows.size();
    rows.resize(base + (size_t) r.second);
    nc::readColumns<Row>(t, r.first, (size_t) r.second, rows.data() + base);
  }
}

void checkRows(const nc::Table &t, int64_t end, const char *what)
{
  if ((size_t) end > nc::dimLen(t.grp, t.rowDim)) {
    throw nc::Error(std::string("titan_dp: committed ") + what +
                    " rows go past the end of the file's table");
  }
}

// names of the layer fields, so the other layer variables are known
// as extension columns

const std::vector<std::string> &layerFieldNames()
{
  static const std::vector<std::string> names = [] {
    std::vector<std::string> n;
    forEachField<LayerRow>([&](const FieldInfo &info, auto) {
      n.push_back(info.name);
    });
    return n;
  }();
  return names;
}

// Read the detail rows of scan iscan, whose storms' file rows are
// fileStorms (with the file's offsets), and give them to ds.

void loadDetails(const StormsTables &t, Dataset &ds, int iscan,
                 const GpropsRow *fileStorms, size_t nStorms)
{
  Ranges layers, hist, runs, projRuns;
  for (size_t i = 0; i < nStorms; i++) {
    const GpropsRow &gp = fileStorms[i];
    addRange(layers, gp.layer_props_offset, gp.n_layers);
    addRange(hist, gp.dbz_hist_offset, gp.n_dbz_intervals);
    addRange(runs, gp.runs_offset, gp.n_runs);
    addRange(projRuns, gp.proj_runs_offset, gp.n_proj_runs);
  }
  for (const auto &r : layers) checkRows(t.layers, r.first + r.second, "layer");
  for (const auto &r : hist) checkRows(t.hist, r.first + r.second, "hist");
  for (const auto &r : runs) checkRows(t.runs, r.first + r.second, "runs");
  for (const auto &r : projRuns) checkRows(t.projRuns, r.first + r.second, "proj_runs");

  ScanDetails det;
  det.scanNum = iscan;
  if (nStorms > 0) {
    const GpropsRow &first = ds.storms(iscan)[0];
    det.layersBase = first.layer_props_offset;
    det.histBase = first.dbz_hist_offset;
    det.runsBase = first.runs_offset;
    det.projRunsBase = first.proj_runs_offset;
  }
  readRanges(t.layers, layers, det.layers);

  // layer variables no field claims are layer extension columns, read
  // through the same ranges as the layer rows
  const std::vector<std::string> &layerNames = layerFieldNames();
  det.layersExt = ds.layersExtSchema();
  det.layersExt.resize(det.layers.size());
  size_t extStart = 0;
  for (const auto &r : layers) {
    nc::readExtColumns(t.layers, layerNames, r.first, (size_t) r.second,
                       det.layersExt, extStart);
    extStart += (size_t) r.second;
  }

  readRanges(t.hist, hist, det.hist);
  readRanges(t.runs, runs, det.runs);
  readRanges(t.projRuns, projRuns, det.projRuns);
  ds.setScanDetails(std::move(det));
}

} // namespace

/////////////////////////////////////////////////////////////
// StormsFileReader

int StormsFileReader::read(const std::string &path, Dataset &ds)
{
  return read(path, ds, Options());
}

int StormsFileReader::read(const std::string &path, Dataset &ds,
                           const Options &options)
{
  _errStr.clear();
  try {

    nc::File file;
    nc::check(nc::openWithRetry(file, path, false, options.lockWaitSecs),
              "opening " + path);
    int ncid = file.id();
    _commit = layout::getCommitScalars(ncid);
    int nScans = _commit.nScansCommitted;
    StormsTables t = findLayout(ncid);

    ds.clear();
    // the day the file is named for, which may be later than its first
    // scan (a restart overlap); none in a TitanFile layout file
    ds.setFileTime(dayStartTime(nc::getAttText(ncid, NC_GLOBAL, "day")));
    nc::readColumns<StormParams>(t.params, 0, 1, &ds.params());
    if (t.dpParamsGrp >= 0) {
      nc::readDpParams(t.dpParamsGrp, ds.dpParams());
    } else {
      ds.dpParams().clear();
    }

    checkRows(t.scans, nScans, "scan");
    std::vector<ScanRow> scans(nScans);
    nc::readColumns<ScanRow>(t.scans, 0, nScans, scans.data());

    // gprops of the committed scans, through each scan's stored offset
    Ranges stormRanges;
    for (const ScanRow &scan : scans) {
      addRange(stormRanges, scan.gprops_offset, scan.nstorms);
    }
    for (const auto &r : stormRanges) {
      checkRows(t.gprops, r.first + r.second, "gprops");
    }
    std::vector<GpropsRow> fileStorms;
    std::vector<std::string> fieldNames;
    for (const auto &r : stormRanges) {
      size_t base = fileStorms.size();
      fileStorms.resize(base + (size_t) r.second);
      nc::readColumns<GpropsRow>(t.gprops, r.first, (size_t) r.second,
                                 fileStorms.data() + base,
                                 fieldNames.empty() ? &fieldNames : nullptr);
    }

    size_t next = 0;
    for (const ScanRow &scan : scans) {
      std::vector<GpropsRow> rows(fileStorms.begin() + next,
                                  fileStorms.begin() + next + scan.nstorms);
      ds.addScan(scan, rows);
      next += scan.nstorms;
    }

    // variables no field claims become extension columns
    if (fieldNames.empty()) {
      forEachField<GpropsRow>([&](const FieldInfo &info, auto) {
        fieldNames.push_back(info.name);
      });
    }
    size_t extStart = 0;
    for (const auto &r : stormRanges) {
      nc::readExtColumns(t.gprops, fieldNames, r.first, (size_t) r.second,
                         ds.gpropsExt(), extStart);
      extStart += (size_t) r.second;
    }

    // the layer extension columns, known before any details are read,
    // so a reader sees them all whichever scans it loads
    ExtColumnSet layerCols;
    nc::readExtColumns(t.layers, layerFieldNames(), 0, 0, layerCols, 0);
    for (size_t c = 0; c < layerCols.nColumns(); c++) {
      const ExtColumn &col = layerCols.column(c);
      if (col.dimName.empty()) {
        ds.addLayersExtColumn(col.name, col.units, col.longName);
      } else {
        ds.addLayersExtColumn2D(col.name, col.width, col.dimName,
                                col.units, col.longName);
      }
    }

    ds.setScansCommitted(nScans);

    int firstDetails = nScans;
    if (options.details == Details::kAll) {
      firstDetails = 0;
    } else if (options.details == Details::kWindow) {
      firstDetails = std::max(0, nScans - ds.detailWindowScans());
    }
    next = 0;
    for (int iscan = 0; iscan < nScans; iscan++) {
      if (iscan >= firstDetails) {
        loadDetails(t, ds, iscan, fileStorms.data() + next, scans[iscan].nstorms);
      }
      next += scans[iscan].nstorms;
    }

    file.close();

  } catch (const nc::Error &e) {
    _errStr = std::string("titan_dp::StormsFileReader::read: ") + e.what();
    return -1;
  } catch (const std::exception &e) {
    // the file's contents broke a Dataset invariant
    _errStr = "titan_dp::StormsFileReader::read: bad data in " + path + ": " + e.what();
    return -1;
  }
  return 0;
}

int StormsFileReader::readScanDetails(const std::string &path, Dataset &ds,
                                      int iscan, double lockWaitSecs)
{
  return readScanDetails(path, ds, std::vector<int>(1, iscan), lockWaitSecs);
}

int StormsFileReader::readScanDetails(const std::string &path, Dataset &ds,
                                      const std::vector<int> &scans,
                                      double lockWaitSecs)
{
  _errStr.clear();
  if (scans.empty()) {
    return 0;
  }
  try {
    // one open for all the scans: opening the file and finding its
    // layout cost more than reading one scan's details
    nc::File file;
    nc::check(nc::openWithRetry(file, path, false, lockWaitSecs),
              "opening " + path);
    StormsTables t = findLayout(file.id());
    for (int iscan : scans) {
      if (iscan < 0 || iscan >= ds.nScans()) {
        throw nc::Error("scan " + std::to_string(iscan) + " not in the dataset");
      }
      ScanRow scan;
      checkRows(t.scans, iscan + 1, "scan");
      nc::readColumns<ScanRow>(t.scans, iscan, 1, &scan);
      if (scan.nstorms != ds.scan(iscan).nstorms) {
        throw nc::Error("scan " + std::to_string(iscan) +
                        " in the file does not match the dataset");
      }
      std::vector<GpropsRow> fileStorms(scan.nstorms);
      checkRows(t.gprops, scan.gprops_offset + scan.nstorms, "gprops");
      nc::readColumns<GpropsRow>(t.gprops, scan.gprops_offset, scan.nstorms,
                                 fileStorms.data());
      loadDetails(t, ds, iscan, fileStorms.data(), fileStorms.size());
    }
    file.close();
  } catch (const nc::Error &e) {
    _errStr = std::string("titan_dp::StormsFileReader::readScanDetails: ") + e.what();
    return -1;
  } catch (const std::exception &e) {
    _errStr = "titan_dp::StormsFileReader::readScanDetails: bad data in " +
      path + ": " + e.what();
    return -1;
  }
  return 0;
}

} // namespace titan_dp
