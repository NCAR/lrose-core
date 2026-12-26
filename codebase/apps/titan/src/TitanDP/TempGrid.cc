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
// TempGrid.cc
//
// Temperature levels per grid column. See TempGrid.hh.
//
// EOL, NCAR, Boulder CO
//
// Dec 2026
//
// Mike Dixon
//
/////////////////////////////////////////////////////////////

#include "TempGrid.hh"
using namespace std;

TempGrid::TempGrid() :
        _valid(false)
{
  _thresholdC[kFreezing] = 0.0;
  _thresholdC[kMinus20] = -20.0;
  _thresholdC[kDivergence] = -25.0;
}

bool TempGrid::_isKelvin(const string &units)
{
  // as ModelProfile: C unless the field says K
  return (units == "K" || units == "degK" || units == "deg_K" ||
          units == "Kelvin" || units == "kelvin");
}

/////////////////////////////////////////////////////////////
// Compute the levels for every column.
//
// Each column is scanned from the top down over its valid levels. The
// first valid level at or warmer than a threshold, coming down, is the
// level just below the highest crossing; the crossing is interpolated
// linearly in height between it and the valid level above it. Missing
// levels in between are skipped, so the interpolation spans them.

void TempGrid::compute(const DpFields::Data &temp, const MdvxField &tempField,
                       int nx, int ny, int nz, double minz, double dz)

{

  int64_t nCols = (int64_t) nx * ny;
  for (int il = 0; il < kNLevels; il++) {
    _state[il].assign(nCols, kNoData);
    _height[il].assign(nCols, 0.0f);
  }

  double offsetC = _isKelvin(tempField.getFieldHeader().units) ? -273.15 : 0.0;

  for (int64_t col = 0; col < nCols; col++) {

    for (int il = 0; il < kNLevels; il++) {

      double thr = _thresholdC[il];
      int izAbove = -1;      // nearest valid level above, while scanning down
      double tAbove = 0.0;
      State state = kNoData;
      float ht = 0.0f;

      for (int iz = nz - 1; iz >= 0; iz--) {
        fl32 val = temp.vol[iz * nCols + col];
        if (!temp.valid(val)) {
          continue;
        }
        double tc = val + offsetC;
        if (tc >= thr) {
          if (izAbove < 0) {
            // warmer than the threshold at the top valid level
            state = kAboveGrid;
          } else {
            double zz = minz + iz * dz;
            double zAbove = minz + izAbove * dz;
            // tAbove < thr <= tc, so the denominator is positive
            double frac = (tc - thr) / (tc - tAbove);
            ht = (float) (zz + frac * (zAbove - zz));
            state = kFound;
          }
          break;
        }
        izAbove = iz;
        tAbove = tc;
      } // iz

      // no valid level at or warmer than the threshold
      if (state == kNoData && izAbove >= 0) {
        state = kBelowGrid;
      }

      _state[il][col] = state;
      _height[il][col] = ht;

    } // il

  } // col

  _valid = true;

}
