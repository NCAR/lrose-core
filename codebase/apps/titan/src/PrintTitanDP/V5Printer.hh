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
// V5Printer.hh
//
// Mike Dixon, EOL, NCAR, P.O.Box 3000, Boulder, CO, 80307-3000, USA
//
// Dec 2026
//
/////////////////////////////////////////////////////////////
//
// The v5 output format of PrintTitanDP: the same text that
// PrintTitanFiles prints for a TitanFile NetCDF file, so TitanDP
// output can be diffed against Titan v5 output (plan M4, M6, M8).
//
// Each TitanDP row is converted to the matching TitanData class, and
// printed with that class's own print() method, in the order that
// PrintTitanFiles::_printStormsNc() and _printTracksNc() use. The
// labels and number formats then match by construction, and only the
// conversion here needs checking.
//
// Expected differences from PrintTitanFiles (values TitanDP does not
// hold, or derives differently) are listed in the implementation plan,
// M4. In short: file offsets are TitanDP's derived row indexes, the
// storm header file_time and the track verification block are not
// held, and simple tracks print at most 8 parents and children.
// Counts that TitanData's print() functions use to index fixed arrays
// are clamped to the array sizes, so a bad file cannot crash it.
//
// The conversion itself is TitanDPToV5, in libs/titan, which
// TitanServer also uses to serve TitanDP files; this class prints.
// Kept for the parity tests (plan M10).
//
/////////////////////////////////////////////////////////////

#ifndef V5Printer_HH
#define V5Printer_HH

#include <cstdio>
#include <vector>
#include <titan/TitanData.hh>
#include <titan/TitanDPToV5.hh>
#include <titan/dp/Dataset.hh>
#include <titan/dp/TrackSet.hh>
#include "Params.hh"

class PrintTitanDP;

class V5Printer {

public:

  // The printer reads from ds and ts, and asks app to load scan
  // details as needed (they are not all held in memory).

  V5Printer(PrintTitanDP &app, const Params &params,
            const titan_dp::Dataset &ds, const titan_dp::TrackSet &ts);

  // As PrintTitanFiles prints the storms and the tracks of a NetCDF
  // file. Return 0 on success, -1 on error.

  int printStorms(FILE *out);
  int printTracks(FILE *out);

private:

  PrintTitanDP &_app;
  const Params &_params;
  const titan_dp::Dataset &_ds;
  const titan_dp::TrackSet &_ts;

  // conversion of TitanDP rows to TitanData (libs/titan)

  TitanDPToV5 _conv;
  const TitanData::StormParams &_stormParams;

  // printing

  int _printStorm(FILE *out, int64_t stormIndex);
  int _printTracksFull(FILE *out);
  int _printTracksSummary(FILE *out);
  void _printTrackArrays(FILE *out, const TitanData::TrackHeader &header);

  std::vector<int> _simplesForComplex(int complexNum) const;

  static TitanData::StormParams _convert(const titan_dp::StormParams &in);
  static TitanData::TrackingParams _convert(const titan_dp::TrackingParams &in);
  static TitanData::TrackFcastProps _convert(const titan_dp::FcastProps &in);
  static TitanData::TrackContingency _convert(const titan_dp::Contingency &in);
  static Mdvx::coord_t _convert(const titan_dp::Grid &in);

};

#endif
