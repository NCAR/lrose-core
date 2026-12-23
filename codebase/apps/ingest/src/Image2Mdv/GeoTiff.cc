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
// GeoTiff.cc
//
// EOL, NCAR, P.O.Box 3000, Boulder, CO, 80307-3000, USA
//
// Dec 2026
//
/////////////////////////////////////////////////////////////
//
// Reads GeoTIFF georeferencing with libtiff. See GeoTiff.hh.
//
// Handled:
//   Grid: ModelPixelScale + one ModelTiepoint, or a
//     ModelTransformation without rotation; PixelIsArea (tiepoint at
//     the pixel corner, the usual case) or PixelIsPoint (at the
//     centre).
//   Geographic: any geographic system in degrees -> PROJ_LATLON. A
//     datum other than WGS84, NAD83 or ETRS89 gives a warning.
//
// Projected systems (UTM, Lambert, Web Mercator, ...) are rejected,
// with a message advising reprojection to lat/lon (EPSG:4326). MDV
// projections use a spherical earth, but GeoTIFF projected
// coordinates are ellipsoidal: placed through the matching MDV
// projection, a UTM image near 25N lands about 16 km too far south.
// Lat/lon maps exactly. Projected images can be supported once MDV
// projections are ellipsoidal (PROJ).
//
/////////////////////////////////////////////////////////////

#include "GeoTiff.hh"
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <map>

#ifdef HAVE_LIBTIFF
#include <tiffio.h>
#endif

using namespace std;

///////////////////////////////////////////////////////////
// is the file a TIFF? check the header bytes:
// "II" or "MM", then 42 (classic TIFF) or 43 (BigTIFF)

bool GeoTiff::isTiff(const string &path)
{
  ifstream in(path.c_str(), ios::binary);
  unsigned char hdr[4];
  if (!in.read((char *) hdr, 4)) {
    return false;
  }
  if (hdr[0] == 'I' && hdr[1] == 'I') {
    return hdr[3] == 0 && (hdr[2] == 42 || hdr[2] == 43);
  }
  if (hdr[0] == 'M' && hdr[1] == 'M') {
    return hdr[2] == 0 && (hdr[3] == 42 || hdr[3] == 43);
  }
  return false;
}

#ifndef HAVE_LIBTIFF

bool GeoTiff::available()
{
  return false;
}

GeoTiff::Status GeoTiff::read(const string & /* path */,
                              Result & /* result */,
                              string & /* errStr */)
{
  return NOT_GEOTIFF;
}

void GeoTiff::registerTags()
{
}

#else

bool GeoTiff::available()
{
  return true;
}

namespace {

  // GeoTIFF tags

  const ttag_t TAG_MODEL_PIXEL_SCALE = 33550;
  const ttag_t TAG_MODEL_TIEPOINT = 33922;
  const ttag_t TAG_MODEL_TRANSFORMATION = 34264;
  const ttag_t TAG_GEO_KEY_DIRECTORY = 34735;
  const ttag_t TAG_GEO_DOUBLE_PARAMS = 34736;
  const ttag_t TAG_GEO_ASCII_PARAMS = 34737;

  // GeoKeys used here

  enum {
    GTModelTypeGeoKey = 1024,
    GTRasterTypeGeoKey = 1025,
    GTCitationGeoKey = 1026,
    GeographicTypeGeoKey = 2048,
    GeogAngularUnitsGeoKey = 2054,
    ProjectedCSTypeGeoKey = 3072
  };


  const int USER_DEFINED = 32767;

  // GTModelType, GTRasterType and coordinate transformation codes

  const int MODEL_PROJECTED = 1;
  const int MODEL_GEOGRAPHIC = 2;
  const int RASTER_PIXEL_IS_POINT = 2;

  // libtiff knows nothing of the GeoTIFF tags. Register them, as
  // libgeotiff does, through a tag extender run on each TIFFOpen.
  // The count of a variable-length field is then a uint32_t
  // (TIFF_VARIABLE2).

  TIFFExtendProc parentExtender = nullptr;

  void geoTagExtender(TIFF *tif)
  {
    static const TIFFFieldInfo fields[] = {
      { TAG_MODEL_PIXEL_SCALE, TIFF_VARIABLE2, TIFF_VARIABLE2, TIFF_DOUBLE,
        FIELD_CUSTOM, 1, 1, (char *) "ModelPixelScale" },
      { TAG_MODEL_TIEPOINT, TIFF_VARIABLE2, TIFF_VARIABLE2, TIFF_DOUBLE,
        FIELD_CUSTOM, 1, 1, (char *) "ModelTiepoint" },
      { TAG_MODEL_TRANSFORMATION, TIFF_VARIABLE2, TIFF_VARIABLE2,
        TIFF_DOUBLE, FIELD_CUSTOM, 1, 1, (char *) "ModelTransformation" },
      { TAG_GEO_KEY_DIRECTORY, TIFF_VARIABLE2, TIFF_VARIABLE2, TIFF_SHORT,
        FIELD_CUSTOM, 1, 1, (char *) "GeoKeyDirectory" },
      { TAG_GEO_DOUBLE_PARAMS, TIFF_VARIABLE2, TIFF_VARIABLE2, TIFF_DOUBLE,
        FIELD_CUSTOM, 1, 1, (char *) "GeoDoubleParams" },
      { TAG_GEO_ASCII_PARAMS, -1, -1, TIFF_ASCII,
        FIELD_CUSTOM, 1, 0, (char *) "GeoAsciiParams" }
    };
    TIFFMergeFieldInfo(tif, fields, sizeof(fields) / sizeof(fields[0]));
    if (parentExtender) {
      parentExtender(tif);
    }
  }

  // libtiff reports problems through global handlers. While reading
  // the tags, collect errors for the message and drop warnings (about
  // other unknown tags, for example). The program is single threaded.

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

  class TiffHandlers {
  public:
    explicit TiffHandlers(string &errors) {
      tiffErrors = &errors;
      _oldError = TIFFSetErrorHandler(collectTiffError);
      _oldWarning = TIFFSetWarningHandler(nullptr);
    }
    ~TiffHandlers() {
      TIFFSetErrorHandler(_oldError);
      TIFFSetWarningHandler(_oldWarning);
      tiffErrors = nullptr;
    }
  private:
    TIFFErrorHandler _oldError;
    TIFFErrorHandler _oldWarning;
  };

  // read a variable-length double tag; empty if absent

  vector<double> getDoubles(TIFF *tif, ttag_t tag)
  {
    uint32_t count = 0;
    double *vals = nullptr;
    if (TIFFGetField(tif, tag, &count, &vals) != 1 || vals == nullptr) {
      return vector<double>();
    }
    return vector<double>(vals, vals + count);
  }

  // The GeoKeys of a file. Each key's value is a short held in the
  // directory, doubles in GeoDoubleParams, or text in GeoAsciiParams.
  // Only lat/lon is supported, so only short and text keys are kept.

  class GeoKeys {
  public:

    bool load(TIFF *tif, string &errStr) {
      uint32_t count = 0;
      uint16_t *dir = nullptr;
      if (TIFFGetField(tif, TAG_GEO_KEY_DIRECTORY, &count, &dir) != 1 ||
          dir == nullptr) {
        return false;
      }
      char *ascii = nullptr;
      string asciiParams;
      if (TIFFGetField(tif, TAG_GEO_ASCII_PARAMS, &ascii) == 1 &&
          ascii != nullptr) {
        asciiParams = ascii;
      }
      if (count < 4 || count < 4 + 4 * (uint32_t) dir[3]) {
        errStr = "GeoKeyDirectory is too short";
        return false;
      }
      int nKeys = dir[3];
      for (int ii = 0; ii < nKeys; ii++) {
        const uint16_t *entry = dir + 4 + 4 * ii;
        int key = entry[0];
        int location = entry[1];
        int nVals = entry[2];
        int offset = entry[3];
        if (location == 0) {
          _shorts[key] = offset;
        } else if (location == (int) TAG_GEO_ASCII_PARAMS) {
          if (offset + nVals <= (int) asciiParams.size()) {
            string text = asciiParams.substr(offset, nVals);
            // GeoTIFF ends each string with '|'
            while (!text.empty() &&
                   (text.back() == '|' || text.back() == '\0')) {
              text.pop_back();
            }
            _ascii[key] = text;
          }
        } else if (location == (int) TAG_GEO_KEY_DIRECTORY) {
          if (4 + offset < (int) count) {
            _shorts[key] = dir[4 + offset];
          }
        }
      }
      return true;
    }

    // a short-valued key, or def if absent

    int getShort(int key, int def = 0) const {
      auto it = _shorts.find(key);
      return (it == _shorts.end() ? def : it->second);
    }

    bool has(int key) const {
      return _shorts.count(key) > 0;
    }

    string getAscii(int key) const {
      auto it = _ascii.find(key);
      return (it == _ascii.end() ? string() : it->second);
    }

  private:
    map<int, int> _shorts;
    map<int, string> _ascii;
  };

  // Datums whose difference from WGS84 is below a metre or so.

  bool closeToWgs84(int gcsCode)
  {
    return gcsCode == 4326 || gcsCode == 4269 || gcsCode == 4258 ||
      gcsCode == 4283 || gcsCode == 0 || gcsCode == USER_DEFINED;
  }

} // namespace

///////////////////////////////////////////////////////////
// register the GeoTIFF tags with libtiff, once

void GeoTiff::registerTags()
{
  static bool registered = false;
  if (!registered) {
    parentExtender = TIFFSetTagExtender(geoTagExtender);
    registered = true;
  }
}

///////////////////////////////////////////////////////////
// read the georeferencing of a TIFF

GeoTiff::Status GeoTiff::read(const string &path, Result &result,
                              string &errStr)
{

  result = Result();
  errStr.clear();

  if (!isTiff(path)) {
    return NOT_GEOTIFF;
  }

  registerTags();

  string tiffErrors;
  TiffHandlers handlers(tiffErrors);

  TIFF *tif = TIFFOpen(path.c_str(), "r");
  if (tif == nullptr) {
    errStr = "libtiff cannot open the file";
    if (!tiffErrors.empty()) {
      errStr += ": " + tiffErrors;
    }
    return FAILED;
  }

  vector<double> pixelScale = getDoubles(tif, TAG_MODEL_PIXEL_SCALE);
  vector<double> tiepoints = getDoubles(tif, TAG_MODEL_TIEPOINT);
  vector<double> transform = getDoubles(tif, TAG_MODEL_TRANSFORMATION);
  GeoKeys keys;
  bool haveKeys = keys.load(tif, errStr);
  TIFFClose(tif);
  if (!errStr.empty()) {
    return FAILED;
  }

  bool haveGridTags = (transform.size() >= 16 ||
                       (pixelScale.size() >= 2 && tiepoints.size() >= 6));
  if (!haveGridTags && !haveKeys && tiepoints.empty()) {
    return NOT_GEOTIFF;
  }

  // the model coordinates of raster point (0, 0), and the pixel size

  double x0 = 0.0, y0 = 0.0, dx = 0.0, dy = 0.0;
  if (transform.size() >= 16) {
    // X = a I + b J + d, Y = e I + f J + h; MDV grids cannot rotate
    double aa = transform[0], bb = transform[1], dd = transform[3];
    double ee = transform[4], ff = transform[5], hh = transform[7];
    if (fabs(bb) > 1.0e-10 * fabs(aa) || fabs(ee) > 1.0e-10 * fabs(ff)) {
      errStr = "the image is rotated (ModelTransformation); reproject it "
        "to a north-up grid first";
      return FAILED;
    }
    dx = aa;
    dy = ff;
    x0 = dd;
    y0 = hh;
  } else if (pixelScale.size() >= 2 && tiepoints.size() >= 6) {
    // the first tiepoint ties raster point (I, J) to model (X, Y);
    // a positive y scale means the rows run north to south
    dx = pixelScale[0];
    dy = -pixelScale[1];
    x0 = tiepoints[3] - tiepoints[0] * dx;
    y0 = tiepoints[4] - tiepoints[1] * dy;
  } else if (tiepoints.size() > 6) {
    errStr = "the image is georeferenced by ground control points only; "
      "warp it to a regular grid first (gdalwarp)";
    return FAILED;
  } else {
    errStr = "incomplete grid tags: need ModelPixelScale and "
      "ModelTiepoint, or ModelTransformation";
    return FAILED;
  }
  if (!std::isfinite(dx) || !std::isfinite(dy) || dx == 0.0 || dy == 0.0 ||
      !std::isfinite(x0) || !std::isfinite(y0)) {
    errStr = "invalid pixel size or tiepoint in the grid tags";
    return FAILED;
  }

  // Raster point (0, 0) is the upper-left corner of the first pixel
  // for PixelIsArea (the default), and its centre for PixelIsPoint.
  // MDV and world files use the centre.

  if (haveKeys &&
      keys.getShort(GTRasterTypeGeoKey, 1) == RASTER_PIXEL_IS_POINT) {
    result.startX = x0;
    result.startY = y0;
  } else {
    result.startX = x0 + dx / 2.0;
    result.startY = y0 + dy / 2.0;
  }
  result.dx = dx;
  result.dy = dy;

  if (!haveKeys) {
    // the caller supplies the projection and units
    result.description = "grid tags without GeoKeys";
    return FOUND;
  }

  // geographic or projected

  int modelType = keys.getShort(GTModelTypeGeoKey, 0);
  if (modelType == 0) {
    if (keys.has(ProjectedCSTypeGeoKey)) {
      modelType = MODEL_PROJECTED;
    } else if (keys.has(GeographicTypeGeoKey)) {
      modelType = MODEL_GEOGRAPHIC;
    }
  }

  if (modelType == MODEL_GEOGRAPHIC) {
    int angular = keys.getShort(GeogAngularUnitsGeoKey, 9102);
    if (angular != 9102) {
      errStr = "geographic angular units " + to_string(angular) +
        " are not supported (only degrees, 9102)";
      return FAILED;
    }
    int gcs = keys.getShort(GeographicTypeGeoKey, 0);
    result.proj.initLatlon();
    result.haveProjection = true;
    result.description = "geographic lat/lon";
    if (gcs != 0 && gcs != USER_DEFINED) {
      result.description += " (EPSG " + to_string(gcs) + ")";
    }
    if (!closeToWgs84(gcs)) {
      result.warnings.push_back
        ("Datum of EPSG " + to_string(gcs) + " is not WGS84; the image "
         "may be offset by up to a few hundred metres");
    }
    return FOUND;
  }

  if (modelType != MODEL_PROJECTED) {
    errStr = "model type " + to_string(modelType) +
      " is not supported (only geographic lat/lon)";
    return FAILED;
  }

  // Projected: name the system in the message, then reject it
  // (see the top of this file for why).

  int csCode = keys.getShort(ProjectedCSTypeGeoKey, USER_DEFINED);
  string system = "a projected coordinate system";
  if (csCode != USER_DEFINED) {
    system += " (EPSG " + to_string(csCode) + ")";
  }
  string citation = keys.getAscii(GTCitationGeoKey);
  if (!citation.empty()) {
    system += " (" + citation + ")";
  }
  errStr = "the image is in " + system + ". Only geographic lat/lon "
    "GeoTIFFs are supported: MDV projections use a spherical earth, so "
    "a projected image would be misplaced by up to tens of km. "
    "Reproject it to lat/lon: gdalwarp -t_srs EPSG:4326 in.tif out.tif";
  return FAILED;

}

#endif
