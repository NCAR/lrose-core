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
//////////////////////////////////////////////////////////////////////////
// NcStormsOutput.hh
//
// Writes the TitanDP NetCDF storms file (YYYYMMDD.storms.nc), alongside
// the v5 storm file, during the transition (M6 in
// docs/titan/TitanDP_implementation_plan.md).
//
// EOL, NCAR, Boulder CO
//
// Dec 2026
//
// Mike Dixon
//
//////////////////////////////////////////////////////////////////////////
//
// Identification still writes the v5 storm file, which tracking reads.
// As each storm and scan is written there, this class converts the v5
// records into titan_dp rows, adds the scan to a titan_dp::Dataset, and
// appends it to the day's NetCDF storms file in storm_data_dir.
// When tracking moves to the Dataset (M7), the v5 writes go and Props
// fills the rows directly.
//
// Days and restarts: the NetCDF files are per UTC day. When the first
// scan of a day arrives, the day's existing file is read, and only its
// scans earlier than the new scan are kept; the rest are overwritten
// as new scans are appended. The same rule covers a new file, a
// realtime restart, the restart overlap period and an archive rerun.
// If an existing file cannot be read, NetCDF output is off for that
// day, so the file is never overwritten blindly.
//
// Failures here never stop the v5 output. A failed append (for
// example a file held locked by a reader) leaves the scan uncommitted
// in the Dataset, and the next append writes it.
//
//////////////////////////////////////////////////////////////////////////

#ifndef NcStormsOutput_HH
#define NcStormsOutput_HH

#include "Worker.hh"
#include <titan/TitanStormFile.hh>
#include <titan/dp/Dataset.hh>
#include <titan/dp/StormsFile.hh>
#include <Mdv/Mdvx.hh>
#include <vector>
using namespace std;

class NcStormsOutput : public Worker {

public:

  NcStormsOutput(const string &prog_name, const Params &params);
  virtual ~NcStormsOutput();

  // Start a scan: drop any storms left from a scan that failed.

  void beginScan();

  // Add a storm just written to the v5 storm file, with its layers,
  // histogram and runs, which sfile still holds.

  void addStorm(const TitanStormFile &sfile, int stormNum);

  // Add the scan just written to the v5 storm file, with the storms
  // added since beginScan(), and append it to the NetCDF file.
  // coord is the input grid. Returns 0 on success, -1 on failure.

  int commitScan(const TitanStormFile &sfile, const Mdvx::coord_t &coord);

private:

  // a storm waiting for its scan to be committed

  struct PendingStorm {
    titan_dp::GpropsRow gprops;
    vector<titan_dp::LayerRow> layers;
    vector<titan_dp::HistRow> hist;
    vector<titan_dp::RunRow> runs;
    vector<titan_dp::RunRow> projRuns;
  };

  vector<PendingStorm> _pending;
  titan_dp::Dataset _dataset;
  titan_dp::StormsFileWriter _writer;
  long long _day;       // UTC day of _dataset, -1 if none
  bool _dayDisabled;    // existing file unreadable: no output this day

  int _startDay(time_t scanTime);
  int _append();

  // v5 to titan_dp conversions

  static titan_dp::StormParams _convert(const storm_file_params_t &in);
  static titan_dp::Grid _convert(const Mdvx::coord_t &in);
  static titan_dp::GpropsRow _convert(const storm_file_global_props_t &in,
                                      int gpropsUnionType);
  static titan_dp::LayerRow _convert(const storm_file_layer_props_t &in);
  static titan_dp::HistRow _convert(const storm_file_dbz_hist_t &in);
  static titan_dp::RunRow _convert(const storm_file_run_t &in);

};

#endif
