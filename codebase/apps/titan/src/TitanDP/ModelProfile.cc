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
// Model data for TitanDP: the layer-mean model wind at a storm.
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
  _fieldsFromInput = false;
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
  if (_fieldsFromInput) {
    _clearFields();
  }
  _inputMdvx = inputMdvx;
}

/////////////////////////////////////////////////////////
// Load the U/V winds for a scan time.
// Returns 0 on success, -1 on failure.

int ModelProfile::loadWinds(time_t scanTime)
{

  if (!_params.use_model_winds_from_input_volume) {
    return _readModelWinds(scanTime);
  }

  // Use the volume in memory if it is the one for this scan. The scan
  // time is the volume's time_centroid (Identify), so this is exact.
  
  if (_inputMdvx != nullptr &&
      _inputMdvx->getMasterHeader().time_centroid == scanTime) {
    return _setFields(*_inputMdvx, true);
  }

  // restart or retrack: no volume in memory for this scan
  
  return _readInputWinds(scanTime);

}

/////////////////////////////////////////////////////////
// Read U/V from the input volume at input_url, for a scan that is
// being tracked again. The scan time is the volume's time_centroid,
// so the search margin is 0.

int ModelProfile::_readInputWinds(time_t scanTime)
{

  _clearFields();
  _readOk = false;
  _readUrl.clear();

  _readMdvx.clearRead();
  _readMdvx.setReadTime(Mdvx::READ_CLOSEST, _params.input_url, 0, scanTime);
  _readMdvx.addReadField(_params.model_winds_U_motion_name);
  _readMdvx.addReadField(_params.model_winds_V_motion_name);
  _readMdvx.setReadEncodingType(Mdvx::ENCODING_FLOAT32);
  _readMdvx.setReadCompressionType(Mdvx::COMPRESSION_NONE);

  if (_readMdvx.readVolume()) {
    cerr << "ERROR - ModelProfile::_readInputWinds" << endl;
    cerr << "  Cannot read U/V winds from input volume" << endl;
    cerr << "  URL: " << _params.input_url << endl;
    cerr << "  Scan time: " << DateTime::strm(scanTime) << endl;
    cerr << _readMdvx.getErrStr() << endl;
    return -1;
  }

  MdvxField *uField =
    _readMdvx.getField(_params.model_winds_U_motion_name);
  MdvxField *vField =
    _readMdvx.getField(_params.model_winds_V_motion_name);
  if (uField != nullptr && vField != nullptr) {
    _matchInputVlevels(uField, vField);
  }

  return _setFields(_readMdvx, false);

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
// Read U/V from model_winds_url, closest in time to the scan.
// In realtime mode, wait up to model_winds_realtime_wait_secs after
// the scan time for the data to arrive. The file is only read again
// when the closest file changes, since model data is updated much
// less often than radar scans.

int ModelProfile::_readModelWinds(time_t scanTime)
{

  time_t modelTime = 0;
  while (true) {
    MdvxTimeList timeList;
    timeList.setModeClosest(_params.model_winds_url, scanTime,
                            _params.model_winds_search_margin_secs);
    if (timeList.compile() == 0 && timeList.getValidTimes().size() > 0) {
      modelTime = timeList.getValidTimes()[0];
      break;
    }
    double delaySecs = (double) time(nullptr) - (double) scanTime;
    if (_params.mode != Params::REALTIME ||
        delaySecs > _params.model_winds_realtime_wait_secs) {
      cerr << "ERROR - ModelProfile::_readModelWinds" << endl;
      cerr << "  Cannot find model winds within search margin" << endl;
      cerr << "  URL: " << _params.model_winds_url << endl;
      cerr << "  Scan time: " << DateTime::strm(scanTime) << endl;
      cerr << "  Search margin (secs): "
           << _params.model_winds_search_margin_secs << endl;
      cerr << timeList.getErrStr() << endl;
      _clearFields();
      _readOk = false;
      return -1;
    }
    PMU_auto_register("Waiting for model winds");
    umsleep(2000);
  }

  // same file as last time?

  if (_readOk && _readUrl == _params.model_winds_url &&
      _readTime == modelTime && _uField != nullptr) {
    return 0;
  }

  _clearFields();
  _readOk = false;
  _readMdvx.clearRead();
  _readMdvx.setReadTime(Mdvx::READ_CLOSEST, _params.model_winds_url,
                        _params.model_winds_search_margin_secs, modelTime);
  _readMdvx.addReadField(_params.model_winds_U_motion_name);
  _readMdvx.addReadField(_params.model_winds_V_motion_name);
  _readMdvx.setReadEncodingType(Mdvx::ENCODING_FLOAT32);
  _readMdvx.setReadCompressionType(Mdvx::COMPRESSION_NONE);

  if (_readMdvx.readVolume()) {
    cerr << "ERROR - ModelProfile::_readModelWinds" << endl;
    cerr << "  Cannot read model winds" << endl;
    cerr << "  URL: " << _params.model_winds_url << endl;
    cerr << "  Model time: " << DateTime::strm(modelTime) << endl;
    cerr << _readMdvx.getErrStr() << endl;
    return -1;
  }

  if (_setFields(_readMdvx, false)) {
    return -1;
  }

  _readOk = true;
  _readUrl = _params.model_winds_url;
  _readTime = modelTime;
  return 0;

}

/////////////////////////////////////////////////////////
// Find and check the U/V fields, set up the projection, and choose
// the levels in the layer.
// Returns 0 on success, -1 on failure.

int ModelProfile::_setFields(const DsMdvx &mdvx, bool fromInput)
{

  _clearFields();

  const MdvxField *uField = mdvx.getField(_params.model_winds_U_motion_name);
  const MdvxField *vField = mdvx.getField(_params.model_winds_V_motion_name);
  if (uField == nullptr || vField == nullptr) {
    cerr << "ERROR - ModelProfile::_setFields" << endl;
    cerr << "  Cannot find model wind fields: "
         << _params.model_winds_U_motion_name << ", "
         << _params.model_winds_V_motion_name << endl;
    cerr << "  File: " << mdvx.getPathInUse() << endl;
    return -1;
  }

  const Mdvx::field_header_t &uFhdr = uField->getFieldHeader();
  const Mdvx::field_header_t &vFhdr = vField->getFieldHeader();

  if (uFhdr.nx != vFhdr.nx || uFhdr.ny != vFhdr.ny || uFhdr.nz != vFhdr.nz) {
    cerr << "ERROR - ModelProfile::_setFields" << endl;
    cerr << "  U and V wind fields are on different grids" << endl;
    cerr << "  File: " << mdvx.getPathInUse() << endl;
    return -1;
  }

  if (uFhdr.encoding_type != Mdvx::ENCODING_FLOAT32 ||
      vFhdr.encoding_type != Mdvx::ENCODING_FLOAT32) {
    cerr << "ERROR - ModelProfile::_setFields" << endl;
    cerr << "  U and V wind fields must be FLOAT32" << endl;
    cerr << "  File: " << mdvx.getPathInUse() << endl;
    return -1;
  }

  // heights must be in km, to compare with the layer limits
  
  if (uFhdr.vlevel_type != Mdvx::VERT_TYPE_Z ||
      vFhdr.vlevel_type != Mdvx::VERT_TYPE_Z) {
    cerr << "ERROR - ModelProfile::_setFields" << endl;
    cerr << "  Wind field vertical levels must be heights in km MSL" << endl;
    cerr << "  vlevel type: " << Mdvx::vertType2Str(uFhdr.vlevel_type) << endl;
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
      _layerIndexes.push_back(iz);
    }
  }
  if (_layerIndexes.empty()) {
    double midHt = (minHt + maxHt) / 2.0;
    int closest = 0;
    for (int iz = 1; iz < uFhdr.nz; iz++) {
      if (fabs(vhdr.level[iz] - midHt) <
          fabs(vhdr.level[closest] - midHt)) {
        closest = iz;
      }
    }
    _layerIndexes.push_back(closest);
  }

  _proj.init(mdvx.getMasterHeader(), uFhdr);
  _uField = uField;
  _vField = vField;
  _fieldsFromInput = fromInput;

  if (_params.debug >= Params::DEBUG_VERBOSE) {
    cerr << "ModelProfile - using model winds" << endl;
    cerr << "  File: " << mdvx.getPathInUse() << endl;
    cerr << "  Fields: " << uFhdr.field_name << ", "
         << vFhdr.field_name << endl;
    cerr << "  Levels (km):";
    for (size_t ii = 0; ii < _layerIndexes.size(); ii++) {
      cerr << " " << vhdr.level[_layerIndexes[ii]];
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
  if (_proj.latlon2xyIndex(lat, lon, ix, iy, true)) {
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
  for (size_t ii = 0; ii < _layerIndexes.size(); ii++) {
    size_t index = _layerIndexes[ii] * nPtsPlane + offset;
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
// Drop the fields in use

void ModelProfile::_clearFields()
{
  _uField = nullptr;
  _vField = nullptr;
  _fieldsFromInput = false;
  _layerIndexes.clear();
}
