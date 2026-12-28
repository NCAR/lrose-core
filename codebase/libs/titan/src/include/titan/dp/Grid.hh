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
// titan/dp/Grid.hh
//
// The Cartesian grid and projection of the input volume for a scan.
//
// A plain struct of numbers, so it can sit inside ScanRow and be
// serialized through the field tables like any other row data. It
// holds the subset of Mdvx::coord_t that the TitanData model stores
// per scan (grid_* and proj_* variables in the scans group). The
// units strings of coord_t are not stored: they follow from proj_type
// (see horizUnits()).
//
// The app fills it from the input Mdvx projection (TitanDP M6), so
// this header does not depend on Mdv.
//
// Layout: doubles first, then 4-byte members, an even number of them,
// so the struct has no padding (design doc §3.2).
//
// Mike Dixon, EOL, NCAR, Boulder, CO, USA
// Dec 2026
//
////////////////////////////////////////////////////////////////

#ifndef TITANDP_GRID_HH
#define TITANDP_GRID_HH

#include <cstdint>
#include <string>

namespace titan_dp {

struct Grid {

  // projection type values used here, as in Mdvx (Mdvx::PROJ_LATLON,
  // Mdvx::PROJ_FLAT). Other Mdvx projection types are stored as is.

  static constexpr int32_t kProjLatLon = 0;
  static constexpr int32_t kProjFlat = 8;

  double minx = 0.0;
  double miny = 0.0;
  double minz = 0.0;
  double dx = 0.0;
  double dy = 0.0;
  double dz = 0.0;
  double sensor_x = 0.0;
  double sensor_y = 0.0;
  double sensor_z = 0.0;
  double sensor_lat = 0.0;
  double sensor_lon = 0.0;
  double proj_origin_lat = 0.0;
  double proj_origin_lon = 0.0;
  double proj_lat1 = 0.0;
  double proj_lat2 = 0.0;
  double proj_tangent_lat = 0.0;
  double proj_tangent_lon = 0.0;

  int32_t nx = 0;
  int32_t ny = 0;
  int32_t nz = 0;
  int32_t dz_constant = 1;
  int32_t proj_type = kProjFlat;
  int32_t proj_pole_type = 0;
  float proj_rotation = 0.0f;
  float proj_central_scale = 1.0f;

  bool isLatLon() const { return proj_type == kProjLatLon; }

  // units of horizontal positions and distances: "deg" for a
  // lat/lon grid, "km" otherwise

  std::string horizUnits() const { return isLatLon() ? "deg" : "km"; }

  // units of horizontal speeds: "deg/hr" or "km/hr"

  std::string speedUnits() const { return isLatLon() ? "deg/hr" : "km/hr"; }

};

} // namespace titan_dp

#endif
