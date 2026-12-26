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
// TempGrid.hh
//
// Temperature levels per grid column, for the enhanced storm
// properties (storm properties plan §3.2, step S3).
//
// EOL, NCAR, Boulder CO
//
// Dec 2026
//
// Mike Dixon
//
/////////////////////////////////////////////////////////////
//
// For each column of the radar grid, TempGrid finds the heights of
// the freezing level (0 C), of -20 C and of the divergence level
// (divergence_level_temp_c), each as the HIGHEST crossing of its
// temperature (plan D5): above that height the column is colder than
// the threshold throughout, so the temperature regions of the storm
// can be told by height alone, and agree with the stored levels. A
// low-level inversion therefore does not lower the freezing level.
//
// Each level has a state as well as a height:
//
//   kFound      crossing between two grid levels, height interpolated
//   kBelowGrid  the column is colder than the threshold at every valid
//               level: the level is below the grid (or below ground)
//   kAboveGrid  the column is warmer than the threshold at the top
//               valid level: the level is above the grid
//   kNoData     no valid temperature in the column
//
// Heights are stored only for kFound; they are averaged over a storm's
// columns for the stored levels. For the regions (above or below a
// level), kBelowGrid counts as minus infinity and kAboveGrid as plus
// infinity, so every cell of a column with temperature data is in a
// region; only kNoData columns are left out.
//
// Source (plan §3.2): step S3 uses the 3-D model temperature in the
// input volume only (temp_source kTempFromInputVolume). The model
// data at model_data_url, the column profile and the standard
// atmosphere are later steps.
//
// Computed once per scan, after the read, by InputMdv; then read only
// by DpAccumulator, for every storm of the scan.
//
/////////////////////////////////////////////////////////////

#ifndef TempGrid_HH
#define TempGrid_HH

#include <cstdint>
#include <string>
#include <vector>
#include <Mdv/MdvxField.hh>
#include "DpFields.hh"

class TempGrid {

public:

  enum Level { kFreezing = 0, kMinus20, kDivergence, kNLevels };

  enum State : uint8_t { kNoData = 0, kFound, kBelowGrid, kAboveGrid };

  TempGrid();

  // Set the divergence level temperature (C), from the params.
  void setDivergenceTempC(double tempC) { _thresholdC[kDivergence] = tempC; }
  double thresholdC(Level level) const { return _thresholdC[level]; }

  // Compute the levels for every column, from the temperature field
  // (data from DpFields, on the reflectivity grid after the vertical
  // remap; units from the field header). nx, ny, nz, minz and dz (km)
  // are those of the reflectivity grid.
  void compute(const DpFields::Data &temp, const MdvxField &tempField,
               int nx, int ny, int nz, double minz, double dz);

  // forget the scan, before the volume is read again
  void clear() { _valid = false; }

  // true if compute() has run for this scan
  bool valid() const { return _valid; }

  // A column's level: its state, and its height (km MSL) if kFound.
  // col is the offset in the plane, iy * nx + ix.
  State state(Level level, int64_t col) const {
    return (State) _state[level][col];
  }
  float height(Level level, int64_t col) const {
    return _height[level][col];
  }

  // true if a cell at height zKm is at or above the level in column
  // col; false if below. Not to be called for a kNoData column.
  bool atOrAbove(Level level, int64_t col, double zKm) const {
    switch (_state[level][col]) {
      case kBelowGrid: return true;
      case kAboveGrid: return false;
      default: return zKm >= _height[level][col];
    }
  }

private:

  bool _valid;
  double _thresholdC[kNLevels];
  std::vector<uint8_t> _state[kNLevels];
  std::vector<float> _height[kNLevels];

  static bool _isKelvin(const std::string &units);

};

#endif
