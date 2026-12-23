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
// DpAccumulator.cc
//
// Accumulates the enhanced storm properties over a storm's grid
// cells. See DpAccumulator.hh.
//
// EOL, NCAR, Boulder CO
//
// Dec 2026
//
// Mike Dixon
//
/////////////////////////////////////////////////////////////

#include "DpAccumulator.hh"
#include "InputMdv.hh"
#include <iostream>
using namespace std;

DpAccumulator::DpAccumulator(const string &progName, const Params &params,
                             const InputMdv &inputMdv) :
        _progName(progName),
        _params(params),
        _inputMdv(inputMdv)
{
  initStorm();
}

bool DpAccumulator::active() const
{
  return _inputMdv.dpFields.anyNeeded();
}

void DpAccumulator::initStorm()
{
  _nCells = 0;
  for (int ii = 0; ii < DpFields::kNRoles; ii++) {
    _nValid[ii] = 0;
  }
}

void DpAccumulator::addInterval(int iz, int64_t planeOffset, int len)

{

  const DpFields &fields = _inputMdv.dpFields;
  int64_t nptsPlane = (int64_t) _inputMdv.grid.nx * _inputMdv.grid.ny;
  _nCells += len;

  for (int ii = 0; ii < DpFields::kNRoles; ii++) {
    const DpFields::Data &data = fields.data((DpFields::Role) ii);
    if (data.vol == nullptr) {
      continue;
    }
    // a 2-D field is visited at every level of the column for now;
    // the 2-D properties will use each column once
    const fl32 *val = data.vol + planeOffset;
    if (!data.is2D) {
      val += iz * nptsPlane;
    }
    int64_t nValid = 0;
    for (int ix = 0; ix < len; ix++) {
      if (data.valid(val[ix])) {
        nValid++;
      }
    }
    _nValid[ii] += nValid;
  }

}

void DpAccumulator::finish(int stormNum, titan_dp::DpProps & /* dp */) const

{

  // No property is computed yet (step S2): the DpProps members keep
  // their missing values.

  if (_params.debug >= Params::DEBUG_EXTRA) {
    cerr << "DpAccumulator: storm " << stormNum
         << ", cells " << _nCells << ", valid values:";
    const DpFields &fields = _inputMdv.dpFields;
    for (int ii = 0; ii < DpFields::kNRoles; ii++) {
      if (fields.data((DpFields::Role) ii).vol != nullptr) {
        cerr << " " << DpFields::roleLabel((DpFields::Role) ii)
             << " " << _nValid[ii];
      }
    }
    cerr << endl;
  }

}
