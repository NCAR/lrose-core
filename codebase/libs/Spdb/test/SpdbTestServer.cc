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
// SpdbTestServer.cc
//
// Tests of DsSpdbServer, run by run_server_tests.sh, which
// starts three servers on localhost with DATA_DIR set:
//   port1: plain server
//   port2: secure server (-secure)
//   port3: no_threads server forwarding puts to port1, dir fwd/db
//
// Tests:
//   * put and get through the server with compressed transfer:
//     interval, refs-only, first-after, time list, latest, times
//   * absolute and '..' param specs rejected with an error reply
//   * secure server refuses an absolute dir on a get
//   * no_threads forwarding server forwards and stays up
//
// Usage: SpdbTestServer port1 port2 port3 abs_dir
//   abs_dir: an absolute path to an SPDB dir outside DATA_DIR
//
// Exit status 0 if all tests pass.
///////////////////////////////////////////////////////////////

#include <Spdb/DsSpdb.hh>
#include <iostream>
#include <string>
#include <cstring>
#include <cstdio>
#include <ctime>
#include <unistd.h>
using namespace std;

static int fails = 0;
#define CHECK(c) do { if (!(c)) { cerr << "FAIL line " << __LINE__ \
  << ": " #c << endl; fails++; } } while(0)

static const time_t t0 = 1798761600; // 2027-01-01 00:00 UTC

static void section(const char *name) { cerr << "---- " << name << endl; }

int main(int argc, char **argv)
{

  if (argc != 5) {
    cerr << "Usage: " << argv[0] << " port1 port2 port3 abs_dir" << endl;
    return 2;
  }
  string port1 = argv[1], port2 = argv[2], port3 = argv[3];
  string absDir = argv[4];
  string url1 = "spdbp:://localhost:" + port1 + ":";
  string url2 = "spdbp:://localhost:" + port2 + ":";
  string url3 = "spdbp:://localhost:" + port3 + ":";
  string db = url1 + "rel/db";

  // absolute dir for the plain-server check

  {
    Spdb s; s.addPutChunk(1, t0, t0, 4, "abs");
    CHECK(s.put(absDir, 1, "abs") == 0);
  }

  section("put and get through the server");
  {
    DsSpdb s; s.setPutMode(Spdb::putModeAdd);
    s.setDataCompressForTransfer(Spdb::COMPRESSION_GZIP);
    for (int i = 0; i < 50; i++) {
      char b[64]; snprintf(b, sizeof(b), "server chunk %d", i);
      s.addPutChunk(i % 4, t0 + i * 60, t0 + i * 60, strlen(b) + 1, b,
                    0, "srvtag");
    }
    CHECK(s.put(db, 7777, "srvtest") == 0);
    DsSpdb g; g.setDataCompressForTransfer(Spdb::COMPRESSION_GZIP);
    CHECK(g.getInterval(db, t0, t0 + 86400) == 0);
    CHECK(g.getNChunks() == 50);
    if (g.getNChunks() == 50) {
      CHECK(strcmp((char *) g.getChunks()[7].data, "server chunk 7") == 0);
      CHECK(g.getChunks()[7].tag == "srvtag");
    }
    DsSpdb r;
    CHECK(r.getInterval(db, t0, t0 + 86400, 0, 0, true) == 0);
    CHECK(r.getNChunks() == 50);
    DsSpdb fa;
    CHECK(fa.getFirstAfter(db, t0 + 1, 3600, 2) == 0);
    CHECK(fa.getNChunks() == 1);
    DsSpdb tl;
    CHECK(tl.compileTimeList(db, t0, t0 + 86400) == 0);
    CHECK(tl.getTimeList().size() == 50);
    DsSpdb gl;
    CHECK(gl.getLatest(db, 0, 3) == 0);
    CHECK(gl.getNChunks() == 1);
    // remote TIMES carries the product id and label
    DsSpdb gt;
    time_t first, last, lastValid;
    CHECK(gt.getTimes(db, first, last, lastValid) == 0);
    CHECK(gt.getProdId() == 7777);
    CHECK(gt.getProdLabel() == "srvtest");
    CHECK(first == t0 && last == t0 + 49 * 60);
  }

  section("unsafe param specs rejected with an error reply");
  {
    time_t start = time(NULL);
    DsSpdb g;
    CHECK(g.getInterval("spdbp::/etc/passwd//localhost:" + port1 + ":rel/db",
                        t0, t0 + 86400) != 0);
    CHECK(time(NULL) - start < 5);
    CHECK(g.getErrStr().find("plain name") != string::npos);
    DsSpdb p; p.addPutChunk(1, t0, t0, 4, "abc");
    CHECK(p.put("spdbp::../../x//localhost:" + port1 + ":rel/db",
                1, "x") != 0);
  }

  section("secure server");
  {
    DsSpdb g;
    CHECK(g.getInterval(url2 + absDir, t0, t0 + 86400) != 0);
    CHECK(g.getErrStr().find("secure") != string::npos);
    DsSpdb g2;
    CHECK(g2.getInterval(url2 + "rel/db", t0, t0 + 86400) == 0);
    CHECK(g2.getNChunks() == 50);
    DsSpdb g3;
    CHECK(g3.getInterval(url1 + absDir, t0, t0 + 86400) == 0);
    CHECK(g3.getNChunks() == 1);
  }

  section("no_threads forwarding server");
  {
    for (int i = 0; i < 3; i++) {
      DsSpdb s; s.setPutMode(Spdb::putModeAdd);
      s.addPutChunk(1, t0 + i, t0 + i, 4, "fwd");
      CHECK(s.put(url3 + "in/db", 1, "f") == 0);
    }
    sleep(2);
    DsSpdb g;
    CHECK(g.getInterval(url1 + "fwd/db", t0, t0 + 100) == 0);
    CHECK(g.getNChunks() == 3);
  }

  cerr << (fails ? "FAILURES: " : "ALL OK ") << fails << endl;
  return fails != 0;

}
