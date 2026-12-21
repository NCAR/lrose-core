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
// Image2Mdv.cc
//
// EOL, NCAR, P.O.Box 3000, Boulder, CO, 80307-3000, USA
//
// Dec 2026
//
/////////////////////////////////////////////////////////////
//
// Image2Mdv converts image files into MDV files holding one RGBA
// field (Mdvx::ENCODING_RGBA32). See Image2Mdv.hh.
//
/////////////////////////////////////////////////////////////

#include "Image2Mdv.hh"
#include <Mdv/DsMdvx.hh>
#include <Mdv/MdvxField.hh>
#include <didss/DsInputPath.hh>
#include <toolsa/DateTime.hh>
#include <toolsa/Path.hh>
#include <toolsa/pmu.h>
#include <toolsa/str.h>
#include <toolsa/umisc.h>
#include <QImage>
#include <QImageReader>
#include <QString>
#include <cerrno>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <vector>
#include <sys/stat.h>
#include <unistd.h>

using namespace std;

// Constructor

Image2Mdv::Image2Mdv(int argc, char **argv)

{

  OK = true;
  _progName = "Image2Mdv";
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
  // instead of on each file

  if (!_params.realtime_mode && _args.inputFileList.size() == 0) {
    cerr << "ERROR: " << _progName << endl;
    cerr << "  No images given. Use -f or -i, or set realtime_mode." << endl;
    OK = false;
  }

  if (_params.data_time_source == Params::SPECIFIED_TIME &&
      DateTime::parseDateTime(_params.specified_time) == DateTime::NEVER) {
    cerr << "ERROR: " << _progName << endl;
    cerr << "  Cannot parse specified_time: '"
         << _params.specified_time << "'" << endl;
    cerr << "  Format is 'yyyy mm dd hh mm ss'" << endl;
    OK = false;
  }

  MdvxProj proj;
  if (_initProj(proj)) {
    OK = false;
  }

  if (!OK) {
    return;
  }

  if (_params.realtime_mode) {
    PMU_auto_init(_progName.c_str(), _params.instance,
                  PROCMAP_REGISTER_INTERVAL);
  }

}

// destructor

Image2Mdv::~Image2Mdv()

{
  PMU_auto_unregister();
}

//////////////////////////////////////////////////
// Run

int Image2Mdv::Run()
{
  if (_params.realtime_mode) {
    return _runRealtime();
  }
  return _runFileList();
}

//////////////////////////////////////////////////
// Convert the images named on the command line.
// A failed image is reported and the rest are still converted.

int Image2Mdv::_runFileList()
{
  int iret = 0;
  for (size_t ii = 0; ii < _args.inputFileList.size(); ii++) {
    if (_processFile(_args.inputFileList[ii])) {
      cerr << "ERROR - Image2Mdv::_runFileList" << endl;
      cerr << "  Cannot convert image: " << _args.inputFileList[ii] << endl;
      iret = -1;
    }
  }
  return iret;
}

//////////////////////////////////////////////////
// Watch input_dir and convert each new image.
// DsInputPath::next() blocks until a file arrives, so this
// runs until the program is killed.

int Image2Mdv::_runRealtime()
{

  DsInputPath input(_progName,
                    _params.debug >= Params::DEBUG_VERBOSE,
                    _params.input_dir,
                    _params.max_realtime_valid_age,
                    PMU_auto_register,
                    false,  // no latest_data_info: plain image files
                    true);  // latest file only
  if (strlen(_params.file_extension) > 0) {
    input.setSearchExt(_params.file_extension);
  }

  PMU_auto_register("Waiting for data");

  const char *path;
  while ((path = input.next()) != NULL) {
    string imagePath(path);
    PMU_auto_register(("Processing " + imagePath).c_str());
    if (_processFile(imagePath)) {
      cerr << "ERROR - Image2Mdv::_runRealtime" << endl;
      cerr << "  Cannot convert image: " << imagePath << endl;
    }
    if (_params.erase_files) {
      if (unlink(imagePath.c_str())) {
        int errNum = errno;
        cerr << "WARNING - cannot erase file: " << imagePath << endl;
        cerr << "  " << strerror(errNum) << endl;
      }
    }
  }

  return 0;

}

//////////////////////////////////////////////////
// Convert one image. Returns 0 on success, -1 on failure.

int Image2Mdv::_processFile(const string &imagePath)
{

  if (_params.debug) {
    cerr << "Processing image: " << imagePath << endl;
  }

  QImageReader reader(QString::fromStdString(imagePath));
  QImage image = reader.read();
  if (image.isNull()) {
    cerr << "ERROR - Image2Mdv::_processFile" << endl;
    cerr << "  Cannot read image: " << imagePath << endl;
    cerr << "  " << reader.errorString().toStdString() << endl;
    string ext = Path(imagePath).getExt();
    if (ext == "tif" || ext == "tiff" || ext == "TIF" || ext == "TIFF") {
      cerr << "  TIFF needs the Qt imageformats plugins: package"
           << " qt6-qtimageformats or qt6-image-formats-plugins" << endl;
    }
    return -1;
  }

  // one 32-bit pixel layout, whatever the file held; non-premultiplied,
  // so the RGB values are stored as they are in the file

  image = image.convertToFormat(QImage::Format_ARGB32);

  if (_params.debug) {
    cerr << "  Image size: " << image.width() << " x "
         << image.height() << endl;
  }

  ImageGrid grid;
  if (_getGrid(imagePath, grid)) {
    return -1;
  }

  time_t dataTime = _getDataTime(imagePath);
  if (dataTime < 0) {
    return -1;
  }

  return _writeMdv(imagePath, image, grid, dataTime);

}

//////////////////////////////////////////////////
// Set up the projection from the params.
// Returns 0 on success, -1 on failure.

int Image2Mdv::_initProj(MdvxProj &proj) const
{

  const Params::proj_param_t &pp = _params.proj;
  double scale1 = (pp.param1 == 0.0 ? 1.0 : pp.param1);

  switch (_params.in_projection) {
    case Params::PROJ_LATLON:
      proj.initLatlon();
      break;
    case Params::PROJ_FLAT:
      proj.initFlat(pp.origin_lat, pp.origin_lon, pp.param1);
      break;
    case Params::PROJ_LAMBERT_CONF:
      proj.initLambertConf(pp.origin_lat, pp.origin_lon,
                           pp.param1, pp.param2);
      break;
    case Params::PROJ_MERCATOR:
      proj.initMercator(pp.origin_lat, pp.origin_lon);
      break;
    case Params::PROJ_POLAR_STEREO: {
      Mdvx::pole_type_t pole =
        (pp.param2 >= 0.0 ? Mdvx::POLE_NORTH : Mdvx::POLE_SOUTH);
      double scale3 = (pp.param3 == 0.0 ? 1.0 : pp.param3);
      proj.initPolarStereo(pp.param1, pole, scale3);
      // with no origin given, the grid is relative to the pole
      if (pp.origin_lat != 0.0 || pp.origin_lon != 0.0) {
        proj.setOffsetOrigin(pp.origin_lat, pp.origin_lon);
      }
      break;
    }
    case Params::PROJ_STEREOGRAPHIC:
      proj.initStereographic(pp.origin_lat, pp.origin_lon, scale1);
      break;
    case Params::PROJ_TRANS_MERCATOR:
      proj.initTransMercator(pp.origin_lat, pp.origin_lon, scale1);
      break;
    case Params::PROJ_ALBERS:
      proj.initAlbers(pp.origin_lat, pp.origin_lon, pp.param1, pp.param2);
      break;
    case Params::PROJ_LAMBERT_AZIM:
      proj.initLambertAzim(pp.origin_lat, pp.origin_lon);
      break;
    default:
      cerr << "ERROR - Image2Mdv::_initProj" << endl;
      cerr << "  Unsupported projection: " << _params.in_projection << endl;
      return -1;
  }

  return 0;

}

//////////////////////////////////////////////////
// Get the grid of an image: from its world file if there is one
// and use_world_file is set, else from the 'grid' param.
// Returns 0 on success, -1 on failure.

int Image2Mdv::_getGrid(const string &imagePath, ImageGrid &grid) const
{

  bool fromWorldFile = false;
  if (_params.use_world_file) {
    string worldPath = _findWorldFile(imagePath);
    if (worldPath.size() > 0) {
      if (_readWorldFile(worldPath, grid)) {
        return -1;
      }
      fromWorldFile = true;
      if (_params.debug) {
        cerr << "  Grid from world file: " << worldPath << endl;
      }
    }
  }

  if (!fromWorldFile) {
    grid.startX = _params.grid.start_x;
    grid.startY = _params.grid.start_y;
    grid.dx = _params.grid.dx;
    grid.dy = _params.grid.dy;
    if (_params.debug) {
      cerr << "  Grid from the 'grid' parameter" << endl;
    }
  }

  if (grid.dx == 0.0 || grid.dy == 0.0) {
    cerr << "ERROR - Image2Mdv::_getGrid" << endl;
    cerr << "  Pixel size is zero: dx = " << grid.dx
         << ", dy = " << grid.dy << endl;
    return -1;
  }

  return 0;

}

//////////////////////////////////////////////////
// Find the world file of an image, trying in turn:
//   name.<first and last letters of ext>w  (png -> pgw)
//   name.<ext>w                            (png -> pngw)
//   name.wld
// Returns the path, or an empty string if there is none.

string Image2Mdv::_findWorldFile(const string &imagePath)
{

  Path path(imagePath);
  string ext = path.getExt();
  string base = imagePath.substr(0, imagePath.size() - ext.size());
  if (ext.size() == 0) {
    // no extension; Path leaves no trailing '.'
    base = imagePath + ".";
  }

  // match the case of the image extension: .PNG -> .PGW
  bool upper = (ext.size() > 0 && isupper((unsigned char) ext[0]));
  string w = (upper ? "W" : "w");

  vector<string> candidates;
  if (ext.size() >= 2) {
    candidates.push_back(base + ext.substr(0, 1) +
                         ext.substr(ext.size() - 1) + w);
  }
  if (ext.size() > 0) {
    candidates.push_back(base + ext + w);
  }
  candidates.push_back(base + (upper ? "WLD" : "wld"));

  for (size_t ii = 0; ii < candidates.size(); ii++) {
    struct stat sbuf;
    if (stat(candidates[ii].c_str(), &sbuf) == 0 && S_ISREG(sbuf.st_mode)) {
      return candidates[ii];
    }
  }
  return "";

}

//////////////////////////////////////////////////
// Read a world file: six numbers, one a line:
//   x pixel size, row rotation, column rotation, y pixel size,
//   x and y of the centre of the upper-left pixel.
// Returns 0 on success, -1 on failure.

int Image2Mdv::_readWorldFile(const string &worldPath, ImageGrid &grid) const
{

  ifstream in(worldPath.c_str());
  double vals[6];
  for (int ii = 0; ii < 6; ii++) {
    if (!(in >> vals[ii])) {
      cerr << "ERROR - Image2Mdv::_readWorldFile" << endl;
      cerr << "  Cannot read 6 numbers from world file: "
           << worldPath << endl;
      return -1;
    }
  }

  // MDV grids are not rotated, so a rotated or skewed image
  // cannot be stored as it is

  if (vals[1] != 0.0 || vals[2] != 0.0) {
    cerr << "ERROR - Image2Mdv::_readWorldFile" << endl;
    cerr << "  Rotation terms are not zero in world file: "
         << worldPath << endl;
    cerr << "  Reproject the image to a north-up grid first." << endl;
    return -1;
  }

  grid.dx = vals[0];
  grid.dy = vals[3];
  grid.startX = vals[4];
  grid.startY = vals[5];

  if (_params.in_projection != Params::PROJ_LATLON &&
      _params.world_file_in_meters) {
    grid.dx /= 1000.0;
    grid.dy /= 1000.0;
    grid.startX /= 1000.0;
    grid.startY /= 1000.0;
  }

  return 0;

}

//////////////////////////////////////////////////
// Data time of an image. Returns -1 on failure.

time_t Image2Mdv::_getDataTime(const string &imagePath) const
{

  if (_params.data_time_source == Params::SPECIFIED_TIME) {
    // checked in the constructor
    return DateTime::parseDateTime(_params.specified_time);
  }

  struct stat sbuf;
  if (stat(imagePath.c_str(), &sbuf)) {
    int errNum = errno;
    cerr << "ERROR - Image2Mdv::_getDataTime" << endl;
    cerr << "  Cannot stat image: " << imagePath << endl;
    cerr << "  " << strerror(errNum) << endl;
    return -1;
  }
  return sbuf.st_mtime;

}

//////////////////////////////////////////////////
// Build the RGBA field and write the MDV file.
// Returns 0 on success, -1 on failure.

int Image2Mdv::_writeMdv(const string &imagePath, const QImage &image,
                         const ImageGrid &grid, time_t dataTime)
{

  int nx = image.width();
  int ny = image.height();

  // Mdvx falls back to NetCDF, which cannot hold RGBA (see below),
  // for files of 2 GB or more and for data times from 2038 on

  if ((double) nx * ny * 4.0 >= (double) SI32_MAX) {
    cerr << "ERROR - Image2Mdv::_writeMdv" << endl;
    cerr << "  Image too large for an MDV file: "
         << nx << " x " << ny << endl;
    return -1;
  }
  if (DateTime(dataTime).getYear() >= 2038) {
    cerr << "ERROR - Image2Mdv::_writeMdv" << endl;
    cerr << "  Data time must be before 2038 for an MDV file: "
         << DateTime::strm(dataTime) << endl;
    return -1;
  }

  // MDV grids run from the south-west corner, with positive dx and
  // dy, and minx/miny at the centre of that corner's cell. Images
  // usually start at the north-west corner (negative dy), so the
  // rows are reversed; a negative dx reverses the columns.

  bool flipRows = (grid.dy < 0.0);
  bool flipCols = (grid.dx < 0.0);
  double dx = fabs(grid.dx);
  double dy = fabs(grid.dy);
  double minx = (flipCols ? grid.startX + (nx - 1) * grid.dx : grid.startX);
  double miny = (flipRows ? grid.startY + (ny - 1) * grid.dy : grid.startY);

  // pack the pixels as MDV RGBA32 cells: R in the low byte, then
  // G, B and A (see MdvGetR() etc. in Mdvx_enums.hh)

  int transR = _params.RGB_transparent_value.rval;
  int transG = _params.RGB_transparent_value.gval;
  int transB = _params.RGB_transparent_value.bval;

  vector<ui32> cells((size_t) nx * ny);
  for (int iy = 0; iy < ny; iy++) {
    const QRgb *line = (const QRgb *) image.constScanLine(iy);
    int outRow = (flipRows ? ny - 1 - iy : iy);
    for (int ix = 0; ix < nx; ix++) {
      QRgb pix = line[ix];
      ui32 rr = qRed(pix), gg = qGreen(pix), bb = qBlue(pix);
      double alpha = (_params.use_image_alpha ? qAlpha(pix) : 255);
      ui32 aa = (ui32) floor(alpha * _params.default_alpha + 0.5);
      if (_params.set_RGB_transparent &&
          (int) rr == transR && (int) gg == transG && (int) bb == transB) {
        aa = 0;
      }
      int outCol = (flipCols ? nx - 1 - ix : ix);
      cells[(size_t) outRow * nx + outCol] =
        rr | (gg << 8) | (bb << 16) | (aa << 24);
    }
  }

  // projection and grid

  MdvxProj proj;
  if (_initProj(proj)) {
    return -1;
  }
  proj.setGrid(nx, ny, dx, dy, minx, miny);

  // field header

  Mdvx::field_header_t fhdr;
  memset(&fhdr, 0, sizeof(fhdr));
  proj.syncToFieldHdr(fhdr);
  fhdr.nz = 1;
  fhdr.grid_dz = 0.0;
  fhdr.grid_minz = 0.0;
  fhdr.native_vlevel_type = Mdvx::VERT_EARTH_IMAGE;
  fhdr.vlevel_type = Mdvx::VERT_EARTH_IMAGE;
  fhdr.dz_constant = true;
  fhdr.encoding_type = Mdvx::ENCODING_RGBA32;
  fhdr.data_element_nbytes = 4;
  fhdr.volume_size = nx * ny * 4;
  fhdr.compression_type = Mdvx::COMPRESSION_NONE;
  fhdr.transform_type = Mdvx::DATA_TRANSFORM_NONE;
  fhdr.scaling_type = Mdvx::SCALING_NONE;
  fhdr.scale = 1.0;
  fhdr.bias = 0.0;
  fhdr.bad_data_value = (fl32) (ui32) _params.missing_data_color;
  fhdr.missing_data_value = (fl32) (ui32) _params.missing_data_color;
  STRncopy(fhdr.field_name, _params.field_name, MDV_SHORT_FIELD_LEN);
  STRncopy(fhdr.field_name_long, _params.field_name_long, MDV_LONG_FIELD_LEN);
  STRncopy(fhdr.units, _params.field_units, MDV_UNITS_LEN);
  STRncopy(fhdr.transform, "From Image", MDV_TRANSFORM_LEN);

  Mdvx::vlevel_header_t vhdr;
  memset(&vhdr, 0, sizeof(vhdr));
  vhdr.level[0] = 0.0;
  vhdr.type[0] = Mdvx::VERT_EARTH_IMAGE;

  // min and max mean nothing for packed colours

  MdvxField *field = new MdvxField(fhdr, vhdr, cells.data(),
                                   false,  // init with missing
                                   false); // compute min and max
  if (_params.write_compressed_images) {
    field->requestCompression(Mdvx::COMPRESSION_GZIP);
  }

  // master header

  Mdvx::master_header_t mhdr;
  memset(&mhdr, 0, sizeof(mhdr));
  mhdr.time_gen = time(NULL);
  mhdr.time_begin = dataTime;
  mhdr.time_end = dataTime;
  mhdr.time_centroid = dataTime;
  mhdr.time_expire = dataTime + _params.valid_period_secs;
  mhdr.num_data_times = 1;
  mhdr.data_dimension = 2;
  mhdr.data_collection_type = Mdvx::DATA_GRAPHIC;
  mhdr.native_vlevel_type = Mdvx::VERT_EARTH_IMAGE;
  mhdr.vlevel_type = Mdvx::VERT_EARTH_IMAGE;
  mhdr.vlevel_included = FALSE;
  mhdr.grid_orientation = Mdvx::ORIENT_SN_WE;
  mhdr.data_ordering = Mdvx::ORDER_XYZ;
  mhdr.field_grids_differ = FALSE;
  mhdr.max_nx = nx;
  mhdr.max_ny = ny;
  mhdr.max_nz = 1;

  DsMdvx mdvx;
  mdvx.setMasterHeader(mhdr);
  mdvx.setDataSetName(Path(imagePath).getFile().c_str());
  mdvx.setDataSetSource(imagePath.c_str());
  mdvx.setDataSetInfo("Image converted by Image2Mdv");
  mdvx.addField(field); // mdvx owns the field

  if (_params.write_ldata_info) {
    mdvx.setWriteLdataInfo();
  } else {
    mdvx.clearWriteLdataInfo();
  }

  // Write native MDV. Mdvx writes NetCDF unless MDV_WRITE_FORMAT
  // says otherwise (it resets the format before each write, so
  // setWriteFormat() alone is not enough), and the NetCDF translation
  // stores an RGBA32 field as FLOAT32, which corrupts the packed
  // colours. The program is single threaded, so setting the
  // process-wide directive here is safe; the same approach as MdvSim.

  if (setenv("MDV_WRITE_FORMAT", "FORMAT_MDV", 1)) {
    int errNum = errno;
    cerr << "ERROR - Image2Mdv::_writeMdv" << endl;
    cerr << "  Cannot select MDV output format: " << strerror(errNum) << endl;
    return -1;
  }
  mdvx.setWriteFormat(Mdvx::FORMAT_MDV);

  int iret;
  if (_args.outputPath.size() > 0) {
    iret = mdvx.writeToPath(_args.outputPath);
  } else {
    iret = mdvx.writeToDir(_params.output_dir);
  }
  if (iret) {
    cerr << "ERROR - Image2Mdv::_writeMdv" << endl;
    cerr << mdvx.getErrStr() << endl;
    return -1;
  }

  if (_params.debug) {
    cerr << "  Grid: nx, ny = " << nx << ", " << ny
         << "; minx, miny = " << minx << ", " << miny
         << "; dx, dy = " << dx << ", " << dy << endl;
    cerr << "  Wrote: "
         << (_args.outputPath.size() > 0 ?
             _args.outputPath : mdvx.getPathInUse()) << endl;
  }

  return 0;

}
