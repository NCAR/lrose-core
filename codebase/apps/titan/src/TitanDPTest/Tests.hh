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
// Tests.hh
//
// The TitanDPTest tests (implementation plan, M3). Each records its
// failures through TDPT_CHECK (TestSupport.hh) and may also throw,
// which Main counts as a failure.
//
// Mike Dixon, EOL, NCAR, Boulder, CO, USA
// Dec 2026
//
////////////////////////////////////////////////////////////////

#ifndef TITANDPTEST_TESTS_HH
#define TITANDPTEST_TESTS_HH

#include "TestSupport.hh"

namespace tdtest {

void testModel(const Options &opts);            // T0
void testRoundTrip(const Options &opts);        // T1
void testTolerantReader(const Options &opts);   // T2
void testFieldCoverage(const Options &opts);    // T3
void testInterruptedWrite(const Options &opts); // T4
void testNonCompact(const Options &opts);       // T5
void testLocking(const Options &opts);          // T6
void testIncludes(const Options &opts);         // T7
void testPairReader(const Options &opts);       // T8
void testExtAndDpParams(const Options &opts);   // T9
void testDpSettingsFile(const Options &opts);   // T10
void testRealData(const Options &opts);         // R1

// -synthetic: the M5 measurements (Measure.cc), not a test

struct MeasureOptions {
  int nScans = 288;
  int nStorms = 200;
  int intervalSecs = 300;
  int lifetimeSecs = 2400;   // mean simple-track lifetime
  double runsFrac = 1.0;     // fraction of each template storm's runs kept
  int tracksEvery = 0;       // rewrite tracks every n scans; 0: nScans/24
};

int runMeasure(const Options &opts, const MeasureOptions &m);

// -tile: a large day made of copies of a real one, for measuring
// tracking (Tile.cc, plan M9), not a test

struct TileOptions {
  std::string stormsPath;    // a TitanDP storms file
  int ntx = 1;               // copies across
  int nty = 1;               // copies down
};

int runTile(const Options &opts, const TileOptions &t);

} // namespace tdtest

#endif
