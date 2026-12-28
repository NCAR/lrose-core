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
//////////////////////////////////////////////////////////////////////////
// ModelProfile.cc
//
// Model data for TitanDP: temperature profile and layer-mean winds.
//
// EOL, NCAR, Boulder CO
//
// Dec 2026
//
// Mike Dixon
//
//////////////////////////////////////////////////////////////////////////

#include "ModelProfile.hh"
#include <Mdv/MdvxTimeList.hh>
#include <toolsa/DateTime.hh>
#include <toolsa/pmu.h>
#include <toolsa/umisc.h>
#include <cmath>
#include <iostream>
using namespace std;

// Constructor

ModelProfile::ModelProfile(const string &prog_name, const Params &params) :
        Worker(prog_name, params)
{
  _inputMdvx = nullptr;
  _readTime = 0;
  _readOk = false;
  _uField = nullptr;
  _vField = nullptr;
  _windsFromInput = false;
  _tempField = nullptr;
  _tempFromInput = false;
  _tempIsKelvin = false;
  loadStandardAtmosphere(_scanProfile);
}

// destructor

ModelProfile::~ModelProfile()
{
}

/////////////////////////////////////////////////////////
// Set (or unset) the in-memory input volume.
// Fields taken from the previous volume are dropped, since that
// volume is about to be cleared.

void ModelProfile::setInputVolume(const DsMdvx *inputMdvx)
{
  if (_windsFromInput) {
    _clearWinds();
  }
  if (_tempFromInput) {
    _clearTemp();
  }
  _inputMdvx = inputMdvx;
}

/////////////////////////////////////////////////////////
// The ICAO standard atmosphere: the default specified_sounding of
// Titan v5, so that TitanDP without model temperature gives the same
// freezing level and hail metrics as v5.

void ModelProfile::loadStandardAtmosphere(TempProfile &profile)
{
  // height (km), temperature (C), pressure (hPa)
  static const double icao[4][3] = {
    { -0.61, 19.0, 1089.0 },
    { 11.0, -56.5, 226.32 },
    { 20.0, -56.5, 54.75 },
    { 32.0, -44.5, 8.68 }
  };
  profile.clear();
  for (int ii = 0; ii < 4; ii++) {
    TempProfile::PointVal point;
    point.setHtKm(icao[ii][0]);
    point.setTmpC(icao[ii][1]);
    point.setPressHpa(icao[ii][2]);
    profile.addPoint(point);
  }
  profile.prepareForUse();
}

/////////////////////////////////////////////////////////
// What is needed

bool ModelProfile::_wantWinds() const
{
  return _params.override_early_storm_motion_using_model_winds;
}

bool ModelProfile::_wantTemp() const
{
  return _params.use_model_temperature;
}

/////////////////////////////////////////////////////////
// The input volume in memory, if it is the one for this scan. The
// scan time is the volume's time_centroid (Identify), so this is
// exact.

const DsMdvx *ModelProfile::_getInputData(time_t scanTime) const
{
  if (_inputMdvx != nullptr &&
      _inputMdvx->getMasterHeader().time_centroid == scanTime) {
    return _inputMdvx;
  }
  return nullptr;
}

/////////////////////////////////////////////////////////
// Fields in _readMdvx are about to be replaced

void ModelProfile::_dropReadFields()
{
  if (!_windsFromInput) {
    _clearWinds();
  }
  if (!_tempFromInput) {
    _clearTemp();
  }
}

/////////////////////////////////////////////////////////
// Read the model fields in use (winds and/or temperature) from
// model_data_url, closest in time to the scan. In realtime mode, wait
// up to model_data_realtime_wait_secs after the scan time for the
// data to arrive. The file is only read again when the closest file
// changes, since model data is updated much less often than radar
// scans. Returns nullptr on failure.

const DsMdvx *ModelProfile::_readModelData(time_t scanTime)
{

  time_t modelTime = 0;
  while (true) {
    MdvxTimeList timeList;
    timeList.setModeClosest(_params.model_data_url, scanTime,
                            _params.model_data_search_margin_secs);
    if (timeList.compile() == 0 && timeList.getValidTimes().size() > 0) {
      modelTime = timeList.getValidTimes()[0];
      break;
    }
    double delaySecs = (double) time(nullptr) - (double) scanTime;
    if (_params.mode != Params::REALTIME ||
        delaySecs > _params.model_data_realtime_wait_secs) {
      cerr << "ERROR - ModelProfile::_readModelData" << endl;
      cerr << "  Cannot find model data within search margin" << endl;
      cerr << "  URL: " << _params.model_data_url << endl;
      cerr << "  Scan time: " << DateTime::strm(scanTime) << endl;
      cerr << "  Search margin (secs): "
           << _params.model_data_search_margin_secs << endl;
      cerr << timeList.getErrStr() << endl;
      return nullptr;
    }
    PMU_auto_register("Waiting for model data");
    umsleep(2000);
  }

  // same file as last time?

  if (_readOk && _readUrl == _params.model_data_url &&
      _readTime == modelTime) {
    return &_readMdvx;
  }

  _dropReadFields();
  _readOk = false;
  _readMdvx.clearRead();
  _readMdvx.setReadTime(Mdvx::READ_CLOSEST, _params.model_data_url,
                        _params.model_data_search_margin_secs, modelTime);
  if (_wantWinds()) {
    _readMdvx.addReadField(_params.model_u_field_name);
    _readMdvx.addReadField(_params.model_v_field_name);
  }
  if (_wantTemp()) {
    _readMdvx.addReadField(_params.model_temp_field_name);
  }
  _readMdvx.setReadEncodingType(Mdvx::ENCODING_FLOAT32);
  _readMdvx.setReadCompressionType(Mdvx::COMPRESSION_NONE);

  if (_readMdvx.readVolume()) {
    cerr << "ERROR - ModelProfile::_readModelData" << endl;
    cerr << "  Cannot read model data" << endl;
    cerr << "  URL: " << _params.model_data_url << endl;
    cerr << "  Model time: " << DateTime::strm(modelTime) << endl;
    cerr << _readMdvx.getErrStr() << endl;
    return nullptr;
  }

  _readOk = true;
  _readUrl = _params.model_data_url;
  _readTime = modelTime;
  return &_readMdvx;

}

/////////////////////////////////////////////////////////
// Read U/V from the input volume at input_url, for a scan that is
// being tracked again. The scan time is the volume's time_centroid,
// so the search margin is 0. Returns nullptr on failure.

const DsMdvx *ModelProfile::_readInputWinds(time_t scanTime)
{

  _dropReadFields();
  _readOk = false;
  _readUrl.clear();

  _readMdvx.clearRead();
  _readMdvx.setReadTime(Mdvx::READ_CLOSEST, _params.input_url, 0, scanTime);
  _readMdvx.addReadField(_params.model_u_field_name);
  _readMdvx.addReadField(_params.model_v_field_name);
  _readMdvx.setReadEncodingType(Mdvx::ENCODING_FLOAT32);
  _readMdvx.setReadCompressionType(Mdvx::COMPRESSION_NONE);

  if (_readMdvx.readVolume()) {
    cerr << "ERROR - ModelProfile::_readInputWinds" << endl;
    cerr << "  Cannot read U/V winds from input volume" << endl;
    cerr << "  URL: " << _params.input_url << endl;
    cerr << "  Scan time: " << DateTime::strm(scanTime) << endl;
    cerr << _readMdvx.getErrStr() << endl;
    return nullptr;
  }

  MdvxField *uField = _readMdvx.getField(_params.model_u_field_name);
  MdvxField *vField = _readMdvx.getField(_params.model_v_field_name);
  if (uField != nullptr && vField != nullptr) {
    _matchInputVlevels(uField, vField);
  }

  return &_readMdvx;

}

/////////////////////////////////////////////////////////
// Put U/V read from input_url onto the vertical levels that InputMdv
// gives them when it reads the whole volume (InputMdv::_setDzConstant),
// so a retracked scan sees the same winds as in real time.
// In the automatic case InputMdv remaps every field to the levels of
// DBZ made constant; U/V written with DBZ on the same native levels
// give the same result when made constant themselves.

void ModelProfile::_matchInputVlevels(MdvxField *uField,
                                      MdvxField *vField)
{

  if (_params.remap_z_to_constant_grid) {
    uField->remapVlevels(_params.remap_z_grid.nz,
                         _params.remap_z_grid.minz,
                         _params.remap_z_grid.dz);
    vField->remapVlevels(_params.remap_z_grid.nz,
                         _params.remap_z_grid.minz,
                         _params.remap_z_grid.dz);
  } else {
    uField->setDzConstant();
    const Mdvx::field_header_t &uFhdr = uField->getFieldHeader();
    vField->remapVlevels(uFhdr.nz, uFhdr.grid_minz, uFhdr.grid_dz);
  }

}

/////////////////////////////////////////////////////////
// Check that a model field exists, is FLOAT32, and has heights in km.
// Returns 0 if usable, -1 if not.

int ModelProfile::_checkField(const DsMdvx &mdvx, const MdvxField *field,
                              const string &name)
{

  if (field == nullptr) {
    cerr << "ERROR - ModelProfile" << endl;
    cerr << "  Cannot find model field: " << name << endl;
    cerr << "  File: " << mdvx.getPathInUse() << endl;
    return -1;
  }

  const Mdvx::field_header_t &fhdr = field->getFieldHeader();
  if (fhdr.encoding_type != Mdvx::ENCODING_FLOAT32) {
    cerr << "ERROR - ModelProfile" << endl;
    cerr << "  Model field must be FLOAT32: " << name << endl;
    cerr << "  File: " << mdvx.getPathInUse() << endl;
    return -1;
  }

  // heights must be in km, to compare with heights in the radar grid
  
  if (fhdr.vlevel_type != Mdvx::VERT_TYPE_Z) {
    cerr << "ERROR - ModelProfile" << endl;
    cerr << "  Model field vertical levels must be heights in km MSL: "
         << name << endl;
    cerr << "  vlevel type: " << Mdvx::vertType2Str(fhdr.vlevel_type) << endl;
    cerr << "  File: " << mdvx.getPathInUse() << endl;
    return -1;
  }

  return 0;

}

/////////////////////////////////////////////////////////
// Winds
/////////////////////////////////////////////////////////

/////////////////////////////////////////////////////////
// Load the U/V winds for a scan time.
// Returns 0 on success, -1 on failure.

int ModelProfile::loadWinds(time_t scanTime)
{

  _clearWinds();

  const DsMdvx *mdvx = nullptr;
  bool fromInput = false;
  if (_params.use_model_data_from_input_volume) {
    mdvx = _getInputData(scanTime);
    if (mdvx != nullptr) {
      fromInput = true;
    } else {
      // restart or retrack: no volume in memory for this scan
      mdvx = _readInputWinds(scanTime);
    }
  } else {
    mdvx = _readModelData(scanTime);
  }

  if (mdvx == nullptr) {
    return -1;
  }
  return _setWinds(*mdvx, fromInput);

}

/////////////////////////////////////////////////////////
// Find and check the U/V fields, set up the projection, and choose
// the levels in the layer.
// Returns 0 on success, -1 on failure.

int ModelProfile::_setWinds(const DsMdvx &mdvx, bool fromInput)
{

  _clearWinds();

  const MdvxField *uField = mdvx.getField(_params.model_u_field_name);
  const MdvxField *vField = mdvx.getField(_params.model_v_field_name);
  if (_checkField(mdvx, uField, _params.model_u_field_name) ||
      _checkField(mdvx, vField, _params.model_v_field_name)) {
    return -1;
  }

  const Mdvx::field_header_t &uFhdr = uField->getFieldHeader();
  const Mdvx::field_header_t &vFhdr = vField->getFieldHeader();
  if (uFhdr.nx != vFhdr.nx || uFhdr.ny != vFhdr.ny || uFhdr.nz != vFhdr.nz) {
    cerr << "ERROR - ModelProfile::_setWinds" << endl;
    cerr << "  U and V wind fields are on different grids" << endl;
    cerr << "  File: " << mdvx.getPathInUse() << endl;
    return -1;
  }

  // levels in the layer; if none, the level closest to its middle,
  // so a coarse model grid still gives a wind

  const Mdvx::vlevel_header_t &vhdr = uField->getVlevelHeader();
  double minHt = _params.model_winds_min_altitude_km;
  double maxHt = _params.model_winds_max_altitude_km;
  for (int iz = 0; iz < uFhdr.nz; iz++) {
    if (vhdr.level[iz] >= minHt && vhdr.level[iz] <= maxHt) {
      _windLayerIndexes.push_back(iz);
    }
  }
  if (_windLayerIndexes.empty()) {
    double midHt = (minHt + maxHt) / 2.0;
    int closest = 0;
    for (int iz = 1; iz < uFhdr.nz; iz++) {
      if (fabs(vhdr.level[iz] - midHt) <
          fabs(vhdr.level[closest] - midHt)) {
        closest = iz;
      }
    }
    _windLayerIndexes.push_back(closest);
  }

  _windProj.init(mdvx.getMasterHeader(), uFhdr);
  _uField = uField;
  _vField = vField;
  _windsFromInput = fromInput;

  if (_params.debug >= Params::DEBUG_VERBOSE) {
    cerr << "ModelProfile - using model winds" << endl;
    cerr << "  File: " << mdvx.getPathInUse() << endl;
    cerr << "  Fields: " << uFhdr.field_name << ", "
         << vFhdr.field_name << endl;
    cerr << "  Levels (km):";
    for (size_t ii = 0; ii < _windLayerIndexes.size(); ii++) {
      cerr << " " << vhdr.level[_windLayerIndexes[ii]];
    }
    cerr << endl;
  }

  return 0;

}

/////////////////////////////////////////////////////////
// Mean U and V (m/s) over the layer at the closest grid point.
// A level counts only if both U and V are valid there.

int ModelProfile::getLayerMeanWind(double lat, double lon,
                                   double &uu, double &vv) const
{

  if (_uField == nullptr || _vField == nullptr) {
    return -1;
  }

  int ix, iy;
  if (_windProj.latlon2xyIndex(lat, lon, ix, iy, true)) {
    // outside the grid
    return -1;
  }

  const Mdvx::field_header_t &uFhdr = _uField->getFieldHeader();
  const Mdvx::field_header_t &vFhdr = _vField->getFieldHeader();
  const fl32 *uVol = (const fl32 *) _uField->getVol();
  const fl32 *vVol = (const fl32 *) _vField->getVol();
  size_t nPtsPlane = (size_t) uFhdr.nx * uFhdr.ny;
  size_t offset = (size_t) iy * uFhdr.nx + ix;

  double sumU = 0.0, sumV = 0.0;
  int count = 0;
  for (size_t ii = 0; ii < _windLayerIndexes.size(); ii++) {
    size_t index = _windLayerIndexes[ii] * nPtsPlane + offset;
    fl32 uVal = uVol[index];
    fl32 vVal = vVol[index];
    if (uVal == uFhdr.missing_data_value || uVal == uFhdr.bad_data_value ||
        vVal == vFhdr.missing_data_value || vVal == vFhdr.bad_data_value) {
      continue;
    }
    sumU += uVal;
    sumV += vVal;
    count++;
  }

  if (count == 0) {
    return -1;
  }

  uu = sumU / count;
  vv = sumV / count;
  return 0;

}

/////////////////////////////////////////////////////////
// Drop the winds in use

void ModelProfile::_clearWinds()
{
  _uField = nullptr;
  _vField = nullptr;
  _windsFromInput = false;
  _windLayerIndexes.clear();
}

/////////////////////////////////////////////////////////
// Temperature
/////////////////////////////////////////////////////////

/////////////////////////////////////////////////////////
// Load the temperature for a new scan, and set the scan profile.
// Any failure falls back to the standard atmosphere, with a warning:
// identification goes ahead either way.

void ModelProfile::loadTemp(time_t scanTime, const MdvxProj &radarProj)
{

  _clearTemp();
  loadStandardAtmosphere(_scanProfile);
  if (!_wantTemp()) {
    return;
  }

  const DsMdvx *mdvx = nullptr;
  bool fromInput = false;
  if (_params.use_model_data_from_input_volume) {
    mdvx = _getInputData(scanTime);
    fromInput = true;
    if (mdvx == nullptr) {
      cerr << "ERROR - ModelProfile::loadTemp" << endl;
      cerr << "  No input volume for scan time: "
           << DateTime::strm(scanTime) << endl;
    }
  } else {
    mdvx = _readModelData(scanTime);
  }

  if (mdvx == nullptr ||
      _setTemp(*mdvx, fromInput) ||
      _computeScanProfile(radarProj)) {
    cerr << "WARNING - ModelProfile::loadTemp" << endl;
    cerr << "  No model temperature, using the standard atmosphere" << endl;
    cerr << "  Scan time: " << DateTime::strm(scanTime) << endl;
    _clearTemp();
    loadStandardAtmosphere(_scanProfile);
    return;
  }

  if (_params.debug) {
    cerr << "ModelProfile - model temperature for scan: "
         << DateTime::strm(scanTime) << endl;
    cerr << "  File: " << mdvx->getPathInUse() << endl;
    cerr << "  Scan freezing level (km): "
         << _scanProfile.getFreezingLevel() << endl;
    cerr << "  Scan height of -20C (km): "
         << _scanProfile.getHtKmForTempC(-20.0) << endl;
  }
  if (_params.debug >= Params::DEBUG_VERBOSE) {
    _scanProfile.print(cerr);
  }

}

/////////////////////////////////////////////////////////
// Find and check the temperature field.
// Returns 0 on success, -1 on failure.

int ModelProfile::_setTemp(const DsMdvx &mdvx, bool fromInput)
{

  _clearTemp();

  const MdvxField *tempField = mdvx.getField(_params.model_temp_field_name);
  if (_checkField(mdvx, tempField, _params.model_temp_field_name)) {
    return -1;
  }

  // units: C unless the field says K

  const Mdvx::field_header_t &fhdr = tempField->getFieldHeader();
  string units(fhdr.units);
  _tempIsKelvin = (units == "K" || units == "degK" || units == "deg_K" ||
                   units == "Kelvin" || units == "kelvin");

  _tempProj.init(mdvx.getMasterHeader(), fhdr);
  _tempField = tempField;
  _tempFromInput = fromInput;
  return 0;

}

/////////////////////////////////////////////////////////
// A profile is usable if it gives both the freezing level and the
// height of -20 C, the two heights the hail metrics need. A column
// that is below 0 C at its lowest level, for example, is not.

bool ModelProfile::_profileUsable(const TempProfile &profile) const
{
  return (profile.getFreezingLevel() != TempProfile::missingValue &&
          profile.getHtKmForTempC(-20.0) != TempProfile::missingValue);
}

/////////////////////////////////////////////////////////
// Load the profile in one model column.
// Returns 0 if the profile is usable, -1 if not.

int ModelProfile::_loadColumnProfile(int ix, int iy,
                                     TempProfile &profile) const
{

  profile.clear();
  const Mdvx::field_header_t &fhdr = _tempField->getFieldHeader();
  const Mdvx::vlevel_header_t &vhdr = _tempField->getVlevelHeader();
  const fl32 *vol = (const fl32 *) _tempField->getVol();
  size_t nPtsPlane = (size_t) fhdr.nx * fhdr.ny;
  size_t offset = (size_t) iy * fhdr.nx + ix;

  for (int iz = 0; iz < fhdr.nz; iz++) {
    fl32 val = vol[iz * nPtsPlane + offset];
    if (val == fhdr.missing_data_value || val == fhdr.bad_data_value) {
      continue;
    }
    TempProfile::PointVal point;
    point.setHtKm(vhdr.level[iz]);
    point.setTmpC(_tempIsKelvin ? val - 273.15 : val);
    profile.addPoint(point);
  }

  if (profile.getProfile().size() < 2) {
    return -1;
  }
  profile.prepareForUse();
  return _profileUsable(profile) ? 0 : -1;

}

/////////////////////////////////////////////////////////
// Scan profile: the mean temperature per level over the model grid
// points inside the radar grid. If no model point falls inside (a
// coarse model and a small radar grid), the column closest to the
// centre of the radar grid is used.
// Returns 0 on success, -1 if no usable profile.

int ModelProfile::_computeScanProfile(const MdvxProj &radarProj)
{

  const Mdvx::field_header_t &fhdr = _tempField->getFieldHeader();
  const Mdvx::vlevel_header_t &vhdr = _tempField->getVlevelHeader();
  const fl32 *vol = (const fl32 *) _tempField->getVol();
  size_t nPtsPlane = (size_t) fhdr.nx * fhdr.ny;

  // the model points inside the radar grid; all of them if the
  // temperature is in the input volume, on the radar grid itself

  vector<size_t> inside;
  for (int iy = 0; iy < fhdr.ny; iy++) {
    for (int ix = 0; ix < fhdr.nx; ix++) {
      if (!_tempFromInput) {
        double lat, lon;
        _tempProj.xyIndex2latlon(ix, iy, lat, lon);
        int rx, ry;
        if (radarProj.latlon2xyIndex(lat, lon, rx, ry)) {
          continue;
        }
      }
      inside.push_back((size_t) iy * fhdr.nx + ix);
    }
  }

  if (inside.empty()) {
    const Mdvx::coord_t &coord = radarProj.getCoord();
    double xx = coord.minx + coord.dx * (coord.nx - 1) / 2.0;
    double yy = coord.miny + coord.dy * (coord.ny - 1) / 2.0;
    double lat, lon;
    radarProj.xy2latlon(xx, yy, lat, lon);
    int ix, iy;
    if (_tempProj.latlon2xyIndex(lat, lon, ix, iy, true)) {
      cerr << "ERROR - ModelProfile::_computeScanProfile" << endl;
      cerr << "  Radar grid is outside the model grid" << endl;
      return -1;
    }
    return _loadColumnProfile(ix, iy, _scanProfile);
  }

  _scanProfile.clear();
  for (int iz = 0; iz < fhdr.nz; iz++) {
    const fl32 *plane = vol + iz * nPtsPlane;
    double sum = 0.0;
    size_t count = 0;
    for (size_t ii = 0; ii < inside.size(); ii++) {
      fl32 val = plane[inside[ii]];
      if (val == fhdr.missing_data_value || val == fhdr.bad_data_value) {
        continue;
      }
      sum += val;
      count++;
    }
    if (count > 0) {
      double mean = sum / count;
      TempProfile::PointVal point;
      point.setHtKm(vhdr.level[iz]);
      point.setTmpC(_tempIsKelvin ? mean - 273.15 : mean);
      _scanProfile.addPoint(point);
    }
  }

  if (_scanProfile.getProfile().size() < 2) {
    return -1;
  }
  _scanProfile.prepareForUse();
  return _profileUsable(_scanProfile) ? 0 : -1;

}

/////////////////////////////////////////////////////////
// Temperature profile in the column closest to (lat, lon), or the
// scan profile if the column is not usable.

const TempProfile &ModelProfile::getTempProfile(double lat, double lon)
{
  if (_tempField == nullptr) {
    return _scanProfile;
  }
  int ix, iy;
  if (_tempProj.latlon2xyIndex(lat, lon, ix, iy, true)) {
    return _scanProfile;
  }
  if (_loadColumnProfile(ix, iy, _columnProfile)) {
    return _scanProfile;
  }
  if (_params.debug >= Params::DEBUG_EXTRA) {
    cerr << "ModelProfile - temperature column ix, iy: " << ix << ", " << iy
         << "; freezing level (km): " << _columnProfile.getFreezingLevel()
         << "; height of -20C (km): " << _columnProfile.getHtKmForTempC(-20.0)
         << endl;
  }
  return _columnProfile;
}

/////////////////////////////////////////////////////////
// Drop the temperature field in use (the scan profile is kept)

void ModelProfile::_clearTemp()
{
  _tempField = nullptr;
  _tempFromInput = false;
  _tempIsKelvin = false;
}
