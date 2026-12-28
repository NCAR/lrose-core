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
// Mdv2Image.cc
//
// EOL, NCAR, P.O.Box 3000, Boulder, CO, 80307-3000, USA
//
// Dec 2026
//
/////////////////////////////////////////////////////////////
//
// Mdv2Image writes each plane of each field of an MDV file as an
// image. See Mdv2Image.hh.
//
/////////////////////////////////////////////////////////////

#include "Mdv2Image.hh"
#include "TiffWriter.hh"
#include <Mdv/DsMdvx.hh>
#include <Mdv/MdvxField.hh>
#include <toolsa/DateTime.hh>
#include <toolsa/file_io.h>
#include <toolsa/umisc.h>
#include <QImage>
#include <QImageWriter>
#include <QByteArray>
#include <QString>
#include <cerrno>
#include <cmath>
#include <cstring>
#include <fstream>
#include <vector>
#include <sys/stat.h>

using namespace std;

// Constructor

Mdv2Image::Mdv2Image(int argc, char **argv)

{

  OK = true;
  _dataTime = 0;
  _progName = "Mdv2Image";
  ucopyright(_progName.c_str());

  if (_args.parse(argc, argv, _progName)) {
    cerr << "ERROR: " << _progName << endl;
    cerr << "Problem with command line args." << endl;
    OK = false;
    return;
  }

  _paramsPath = (char *) "unknown";
  if (_params.loadFromArgs(argc, argv,
                           _args.override.list, &_paramsPath)) {
    cerr << "ERROR: " << _progName << endl;
    cerr << "Problem with TDRP parameters." << endl;
    OK = false;
    return;
  }

  // check the parameters now, so that a bad setting fails at once
  
  _readSearchTime = DateTime::parseDateTime(_params.read_search_time);
  if (_params.specify_file_by_time &&
      _params.read_search_mode != Params::READ_LATEST &&
      _readSearchTime == DateTime::NEVER) {
    cerr << "ERROR: " << _progName << endl;
    cerr << "  Cannot parse read_search_time: '"
         << _params.read_search_time << "'" << endl;
    cerr << "  Format is 'yyyy mm dd hh mm ss'" << endl;
    OK = false;
  }

  QByteArray format = QByteArray(_params.image_type).toLower();
  if (!_useTiffWriter() &&
      !QImageWriter::supportedImageFormats().contains(format)) {
    cerr << "ERROR: " << _progName << endl;
    cerr << "  Image type not supported by Qt here: "
         << _params.image_type << endl;
    cerr << "  Supported:";
    for (const QByteArray &fmt : QImageWriter::supportedImageFormats()) {
      cerr << " " << fmt.toStdString();
    }
    cerr << endl;
    if (format == "tif" || format == "tiff") {
      cerr << "  TIFF needs the Qt imageformats plugins: package"
           << " qt6-qtimageformats or qt6-image-formats-plugins" << endl;
    }
    OK = false;
  }

}

// destructor

Mdv2Image::~Mdv2Image()

{
}

//////////////////////////////////////////////////
// Run

int Mdv2Image::Run()
{

  // reads by time: one volume

  if (_params.specify_file_by_time) {
    DsMdvx mdvx;
    mdvx.setReadTime((Mdvx::read_search_mode_t) _params.read_search_mode,
                     _params.url,
                     _params.read_search_margin,
                     _readSearchTime,
                     _params.read_forecast_lead_time);
    _setupRead(mdvx);
    return _processVolume(mdvx);
  }

  // reads by path: the files from -f, else 'path'.
  // A failed file is reported and the rest are still converted.

  vector<string> paths = _args.inputFileList;
  if (paths.size() == 0) {
    paths.push_back(_params.path);
  }

  int iret = 0;
  for (size_t ii = 0; ii < paths.size(); ii++) {
    DsMdvx mdvx;
    mdvx.setReadPath(paths[ii]);
    _setupRead(mdvx);
    if (_processVolume(mdvx)) {
      cerr << "ERROR - Mdv2Image::Run" << endl;
      cerr << "  Cannot convert file: " << paths[ii] << endl;
      iret = -1;
    }
  }
  return iret;

}

//////////////////////////////////////////////////
// Set the read options from the params

void Mdv2Image::_setupRead(DsMdvx &mdvx) const
{

  if (_params.debug >= Params::DEBUG_VERBOSE) {
    mdvx.setDebug();
  }

  // read as stored, uncompressed: data fields are converted to
  // float afterwards; RGBA fields cannot be converted

  mdvx.setReadEncodingType(Mdvx::ENCODING_ASIS);
  mdvx.setReadCompressionType(Mdvx::COMPRESSION_NONE);

  if (_params.read_set_field_names) {
    for (int ii = 0; ii < _params.read_field_names_n; ii++) {
      mdvx.addReadField(_params._read_field_names[ii]);
    }
  } else if (_params.read_set_field_nums) {
    for (int ii = 0; ii < _params.read_field_nums_n; ii++) {
      mdvx.addReadField(_params._read_field_nums[ii]);
    }
  }

  if (_params.read_set_horiz_limits) {
    mdvx.setReadHorizLimits(_params.read_horiz_limits.min_lat,
                            _params.read_horiz_limits.min_lon,
                            _params.read_horiz_limits.max_lat,
                            _params.read_horiz_limits.max_lon);
  }

  if (_params.read_set_vlevel_limits) {
    mdvx.setReadVlevelLimits(_params.read_lower_vlevel,
                             _params.read_upper_vlevel);
  } else if (_params.read_set_plane_num_limits) {
    mdvx.setReadPlaneNumLimits(_params.read_lower_plane_num,
                               _params.read_upper_plane_num);
  }

  if (_params.read_composite) {
    mdvx.setReadComposite();
  }

  if (_params.read_set_decimation) {
    mdvx.setReadDecimate(_params.decimation_max_nxy);
  }

  if (_params.debug >= Params::DEBUG_VERBOSE) {
    mdvx.printReadRequest(cerr);
  }

}

//////////////////////////////////////////////////
// Read a volume and write its fields as images.
// Returns 0 on success, -1 on failure.

int Mdv2Image::_processVolume(DsMdvx &mdvx)
{

  if (mdvx.readVolume()) {
    cerr << "ERROR - Mdv2Image::_processVolume" << endl;
    cerr << mdvx.getErrStr() << endl;
    return -1;
  }

  if (_params.debug) {
    cerr << "Read file: " << mdvx.getPathInUse() << endl;
  }

  _dataTime = mdvx.getMasterHeader().time_centroid;

  int iret = 0;
  for (size_t ifield = 0; ifield < mdvx.getNFields(); ifield++) {
    if (_writeField(*mdvx.getField(ifield))) {
      iret = -1;
    }
  }
  return iret;

}

//////////////////////////////////////////////////
// Write one image per plane of a field.
// Returns 0 on success, -1 on failure.

int Mdv2Image::_writeField(MdvxField &field)
{

  const Mdvx::field_header_t &fhdr0 = field.getFieldHeader();
  bool isRgba = (fhdr0.encoding_type == Mdvx::ENCODING_RGBA32);

  // data fields as uncompressed floats; RGBA stays as it is

  if (!isRgba) {
    if (field.convertType(Mdvx::ENCODING_FLOAT32, Mdvx::COMPRESSION_NONE)) {
      cerr << "ERROR - Mdv2Image::_writeField" << endl;
      cerr << field.getErrStr() << endl;
      return -1;
    }
    if (_params.read_transform_to_linear &&
        field.getFieldHeader().transform_type == Mdvx::DATA_TRANSFORM_LOG) {
      if (field.transform2Linear()) {
        cerr << "WARNING - Mdv2Image::_writeField" << endl;
        cerr << field.getErrStr() << endl;
      }
    }
  }

  const Mdvx::field_header_t &fhdr = field.getFieldHeader();
  const ColorMap *cmap = (isRgba ? NULL : &_getColorMap(field));

  int iret = 0;
  for (int plane = 0; plane < fhdr.nz; plane++) {
    QImage image(fhdr.nx, fhdr.ny, QImage::Format_ARGB32);
    if (isRgba) {
      _fillRgba(field, plane, image);
    } else {
      _fillData(field, plane, *cmap, image);
    }
    if (_writeImage(field, plane, image)) {
      iret = -1;
    }
  }
  return iret;

}

//////////////////////////////////////////////////
// Copy an RGBA plane into the image.
// MDV rows run south to north, image rows top down, so rows are
// reversed. MDV cells hold R in the low byte (MdvGetR() etc.);
// QImage ARGB32 pixels are 0xAARRGGBB, non-premultiplied.

void Mdv2Image::_fillRgba(const MdvxField &field, int plane,
                          QImage &image) const
{
  const Mdvx::field_header_t &fhdr = field.getFieldHeader();
  int nx = fhdr.nx, ny = fhdr.ny;
  const ui32 *cells = (const ui32 *) field.getVol() + (size_t) plane * nx * ny;
  for (int iy = 0; iy < ny; iy++) {
    QRgb *line = (QRgb *) image.scanLine(ny - 1 - iy);
    const ui32 *row = cells + (size_t) iy * nx;
    for (int ix = 0; ix < nx; ix++) {
      ui32 cell = row[ix];
      line[ix] = qRgba(cell & 0xff, (cell >> 8) & 0xff,
                       (cell >> 16) & 0xff, (cell >> 24) & 0xff);
    }
  }
}

//////////////////////////////////////////////////
// Colour a float data plane into the image.
// Missing and bad data, and values outside the colour scale, are
// transparent, as in the displays.

void Mdv2Image::_fillData(const MdvxField &field, int plane,
                          const ColorMap &cmap, QImage &image) const
{
  const Mdvx::field_header_t &fhdr = field.getFieldHeader();
  int nx = fhdr.nx, ny = fhdr.ny;
  fl32 missing = fhdr.missing_data_value;
  fl32 bad = fhdr.bad_data_value;
  const fl32 *vals = (const fl32 *) field.getVol() + (size_t) plane * nx * ny;
  for (int iy = 0; iy < ny; iy++) {
    QRgb *line = (QRgb *) image.scanLine(ny - 1 - iy);
    const fl32 *row = vals + (size_t) iy * nx;
    for (int ix = 0; ix < nx; ix++) {
      fl32 val = row[ix];
      if (val == missing || val == bad || !std::isfinite(val) ||
          !cmap.withinValidRange(val)) {
        line[ix] = qRgba(0, 0, 0, 0);
      } else {
        int red, green, blue;
        cmap.dataColor(val, red, green, blue);
        line[ix] = qRgba(red, green, blue, 255);
      }
    }
  }
}

//////////////////////////////////////////////////
// Colour map for a data field: from its entry in color_scales, or
// else a rainbow over the field's data range. Cached by field name,
// so each file is read once.

const ColorMap &Mdv2Image::_getColorMap(const MdvxField &field)
{

  const Mdvx::field_header_t &fhdr = field.getFieldHeader();
  string name = fhdr.field_name;
  map<string, ColorMap>::iterator it = _colorMaps.find(name);
  if (it != _colorMaps.end()) {
    return it->second;
  }

  for (int ii = 0; ii < _params.color_scales_n; ii++) {
    if (name == _params._color_scales[ii].field_name) {
      string path = string(_params.color_scale_dir) + "/" +
        _params._color_scales[ii].color_file;
      ColorMap cmap;
      if (cmap.readMap(path) == 0) {
        if (_params.debug) {
          cerr << "  Field " << name << ": colour scale " << path << endl;
        }
        return _colorMaps[name] = cmap;
      }
      cerr << "WARNING - Mdv2Image: cannot read colour scale: "
           << path << endl;
      break;
    }
  }

  // fallback: rainbow over the data range. The colour map leaves
  // out its top value, so the range is widened slightly to keep
  // the maximum.

  double minVal = fhdr.min_value, maxVal = fhdr.max_value;
  if (!(maxVal > minVal)) {
    maxVal = minVal + 1.0;
  }
  maxVal += (maxVal - minVal) * 1.0e-4;
  cerr << "WARNING - Mdv2Image: no colour scale for field " << name
       << ", using a rainbow from " << minVal << " to " << maxVal << endl;
  return _colorMaps[name] = ColorMap(minVal, maxVal);

}

//////////////////////////////////////////////////
// Scale the image if requested, and write it, with its world file.
// Returns 0 on success, -1 on failure.

int Mdv2Image::_writeImage(const MdvxField &field, int plane,
                           QImage &image) const
{

  // scale to the requested height, keeping the aspect ratio.
  // RGBA images are smoothed; data images use the nearest cell, so
  // that only colours of the scale appear.

  if (_params.height > 0 && _params.height != image.height()) {
    int height = _params.height;
    int width = (int) floor((double) image.width() * height /
                            image.height() + 0.5);
    if (width < 1) {
      width = 1;
    }
    bool isRgba =
      (field.getFieldHeader().encoding_type == Mdvx::ENCODING_RGBA32);
    image = image.scaled(width, height, Qt::IgnoreAspectRatio,
                         isRgba ? Qt::SmoothTransformation :
                         Qt::FastTransformation);
  }

  // ensure the output directory exists

  if (ta_makedir_recurse(_params.output_dir)) {
    int errNum = errno;
    cerr << "ERROR - Mdv2Image::_writeImage" << endl;
    cerr << "  Cannot create output dir: " << _params.output_dir << endl;
    cerr << "  " << strerror(errNum) << endl;
    return -1;
  }

  string path = _buildFileName(field, plane);
  const Mdvx::field_header_t &fhdr = field.getFieldHeader();

  if (_useTiffWriter()) {
    // GeoTIFF tags for lat/lon grids only; see TiffWriter.hh
    TiffWriter::LatLonGrid grid;
    bool tagged = (_params.write_geotiff_tags &&
                   fhdr.proj_type == Mdvx::PROJ_LATLON);
    if (tagged) {
      double ulx, uly;
      _imageGrid(fhdr, image.width(), image.height(),
                 grid.dLon, grid.dLat, ulx, uly);
      grid.westEdge = ulx - grid.dLon / 2.0;
      grid.northEdge = uly + grid.dLat / 2.0;
    }
    string errStr;
    if (TiffWriter::write(image, path, tagged ? &grid : nullptr, errStr)) {
      cerr << "ERROR - Mdv2Image::_writeImage" << endl;
      cerr << "  Cannot write image: " << path << endl;
      cerr << "  " << errStr << endl;
      return -1;
    }
    if (_params.debug && tagged) {
      cerr << "  GeoTIFF tags: lat/lon (EPSG 4326)" << endl;
    }
  } else if (!image.save(QString::fromStdString(path), _params.image_type)) {
    cerr << "ERROR - Mdv2Image::_writeImage" << endl;
    cerr << "  Cannot write image: " << path << endl;
    return -1;
  }
  if (_params.debug) {
    cerr << "  Wrote: " << path << " (" << image.width() << " x "
         << image.height() << ")" << endl;
  }

  if (_params.write_world_file) {
    return _writeWorldFile(field, path, image.width(), image.height());
  }
  return 0;

}

//////////////////////////////////////////////////
// Write the world file of an image: pixel size, two zero rotation
// terms, and the centre of the upper-left pixel, from the field's
// grid and the image size. The inverse of Image2Mdv's reading.
// Returns 0 on success, -1 on failure.

int Mdv2Image::_writeWorldFile(const MdvxField &field, const string &imagePath,
                               int width, int height) const
{

  const Mdvx::field_header_t &fhdr = field.getFieldHeader();

  // only for grids on the earth's surface

  switch (fhdr.proj_type) {
    case Mdvx::PROJ_POLAR_RADAR:
    case Mdvx::PROJ_RHI_RADAR:
    case Mdvx::PROJ_RADIAL:
    case Mdvx::PROJ_VSECTION:
    case Mdvx::PROJ_TIME_HEIGHT:
      if (_params.debug) {
        cerr << "  No world file for this projection: "
             << Mdvx::projType2Str(fhdr.proj_type) << endl;
      }
      return 0;
    default:
      break;
  }

  double dxImg, dyImg, ulx, uly;
  _imageGrid(fhdr, width, height, dxImg, dyImg, ulx, uly);

  double mult = 1.0;
  if (fhdr.proj_type != Mdvx::PROJ_LATLON && _params.world_file_in_meters) {
    mult = 1000.0;
  }

  // world file extension: first and last letters of the image
  // extension, plus 'w' (png -> pgw)

  string ext = _params.image_type;
  string base = imagePath.substr(0, imagePath.size() - ext.size());
  string worldPath = base + ext.substr(0, 1) + ext.substr(ext.size() - 1) + "w";

  ofstream out(worldPath.c_str());
  out.precision(12);
  out << dxImg * mult << "\n0.0\n0.0\n" << -dyImg * mult << "\n"
      << ulx * mult << "\n" << uly * mult << "\n";
  out.close();
  if (!out) {
    cerr << "ERROR - Mdv2Image::_writeWorldFile" << endl;
    cerr << "  Cannot write world file: " << worldPath << endl;
    return -1;
  }
  if (_params.debug >= Params::DEBUG_VERBOSE) {
    cerr << "  Wrote: " << worldPath << endl;
  }
  return 0;

}

//////////////////////////////////////////////////
// The grid of a (possibly scaled) image of a field: the pixel size,
// and the centre of the upper-left pixel, in grid units. The grid
// covers the same area as the field's cells; minx, miny are cell
// centres.

void Mdv2Image::_imageGrid(const Mdvx::field_header_t &fhdr,
                           int width, int height,
                           double &dx, double &dy,
                           double &ulx, double &uly)
{
  dx = fhdr.nx * fhdr.grid_dx / width;
  dy = fhdr.ny * fhdr.grid_dy / height;
  double westEdge = fhdr.grid_minx - fhdr.grid_dx / 2.0;
  double northEdge = fhdr.grid_miny + (fhdr.ny - 0.5) * fhdr.grid_dy;
  ulx = westEdge + dx / 2.0;
  uly = northEdge - dy / 2.0;
}

//////////////////////////////////////////////////
// TIFFs are written with libtiff, if the build has it, so that
// GeoTIFF tags can be added; other formats with Qt.

bool Mdv2Image::_useTiffWriter() const
{
  QByteArray format = QByteArray(_params.image_type).toLower();
  return (format == "tif" || format == "tiff") && TiffWriter::available();
}

//////////////////////////////////////////////////
// Output file name: dir/field[_yyyymmddhhmmss][_plane].type

string Mdv2Image::_buildFileName(const MdvxField &field, int plane) const
{

  const Mdvx::field_header_t &fhdr = field.getFieldHeader();

  string name = _params.output_dir;
  if (name.size() > 0 && name[name.size() - 1] != '/') {
    name += "/";
  }
  name += fhdr.field_name;

  if (_params.include_time_in_fname) {
    DateTime dtime(_dataTime);
    char timeStr[64];
    snprintf(timeStr, sizeof(timeStr), "_%.4d%.2d%.2d%.2d%.2d%.2d",
             dtime.getYear(), dtime.getMonth(), dtime.getDay(),
             dtime.getHour(), dtime.getMin(), dtime.getSec());
    name += timeStr;
  }

  if (fhdr.nz > 1) {
    char planeStr[32];
    snprintf(planeStr, sizeof(planeStr), "_%d", plane);
    name += planeStr;
  }

  name += ".";
  name += _params.image_type;
  return name;

}
