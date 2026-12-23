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
/////////////////////////////////////////////////////////////
// PrintTitanDP.hh
//
// Mike Dixon, EOL, NCAR, P.O.Box 3000, Boulder, CO, 80307-3000, USA
//
// Dec 2026
//
/////////////////////////////////////////////////////////////
//
// PrintTitanDP prints TitanDP storms and tracks files as text
// (implementation plan M4).
//
// Two output formats:
//  - fields (default): generated from the TitanDP field tables, so
//    it follows the data model without per-field code
//  - v5: the output of PrintTitanFiles for a TitanFile NetCDF file,
//    for parity checks against Titan v5 (V5Printer)
//
// The storms are read without their detail rows. Details are loaded
// one scan at a time as they are printed, so a large day is never
// held in memory at once.
//
/////////////////////////////////////////////////////////////

#ifndef PrintTitanDP_HH
#define PrintTitanDP_HH

#include <cstdio>
#include <string>
#include <titan/dp/Dataset.hh>
#include <titan/dp/TrackSet.hh>
#include <titan/dp/CommitInfo.hh>
#include "Args.hh"
#include "Params.hh"
using namespace std;

class PrintTitanDP {
  
public:

  // constructor

  PrintTitanDP(int argc, char **argv);

  // destructor
  
  ~PrintTitanDP();

  // run 

  int Run();

  // data members

  bool OK;

  // Load the detail rows of scan iscan, if not already held.
  // Returns 0 on success, -1 on error.

  int loadDetails(int iscan);

  // true if scan iscan is in the selected range

  bool scanSelected(int iscan) const {
    return iscan >= _startScan && iscan <= _endScan;
  }

protected:
  
private:

  string _progName;
  char *_paramsPath;
  Args _args;
  Params _params;

  string _stormsPath;
  string _tracksPath;

  // The day's storms and tracks. The detail window is the minimum:
  // printing needs the details of one scan at a time.
  
  titan_dp::Dataset _ds;
  titan_dp::TrackSet _ts;
  bool _haveTracks;
  titan_dp::CommitInfo _stormsCommit;
  titan_dp::CommitInfo _tracksCommit;

  // selected scan range, resolved against the file

  int _startScan;
  int _endScan;

  int _setPaths();
  int _read();

  // fields format

  void _printStormsFields(FILE *out);
  void _printScanFields(FILE *out, int iscan);
  void _printStormFields(FILE *out, int64_t stormIndex, bool details);
  void _printLayersExt(FILE *out, int64_t stormIndex, const titan_dp::Grid &grid);
  void _printTracksFields(FILE *out);
  void _printComplexFields(FILE *out, int complexNum);
  void _printSimpleFields(FILE *out, int simpleNum);

  // summaries, fields format (V5Printer has its own)

  void _printScanSummary(FILE *out);
  void _printTrackSummary(FILE *out);

};

#endif
