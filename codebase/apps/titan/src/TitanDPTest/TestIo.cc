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
// TestIo.cc
//
// TitanDPTest tests of the storms and tracks files: T1 round trip,
// T2 tolerant reader, T4 interrupted write, T5 non-compact files,
// T6 file locking, T8 PairReader, and R1, a round trip of real data.
//
// T4 and T5 put files into states the writers don't produce, by
// editing them with the netCDF API, rather than through test hooks in
// the writers.
//
// Mike Dixon, EOL, NCAR, Boulder, CO, USA
// Dec 2026
//
////////////////////////////////////////////////////////////////

#include "TestSupport.hh"
#include "Tests.hh"

#include <chrono>
#include <map>
#include <stdexcept>
#include <titan/dp/PairReader.hh>
#include <titan/dp/StormsFile.hh>
#include <titan/dp/TracksFile.hh>
#include <netcdf.h>
#include <sys/wait.h>
#include <unistd.h>

namespace tdtest {

namespace {

StormsFileReader::Options readAll()
{
  StormsFileReader::Options opts;
  opts.details = StormsFileReader::Details::kAll;
  return opts;
}

// Write src as real time would: one append per scan, holding details
// for 2 scans, then the tracks file. Returns the storms file path.
std::string writeDay(const Dataset &src, const TrackSet &ts, const std::string &dir)
{
  Dataset rt(2);
  rt.params() = src.params();
  StormsFileWriter sw(dir);
  for (int iscan = 0; iscan < src.nScans(); iscan++) {
    replay(src, rt, iscan, iscan + 1);
    TDPT_CHECK_MSG(sw.append(rt) == 0, sw.errStr());
  }
  TracksFileWriter tw(dir);
  TDPT_CHECK_MSG(tw.write(ts, rt, sw.commitInfo()) == 0, tw.errStr());
  return sw.path();
}

std::string tracksPath(const std::string &dir)
{
  return tracksFilePath(dir, kDayStart);
}

// Open a file for editing; closes on destruction.
struct EditFile {
  int ncid = -1;
  explicit EditFile(const std::string &path)
  {
    ncCheck(nc_open(path.c_str(), NC_WRITE, &ncid), "opening " + path);
  }
  ~EditFile()
  {
    if (ncid >= 0) nc_close(ncid);
  }
  void close()
  {
    int id = ncid;
    ncid = -1;
    ncCheck(nc_close(id), "closing");
  }
};

void putFloats(int grp, const std::string &var, size_t start, size_t n, float value)
{
  int varid = -1;
  ncCheck(nc_inq_varid(grp, var.c_str(), &varid), "finding " + var);
  std::vector<float> vals(n, value);
  ncCheck(nc_put_vara_float(grp, varid, &start, &n, vals.data()), "writing " + var);
}

void putInts(int grp, const std::string &var, size_t start, size_t n, int value)
{
  int varid = -1;
  ncCheck(nc_inq_varid(grp, var.c_str(), &varid), "finding " + var);
  std::vector<int> vals(n, value);
  ncCheck(nc_put_vara_int(grp, varid, &start, &n, vals.data()), "writing " + var);
}

size_t dimLength(int grp, const std::string &dim)
{
  int dimid = -1;
  size_t len = 0;
  ncCheck(nc_inq_dimid(grp, dim.c_str(), &dimid), "finding " + dim);
  ncCheck(nc_inq_dimlen(grp, dimid, &len), "length of " + dim);
  return len;
}

} // namespace

/////////////////////////////////////////////////////////////
// T1. Round trip of the synthetic day, written as in real time;
// restart; reading scan by scan; file names and commit state.

void testRoundTrip(const Options &opts)
{
  Dataset src(1000);
  TrackSet ts;
  buildSynthetic(src, ts);
  std::string dir = testDir(opts, "T1");

  // real time: one append per scan, details for 2 scans
  Dataset rt(2);
  rt.params() = src.params();
  StormsFileWriter sw(dir);
  TracksFileWriter tw(dir);
  for (int iscan = 0; iscan < src.nScans(); iscan++) {
    replay(src, rt, iscan, iscan + 1);
    TDPT_CHECK_MSG(sw.append(rt) == 0, sw.errStr());
    TDPT_CHECK(rt.nScansCommitted() == iscan + 1);
    if (iscan == 2) {
      TDPT_CHECK_MSG(tw.write(ts, rt, sw.commitInfo()) == 0, tw.errStr());
    }
  }
  int held = 0;
  for (int iscan = 0; iscan < rt.nScans(); iscan++) {
    held += rt.hasDetails(iscan) ? 1 : 0;
  }
  TDPT_CHECK(held == 2);
  TDPT_CHECK(sw.path() == dir + "/20150626.titandp.storms.nc");
  TDPT_CHECK(sw.commitInfo().nScansCommitted == 6 && sw.commitInfo().modifyCode == 6 &&
             sw.commitInfo().writeInProgress == 0);

  // an append with nothing new leaves the file alone
  TDPT_CHECK_MSG(sw.append(rt) == 0, sw.errStr());
  TDPT_CHECK(sw.commitInfo().modifyCode == 6);

  // the tracks file, rewritten over the earlier one, and a tagged one
  TDPT_CHECK_MSG(tw.write(ts, rt, sw.commitInfo()) == 0, tw.errStr());
  TDPT_CHECK(tw.path() == dir + "/20150626.titandp.tracks.nc");
  TracksFileWriter tagged(dir, "test");
  TDPT_CHECK_MSG(tagged.write(ts, rt, sw.commitInfo()) == 0, tagged.errStr());
  TDPT_CHECK(tagged.path() == dir + "/20150626.titandp.tracks.test.nc");
  TDPT_CHECK(access((tw.path() + ".tmp").c_str(), F_OK) != 0);

  // read back everything
  StormsFileReader sr;
  Dataset back(1000);
  TDPT_CHECK_MSG(sr.read(sw.path(), back, readAll()) == 0, sr.errStr());
  TDPT_CHECK(compareStorms(src, back, true) == 0);
  TDPT_CHECK(sr.commitInfo().nScansCommitted == 6 && back.nScansCommitted() == 6);
  TracksFileReader tr;
  TrackSet tsBack;
  TDPT_CHECK_MSG(tr.read(tw.path(), tsBack) == 0, tr.errStr());
  TDPT_CHECK(compareTracks(ts, tsBack) == 0);
  TDPT_CHECK(tr.commitInfo().nScansCommitted == 6 && tr.commitInfo().modifyCode == 2);
  TDPT_CHECK(tr.stormsCommitInfo().nScansCommitted == 6 &&
             tr.stormsCommitInfo().modifyCode == 6);
  TrackSet tsTagged;
  TDPT_CHECK_MSG(tr.read(tagged.path(), tsTagged) == 0, tr.errStr());
  TDPT_CHECK(compareTracks(ts, tsTagged) == 0);

  // no details, then one scan at a time, walking forward
  Dataset walk(2);
  StormsFileReader::Options none;
  none.details = StormsFileReader::Details::kNone;
  TDPT_CHECK_MSG(sr.read(sw.path(), walk, none) == 0, sr.errStr());
  TDPT_CHECK(!walk.hasDetails(5));
  for (int iscan = 0; iscan < walk.nScans(); iscan++) {
    TDPT_CHECK_MSG(sr.readScanDetails(sw.path(), walk, iscan) == 0, sr.errStr());
    int nd = 0;
    for (const GpropsRow &gp : walk.storms(iscan)) {
      int64_t is = walk.stormIndex(iscan, gp.storm_num);
      nd += (walk.runs(is).size() != src.runs(is).size());
      for (size_t i = 0; i < walk.runs(is).size(); i++) {
        nd += diffRows(walk.runs(is)[i], src.runs(is)[i], "runs");
      }
      for (size_t i = 0; i < walk.layers(is).size(); i++) {
        nd += diffRows(walk.layers(is)[i], src.layers(is)[i], "layers");
      }
    }
    TDPT_CHECK_MSG(nd == 0, "details of scan " + std::to_string(iscan));
  }
  TDPT_CHECK(!walk.hasDetails(3) && walk.hasDetails(4) && walk.hasDetails(5));

  // restart: read with the window, go back to 3 scans, append again
  Dataset rs(2);
  TDPT_CHECK_MSG(sr.read(sw.path(), rs) == 0, sr.errStr());
  TDPT_CHECK(rs.hasDetails(5) && rs.hasDetails(4) && !rs.hasDetails(3));
  rs.truncateToScans(3);
  StormsFileWriter sw2(dir);
  replay(src, rs, 3, 4);
  TDPT_CHECK_MSG(sw2.append(rs) == 0, sw2.errStr());
  CommitInfo ci;
  std::string err;
  TDPT_CHECK_MSG(readCommitInfo(sw.path(), ci, err) == 0, err);
  TDPT_CHECK(ci.nScansCommitted == 4 && ci.modifyCode == 7);
  Dataset four(1000);
  TDPT_CHECK_MSG(sr.read(sw.path(), four, readAll()) == 0, sr.errStr());
  Dataset expected(1000);
  expected.params() = src.params();
  replay(src, expected, 0, 4);
  TDPT_CHECK(compareStorms(expected, four, true) == 0);
  replay(src, rs, 4, 6);
  TDPT_CHECK_MSG(sw2.append(rs) == 0, sw2.errStr());
  back.clear();
  TDPT_CHECK_MSG(sr.read(sw.path(), back, readAll()) == 0, sr.errStr());
  TDPT_CHECK(compareStorms(src, back, true) == 0);
  TDPT_CHECK(sw2.commitInfo().modifyCode == 8);

  // errors are reported, not thrown
  Dataset none2;
  TDPT_CHECK(sr.read(dir + "/no_such_file.nc", none2) == -1 && !sr.errStr().empty());
  TDPT_CHECK(tr.read(sw.path(), tsBack) == -1);   // a storms file has no tracks
}

/////////////////////////////////////////////////////////////
// T2. Tolerant reader: a variable missing from the file reads as
// missing values; an unknown one becomes an extension column, and a
// read-modify-write keeps it.

void testTolerantReader(const Options &opts)
{
  Dataset src(1000);
  TrackSet ts;
  buildSynthetic(src, ts);
  std::string dir = testDir(opts, "T2");
  std::string path = writeDay(src, ts, dir);

  // rename one variable: vil_from_maxz is now missing, and
  // zzz_unknown is a variable no field claims
  {
    EditFile f(path);
    int gprops = groupByPath(f.ncid, "storms/gprops");
    int varid = -1;
    ncCheck(nc_inq_varid(gprops, "vil_from_maxz", &varid), "finding vil_from_maxz");
    ncCheck(nc_rename_var(gprops, varid, "zzz_unknown"), "renaming");
    f.close();
    EditFile t(tracksPath(dir));
    int entries = groupByPath(t.ncid, "tracks/entries");
    ncCheck(nc_inq_varid(entries, "forecast_valid", &varid), "finding forecast_valid");
    ncCheck(nc_rename_var(entries, varid, "forecast_valid_old"), "renaming");
    t.close();
  }

  StormsFileReader sr;
  Dataset back(1000);
  TDPT_CHECK_MSG(sr.read(path, back, readAll()) == 0, sr.errStr());
  int icol = back.gpropsExt().findColumn("zzz_unknown");
  TDPT_CHECK(icol >= 0);
  if (icol < 0) {
    return;
  }
  Dataset expected = src;
  size_t ecol = expected.gpropsExt().addColumn("zzz_unknown",
                                               back.gpropsExt().column(icol).units,
                                               back.gpropsExt().column(icol).longName);
  for (int64_t i = 0; i < expected.nStorms(); i++) {
    expected.gpropsExt().value(ecol, i) = src.storm(i).vil_from_maxz;
    expected.storm(i).vil_from_maxz = kMissingFloat;
  }
  TDPT_CHECK(compareStorms(expected, back, true) == 0);
  TDPT_CHECK(back.gpropsExt().column(icol).units == "kg/m2");

  TracksFileReader tr;
  TrackSet tsBack;
  TDPT_CHECK_MSG(tr.read(tracksPath(dir), tsBack) == 0, tr.errStr());
  TrackSet tsExpected = ts;
  for (int64_t i = 0; i < tsExpected.nEntries(); i++) {
    if (tsExpected.hasEntry(i)) {
      tsExpected.entry(i).forecast_valid = kMissingInt32;
    }
  }
  TDPT_CHECK(compareTracks(tsExpected, tsBack) == 0);

  // read-modify-write keeps the unknown column
  std::string dir2 = testDir(opts, "T2/rewrite");
  Dataset rt(2);
  rt.params() = back.params();
  StormsFileWriter sw(dir2);
  for (int iscan = 0; iscan < back.nScans(); iscan++) {
    replay(back, rt, iscan, iscan + 1);
    TDPT_CHECK_MSG(sw.append(rt) == 0, sw.errStr());
  }
  Dataset back2(1000);
  TDPT_CHECK_MSG(sr.read(sw.path(), back2, readAll()) == 0, sr.errStr());
  TDPT_CHECK(compareStorms(back, back2, true) == 0);

  // the writer refuses an extension column with the name of a compiled
  // field, which it would write over
  for (int table = 0; table < 2; table++) {
    Dataset clash = src;
    if (table == 0) {
      clash.gpropsExt().addColumn("dp_hail_top_ht", "km");
    } else {
      clash.addLayersExtColumn("zdr_mean", "dB");
    }
    StormsFileWriter cw(testDir(opts, table == 0 ? "T2/clash_gprops" : "T2/clash_layers"));
    TDPT_CHECK(cw.append(clash) != 0);
    TDPT_CHECK(cw.errStr().find("compiled field") != std::string::npos);
  }
}

/////////////////////////////////////////////////////////////
// T4. Interrupted write: the writer died after starting an append
// (write_in_progress set, some rows written beyond the committed
// counts). Readers see exactly the committed scans; after a restart,
// the next appends overwrite the stale rows.

void testInterruptedWrite(const Options &opts)
{
  Dataset src(1000);
  TrackSet ts;
  buildSynthetic(src, ts);
  std::string dir = testDir(opts, "T4");

  Dataset rt(2);
  rt.params() = src.params();
  StormsFileWriter sw(dir);
  for (int iscan = 0; iscan < 4; iscan++) {
    replay(src, rt, iscan, iscan + 1);
    TDPT_CHECK_MSG(sw.append(rt) == 0, sw.errStr());
  }
  std::string path = sw.path();
  size_t nStorms = (size_t) rt.nStorms();
  size_t nRuns = (size_t) rt.sumRuns();

  // what the file looks like after a crash in step 2 of the next
  // append: the flag set, and partial rows past the committed data,
  // further than the real scans will reach
  {
    EditFile f(path);
    putInt64(f.ncid, "write_in_progress", 0, 1);
    int scans = groupByPath(f.ncid, "scans");
    putInt64(scans, "scan_time", 4, 12345);
    putInt64(scans, "scan_time", 7, 12345);
    putFloats(groupByPath(f.ncid, "storms/gprops"), "dbz_max", nStorms, 20, 99.0f);
    putInts(groupByPath(f.ncid, "storms/runs"), "run_ix", nRuns, 500, -7);
    f.close();
  }

  StormsFileReader sr;
  Dataset crashed(2);
  TDPT_CHECK_MSG(sr.read(path, crashed, readAll()) == 0, sr.errStr());
  TDPT_CHECK(sr.commitInfo().writeInProgress == 1 && crashed.nScans() == 4);
  Dataset expected(1000);
  expected.params() = src.params();
  replay(src, expected, 0, 4);
  Dataset crashedAll(1000);
  TDPT_CHECK_MSG(sr.read(path, crashedAll, readAll()) == 0, sr.errStr());
  TDPT_CHECK(compareStorms(expected, crashedAll, true) == 0);

  // restart: a new writer, from what the file holds
  StormsFileWriter sw2(dir);
  replay(src, crashed, 4, 6);
  TDPT_CHECK_MSG(sw2.append(crashed) == 0, sw2.errStr());
  TDPT_CHECK(sw2.commitInfo().writeInProgress == 0 &&
             sw2.commitInfo().nScansCommitted == 6);
  Dataset back(1000);
  TDPT_CHECK_MSG(sr.read(path, back, readAll()) == 0, sr.errStr());
  TDPT_CHECK(compareStorms(src, back, true) == 0);

  // the tables are longer than the committed data, and that is fine
  {
    EditFile f(path);
    TDPT_CHECK(dimLength(groupByPath(f.ncid, "storms/gprops"), "n_storms") >
               (size_t) src.nStorms());
    TDPT_CHECK(dimLength(groupByPath(f.ncid, "storms/runs"), "n_runs") >
               (size_t) src.sumRuns());
    TDPT_CHECK(dimLength(groupByPath(f.ncid, "scans"), "n_scans") == 8);
  }
}

/////////////////////////////////////////////////////////////
// T5. Non-compact files, as an in-place writer or a relocation would
// leave them: rows moved past gaps, reached only through the stored
// offsets; stale rows past the counts. Readers return the right rows.

void testNonCompact(const Options &opts)
{
  Dataset src(1000);
  TrackSet ts;
  buildSynthetic(src, ts);
  std::string dir = testDir(opts, "T5");
  std::string path = writeDay(src, ts, dir);

  // Each edit opens the file afresh and reads before it writes. With
  // netCDF 4.8.1, a write into the middle of an unlimited dimension
  // makes the library report that dimension as ending at the write
  // until the file is closed (the length on disk is not changed), so a
  // later read past that point in the same open fails. The TitanDP
  // writers never read after writing in one open.

  // the storms of scan 2 move past a gap; the old rows are spoiled
  size_t newOff = 0;
  {
    EditFile f(path);
    int scans = groupByPath(f.ncid, "scans");
    int gprops = groupByPath(f.ncid, "storms/gprops");
    size_t off = (size_t) getInt64(scans, "scan_gprops_offset", 2);
    size_t n = (size_t) src.scan(2).nstorms;
    newOff = dimLength(gprops, "n_storms") + 5;
    relocateRows(gprops, "n_storms", off, n, newOff);
    putInt64(scans, "scan_gprops_offset", 2, (long long) newOff);
    putFloats(gprops, "dbz_max", off, n, -1.0f);
    f.close();
  }

  // the layers of the first of those storms (at its new row) move
  {
    EditFile f(path);
    int gprops = groupByPath(f.ncid, "storms/gprops");
    int layers = groupByPath(f.ncid, "storms/layers");
    size_t loff = (size_t) getInt64(gprops, "layer_props_offset", newOff);
    size_t nl = (size_t) getInt64(gprops, "n_layers", newOff);
    size_t newL = dimLength(layers, "n_layers") + 3;
    relocateRows(layers, "n_layers", loff, nl, newL);
    putInt64(gprops, "layer_props_offset", newOff, (long long) newL);
    putFloats(layers, "area", loff, nl, -2.0f);
    f.close();
  }

  // the runs of storm 11 (scan 4) move
  {
    EditFile f(path);
    int gprops = groupByPath(f.ncid, "storms/gprops");
    int runs = groupByPath(f.ncid, "storms/runs");
    size_t roff = (size_t) getInt64(gprops, "runs_offset", 11);
    size_t nr = (size_t) getInt64(gprops, "n_runs", 11);
    TDPT_CHECK(nr > 0);
    size_t newR = dimLength(runs, "n_runs") + 7;
    relocateRows(runs, "n_runs", roff, nr, newR);
    putInt64(gprops, "runs_offset", 11, (long long) newR);
    putInts(runs, "run_len", roff, nr, -3);
    f.close();
  }

  // the parents of track 4 move past a gap
  {
    EditFile t(tracksPath(dir));
    int simple = groupByPath(t.ncid, "tracks/simple");
    size_t poff = (size_t) getInt64(simple, "parents_offset", 4);
    size_t newP = dimLength(simple, "n_parent_links") + 2;
    relocateRows(simple, "n_parent_links", poff, 2, newP);
    putInt64(simple, "parents_offset", 4, (long long) newP);
    putInts(simple, "parents", poff, 2, 0);
    t.close();
  }

  // the list of complex track 5 moves past the first n_simple values,
  // and a stale entry is left past n_entries
  {
    EditFile t(tracksPath(dir));
    int simple = groupByPath(t.ncid, "tracks/simple");
    int entries = groupByPath(t.ncid, "tracks/entries");
    size_t coff = (size_t) getInt64(simple, "simples_per_complex_offsets", 5);
    int member = (int) getInt64(simple, "simples_per_complex", coff);
    size_t newC = dimLength(simple, "n_simple") + 2;
    putInts(simple, "simples_per_complex", newC, 1, member);
    putInt64(simple, "simples_per_complex_offsets", 5, (long long) newC);
    putInts(simple, "simples_per_complex", coff, 1, 1);
    size_t nEntries = (size_t) ts.nEntries();
    putInts(entries, "simple_track_num", nEntries + 2, 1, 1);
    putInts(entries, "scan_num", nEntries + 2, 1, 99);
    t.close();
  }

  StormsFileReader sr;
  Dataset back(1000);
  TDPT_CHECK_MSG(sr.read(path, back, readAll()) == 0, sr.errStr());
  TDPT_CHECK(compareStorms(src, back, true) == 0);
  TracksFileReader tr;
  TrackSet tsBack;
  TDPT_CHECK_MSG(tr.read(tracksPath(dir), tsBack) == 0, tr.errStr());
  TDPT_CHECK(compareTracks(ts, tsBack) == 0);

  // a bad offset is an error, not a crash
  {
    EditFile f(path);
    putInt64(groupByPath(f.ncid, "storms/gprops"), "runs_offset", 11, 1000000000LL);
    f.close();
  }
  Dataset bad(1000);
  TDPT_CHECK(sr.read(path, bad, readAll()) == -1);
}

/////////////////////////////////////////////////////////////
// T6. Locking (plan R4, D7): another process holding the storms file
// open blocks the writer, which gives up after its wait, keeps the
// scans, and writes them at the next append; a writer holding the file
// blocks readers, which wait for it.

namespace {

// Start a child that opens path (for writing or not), tells the parent
// it has the file, holds it for holdSecs, and exits. Returns its pid.
pid_t holdFile(const std::string &path, bool forWrite, int holdSecs)
{
  int fds[2];
  if (pipe(fds)) {
    throw std::runtime_error("pipe failed");
  }
  pid_t pid = fork();
  if (pid == 0) {
    close(fds[0]);
    int ncid = -1;
    int status = nc_open(path.c_str(), forWrite ? NC_WRITE : NC_NOWRITE, &ncid);
    char ok = (status == NC_NOERR) ? 'y' : 'n';
    if (write(fds[1], &ok, 1) != 1) {
      _exit(2);
    }
    sleep(holdSecs);
    if (status == NC_NOERR) {
      nc_close(ncid);
    }
    _exit(0);
  }
  close(fds[1]);
  char ok = 'n';
  if (read(fds[0], &ok, 1) != 1 || ok != 'y') {
    close(fds[0]);
    waitpid(pid, nullptr, 0);
    throw std::runtime_error("child could not open " + path);
  }
  close(fds[0]);
  return pid;
}

} // namespace

void testLocking(const Options &opts)
{
  Dataset src(1000);
  TrackSet ts;
  buildSynthetic(src, ts);
  std::string dir = testDir(opts, "T6");

  Dataset rt(2);
  rt.params() = src.params();
  StormsFileWriter::Options wopts;
  wopts.lockWaitSecs = 0.5;
  StormsFileWriter sw(dir, wopts);
  for (int iscan = 0; iscan < 4; iscan++) {
    replay(src, rt, iscan, iscan + 1);
    TDPT_CHECK_MSG(sw.append(rt) == 0, sw.errStr());
  }
  std::string path = sw.path();

  // a reader holds the file through two scans
  pid_t pid = holdFile(path, false, 3);
  replay(src, rt, 4, 5);
  TDPT_CHECK(sw.append(rt) == -1 && sw.lastFailureWasLock() &&
             !sw.lastFailureWasSettings());
  replay(src, rt, 5, 6);
  TDPT_CHECK(sw.append(rt) == -1 && sw.lastFailureWasLock() &&
             !sw.lastFailureWasSettings());
  TDPT_CHECK(rt.nScansCommitted() == 4 && rt.hasDetails(4) && rt.hasDetails(5));
  waitpid(pid, nullptr, 0);
  // the next append writes both
  TDPT_CHECK_MSG(sw.append(rt) == 0, sw.errStr());
  TDPT_CHECK(rt.nScansCommitted() == 6 && !rt.hasDetails(3));

  // a writer holds the file: a reader with a short wait fails, one
  // with a long wait gets the file once it is released
  StormsFileReader sr;
  Dataset back(1000);
  StormsFileReader::Options quick = readAll();
  quick.lockWaitSecs = 0.3;
  pid = holdFile(path, true, 2);
  TDPT_CHECK(sr.read(path, back, quick) == -1);
  auto t0 = std::chrono::steady_clock::now();
  TDPT_CHECK_MSG(sr.read(path, back, readAll()) == 0, sr.errStr());
  double waited = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
  waitpid(pid, nullptr, 0);
  TDPT_CHECK(waited > 0.5);
  TDPT_CHECK(compareStorms(src, back, true) == 0);
  if (opts.verbose) {
    printf("    reader waited %.1f s for the writer\n", waited);
  }
}

/////////////////////////////////////////////////////////////
// T8. PairReader (design §4.5): a tracks file behind the storms file;
// a consistent pair; a restart in progress, both kinds (the storms
// file now holds fewer scans than the tracks were built from, or the
// same number rewritten), which fails after the retries and reads
// again once the tracks file is rewritten, including by another
// process while the reader retries; and a tracks file with no storms
// commit state, as TitanFile writes, which is not checked.

namespace {

// A restart of the storms writer, as Titan does it: read the file, go
// back to keepScans, and append scan keepScans of src again. rs is left
// holding the result, for writing the tracks file from.
CommitInfo restartStorms(const Dataset &src, const std::string &path,
                         const std::string &dir, int keepScans, Dataset &rs)
{
  StormsFileReader sr;
  rs.clear();
  TDPT_CHECK_MSG(sr.read(path, rs) == 0, sr.errStr());
  rs.truncateToScans(keepScans);
  replay(src, rs, keepScans, keepScans + 1);
  StormsFileWriter sw(dir);
  TDPT_CHECK_MSG(sw.append(rs) == 0, sw.errStr());
  return sw.commitInfo();
}

double secsSince(std::chrono::steady_clock::time_point t0)
{
  return std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
}

} // namespace

void testPairReader(const Options &opts)
{
  Dataset src(1000);
  TrackSet ts;
  buildSynthetic(src, ts);
  std::string dir = testDir(opts, "T8");

  // short retries, so the failing cases are quick
  PairReader::Options popts;
  popts.details = StormsFileReader::Details::kAll;
  popts.maxTries = 3;
  popts.retryWaitSecs = 0.05;
  PairReader pr(popts);

  // storms appended scan by scan; the tracks file written after scan 3
  // only, so it ends 2 scans behind
  Dataset rt(2);
  rt.params() = src.params();
  StormsFileWriter sw(dir);
  TracksFileWriter tw(dir);
  for (int iscan = 0; iscan < src.nScans(); iscan++) {
    replay(src, rt, iscan, iscan + 1);
    TDPT_CHECK_MSG(sw.append(rt) == 0, sw.errStr());
    if (iscan == 3) {
      TDPT_CHECK_MSG(tw.write(ts, rt, sw.commitInfo()) == 0, tw.errStr());
    }
  }
  std::string spath = sw.path();
  std::string tpath = tw.path();

  // tracks behind: the storms are cut to the scans the tracks cover
  {
    Dataset ds(1000);
    TrackSet tsBack;
    TDPT_CHECK_MSG(pr.read(spath, tpath, ds, tsBack) == 0, pr.errStr());
    TDPT_CHECK(ds.nScans() == 4 && pr.nScansInStormsFile() == 6);
    TDPT_CHECK(pr.tracksCommitInfo().nScansCommitted == 4);
    Dataset first4(1000);
    first4.params() = src.params();
    replay(src, first4, 0, 4);
    TDPT_CHECK(compareStorms(first4, ds, true) == 0);
    TDPT_CHECK(compareTracks(ts, tsBack) == 0);
  }

  // consistent: tracks rewritten from all 6 scans
  TDPT_CHECK_MSG(tw.write(ts, rt, sw.commitInfo()) == 0, tw.errStr());
  {
    Dataset ds(1000);
    TrackSet tsBack;
    TDPT_CHECK_MSG(pr.read(spath, tpath, ds, tsBack) == 0, pr.errStr());
    TDPT_CHECK(ds.nScans() == 6 && pr.nScansInStormsFile() == 6);
    TDPT_CHECK(pr.stormsCommitInfo().modifyCode == sw.commitInfo().modifyCode);
    TDPT_CHECK(compareStorms(src, ds, true) == 0);
    TDPT_CHECK(compareTracks(ts, tsBack) == 0);
  }

  // restart in progress, storms truncated: 3 scans now, the tracks
  // were built from 6. Fails after the retries.
  Dataset rs(2);
  CommitInfo restarted = restartStorms(src, spath, dir, 2, rs);
  TDPT_CHECK(restarted.nScansCommitted == 3);
  {
    Dataset ds(1000);
    TrackSet tsBack;
    auto t0 = std::chrono::steady_clock::now();
    TDPT_CHECK(pr.read(spath, tpath, ds, tsBack) == -1);
    TDPT_CHECK_MSG(pr.errStr().find("restart") != std::string::npos, pr.errStr());
    TDPT_CHECK(secsSince(t0) >= 0.09);   // two waits of 0.05 s
  }

  // the restarted writer rewrites the tracks file: consistent again
  {
    TracksFileWriter tw2(dir);
    TDPT_CHECK_MSG(tw2.write(ts, rs, restarted) == 0, tw2.errStr());
    Dataset ds(1000);
    TrackSet tsBack;
    TDPT_CHECK_MSG(pr.read(spath, tpath, ds, tsBack) == 0, pr.errStr());
    TDPT_CHECK(ds.nScans() == 3);
  }

  // restart in progress, storms rewritten: back to 2 scans and scan 2
  // appended again, so the count matches the tracks file but the
  // modify code does not
  restarted = restartStorms(src, spath, dir, 2, rs);
  TDPT_CHECK(restarted.nScansCommitted == 3);
  {
    Dataset ds(1000);
    TrackSet tsBack;
    TDPT_CHECK(pr.read(spath, tpath, ds, tsBack) == -1);
  }

  // the same, with the tracks file rewritten by another process while
  // the reader retries: the read succeeds on a later try
  {
    pid_t pid = fork();
    if (pid == 0) {
      usleep(300000);
      TracksFileWriter twChild(dir);
      _exit(twChild.write(ts, rs, restarted) == 0 ? 0 : 1);
    }
    PairReader::Options patient = popts;
    patient.maxTries = 50;
    patient.retryWaitSecs = 0.1;
    PairReader prPatient(patient);
    Dataset ds(1000);
    TrackSet tsBack;
    auto t0 = std::chrono::steady_clock::now();
    TDPT_CHECK_MSG(prPatient.read(spath, tpath, ds, tsBack) == 0, prPatient.errStr());
    double waited = secsSince(t0);
    int status = -1;
    waitpid(pid, &status, 0);
    TDPT_CHECK(WIFEXITED(status) && WEXITSTATUS(status) == 0);
    TDPT_CHECK(waited > 0.2);
    TDPT_CHECK(ds.nScans() == 3 && prPatient.errStr().empty());
    TDPT_CHECK(prPatient.stormsCommitInfo().modifyCode == restarted.modifyCode);
    if (opts.verbose) {
      printf("    reader waited %.1f s for the tracks file\n", waited);
    }
  }

  // a tracks file with no storms commit state, as TitanFile writes: the
  // pair is not checked, so an out-of-step pair is read
  restartStorms(src, spath, dir, 2, rs);
  {
    Dataset ds(1000);
    TrackSet tsBack;
    TDPT_CHECK(pr.read(spath, tpath, ds, tsBack) == -1);
    EditFile t(tpath);
    putInt64(t.ncid, "storms_n_scans_committed", 0, 0);
    putInt64(t.ncid, "storms_modify_code", 0, 0);
    t.close();
    TDPT_CHECK_MSG(pr.read(spath, tpath, ds, tsBack) == 0, pr.errStr());
    TDPT_CHECK(ds.nScans() == 3);
  }

  // missing files are errors, not retried
  {
    Dataset ds(1000);
    TrackSet tsBack;
    TDPT_CHECK(pr.read(dir + "/no_such.titandp.storms.nc", tpath, ds, tsBack) == -1 &&
               !pr.errStr().empty());
    TDPT_CHECK(pr.read(spath, dir + "/no_such.titandp.tracks.nc", ds, tsBack) == -1 &&
               !pr.errStr().empty());
  }
}

/////////////////////////////////////////////////////////////
// R1. Real data: a file in the TitanData layout written by
// Tstorms2NetCDF from v5 Titan output, read, written as in real time,
// read back; and the derived entry links checked against the v5 byte
// offsets in that file.

namespace {

std::vector<long long> readInt64s(int grp, const std::string &var)
{
  int varid = -1;
  int dimid = -1;
  size_t len = 0;
  ncCheck(nc_inq_varid(grp, var.c_str(), &varid), "finding " + var);
  ncCheck(nc_inq_vardimid(grp, varid, &dimid), "dims of " + var);
  ncCheck(nc_inq_dimlen(grp, dimid, &len), "length of " + var);
  std::vector<long long> vals(len);
  if (len > 0) {
    ncCheck(nc_get_var_longlong(grp, varid, vals.data()), "reading " + var);
  }
  return vals;
}

// tracks/<name>, or <name> at the root (the flat TitanFile layout)
int tracksSubGroup(int ncid, const std::string &name)
{
  int grp = -1;
  if (nc_inq_ncid(ncid, "tracks", &grp) == NC_NOERR &&
      nc_inq_ncid(grp, name.c_str(), &grp) == NC_NOERR) {
    return grp;
  }
  return groupByPath(ncid, name);
}

} // namespace

void testRealData(const Options &opts)
{
  Dataset orig(100000);
  TrackSet origTs;
  StormsFileReader sr;
  TDPT_CHECK_MSG(sr.read(opts.titanNc, orig, readAll()) == 0, sr.errStr());
  TracksFileReader tr;
  TDPT_CHECK_MSG(tr.read(opts.titanNc, origTs) == 0, tr.errStr());
  printf("    %s: %d scans, %ld storms, %ld runs, %d simple and %d complex tracks\n",
         opts.titanNc.c_str(), orig.nScans(), (long) orig.nStorms(),
         (long) orig.sumRuns(), origTs.nSimple(), origTs.nComplex());
  if (orig.nScans() == 0) {
    return;
  }

  std::string dir = testDir(opts, "R1");
  std::string path = writeDay(orig, origTs, dir);
  Dataset back(100000);
  TDPT_CHECK_MSG(sr.read(path, back, readAll()) == 0, sr.errStr());
  TDPT_CHECK(compareStorms(orig, back, true) == 0);
  TrackSet tsBack;
  TDPT_CHECK_MSG(tr.read(tracksPath(dir), tsBack) == 0, tr.errStr());
  TDPT_CHECK(compareTracks(origTs, tsBack) == 0);

  // derived links against the v5 offsets: map each v5 entry offset to
  // its row, then the v5 links must name the same rows
  int inId = -1, outId = -1;
  ncCheck(nc_open(opts.titanNc.c_str(), NC_NOWRITE, &inId), "opening " + opts.titanNc);
  ncCheck(nc_open(tracksPath(dir).c_str(), NC_NOWRITE, &outId), "opening tracks file");
  try {
    int inEntries = tracksSubGroup(inId, "entries");
    int outEntries = groupByPath(outId, "tracks/entries");
    std::vector<long long> v5This = readInt64s(inEntries, "this_entry_offset");
    std::map<long long, long long> rowOf;
    for (size_t i = 0; i < v5This.size(); i++) {
      rowOf[v5This[i]] = (long long) i;
    }
    auto mapped = [&](const std::vector<long long> &v5) {
      std::vector<long long> rows;
      for (long long off : v5) {
        auto it = rowOf.find(off);
        rows.push_back(it == rowOf.end() ? -1 : it->second);
      }
      return rows;
    };
    for (const char *link : {"prev_entry_offset", "next_entry_offset",
                             "next_scan_entry_offset"}) {
      std::vector<long long> derived = readInt64s(outEntries, link);
      derived.resize(v5This.size());
      TDPT_CHECK_MSG(mapped(readInt64s(inEntries, link)) == derived,
                     std::string(link) + " differs from v5");
    }
    std::vector<long long> first =
      readInt64s(groupByPath(outId, "tracks/simple"), "first_entry_offset");
    first.resize(origTs.nSimple());
    std::vector<long long> v5First =
      mapped(readInt64s(tracksSubGroup(inId, "simple"), "first_entry_offset"));
    v5First.resize(origTs.nSimple());
    TDPT_CHECK_MSG(v5First == first, "first_entry_offset differs from v5");
  } catch (...) {
    nc_close(inId);
    nc_close(outId);
    throw;
  }
  nc_close(inId);
  nc_close(outId);
}

/////////////////////////////////////////////////////////////
// T10. DP settings and 2-D extension columns in the storms file
// (storm properties plan §4.2): the settings are stored and read back;
// an append with other settings is refused, unless it rewrites the
// file from its first scan; 2-D columns of the gprops and layers
// tables share their dimension with the settings, in the storms
// group; a file with no settings reads as empty settings.

void testDpSettingsFile(const Options &opts)
{
  Dataset src(1000);
  TrackSet ts;
  buildSynthetic(src, ts);
  std::string dir = testDir(opts, "T10");

  Dataset rt(2);
  rt.params() = src.params();
  StormsFileWriter sw(dir);
  replay(src, rt, 0, 3);
  TDPT_CHECK_MSG(sw.append(rt) == 0, sw.errStr());
  int64_t code3 = sw.commitInfo().modifyCode;

  // the layout: one n_pid_classes, in the storms group
  {
    int ncid = -1;
    ncCheck(nc_open(sw.path().c_str(), NC_NOWRITE, &ncid), "open");
    int storms = groupByPath(ncid, "storms");
    int dimid = -1;
    TDPT_CHECK(nc_inq_dimid(storms, "n_pid_classes", &dimid) == NC_NOERR);
    size_t len = 0;
    nc_inq_dimlen(storms, dimid, &len);
    TDPT_CHECK(len == 4);
    for (const char *path : {"storms/gprops", "storms/layers", "storms/dp_params"}) {
      int grp = groupByPath(ncid, path);
      const char *var = std::string(path) == "storms/dp_params" ?
        "pid_class_code" : "pid_vol_frac";
      int varid = -1, ndims = 0, dims[2] = {-1, -1};
      TDPT_CHECK_MSG(nc_inq_varid(grp, var, &varid) == NC_NOERR, path);
      nc_inq_varndims(grp, varid, &ndims);
      nc_inq_vardimid(grp, varid, dims);
      TDPT_CHECK_MSG(dims[ndims - 1] == dimid, path);
    }
    // the DP props are compiled columns, with the prefix
    int gprops = groupByPath(ncid, "storms/gprops");
    int varid = -1;
    TDPT_CHECK(nc_inq_varid(gprops, "dp_ltg_count", &varid) == NC_NOERR &&
               nc_inq_varid(gprops, "dp_zdr_col_n", &varid) == NC_NOERR);
    nc_close(ncid);
  }

  // other settings: refused, and nothing written
  Dataset changed(2);
  StormsFileReader sr;
  TDPT_CHECK_MSG(sr.read(sw.path(), changed) == 0, sr.errStr());
  TDPT_CHECK(changed.dpParams() == src.dpParams());
  replay(src, changed, 3, 4);
  changed.dpParams().setDouble("divergence_level_temp", -12.0, "C",
                               "divergence level temperature");
  StormsFileWriter sw2(dir);
  TDPT_CHECK(sw2.append(changed) == -1 && !sw2.lastFailureWasLock() &&
             sw2.lastFailureWasSettings());
  TDPT_CHECK_MSG(sw2.errStr().find("divergence_level_temp: values differ") !=
                 std::string::npos, sw2.errStr());
  CommitInfo ci;
  std::string err;
  TDPT_CHECK_MSG(readCommitInfo(sw.path(), ci, err) == 0, err);
  TDPT_CHECK(ci.nScansCommitted == 3 && ci.modifyCode == code3 &&
             changed.nScansCommitted() == 3 && changed.hasDetails(3));

  // the settings put back: the append goes ahead
  changed.dpParams() = src.dpParams();
  TDPT_CHECK_MSG(sw2.append(changed) == 0, sw2.errStr());
  TDPT_CHECK(!sw2.lastFailureWasSettings());
  TDPT_CHECK(sw2.commitInfo().nScansCommitted == 4);

  // a rerun of the day from its first scan with other settings makes
  // the file again, and the modify code carries on
  Dataset rerun(1000);
  rerun.params() = src.params();
  replay(src, rerun, 0, 2);
  rerun.dpParams().setInts("pid_class_code", "n_pid_classes", {3, 4, 6, 10});
  rerun.dpParams().setDouble("divergence_level_temp", -12.0, "C",
                             "divergence level temperature");
  StormsFileWriter sw3(dir);
  TDPT_CHECK_MSG(sw3.append(rerun) == 0, sw3.errStr());
  TDPT_CHECK(sw3.commitInfo().nScansCommitted == 2 &&
             sw3.commitInfo().modifyCode == code3 + 2);
  Dataset back(1000);
  TDPT_CHECK_MSG(sr.read(sw.path(), back, readAll()) == 0, sr.errStr());
  TDPT_CHECK(compareStorms(rerun, back, true) == 0);
  TDPT_CHECK(back.dpParams().find("divergence_level_temp")->doubles[0] == -12.0);

  // no settings: no group, and empty settings on read
  std::string dir2 = testDir(opts, "T10b");
  Dataset plain(1000);
  replay(src, plain, 0, 2);
  plain.dpParams().clear();
  StormsFileWriter sw4(dir2);
  TDPT_CHECK_MSG(sw4.append(plain) == 0, sw4.errStr());
  Dataset plainBack(1000);
  plainBack.dpParams().setInt("left_over", 1);
  TDPT_CHECK_MSG(sr.read(sw4.path(), plainBack, readAll()) == 0, sr.errStr());
  TDPT_CHECK(plainBack.dpParams().empty());
  {
    int ncid = -1;
    ncCheck(nc_open(sw4.path().c_str(), NC_NOWRITE, &ncid), "open");
    int storms = groupByPath(ncid, "storms");
    int grp = -1;
    TDPT_CHECK(nc_inq_ncid(storms, "dp_params", &grp) != NC_NOERR);
    nc_close(ncid);
  }
}

} // namespace tdtest
