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
// titan/dp/Constants.hh
//
// Constants for the TitanDP data model.
//
// These replace the v5 macros (N_POLY_SIDES, MAX_PARENTS,
// MAX_CHILDREN, MISSING_VALUE, ...). They have distinct names, and
// no TitanDP header defines an unprefixed macro, so TitanDP and v5
// headers can be used in the same translation unit while the
// TitanDP app is being ported (design doc §3.0).
//
// Mike Dixon, EOL, NCAR, Boulder, CO, USA
// Dec 2026
//
////////////////////////////////////////////////////////////////

#ifndef TITANDP_CONSTANTS_HH
#define TITANDP_CONSTANTS_HH

#include <cstdint>

namespace titan_dp {

// Version of the TitanDP NetCDF data model, written as the global
// attribute titan_data_model_version. Readers key on which variables
// are present, not on this number (design doc §3.4).

inline constexpr int32_t kDataModelVersion = 1;

// Number of sides of the projected-area shape polygon, as in v5.
// Stored in the file as the n_poly dimension, so readers take it
// from the file, not from here.

inline constexpr int kNPolySides = 72;

// Default limits on parents and children per simple track. These are
// tracking-algorithm limits (TrMatch deletes the smallest overlaps
// beyond them), held as tracking params. The file format has no limit:
// parents and children are ragged arrays (design doc §5.1).

inline constexpr int kMaxParentsDefault = 8;
inline constexpr int kMaxChildrenDefault = 8;

// Max number of weights in the forecast (trend) computation.

inline constexpr int kMaxForecastWeights = 10;

// Missing values, as in TitanData, written as _FillValue.

inline constexpr float kMissingFloat = -999999.0f;
inline constexpr double kMissingDouble = -999999.0;
inline constexpr int32_t kMissingInt32 = -999999;
inline constexpr int64_t kMissingInt64 = -999999;

// Number of recent scans whose detail tables (layers, hist, runs,
// proj_runs) the Dataset keeps in memory. Tracking needs the current
// and previous scans only (design doc §3.1).

inline constexpr int kDetailWindowScansDefault = 2;

} // namespace titan_dp

#endif
