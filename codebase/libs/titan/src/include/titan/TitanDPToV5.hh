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
// TitanDPToV5.hh
//
// Mike Dixon, EOL, NCAR, P.O.Box 3000, Boulder, CO, 80307-3000, USA
//
// Dec 2026
//
/////////////////////////////////////////////////////////////
//
// Converts TitanDP rows (titan_dp::Dataset, titan_dp::TrackSet) to
// the TitanData classes of the v5 layout. TitanData converts on to
// the legacy C structs (convertToLegacy()).
//
// Users: PrintTitanDP -v5, which prints the result for the parity
// tests, and TitanServer, which serves TitanDP files to the DsTitan
// clients (Rview, TimeHist ...). The parity print diff therefore
// also checks what the server serves.
// See docs/titan/TitanDP_v5_server_design.md.
//
// This is v5-side code: it uses both v5 and TitanDP headers. TitanDP
// code itself must not include v5 headers (check_includes.sh).
//
// The converter keeps references to the dataset and track set, which
// must outlive it. Details (layers, histograms, runs) are converted
// only for scans whose details are loaded in the dataset.
//
// Values TitanDP does not hold are set as the v5 code would leave
// them unset (zero, or -1 for offsets); the list is in the
// implementation plan, M4. File offsets are TitanDP's row indexes.
// Lists longer than the v5 fixed arrays (more than 8 parents or
// children, more than 10 forecast weights) are cut to the array size.
//
/////////////////////////////////////////////////////////////

#ifndef TitanDPToV5_HH
#define TitanDPToV5_HH

#include <cstdint>
#include <vector>
#include <titan/dp/Dataset.hh>
#include <titan/dp/Span.hh>
#include <titan/dp/TrackSet.hh>
#include <titan/TitanData.hh>

class TitanDPToV5 {

public:

  TitanDPToV5(const titan_dp::Dataset &ds, const titan_dp::TrackSet &ts);

  // storms

  const TitanData::StormParams &stormParams() const { return _stormParams; }
  TitanData::StormHeader stormHeader() const;
  TitanData::ScanHeader scanHeader(int iscan) const;
  TitanData::StormGprops gprops(int64_t stormIndex) const;
  std::vector<TitanData::StormLprops> lprops(int64_t stormIndex) const;
  std::vector<TitanData::StormDbzHist> hist(int64_t stormIndex) const;
  static std::vector<TitanData::StormRun>
    runs(titan_dp::Span<const titan_dp::RunRow> runs);

  // tracks

  TitanData::TrackHeader trackHeader() const;
  TitanData::SimpleTrackParams simple(int simpleNum) const;
  TitanData::ComplexTrackParams complex(int complexNum) const;
  TitanData::TrackEntry entry(int64_t stormIndex) const;

  // parts

  static TitanData::StormParams convert(const titan_dp::StormParams &in);
  static TitanData::TrackingParams convert(const titan_dp::TrackingParams &in);
  static TitanData::TrackFcastProps convert(const titan_dp::FcastProps &in);
  static TitanData::TrackContingency convert(const titan_dp::Contingency &in);
  static Mdvx::coord_t convert(const titan_dp::Grid &in);

private:

  const titan_dp::Dataset &_ds;
  const titan_dp::TrackSet &_ts;
  TitanData::StormParams _stormParams;

};

#endif
