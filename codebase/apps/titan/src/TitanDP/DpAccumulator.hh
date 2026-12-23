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
/////////////////////////////////////////////////////////////
// DpAccumulator.hh
//
// Accumulates the enhanced storm properties over a storm's grid
// cells, and fills the storm's titan_dp::DpProps (storm properties
// plan §5). Not to be confused with titan_dp::DpProps, the struct in
// the storms file that it fills.
//
// EOL, NCAR, Boulder CO
//
// Dec 2026
//
// Mike Dixon
//
/////////////////////////////////////////////////////////////
//
// Props calls it alongside the v5 computations, which it leaves
// unchanged:
//
//   initStorm()     before the storm's first pass
//   addInterval()   for each run of cells in the first pass
//   finish()        after the first pass, to fill the storm's DpProps
//
// Step S2 of the plan: the skeleton. It visits every needed field at
// every storm cell, counting the valid values, so the run time of the
// reads and the cell loop can be measured before any property is
// computed; the DpProps members stay missing. The properties are
// added group by group from step S3.
//
// It reads the fields through InputMdv's DpFields, valid for the scan
// being processed.
//
/////////////////////////////////////////////////////////////

#ifndef DpAccumulator_HH
#define DpAccumulator_HH

#include <titan/dp/Rows.hh>
#include <cstdint>
#include "Params.hh"
#include "DpFields.hh"

class InputMdv;

class DpAccumulator {

public:

  DpAccumulator(const std::string &progName, const Params &params,
                const InputMdv &inputMdv);

  // true if any enhanced property is enabled; if not, Props need not
  // call the other methods
  bool active() const;

  void initStorm();

  // A run of len cells along x in grid plane iz (counted from the
  // bottom of the grid, not of the valid layers), starting at
  // planeOffset = iy * nx + ix in the plane.
  void addInterval(int iz, int64_t planeOffset, int len);

  // Fill the storm's enhanced properties. stormNum is for debug
  // printing only.
  void finish(int stormNum, titan_dp::DpProps &dp) const;

private:

  std::string _progName;
  const Params &_params;
  const InputMdv &_inputMdv;

  // per storm: cells visited, and valid values per role
  int64_t _nCells;
  int64_t _nValid[DpFields::kNRoles];

};

#endif
