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
// GeoTiff.hh
//
// EOL, NCAR, P.O.Box 3000, Boulder, CO, 80307-3000, USA
//
// Dec 2026
//
/////////////////////////////////////////////////////////////
//
// Reads the georeferencing of a GeoTIFF image: the grid from the
// ModelPixelScale and ModelTiepoint tags (or ModelTransformation),
// and the projection from the GeoKeys. Uses libtiff only, not
// libgeotiff or GDAL. Only geographic lat/lon GeoTIFFs are accepted;
// projected ones are rejected with a message advising reprojection
// (see GeoTiff.cc for why).
//
// Qt reads the pixels; this class reads only the tags.
//
/////////////////////////////////////////////////////////////

#ifndef GeoTiff_HH
#define GeoTiff_HH

#include <Mdv/MdvxProj.hh>
#include <string>
#include <vector>
using namespace std;

class GeoTiff {

public:

  enum Status {
    NOT_GEOTIFF,  // not a TIFF, or a TIFF without georeferencing tags
    FOUND,        // georeferencing read into the result
    FAILED        // georeferencing present but unusable; see errStr
  };

  // The georeferencing of an image. The grid is as in a world file:
  // the centre of the first (upper-left) pixel and the pixel size,
  // dy negative when the first row is the northernmost.
  //
  // If haveProjection, the GeoKeys gave the projection: proj is
  // lat/lon and the grid is in degrees.
  //
  // If not, the file had the grid tags but no GeoKeys: the grid is
  // in the file's own units, and the caller supplies the projection,
  // as for a world file.

  class Result {
  public:
    bool haveProjection = false;
    MdvxProj proj;
    double startX = 0.0, startY = 0.0, dx = 0.0, dy = 0.0;
    string description;      // the projection, for the log
    vector<string> warnings; // e.g. a datum other than WGS84
  };

  // Read the georeferencing of the image at path.
  // TIFF files are recognised by their header, not their name.

  static Status read(const string &path, Result &result, string &errStr);

  // True if this program was built with libtiff, so GeoTIFF tags can
  // be read. Without it, read() always returns NOT_GEOTIFF.

  static bool available();

  // Register the GeoTIFF tags with libtiff (read() does so too).
  // Call before Qt reads a TIFF, so that Qt's TIFF plugin, if it
  // uses the same libtiff, does not warn about them as unknown.

  static void registerTags();

  // True if the file starts with a TIFF or BigTIFF header.

  static bool isTiff(const string &path);

};

#endif
