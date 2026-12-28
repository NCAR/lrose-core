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
// Image2Mdv.hh
//
// EOL, NCAR, P.O.Box 3000, Boulder, CO, 80307-3000, USA
//
// Dec 2026
//
/////////////////////////////////////////////////////////////
//
// Image2Mdv converts image files into MDV files holding one RGBA
// field (Mdvx::ENCODING_RGBA32), as used for background images
// such as relief maps in Lucid and CIDD.
//
// The image is read with Qt's QImage (QtCore and QtGui only, so it
// runs without a display). It replaces the earlier Imlib2 version,
// now in deprecated/apps/ingest/src/Image2Mdv.
//
/////////////////////////////////////////////////////////////

#ifndef Image2Mdv_HH
#define Image2Mdv_HH

#include "Args.hh"
#include "Params.hh"
#include <Mdv/MdvxProj.hh>
#include <string>
#include <ctime>
using namespace std;

class QImage;

class Image2Mdv {

public:

  Image2Mdv(int argc, char **argv);
  ~Image2Mdv();

  // run - returns 0 on success, -1 on failure

  int Run();

  // data members

  bool OK;

  // grid of an image: centre of the first pixel, and pixel size,
  // as in a world file; units are deg (latlon) or km

  class ImageGrid {
  public:
    double startX, startY, dx, dy;
  };

private:

  string _progName;
  char *_paramsPath;
  Args _args;
  Params _params;

  int _runFileList();
  int _runRealtime();
  int _processFile(const string &imagePath);

  int _initProj(MdvxProj &proj) const;
  int _getGeoreference(const string &imagePath, ImageGrid &grid,
                       MdvxProj &proj) const;
  int _readWorldFile(const string &worldPath, ImageGrid &grid) const;
  void _worldUnitsToMdv(ImageGrid &grid) const;
  static int _checkGrid(const ImageGrid &grid);
  static string _findWorldFile(const string &imagePath);
  time_t _getDataTime(const string &imagePath) const;
  int _writeMdv(const string &imagePath, const QImage &image,
                const ImageGrid &grid, const MdvxProj &proj,
                time_t dataTime);

};

#endif
