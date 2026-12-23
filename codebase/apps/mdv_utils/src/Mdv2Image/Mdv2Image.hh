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
// Mdv2Image.hh
//
// EOL, NCAR, P.O.Box 3000, Boulder, CO, 80307-3000, USA
//
// Dec 2026
//
/////////////////////////////////////////////////////////////
//
// Mdv2Image writes each plane of each field of an MDV file as an
// image. RGBA image fields (Mdvx::ENCODING_RGBA32) keep their own
// colours; data fields are coloured through a colour scale.
// A world file can be written with each image, so Image2Mdv can
// read it back on the same grid.
//
// Images are written with Qt's QImage (QtCore and QtGui only, so it
// runs without a display); TIFFs with libtiff, if the build has it,
// with GeoTIFF tags for lat/lon grids (TiffWriter). It replaces the earlier Imlib2 version,
// now in deprecated/apps/mdv_utils/src/Mdv2Image.
//
/////////////////////////////////////////////////////////////

#ifndef Mdv2Image_HH
#define Mdv2Image_HH

#include "Args.hh"
#include "Params.hh"
#include <Mdv/Mdvx.hh>
#include <qtplot/ColorMap.hh>
#include <map>
#include <string>
#include <ctime>
using namespace std;

class DsMdvx;
class MdvxField;
class QImage;

class Mdv2Image {
  
public:

  Mdv2Image(int argc, char **argv);
  ~Mdv2Image();

  // run - returns 0 on success, -1 on failure

  int Run();

  // data members

  bool OK;

private:

  string _progName;
  char *_paramsPath;
  Args _args;
  Params _params;

  time_t _readSearchTime;
  time_t _dataTime;

  // colour maps, by field name, loaded on first use
  map<string, ColorMap> _colorMaps;

  void _setupRead(DsMdvx &mdvx) const;
  int _processVolume(DsMdvx &mdvx);
  int _writeField(MdvxField &field);
  void _fillRgba(const MdvxField &field, int plane, QImage &image) const;
  void _fillData(const MdvxField &field, int plane,
                 const ColorMap &cmap, QImage &image) const;
  const ColorMap &_getColorMap(const MdvxField &field);
  int _writeImage(const MdvxField &field, int plane, QImage &image) const;
  int _writeWorldFile(const MdvxField &field, const string &imagePath,
                      int width, int height) const;
  static void _imageGrid(const Mdvx::field_header_t &fhdr,
                         int width, int height,
                         double &dx, double &dy, double &ulx, double &uly);
  bool _useTiffWriter() const;
  string _buildFileName(const MdvxField &field, int plane) const;

};

#endif
