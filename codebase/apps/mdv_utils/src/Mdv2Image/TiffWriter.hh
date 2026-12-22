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
// TiffWriter.hh
//
// EOL, NCAR, P.O.Box 3000, Boulder, CO, 80307-3000, USA
//
// Dec 2026
//
/////////////////////////////////////////////////////////////
//
// Writes an image as an RGBA TIFF with libtiff, optionally with
// GeoTIFF tags for a lat/lon grid, so that GIS tools and Image2Mdv
// can place it without a world file.
//
// Only lat/lon grids get GeoTIFF tags: MDV projections use a
// spherical earth, and Image2Mdv accepts only lat/lon GeoTIFFs.
//
/////////////////////////////////////////////////////////////

#ifndef TiffWriter_HH
#define TiffWriter_HH

#include <string>
using namespace std;

class QImage;

class TiffWriter {

public:

  // A lat/lon grid for the GeoTIFF tags: the north-west corner of the
  // upper-left pixel, and the pixel size, in degrees.

  class LatLonGrid {
  public:
    double westEdge = 0.0, northEdge = 0.0;
    double dLon = 0.0, dLat = 0.0;
  };

  // True if built with libtiff; otherwise write() always fails.

  static bool available();

  // Write the image as an 8-bit RGBA TIFF (deflate compressed,
  // unassociated alpha), with GeoTIFF tags if grid is not null.
  // Returns 0 on success, -1 on failure with errStr set.

  static int write(const QImage &image, const string &path,
                   const LatLonGrid *grid, string &errStr);

};

#endif
