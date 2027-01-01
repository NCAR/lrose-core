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
// TracksFileWriter.cc
//
// Writes the whole track state to the TitanDP tracks file, via a
// temporary file and rename(). See titan/dp/TracksFile.hh and design
// doc §4.4.
//
// Mike Dixon, EOL, NCAR, Boulder, CO, USA
// Dec 2026
//
////////////////////////////////////////////////////////////////

#include <titan/dp/Fields.hh>
#include <titan/dp/TracksFile.hh>
#include <toolsa/file_io.h>
#include "FileLayout.hh"
#include "NcSchemaIo.hh"

#include <cerrno>
#include <cstdio>
#include <cstring>
#include <unistd.h>

namespace titan_dp {

std::string tracksFilePath(const std::string &dir, int64_t time,
                           const std::string &tag)
{
  std::string path = dir + "/" + dayString(time) + "." + kTracksFileExt;
  if (!tag.empty()) {
    // YYYYMMDD.titandp.tracks.<tag>.nc
    path.insert(path.size() - 3, "." + tag);
  }
  return path;
}

namespace {

// a table in grp on a new unlimited dimension
nc::Table newTable(int grp, const char *dimName, size_t chunk,
                   int deflateLevel, const Grid &grid)
{
  nc::Table t;
  t.grp = grp;
  t.rowDim = nc::defDim(grp, dimName, 0);
  t.chunkRows = chunk;
  t.deflateLevel = deflateLevel;
  t.grid = &grid;
  return t;
}

// Flatten per-track lists into a CF contiguous ragged array: counts,
// offsets and the concatenated values.
template <class GetList>
void flatten(int nLists, GetList getList, std::vector<int32_t> &counts,
             std::vector<int64_t> &offsets, std::vector<int32_t> &values)
{
  counts.assign(nLists, 0);
  offsets.assign(nLists, 0);
  values.clear();
  for (int i = 0; i < nLists; i++) {
    Span<const int32_t> list = getList(i);
    counts[i] = (int32_t) list.size();
    offsets[i] = (int64_t) values.size();
    values.insert(values.end(), list.begin(), list.end());
  }
}

// Define and write one ragged array: count and offset variables on the
// track table, values on their own dimension in the same group.
void writeRagged(const nc::Table &tracks, const char *countName,
                 const char *offsetName, const char *valuesName,
                 const char *valuesDim, const char *longName,
                 const std::vector<int32_t> &counts,
                 const std::vector<int64_t> &offsets,
                 const std::vector<int32_t> &values, int deflateLevel)
{
  int countVar = nc::defSimpleVar<int32_t>(tracks, countName);
  nc::putAtt(tracks.grp, countVar, "sample_dimension", std::string(valuesDim));
  nc::defSimpleVar<int64_t>(tracks, offsetName);
  nc::Table vals = newTable(tracks.grp, valuesDim, layout::kChunkLinks,
                            deflateLevel, *tracks.grid);
  nc::defSimpleVar<int32_t>(vals, valuesName, "", longName);
  nc::putValues<int32_t>(tracks, countName, 0, counts.data(), counts.size());
  nc::putValues<int64_t>(tracks, offsetName, 0, offsets.data(), offsets.size());
  nc::putValues<int32_t>(vals, valuesName, 0, values.data(), values.size());
}

} // namespace

/////////////////////////////////////////////////////////////
// TracksFileWriter

TracksFileWriter::TracksFileWriter(const std::string &dir, const std::string &tag) :
        TracksFileWriter(dir, tag, Options())
{
}

TracksFileWriter::TracksFileWriter(const std::string &dir, const std::string &tag,
                                   const Options &options) :
        _dir(dir),
        _tag(tag),
        _options(options)
{
}

int TracksFileWriter::write(const TrackSet &ts, const Dataset &ds,
                            const CommitInfo &storms)
{
  _errStr.clear();
  if (ds.nScans() == 0) {
    _errStr = "titan_dp::TracksFileWriter::write: no scans";
    return -1;
  }
  int64_t dayTime = ds.fileTime();
  _path = tracksFilePath(_dir, dayTime, _tag);
  std::string tmpPath = _path + ".tmp";
  const Grid &grid = ds.scan(0).grid;
  int deflate = _options.deflateLevel;

  // modify_code continues from the file being replaced, so it changes
  // at every write across restarts too
  if (_modifyCode == 0 && access(_path.c_str(), F_OK) == 0) {
    CommitInfo prev;
    std::string err;
    if (readCommitInfo(_path, prev, err, 0.0) == 0) {
      _modifyCode = prev.modifyCode;
    }
  }

  try {

    if (ta_makedir_recurse(_dir.c_str())) {
      _errStr = "titan_dp::TracksFileWriter::write: cannot make directory " + _dir;
      return -1;
    }

    nc::File file;
    file.create(tmpPath);
    int ncid = file.id();
    layout::putFileAtts(ncid, "tracks", dayTime);
    if (!_tag.empty()) {
      nc::putAtt(ncid, NC_GLOBAL, "tag", _tag);
    }
    layout::defCommitScalars(ncid);
    nc::putScalar<int64_t>(ncid, "file_time", layout::timeNow());
    nc::putScalar<int32_t>(ncid, "storms_n_scans_committed", storms.nScansCommitted);
    nc::putScalar<int64_t>(ncid, "storms_modify_code", storms.modifyCode);

    int nSimple = ts.nSimple();
    int64_t nEntries = ts.nEntries();

    // tracks group: params and counts as scalars

    int tracksGrp = nc::defGroup(ncid, layout::kTracksGrp);
    nc::Table params;
    params.grp = tracksGrp;
    params.weightsDim = nc::defDim(tracksGrp, layout::kWeightsDim, kMaxForecastWeights);
    params.grid = &grid;
    nc::defineColumns<TrackingParams>(params);
    nc::writeColumns<TrackingParams>(params, 0, &ts.params(), 1);
    nc::putScalar<int32_t>(tracksGrp, "n_simple_tracks", nSimple);
    nc::putScalar<int32_t>(tracksGrp, "n_complex_tracks", ts.nComplex());
    nc::putScalar<int64_t>(tracksGrp, "n_entries", nEntries);
    nc::putScalar<int32_t>(tracksGrp, "last_scan_num", ds.nScans() - 1);

    // simple tracks

    int simpleGrp = nc::defGroup(tracksGrp, layout::kSimpleGrp);
    nc::Table simple = newTable(simpleGrp, layout::kSimpleDim,
                                layout::kChunkSimple, deflate, grid);
    nc::defineColumns<SimpleTrackRow>(simple);
    std::vector<SimpleTrackRow> simpleRows;
    simpleRows.reserve(nSimple);
    for (int i = 0; i < nSimple; i++) {
      simpleRows.push_back(ts.simple(i));
    }
    nc::writeColumns<SimpleTrackRow>(simple, 0, simpleRows.data(), simpleRows.size());

    std::vector<int32_t> counts, values;
    std::vector<int64_t> offsets;
    flatten(nSimple, [&](int i) { return ts.parentsOf(i); }, counts, offsets, values);
    writeRagged(simple, "nparents", "parents_offset", "parents",
                layout::kParentLinksDim, "simple track numbers of parents",
                counts, offsets, values, deflate);
    flatten(nSimple, [&](int i) { return ts.childrenOf(i); }, counts, offsets, values);
    writeRagged(simple, "nchildren", "children_offset", "children",
                layout::kChildLinksDim, "simple track numbers of children",
                counts, offsets, values, deflate);

    // first entry of each simple track (derived; -1 if none)
    std::vector<int64_t> firstEntry(nSimple, -1);
    for (int i = 0; i < nSimple; i++) {
      Span<const int64_t> list = ts.stormsForSimple(i);
      if (!list.empty()) {
        firstEntry[i] = list[0];
      }
    }
    nc::defSimpleVar<int64_t>(simple, "first_entry_offset", "",
                              "entry row of the first entry, -1 if none");
    nc::putValues<int64_t>(simple, "first_entry_offset", 0,
                           firstEntry.data(), firstEntry.size());

    // Simple tracks per complex track, as in TitanData: indexed by
    // complex track number, on the simple track dimension. Every simple
    // track is in one complex track, so the flat list has at most
    // n_simple values; any unused tail is -1.
    flatten(nSimple, [&](int i) {
      return ts.isComplex(i) ? ts.simplesForComplex(i) : Span<const int32_t>();
    }, counts, offsets, values);
    if ((int) values.size() > nSimple) {
      throw nc::Error("a simple track is in more than one complex track");
    }
    values.resize(nSimple, -1);
    int spcVar = nc::defSimpleVar<int32_t>(simple, "n_simples_per_complex", "",
                                           "number of simple tracks in complex track");
    nc::putAtt(simpleGrp, spcVar, "sample_dimension", std::string(layout::kSimpleDim));
    nc::defSimpleVar<int64_t>(simple, "simples_per_complex_offsets");
    nc::defSimpleVar<int32_t>(simple, "simples_per_complex", "",
                              "simple track numbers of each complex track");
    nc::putValues<int32_t>(simple, "n_simples_per_complex", 0, counts.data(), counts.size());
    nc::putValues<int64_t>(simple, "simples_per_complex_offsets", 0,
                           offsets.data(), offsets.size());
    nc::putValues<int32_t>(simple, "simples_per_complex", 0, values.data(), values.size());

    // complex tracks: sparse, indexed by complex track number

    int complexGrp = nc::defGroup(tracksGrp, layout::kComplexGrp);
    nc::Table complex = newTable(complexGrp, layout::kComplexDim,
                                 layout::kChunkSimple, deflate, grid);
    nc::defineColumns<ComplexTrackRow>(complex);
    std::vector<ComplexTrackRow> complexRows(nSimple);
    for (int i = 0; i < nSimple; i++) {
      if (ts.isComplex(i)) {
        complexRows[i] = ts.complex(i);
      } else {
        complexRows[i].complex_track_num = -1;
      }
    }
    nc::writeColumns<ComplexTrackRow>(complex, 0, complexRows.data(), complexRows.size());
    std::vector<int32_t> nums(ts.complexTrackNums());
    nums.resize(nSimple, -1);
    nc::defSimpleVar<int32_t>(complex, "complex_track_nums", "",
                              "complex track numbers in use");
    nc::putValues<int32_t>(complex, "complex_track_nums", 0, nums.data(), nums.size());

    // track entries, by storm index, with the derived links (-1: none)

    int entriesGrp = nc::defGroup(tracksGrp, layout::kEntriesGrp);
    nc::Table entries = newTable(entriesGrp, layout::kEntriesDim,
                                 layout::kChunkEntries, deflate, grid);
    nc::defineColumns<EntryRow>(entries);
    std::vector<EntryRow> entryRows(nEntries);
    std::vector<int64_t> thisOff(nEntries, -1), prevOff(nEntries, -1),
      nextOff(nEntries, -1), nextScanOff(nEntries, -1);
    for (int64_t i = 0; i < nEntries; i++) {
      if (ts.hasEntry(i)) {
        entryRows[i] = ts.entry(i);
        thisOff[i] = i;
      } else {
        entryRows[i].simple_track_num = -1;
        entryRows[i].complex_track_num = -1;
      }
    }
    for (int i = 0; i < nSimple; i++) {
      Span<const int64_t> list = ts.stormsForSimple(i);
      for (size_t k = 0; k < list.size(); k++) {
        if (k > 0) {
          prevOff[list[k]] = list[k - 1];
        }
        if (k + 1 < list.size()) {
          nextOff[list[k]] = list[k + 1];
        }
      }
    }
    // next entry in the same scan, walking back from the end
    int64_t nextSet = -1;
    for (int64_t i = nEntries - 1; i >= 0; i--) {
      if (!ts.hasEntry(i)) {
        continue;
      }
      if (nextSet >= 0 && entryRows[nextSet].scan_num == entryRows[i].scan_num) {
        nextScanOff[i] = nextSet;
      }
      nextSet = i;
    }
    nc::writeColumns<EntryRow>(entries, 0, entryRows.data(), entryRows.size());
    const std::pair<const char *, const std::vector<int64_t> *> links[] = {
      {"prev_entry_offset", &prevOff},
      {"this_entry_offset", &thisOff},
      {"next_entry_offset", &nextOff},
      {"next_scan_entry_offset", &nextScanOff}
    };
    for (const auto &link : links) {
      nc::defSimpleVar<int64_t>(entries, link.first, "",
                                "entry row, derived on write, -1 if none");
      nc::putValues<int64_t>(entries, link.first, 0,
                             link.second->data(), link.second->size());
    }

    // commit, close, and move into place
    CommitInfo commit;
    commit.nScansCommitted = ds.nScans();
    commit.writeInProgress = 0;
    commit.modifyCode = _modifyCode + 1;
    layout::putCommitScalars(ncid, commit);
    file.close();

    if (rename(tmpPath.c_str(), _path.c_str())) {
      int errNum = errno;
      unlink(tmpPath.c_str());
      _errStr = "titan_dp::TracksFileWriter::write: cannot rename " + tmpPath +
        " to " + _path + ": " + strerror(errNum);
      return -1;
    }
    _modifyCode = commit.modifyCode;

  } catch (const nc::Error &e) {
    unlink(tmpPath.c_str());
    _errStr = std::string("titan_dp::TracksFileWriter::write: ") + e.what();
    return -1;
  }
  return 0;
}

} // namespace titan_dp
