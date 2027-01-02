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
///////////////////////////////////////////////////////////////
// SpdbTestLocal.cc
//
// Tests of the SPDB library with local (file) I/O, no server:
//   * put, get, erase; bad put times rejected
//   * getLatest with a data type searches back more than 1 day
//   * add-unique puts of several chunks at one time
//   * concurrent readers and writers in one process (threads)
//   * locking: first put into a new dir, reads from read-only
//     dirs, reads from a missing dir
//   * DsSpdbMsg: compression header and chunk bounds checks,
//     clearData() resets per-message fields
//   * an unreadable chunk is skipped, not a failed get
//   * time lists across day boundaries; empty ranges
//
// Usage: SpdbTestLocal work_dir
//   work_dir is emptied and used for the test data bases.
//
// Exit status 0 if all tests pass.
///////////////////////////////////////////////////////////////

#include <Spdb/Spdb.hh>
#include <Spdb/DsSpdbMsg.hh>
#include <toolsa/compress.h>
#include <toolsa/MemBuf.hh>
#include <thread>
#include <vector>
#include <string>
#include <cstring>
#include <cstdio>
#include <cstdlib>
#include <iostream>
#include <sys/stat.h>
#include <unistd.h>
#include <fcntl.h>
using namespace std;

static int fails = 0;
#define CHECK(c) do { if (!(c)) { cerr << "FAIL line " << __LINE__ \
  << ": " #c << endl; fails++; } } while(0)

static const time_t t0 = 1798761600; // 2027-01-01 00:00 UTC

static void section(const char *name) { cerr << "---- " << name << endl; }

static void testPutGet(const string &dir)
{
  section("put and get");
  Spdb s; s.setPutMode(Spdb::putModeAdd);
  for (int i = 0; i < 10; i++) {
    char buf[32]; snprintf(buf, sizeof(buf), "chunk%d", i);
    s.addPutChunk(i % 3 + 1, t0 + i * 600, t0 + i * 600 + 300,
                  strlen(buf) + 1, buf, 0, "tag1");
  }
  CHECK(s.put(dir, 99999, "test") == 0);
  Spdb g;
  CHECK(g.getInterval(dir, t0, t0 + 86400) == 0);
  CHECK(g.getNChunks() == 10);
  if (g.getNChunks() == 10) {
    CHECK(strcmp((char *) g.getChunks()[3].data, "chunk3") == 0);
    CHECK(g.getChunks()[3].tag == "tag1");
  }
}

static void testBadTimes(const string &dir)
{
  section("bad put times rejected");
  Spdb s; s.addPutChunk(1, 0, 10, 4, "abc");
  CHECK(s.put(dir, 99999, "test") != 0);
  Spdb s2; s2.addPutChunk(1, -100, 10, 4, "abc");
  CHECK(s2.put(dir, 99999, "test") != 0);
  Spdb s3; s3.addPutChunk(1, t0, -5, 4, "abc");
  CHECK(s3.put(dir, 99999, "test") != 0);
}

static void testLatestLookBack(const string &dir)
{
  section("getLatest with a data type looks back more than 1 day");
  Spdb s; s.setPutMode(Spdb::putModeAdd);
  s.addPutChunk(7, t0 - 3 * 86400, t0 - 3 * 86400 + 60, 4, "old");
  CHECK(s.put(dir, 99999, "test") == 0);
  Spdb g;
  CHECK(g.getLatest(dir, 0, 7) == 0);
  CHECK(g.getNChunks() == 1);
  if (g.getNChunks() == 1) {
    CHECK(g.getChunks()[0].valid_time == t0 - 3 * 86400);
  }
}

static void testAddUnique(const string &dir)
{
  section("add-unique put of several chunks at one time");
  Spdb s; s.setPutMode(Spdb::putModeAddUnique);
  s.addPutChunk(0, t0 + 60, t0 + 60, 5, "ltg1");
  s.addPutChunk(0, t0 + 60, t0 + 60, 5, "ltg2");
  s.addPutChunk(0, t0 + 60, t0 + 60, 5, "ltg1"); // identical to the first
  s.addPutChunk(0, t0 + 120, t0 + 120, 5, "ltg3");
  CHECK(s.put(dir, 5555, "lightning") == 0);
  Spdb s2; s2.setPutMode(Spdb::putModeAddUnique);
  s2.addPutChunk(0, t0 + 120, t0 + 120, 5, "ltg3"); // already stored
  s2.addPutChunk(0, t0 + 180, t0 + 180, 5, "ltg4");
  CHECK(s2.put(dir, 5555, "lightning") == 0);
  Spdb g;
  CHECK(g.getInterval(dir, t0, t0 + 3600) == 0);
  CHECK(g.getNChunks() == 4);
}

static void testThreads(const string &dir)
{
  section("concurrent writers and readers in one process");
  vector<thread> th;
  for (int k = 0; k < 8; k++) {
    th.emplace_back([&dir, k]() {
      for (int j = 0; j < 20; j++) {
        if (k % 2 == 0) {
          Spdb s; s.setPutMode(Spdb::putModeAdd);
          s.addPutChunk(100 + k, t0 + 7200 + k * 10 + j, t0 + 8000, 5, "thrd");
          if (s.put(dir, 99999, "test")) { cerr << s.getErrStr(); fails++; }
        } else {
          Spdb g;
          if (g.getInterval(dir, t0, t0 + 86400)) {
            cerr << g.getErrStr(); fails++;
          }
        }
      }
    });
  }
  for (auto &t : th) t.join();
  Spdb g;
  CHECK(g.getInterval(dir, t0 + 7000, t0 + 9000) == 0);
  int n = 0;
  for (auto &c : g.getChunks()) if (c.data_type >= 100) n++;
  CHECK(n == 80);
}

static void testErase(const string &dir)
{
  section("erase");
  Spdb s;
  CHECK(s.erase(dir, t0, 1) == 0);
  Spdb g;
  CHECK(g.getExact(dir, t0, 1) == 0);
  CHECK(g.getNChunks() == 0);
}

static void testLocking(const string &work)
{
  section("locking: new dir, read-only dir, missing dir");
  string dir = work + "/lock/a/b";
  {
    Spdb s; s.addPutChunk(1, t0, t0, 4, "abc");
    CHECK(s.put(dir, 99999, "t") == 0);
    struct stat st;
    CHECK(stat((dir + "/_lock").c_str(), &st) == 0);
  }
  if (geteuid() != 0) { // root ignores permissions
    chmod(dir.c_str(), 0555);
    chmod((dir + "/_lock").c_str(), 0444);
    {
      Spdb g; CHECK(g.getExact(dir, t0) == 0); CHECK(g.getNChunks() == 1);
    }
    chmod(dir.c_str(), 0755);
    unlink((dir + "/_lock").c_str());
    chmod(dir.c_str(), 0555);
    {
      Spdb g; CHECK(g.getExact(dir, t0) == 0); CHECK(g.getNChunks() == 1);
    }
    chmod(dir.c_str(), 0755);
  }
  {
    Spdb g; CHECK(g.getExact(work + "/lock/none", t0) == 0);
    CHECK(g.getNChunks() == 0);
  }
}

static void testMsgChecks()
{
  section("DsSpdbMsg compression header and chunk bounds checks");
  {
    char buf[64]; memset(buf, 0, sizeof(buf));
    compress_buf_hdr_t hdr; memset(&hdr, 0, sizeof(hdr));
    hdr.magic_cookie = GZIP_COMPRESSED; hdr.nbytes_uncompressed = 1000;
    hdr.nbytes_compressed = 100000;
    hdr.nbytes_coded = 100000 - sizeof(hdr);
    compress_buf_hdr_to_BE(&hdr); memcpy(buf, &hdr, sizeof(hdr));
    string err;
    CHECK(DsSpdbMsg::checkCompressedBuf(buf, sizeof(buf), err) != 0);
    char data[1000]; memset(data, 'x', sizeof(data));
    ui64 nc;
    void *c = ta_compress(TA_COMPRESSION_GZIP, data, sizeof(data), &nc);
    err.clear();
    CHECK(DsSpdbMsg::checkCompressedBuf(c, nc, err) == 0);
    CHECK(DsSpdbMsg::checkCompressedBuf(c, nc - 1, err) != 0);
    ta_compress_free(c);
  }
  {
    MemBuf refs, auxs, data;
    Spdb::chunk_ref_t r; memset(&r, 0, sizeof(r));
    Spdb::aux_ref_t a; memset(&a, 0, sizeof(a));
    r.valid_time = t0; r.expire_time = t0; r.offset = 0; r.len = 8;
    refs.add(&r, sizeof(r)); auxs.add(&a, sizeof(a));
    data.add("12345678", 8);
    DsSpdbMsg m;
    m.assemblePut("app", "spdbp:://localhost::x", 1, "l",
                  DsSpdbMsg::DS_SPDB_PUT_MODE_ADD,
                  Spdb::LEAD_TIME_NOT_APPLICABLE, 1, refs, auxs, data,
                  false, Spdb::COMPRESSION_GZIP);
    DsSpdbMsg m2;
    CHECK(m2.disassemble(m.assembledMsg(), m.lengthAssembled()) == 0);
    CHECK(m2.getNChunks() == 1 && m2.getChunkDataLen() == 8);
    // chunk extends past the data: must be rejected
    MemBuf refs2; r.offset = 4; refs2.add(&r, sizeof(r));
    DsSpdbMsg m3;
    m3.assemblePut("app", "spdbp:://localhost::x", 1, "l",
                   DsSpdbMsg::DS_SPDB_PUT_MODE_ADD,
                   Spdb::LEAD_TIME_NOT_APPLICABLE, 1, refs2, auxs, data,
                   false, Spdb::COMPRESSION_NONE);
    DsSpdbMsg m4;
    cerr << "  (an ERROR message from checkChunkBounds is expected)" << endl;
    CHECK(m4.disassemble(m3.assembledMsg(), m3.lengthAssembled()) != 0);
  }
}

static void testSkipBadChunk(const string &dir)
{
  section("unreadable chunk is skipped, not a failed get");
  Spdb s; s.setPutMode(Spdb::putModeAdd);
  for (int i = 0; i < 5; i++) {
    char buf[64]; memset(buf, 'a' + i, sizeof(buf)); buf[63] = 0;
    s.addPutChunk(1, t0 + i * 60, t0 + i * 60, sizeof(buf), buf);
  }
  CHECK(s.put(dir, 99999, "test") == 0);
  // cut the data file so the last chunk runs past its end
  string dataPath = dir + "/20270101.data";
  struct stat st;
  CHECK(stat(dataPath.c_str(), &st) == 0);
  CHECK(truncate(dataPath.c_str(), st.st_size - 10) == 0);
  Spdb g;
  cerr << "  (a WARNING about an unreadable chunk is expected)" << endl;
  CHECK(g.getInterval(dir, t0, t0 + 3600) == 0);
  CHECK(g.getNChunks() == 4);
}

static void testTimeList(const string &dir)
{
  section("time list across a day boundary, empty range");
  Spdb s; s.setPutMode(Spdb::putModeAdd);
  // 23:59:30, 23:59:50 on day 1; 00:00:10, 00:01:00 on day 2
  s.addPutChunk(1, t0 - 30, t0 - 30, 4, "abc");
  s.addPutChunk(1, t0 - 10, t0 - 10, 4, "abc");
  s.addPutChunk(1, t0 + 10, t0 + 10, 4, "abc");
  s.addPutChunk(1, t0 + 60, t0 + 60, 4, "abc");
  CHECK(s.put(dir, 99999, "test") == 0);
  Spdb g;
  CHECK(g.compileTimeList(dir, t0 - 3600, t0 + 3600, 1) == 0);
  CHECK(g.getTimeList().size() == 4);
  // 30 s minimum interval, measured across midnight:
  // keeps -30, skips -10 (20 s), keeps +10 (40 s), keeps +60
  Spdb g2;
  CHECK(g2.compileTimeList(dir, t0 - 3600, t0 + 3600, 30) == 0);
  CHECK(g2.getTimeList().size() == 3);
  if (g2.getTimeList().size() == 3) {
    CHECK(g2.getTimeList()[1] == t0 + 10);
  }
  // range with no day files: empty list, not an error
  Spdb g3;
  CHECK(g3.compileTimeList(dir, t0 + 30 * 86400, t0 + 31 * 86400) == 0);
  CHECK(g3.getTimeList().size() == 0);
}

static void testMsgClearData()
{
  section("DsSpdbMsg::clearData resets per-message fields");
  DsSpdbMsg m;
  m.assembleGetInterval("spdbp:://localhost::x", t0, t0 + 60, 5, 6,
                        1, 1, 0, false, 0, Spdb::COMPRESSION_NONE);
  CHECK(m.getInfo().data_type == 5);
  m.clearData();
  CHECK(m.getInfo().data_type == 0);
  CHECK(m.getInfo().data_type2 == 0);
  CHECK(m.getInfo().get_refs_only == 0);
  CHECK(m.getUrlStr().size() == 0);
}

int main(int argc, char **argv)
{
  if (argc != 2) {
    cerr << "Usage: " << argv[0] << " work_dir" << endl;
    return 2;
  }
  string work = argv[1];
  string cmd = "rm -rf '" + work + "' && mkdir -p '" + work + "'";
  if (system(cmd.c_str())) {
    cerr << "Cannot create work dir: " << work << endl;
    return 2;
  }

  testPutGet(work + "/db");
  testBadTimes(work + "/db");
  testLatestLookBack(work + "/db");
  testThreads(work + "/db");
  testErase(work + "/db");
  testAddUnique(work + "/unique");
  testLocking(work);
  testMsgChecks();
  testMsgClearData();
  testSkipBadChunk(work + "/badchunk");
  testTimeList(work + "/timelist");

  cerr << (fails ? "FAILURES: " : "ALL OK ") << fails << endl;
  return fails != 0;
}
