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
// TiffWriter.cc
//
// EOL, NCAR, P.O.Box 3000, Boulder, CO, 80307-3000, USA
//
// Dec 2026
//
/////////////////////////////////////////////////////////////
//
// Writes RGBA TIFFs with libtiff. See TiffWriter.hh.
//
/////////////////////////////////////////////////////////////

#include "TiffWriter.hh"
#include <QImage>
#include <cstdarg>
#include <cstdio>
#include <vector>

#ifdef HAVE_LIBTIFF
#include <tiffio.h>
#endif

using namespace std;

#ifndef HAVE_LIBTIFF

bool TiffWriter::available()
{
  return false;
}

int TiffWriter::write(const QImage & /* image */, const string & /* path */,
                      const LatLonGrid * /* grid */, string &errStr)
{
  errStr = "built without libtiff";
  return -1;
}

#else

namespace {

  // GeoTIFF tags and keys written here

  const ttag_t TAG_MODEL_PIXEL_SCALE = 33550;
  const ttag_t TAG_MODEL_TIEPOINT = 33922;
  const ttag_t TAG_GEO_KEY_DIRECTORY = 34735;

  enum {
    GTModelTypeGeoKey = 1024,
    GTRasterTypeGeoKey = 1025,
    GeographicTypeGeoKey = 2048,
    GeogAngularUnitsGeoKey = 2054
  };

  const uint16_t MODEL_GEOGRAPHIC = 2;
  const uint16_t RASTER_PIXEL_IS_AREA = 1;
  const uint16_t GCS_WGS84 = 4326;
  const uint16_t ANGULAR_DEGREE = 9102;

  // libtiff must know a tag before TIFFSetField accepts it. Register
  // the GeoTIFF tags, as libgeotiff does, through a tag extender run
  // on each TIFFOpen.

  TIFFExtendProc parentExtender = nullptr;

  void geoTagExtender(TIFF *tif)
  {
    static const TIFFFieldInfo fields[] = {
      { TAG_MODEL_PIXEL_SCALE, TIFF_VARIABLE2, TIFF_VARIABLE2, TIFF_DOUBLE,
        FIELD_CUSTOM, 1, 1, (char *) "ModelPixelScale" },
      { TAG_MODEL_TIEPOINT, TIFF_VARIABLE2, TIFF_VARIABLE2, TIFF_DOUBLE,
        FIELD_CUSTOM, 1, 1, (char *) "ModelTiepoint" },
      { TAG_GEO_KEY_DIRECTORY, TIFF_VARIABLE2, TIFF_VARIABLE2, TIFF_SHORT,
        FIELD_CUSTOM, 1, 1, (char *) "GeoKeyDirectory" }
    };
    TIFFMergeFieldInfo(tif, fields, sizeof(fields) / sizeof(fields[0]));
    if (parentExtender) {
      parentExtender(tif);
    }
  }

  // libtiff reports problems through global handlers: collect the
  // errors for the message while writing. Single threaded.

  string *tiffErrors = nullptr;

  void collectTiffError(const char *module, const char *fmt, va_list ap)
  {
    if (tiffErrors == nullptr) {
      return;
    }
    char text[1024];
    vsnprintf(text, sizeof(text), fmt, ap);
    if (!tiffErrors->empty()) {
      *tiffErrors += "; ";
    }
    if (module != nullptr) {
      *tiffErrors += string(module) + ": ";
    }
    *tiffErrors += text;
  }

  class TiffErrorHandler {
  public:
    explicit TiffErrorHandler(string &errors) {
      tiffErrors = &errors;
      _old = TIFFSetErrorHandler(collectTiffError);
    }
    ~TiffErrorHandler() {
      TIFFSetErrorHandler(_old);
      tiffErrors = nullptr;
    }
  private:
    TIFFErrorHandler _old;
  };

  // Set the GeoTIFF tags of a lat/lon grid: PixelIsArea, so the
  // tiepoint ties raster point (0, 0), the outer corner of the
  // upper-left pixel, to the grid's north-west edge.

  bool setGeoTags(TIFF *tif, const TiffWriter::LatLonGrid &grid)
  {
    double scale[3] = { grid.dLon, grid.dLat, 0.0 };
    double tiepoint[6] = { 0.0, 0.0, 0.0,
                           grid.westEdge, grid.northEdge, 0.0 };
    // header (version 1, revision 1.0, key count), then
    // (key, location 0 = value in place, count 1, value), sorted
    uint16_t keys[] = {
      1, 1, 0, 4,
      GTModelTypeGeoKey, 0, 1, MODEL_GEOGRAPHIC,
      GTRasterTypeGeoKey, 0, 1, RASTER_PIXEL_IS_AREA,
      GeographicTypeGeoKey, 0, 1, GCS_WGS84,
      GeogAngularUnitsGeoKey, 0, 1, ANGULAR_DEGREE
    };
    return
      TIFFSetField(tif, TAG_MODEL_PIXEL_SCALE, (uint32_t) 3, scale) == 1 &&
      TIFFSetField(tif, TAG_MODEL_TIEPOINT, (uint32_t) 6, tiepoint) == 1 &&
      TIFFSetField(tif, TAG_GEO_KEY_DIRECTORY,
                   (uint32_t) (sizeof(keys) / sizeof(keys[0])), keys) == 1;
  }

} // namespace

bool TiffWriter::available()
{
  return true;
}

int TiffWriter::write(const QImage &image, const string &path,
                      const LatLonGrid *grid, string &errStr)
{

  errStr.clear();

  static bool registered = false;
  if (!registered) {
    parentExtender = TIFFSetTagExtender(geoTagExtender);
    registered = true;
  }

  // RGBA8888 is R, G, B, A bytes in memory order, not premultiplied:
  // the TIFF sample layout

  QImage rgba = image.convertToFormat(QImage::Format_RGBA8888);
  uint32_t width = rgba.width();
  uint32_t height = rgba.height();

  string tiffErrors;
  TiffErrorHandler handler(tiffErrors);

  TIFF *tif = TIFFOpen(path.c_str(), "w");
  if (tif == nullptr) {
    errStr = "cannot create the file";
    if (!tiffErrors.empty()) {
      errStr += ": " + tiffErrors;
    }
    return -1;
  }

  uint16_t extra[1] = { EXTRASAMPLE_UNASSALPHA };
  TIFFSetField(tif, TIFFTAG_IMAGEWIDTH, width);
  TIFFSetField(tif, TIFFTAG_IMAGELENGTH, height);
  TIFFSetField(tif, TIFFTAG_BITSPERSAMPLE, 8);
  TIFFSetField(tif, TIFFTAG_SAMPLESPERPIXEL, 4);
  TIFFSetField(tif, TIFFTAG_EXTRASAMPLES, 1, extra);
  TIFFSetField(tif, TIFFTAG_PHOTOMETRIC, PHOTOMETRIC_RGB);
  TIFFSetField(tif, TIFFTAG_PLANARCONFIG, PLANARCONFIG_CONTIG);
  TIFFSetField(tif, TIFFTAG_ORIENTATION, ORIENTATION_TOPLEFT);
  TIFFSetField(tif, TIFFTAG_COMPRESSION, COMPRESSION_ADOBE_DEFLATE);
  TIFFSetField(tif, TIFFTAG_PREDICTOR, PREDICTOR_HORIZONTAL);
  TIFFSetField(tif, TIFFTAG_ROWSPERSTRIP,
               TIFFDefaultStripSize(tif, (uint32_t) -1));

  bool ok = true;
  if (grid != nullptr && !setGeoTags(tif, *grid)) {
    ok = false;
  }

  // TIFFWriteScanline may modify the buffer it is given (the
  // predictor works in place), so each row is copied first

  vector<unsigned char> row(width * 4);
  for (uint32_t iy = 0; ok && iy < height; iy++) {
    const unsigned char *line = rgba.constScanLine(iy);
    row.assign(line, line + width * 4);
    if (TIFFWriteScanline(tif, row.data(), iy, 0) < 0) {
      ok = false;
    }
  }

  // TIFFClose writes the directory; errors there show in tiffErrors
  TIFFClose(tif);

  if (!ok || !tiffErrors.empty()) {
    errStr = "cannot write the file";
    if (!tiffErrors.empty()) {
      errStr += ": " + tiffErrors;
    }
    remove(path.c_str());
    return -1;
  }
  return 0;

}

#endif
