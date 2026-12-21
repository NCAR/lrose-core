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
// TracksFileReader.cc
//
// Reads a TitanDP tracks file, or the tracks group of a file in the
// TitanData layout, into a TrackSet. See titan/dp/TracksFile.hh.
//
// Mike Dixon, EOL, NCAR, Boulder, CO, USA
// Dec 2026
//
////////////////////////////////////////////////////////////////

#include <titan/dp/Fields.hh>
#include <titan/dp/TracksFile.hh>
#include "FileLayout.hh"
#include "NcSchemaIo.hh"

namespace titan_dp {

namespace {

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

void checkRows(const nc::Table &t, int64_t end, const char *what)
{
  if ((size_t) end > nc::dimLen(t.grp, t.rowDim)) {
    throw nc::Error(std::string("titan_dp: ") + what +
                    " rows go past the end of the file's table");
  }
}

template <class T>
std::vector<T> getColumn(const nc::Table &t, const std::string &name, size_t n)
{
  std::vector<T> values(n);
  if (!nc::getValues<T>(t, name, 0, values.data(), n)) {
    throw nc::Error("titan_dp: no variable " + name + " in file");
  }
  return values;
}

// Per-track lists from a ragged array (TitanDP layout): counts and
// offsets on the track table, values on their own dimension.
std::vector<std::vector<int32_t>> readRagged(const nc::Table &tracks, size_t nTracks,
                                             const char *countName,
                                             const char *offsetName,
                                             const char *valuesName,
                                             const char *valuesDim)
{
  std::vector<int32_t> counts = getColumn<int32_t>(tracks, countName, nTracks);
  std::vector<int64_t> offsets = getColumn<int64_t>(tracks, offsetName, nTracks);
  nc::Table vals = findTable(tracks.grp, valuesDim);
  std::vector<int32_t> values =
    getColumn<int32_t>(vals, valuesName, nc::dimLen(vals.grp, vals.rowDim));
  std::vector<std::vector<int32_t>> lists(nTracks);
  for (size_t i = 0; i < nTracks; i++) {
    if (counts[i] < 0 || offsets[i] < 0 ||
        offsets[i] + counts[i] > (int64_t) values.size()) {
      throw nc::Error(std::string("titan_dp: bad offset or count in ") + countName);
    }
    lists[i].assign(values.begin() + offsets[i],
                    values.begin() + offsets[i] + counts[i]);
  }
  return lists;
}

// Per-track lists from a fixed 2-D array plus counts (TitanData
// layout: nparents and parent[n_simple][max_parents]).
std::vector<std::vector<int32_t>> readFixed(const nc::Table &tracks, size_t nTracks,
                                            const char *countName,
                                            const char *arrayName)
{
  std::vector<int32_t> counts = getColumn<int32_t>(tracks, countName, nTracks);
  int varid = nc::findVar(tracks.grp, arrayName);
  int ndims = 0;
  int dims[NC_MAX_VAR_DIMS];
  nc::check(nc_inq_var(tracks.grp, varid, nullptr, nullptr, &ndims, dims, nullptr),
            std::string("inquiring ") + arrayName);
  if (ndims != 2) {
    throw nc::Error(std::string("titan_dp: ") + arrayName + " is not 2-D");
  }
  size_t width = nc::dimLen(tracks.grp, dims[1]);
  std::vector<int> values(nTracks * width);
  size_t start[2] = {0, 0};
  size_t count[2] = {nTracks, width};
  if (nTracks > 0) {
    nc::check(nc_get_vara_int(tracks.grp, varid, start, count, values.data()),
              std::string("reading ") + arrayName);
  }
  std::vector<std::vector<int32_t>> lists(nTracks);
  for (size_t i = 0; i < nTracks; i++) {
    if (counts[i] < 0 || (size_t) counts[i] > width) {
      throw nc::Error(std::string("titan_dp: bad count in ") + countName);
    }
    lists[i].assign(values.begin() + i * width, values.begin() + i * width + counts[i]);
  }
  return lists;
}

} // namespace

int TracksFileReader::read(const std::string &path, TrackSet &ts, double lockWaitSecs)
{
  _errStr.clear();
  try {

    nc::File file;
    nc::check(nc::openWithRetry(file, path, false, lockWaitSecs), "opening " + path);
    int ncid = file.id();
    _commit = layout::getCommitScalars(ncid);
    _stormsCommit = CommitInfo();
    _stormsCommit.nScansCommitted =
      nc::getScalar<int32_t>(ncid, "storms_n_scans_committed", 0);
    _stormsCommit.modifyCode = nc::getScalar<int64_t>(ncid, "storms_modify_code", 0);

    ts.clear();
    int tracksGrp = nc::getGroup(ncid, layout::kTracksGrp);
    nc::Table params;
    params.grp = tracksGrp;
    nc::readColumns<TrackingParams>(params, 0, 1, &ts.params());

    // simple tracks, numbered by row

    nc::Table simple = findTable(nc::getSubGroup(ncid, tracksGrp, layout::kSimpleGrp),
                                 layout::kSimpleDim);
    int nSimple = nc::getScalar<int32_t>(tracksGrp, "n_simple_tracks", -1);
    if (nSimple < 0) {
      nSimple = (int) nc::dimLen(simple.grp, simple.rowDim);
    }
    checkRows(simple, nSimple, "simple track");
    std::vector<SimpleTrackRow> simpleRows(nSimple);
    nc::readColumns<SimpleTrackRow>(simple, 0, nSimple, simpleRows.data());
    for (int i = 0; i < nSimple; i++) {
      if (simpleRows[i].simple_track_num != i) {
        throw nc::Error("simple track " + std::to_string(i) + " has number " +
                        std::to_string(simpleRows[i].simple_track_num));
      }
      ts.addSimple();
      ts.simple(i) = simpleRows[i];
    }

    // parents and children: ragged (TitanDP) or fixed arrays (TitanData)

    if (nc::findVar(simple.grp, "parents") >= 0) {
      ts.setLinks(readRagged(simple, nSimple, "nparents", "parents_offset",
                             "parents", layout::kParentLinksDim),
                  readRagged(simple, nSimple, "nchildren", "children_offset",
                             "children", layout::kChildLinksDim));
    } else if (nc::findVar(simple.grp, "parent") >= 0) {
      ts.setLinks(readFixed(simple, nSimple, "nparents", "parent"),
                  readFixed(simple, nSimple, "nchildren", "child"));
    }

    // complex tracks: rows indexed by complex track number

    nc::Table complex = findTable(nc::getSubGroup(ncid, tracksGrp, layout::kComplexGrp),
                                  layout::kComplexDim);
    size_t nComplexRows = nc::dimLen(complex.grp, complex.rowDim);
    std::vector<ComplexTrackRow> complexRows(nComplexRows);
    nc::readColumns<ComplexTrackRow>(complex, 0, nComplexRows, complexRows.data());
    int nComplex = nc::getScalar<int32_t>(tracksGrp, "n_complex_tracks", 0);
    std::vector<int32_t> nums = getColumn<int32_t>(complex, "complex_track_nums",
                                                   (size_t) nComplex);
    bool haveLists = nc::findVar(simple.grp, "simples_per_complex") >= 0;
    std::vector<int32_t> spcCounts, spcValues;
    std::vector<int64_t> spcOffsets;
    if (haveLists) {
      spcCounts = getColumn<int32_t>(simple, "n_simples_per_complex", nSimple);
      spcOffsets = getColumn<int64_t>(simple, "simples_per_complex_offsets", nSimple);
      // the whole variable: an in-place writer may relocate a list
      // past the first n_simple values (design doc §4.4)
      spcValues = getColumn<int32_t>(simple, "simples_per_complex",
                                     nc::dimLen(simple.grp, simple.rowDim));
    }
    for (int32_t num : nums) {
      if (num < 0 || num >= nSimple || (size_t) num >= nComplexRows) {
        throw nc::Error("bad complex track number " + std::to_string(num));
      }
      ComplexTrackRow &row = ts.addComplex(num);
      row = complexRows[num];
      row.n_simple_tracks = 0;   // recounted by addSimpleToComplex()
      if (haveLists) {
        int64_t off = spcOffsets[num];
        int32_t cnt = spcCounts[num];
        if (off < 0 || cnt < 0 || off + cnt > (int64_t) spcValues.size()) {
          throw nc::Error("bad simples_per_complex for complex track " +
                          std::to_string(num));
        }
        for (int64_t k = off; k < off + cnt; k++) {
          ts.addSimpleToComplex(spcValues[k], num);
        }
      }
    }
    if (!haveLists) {
      // derive the lists from the simple tracks' complex track numbers
      for (int i = 0; i < nSimple; i++) {
        int num = ts.simple(i).complex_track_num;
        if (ts.isComplex(num)) {
          ts.addSimpleToComplex(i, num);
        }
      }
    }

    // track entries, by storm index; rows without a simple track are
    // storms without an entry

    nc::Table entries = findTable(nc::getSubGroup(ncid, tracksGrp, layout::kEntriesGrp),
                                  layout::kEntriesDim);
    int64_t nEntries = nc::getScalar<int64_t>(tracksGrp, "n_entries", -1);
    if (nEntries < 0) {
      nEntries = (int64_t) nc::dimLen(entries.grp, entries.rowDim);
    }
    checkRows(entries, nEntries, "entry");
    std::vector<EntryRow> entryRows(nEntries);
    nc::readColumns<EntryRow>(entries, 0, nEntries, entryRows.data());
    for (int64_t i = 0; i < nEntries; i++) {
      int num = entryRows[i].simple_track_num;
      if (num >= 0 && num < nSimple) {
        ts.setEntry(i, entryRows[i]);
      }
    }

    file.close();

  } catch (const nc::Error &e) {
    _errStr = std::string("titan_dp::TracksFileReader::read: ") + e.what();
    return -1;
  } catch (const std::exception &e) {
    _errStr = "titan_dp::TracksFileReader::read: bad data in " + path + ": " + e.what();
    return -1;
  }
  return 0;
}

} // namespace titan_dp
