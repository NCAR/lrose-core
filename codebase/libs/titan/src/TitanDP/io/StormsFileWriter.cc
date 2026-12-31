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
// StormsFileWriter.cc
//
// Appends scans to the TitanDP storms file under the commit protocol.
// See titan/dp/StormsFile.hh and design doc §4.3.
//
// Mike Dixon, EOL, NCAR, Boulder, CO, USA
// Dec 2026
//
////////////////////////////////////////////////////////////////

#include <titan/dp/Fields.hh>
#include <titan/dp/StormsFile.hh>
#include <toolsa/file_io.h>
#include "FileLayout.hh"
#include "NcSchemaIo.hh"

#include <algorithm>
#include <unistd.h>

namespace titan_dp {

std::string stormsFilePath(const std::string &dir, int64_t time)
{
  return dir + "/" + dayString(time) + "." + kStormsFileExt;
}

namespace {

// The tables of an open storms file.

struct StormsTables {
  nc::Table params, scans, gprops, layers, hist, runs, projRuns;
  int stormsGrp = -1;
};

// Define the groups, dimensions and variables of the storms file, or
// find the ones that exist. Defining what is missing means a file
// begun by an older build gains the fields added since; their earlier
// rows read as missing. Attributes that only describe the layout are
// written once, when the file is new.

StormsTables defineLayout(int ncid, const Grid &grid, int deflateLevel, bool newFile)
{
  using namespace layout;
  StormsTables t;

  auto table = [&](int grp, int rowDim, size_t chunk, bool shuffle) {
    nc::Table tab;
    tab.grp = grp;
    tab.rowDim = rowDim;
    tab.chunkRows = chunk;
    tab.deflateLevel = deflateLevel;
    tab.shuffle = shuffle;
    tab.grid = &grid;
    return tab;
  };

  int scansGrp = nc::defGroup(ncid, kScansGrp);
  t.scans = table(scansGrp, nc::defDim(scansGrp, kScansDim, 0), kChunkScans, false);
  nc::defineColumns<ScanRow>(t.scans);

  int stormsGrp = nc::defGroup(ncid, kStormsGrp);
  t.stormsGrp = stormsGrp;
  t.params = table(stormsGrp, -1, 0, false);
  nc::defineColumns<StormParams>(t.params);

  int gpropsGrp = nc::defGroup(stormsGrp, kGpropsGrp);
  t.gprops = table(gpropsGrp, nc::defDim(gpropsGrp, kStormsDim, 0), kChunkStorms, false);
  t.gprops.polyDim = nc::defDim(gpropsGrp, kPolyDim, kNPolySides);
  t.gprops.extDimGrp = stormsGrp;
  nc::defineColumns<GpropsRow>(t.gprops);

  int layersGrp = nc::defGroup(stormsGrp, kLayersGrp);
  t.layers = table(layersGrp, nc::defDim(layersGrp, kLayersDim, 0), kChunkLayers, false);
  t.layers.extDimGrp = stormsGrp;
  nc::defineColumns<LayerRow>(t.layers);

  int histGrp = nc::defGroup(stormsGrp, kHistGrp);
  t.hist = table(histGrp, nc::defDim(histGrp, kHistDim, 0), kChunkHist, false);
  nc::defineColumns<HistRow>(t.hist);

  // runs are small integers: shuffle groups their high bytes, which
  // then compress well
  int runsGrp = nc::defGroup(stormsGrp, kRunsGrp);
  t.runs = table(runsGrp, nc::defDim(runsGrp, kRunsDim, 0), kChunkRuns, true);
  nc::defineColumns<RunRow>(t.runs);

  int projRunsGrp = nc::defGroup(stormsGrp, kProjRunsGrp);
  t.projRuns = table(projRunsGrp, nc::defDim(projRunsGrp, kProjRunsDim, 0),
                     kChunkRuns, true);
  nc::defineColumns<RunRow>(t.projRuns);

  if (newFile) {
    // CF contiguous ragged arrays (design doc §3.4): each count
    // variable names the dimension of the rows it counts. The offsets
    // are stored too, for direct access and non-compact files.
    const std::pair<const char *, const char *> counts[] = {
      {"n_layers", kLayersDim},
      {"n_dbz_intervals", kHistDim},
      {"n_runs", kRunsDim},
      {"n_proj_runs", kProjRunsDim}
    };
    for (const auto &c : counts) {
      nc::putAtt(gpropsGrp, nc::findVar(gpropsGrp, c.first),
                 "sample_dimension", std::string(c.second));
    }
  }

  return t;
}

// The DP settings stored in a storms file; empty if it has none (a
// file begun before they were stored, or with none set).

DpParams readFileDpParams(int ncid)
{
  DpParams dp;
  int stormsGrp = nc::findGroup(ncid, layout::kStormsGrp);
  if (stormsGrp >= 0) {
    int grp = nc::findGroup(stormsGrp, layout::kDpParamsGrp);
    if (grp >= 0) {
      nc::readDpParams(grp, dp);
    }
  }
  return dp;
}

// Throw if an extension column has the name of a compiled field of
// Row: it would be written over the field's variable, and read back
// as the field.

template <class Row>
void checkExtNames(const ExtColumnSet &ext, const char *table)
{
  forEachField<Row>([&](const FieldInfo &info, auto) {
    if (ext.findColumn(info.name) >= 0) {
      throw nc::Error(std::string("titan_dp::StormsFileWriter: ") + table +
                      " extension column " + info.name +
                      " has the name of a compiled field");
    }
  });
}

} // namespace

/////////////////////////////////////////////////////////////
// StormsFileWriter

StormsFileWriter::StormsFileWriter(const std::string &dir) :
        StormsFileWriter(dir, Options())
{
}

StormsFileWriter::StormsFileWriter(const std::string &dir, const Options &options) :
        _dir(dir),
        _options(options)
{
}

int StormsFileWriter::append(Dataset &ds)
{
  _errStr.clear();
  _lockFailure = false;
  _settingsFailure = false;

  if (ds.scanInProgress()) {
    _errStr = "titan_dp::StormsFileWriter::append: a scan is in progress";
    return -1;
  }
  int nScans = ds.nScans();
  if (nScans == 0) {
    return 0;
  }
  int64_t dayTime = ds.fileTime();
  if (!ds.fileTimeSet() &&
      dayString(ds.scan(nScans - 1).time) != dayString(dayTime)) {
    _errStr = "titan_dp::StormsFileWriter::append: scans span more than one day";
    return -1;
  }
  _path = stormsFilePath(_dir, dayTime);

  try {

    checkExtNames<GpropsRow>(ds.gpropsExt(), "gprops");
    checkExtNames<LayerRow>(ds.layersExtSchema(), "layers");

    nc::File file;
    CommitInfo prev;
    bool newFile = (access(_path.c_str(), F_OK) != 0);
    if (newFile) {
      if (ta_makedir_recurse(_dir.c_str())) {
        _errStr = "titan_dp::StormsFileWriter::append: cannot make directory " + _dir;
        return -1;
      }
      file.create(_path);
      layout::putFileAtts(file.id(), "storms", dayTime);
      layout::defCommitScalars(file.id());
      layout::putCommitScalars(file.id(), prev);
    } else {
      int status = nc::openWithRetry(file, _path, true, _options.lockWaitSecs);
      if (status == NC_EHDFERR) {
        _lockFailure = true;
      }
      nc::check(status, "opening " + _path + " for writing");
      prev = layout::getCommitScalars(file.id());
    }

    // Write from the first scan that either side lacks: normally
    // ds.nScansCommitted(); lower after a restart truncation (ds was
    // set back); lower still if the file has fewer scans than ds thinks
    // were written, as long as ds still holds those scans' details.
    int from = std::min(ds.nScansCommitted(), prev.nScansCommitted);
    for (int iscan = from; iscan < nScans; iscan++) {
      if (!ds.hasDetails(iscan)) {
        _errStr = "titan_dp::StormsFileWriter::append: details of scan " +
          std::to_string(iscan) + " are no longer held, cannot write " + _path;
        return -1;
      }
    }

    // The DP settings fix the file's class and bin dimensions and say
    // what its columns mean (DpParams.hh), so they must not change
    // within a day file. If they differ from the file's, the write is
    // refused, unless it rewrites the file from its first scan: then
    // nothing in the file is kept, and the file is made again. The
    // modify code carries on, so readers still see a change.
    if (!newFile) {
      DpParams fileDp = readFileDpParams(file.id());
      if (fileDp != ds.dpParams()) {
        if (from > 0) {
          _settingsFailure = true;
          _errStr = "titan_dp::StormsFileWriter::append: the DP settings differ from "
            "those stored in " + _path + " (" + ds.dpParams().firstDifference(fileDp) +
            "); they must not change within a day: rerun the day from its first "
            "scan, or restore the settings";
          return -1;
        }
        int64_t modifyCode = prev.modifyCode;
        file.close();
        file.create(_path);
        newFile = true;
        layout::putFileAtts(file.id(), "storms", dayTime);
        layout::defCommitScalars(file.id());
        prev = CommitInfo();
        prev.modifyCode = modifyCode;
        layout::putCommitScalars(file.id(), prev);
      }
    }

    if (from == nScans && prev.nScansCommitted == nScans) {
      // nothing new: leave the file as it is
      file.close();
      _commit = prev;
      ds.setScansCommitted(nScans);
      return 0;
    }

    StormsTables t = defineLayout(file.id(), ds.scan(0).grid,
                                  _options.deflateLevel, newFile);
    if (newFile && !ds.dpParams().empty()) {
      int dpGrp = nc::defGroup(t.stormsGrp, layout::kDpParamsGrp);
      nc::writeDpParams(dpGrp, t.stormsGrp, ds.dpParams());
    }

    // 1. mark the write, so a reader of an interrupted file can tell
    CommitInfo commit = prev;
    commit.writeInProgress = 1;
    layout::putCommitScalars(file.id(), commit);
    file.sync();

    // 2. the new rows, one call per variable per table
    nc::writeColumns<StormParams>(t.params, 0, &ds.params(), 1);

    std::vector<ScanRow> scans;
    for (int iscan = from; iscan < nScans; iscan++) {
      scans.push_back(ds.scan(iscan));
    }
    nc::writeColumns<ScanRow>(t.scans, from, scans.data(), scans.size());

    int64_t firstStorm = ds.scan(from).gprops_offset;
    std::vector<GpropsRow> storms;
    for (int64_t istorm = firstStorm; istorm < ds.nStorms(); istorm++) {
      storms.push_back(ds.storm(istorm));
    }
    nc::writeColumns<GpropsRow>(t.gprops, firstStorm, storms.data(), storms.size());
    nc::writeExtColumns(t.gprops, ds.gpropsExt(), firstStorm, storms.size());

    for (int iscan = from; iscan < nScans; iscan++) {
      const ScanDetails *det = ds.details(iscan);
      nc::writeColumns<LayerRow>(t.layers, det->layersBase,
                                 det->layers.data(), det->layers.size());
      nc::writeExtColumns(t.layers, det->layersExt, det->layersBase, 0,
                          det->layers.size());
      nc::writeColumns<HistRow>(t.hist, det->histBase,
                                det->hist.data(), det->hist.size());
      nc::writeColumns<RunRow>(t.runs, det->runsBase,
                               det->runs.data(), det->runs.size());
      nc::writeColumns<RunRow>(t.projRuns, det->projRunsBase,
                               det->projRuns.data(), det->projRuns.size());
    }

    // 3. the counts, then the commit
    int ncid = file.id();
    nc::putScalar<int64_t>(ncid, "file_time", layout::timeNow());
    nc::putScalar<int64_t>(ncid, "start_time", ds.scan(0).time);
    nc::putScalar<int64_t>(ncid, "end_time", ds.scan(nScans - 1).time);
    nc::putScalar<int32_t>(ncid, layout::kNScans, nScans);
    nc::putScalar<int64_t>(ncid, "sum_storms", ds.nStorms());
    nc::putScalar<int64_t>(ncid, "sum_layers", ds.sumLayers());
    nc::putScalar<int64_t>(ncid, "sum_hist", ds.sumHist());
    nc::putScalar<int64_t>(ncid, "sum_runs", ds.sumRuns());
    nc::putScalar<int64_t>(ncid, "sum_proj_runs", ds.sumProjRuns());

    commit.nScansCommitted = nScans;
    commit.writeInProgress = 0;
    commit.modifyCode = prev.modifyCode + 1;
    layout::putCommitScalars(ncid, commit);

    // 4.
    file.sync();
    file.close();
    _commit = commit;

  } catch (const nc::Error &e) {
    _errStr = std::string("titan_dp::StormsFileWriter::append: ") + e.what();
    return -1;
  }

  ds.setScansCommitted(nScans);
  return 0;
}

} // namespace titan_dp
