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
// InputMdv.cc
//
// InputMdv class
//
// Mike Dixon, RAP, NCAR, P.O.Box 3000, Boulder, CO, 80307-3000, USA
//
// November 1998
//
///////////////////////////////////////////////////////////////

#include "InputMdv.hh"
#include <toolsa/umisc.h>
#include <toolsa/str.h>
#include <didss/DsURL.hh>
#include <Mdv/MdvxRadar.hh>
using namespace std;

//////////////
// constructor
//

InputMdv::InputMdv(const string &prog_name, const Params &params) :
        Worker(prog_name, params),
        dpFields(prog_name, params)

{

  dbzField = nullptr;
  dbzVol = nullptr;
  compDbz = nullptr;
  dbzMiss = -9999;
  
  velField = nullptr;
  velVol = nullptr;

  convVol = nullptr;
  convMiss = -9999;

}

/////////////
// destructor
//

InputMdv::~InputMdv()

{
  if (compDbz) {
    delete[] compDbz;
  }
}

/////////////////////////////////////////////////////
// Set up the read request for the input volume

void InputMdv::_setUpRead(time_t data_time, bool withModelData)

{

  mdvx.clearRead();

  mdvx.setReadTime(Mdvx::READ_FIRST_BEFORE,
		    _params.input_url,
		    0, data_time);

  // The fields InputMdv and ModelProfile use, in v5's order. Their
  // names are kept, so that the enhanced properties' fields are not
  // requested twice.

  set<string> names;
  auto addField = [&](const string &name) {
    mdvx.addReadField(name);
    names.insert(name);
  };

  addField(_params.reflectivity_field_name);

  if (_params.apply_convectivity_threshold) {
    addField(_params.convectivity_field_name);
  }

  if (withModelData) {
    if (_params.override_early_storm_motion_using_model_winds) {
      addField(_params.model_u_field_name);
      addField(_params.model_v_field_name);
    }
    if (_params.use_model_temperature) {
      addField(_params.model_temp_field_name);
    }
  }
  
  // The ancillary fields, the velocity included: only those that are
  // needed and that the volume holds (plan §3.1; reading every field
  // doubled the run time, plan M10).

  dpFields.addReadFields(mdvx, names);

  mdvx.setReadEncodingType(Mdvx::ENCODING_FLOAT32);
  mdvx.setReadCompressionType(Mdvx::COMPRESSION_NONE);

}

///////////////////////////////////////
// read()
//
// Read in file for given time
//
// returns 0 on success, -1 on failure
//

int InputMdv::read(time_t data_time)

{

  if (strlen(_params.reflectivity_field_name) == 0) {
    cerr << "ERROR - " << _progName << ": InputMdv::read" << endl;
    cerr << "  parameter reflectivity_field_name is empty" << endl;
    cerr << "  You must specify a valid reflectivity_field_name" << endl;
    return -1;
  }

  // Set up the read. The model fields are optional: a volume without
  // them is still processed, with the standard atmosphere and Titan
  // motion. Mdvx fails the whole read if a requested field is missing,
  // so in that case read again without them.

  bool withModelData =
    _params.use_model_data_from_input_volume &&
    (_params.override_early_storm_motion_using_model_winds ||
     _params.use_model_temperature);

  // First ask for the ancillary fields the volume is expected to hold
  // (DpFields::choosePresent), so a scan usually costs one read. Only
  // if that read fails are the headers read, to find which fields the
  // volume holds, and the volume read again without the missing ones.
  // A header read on every scan cost about as much as the read itself
  // on CF NetCDF volumes (storm properties plan §9.2).

  dpFields.clearScan();
  tempGrid.clear();
  dpFields.choosePresent(data_time);

  _setUpRead(data_time, withModelData);

  if (_params.debug >= Params::DEBUG_EXTRA) {
    mdvx.printReadRequest(cerr);
  }
  
  // perform the read
  
  int readFailed = mdvx.readVolume();
  if (readFailed && dpFields.anyNeeded()) {
    if (_findDpFields(data_time)) {
      return -1;
    }
    _setUpRead(data_time, withModelData);
    readFailed = mdvx.readVolume();
  }

  if (readFailed) {
    bool failed = true;
    if (withModelData) {
      string errStr = mdvx.getErrStr();
      _setUpRead(data_time, false);
      if (mdvx.readVolume() == 0) {
        failed = false;
        cerr << "WARNING - " << _progName << ": InputMdv::read" << endl;
        cerr << "  Cannot read model fields from input volume" << endl;
        cerr << "  Read without them: standard atmosphere, Titan motion"
             << endl;
        cerr << errStr;
      }
    }
    if (failed) {
      cerr << "ERROR - " << _progName << ": InputMdv::read" << endl;
      cerr << mdvx.getErrStr();
      return -1;
    }
  }

  if (_params.debug) {
    cerr << "Read input file: " << mdvx.getPathInUse() << endl;
  }

  // set headers, fields etc
  
  const Mdvx::master_header_t &mhdr = mdvx.getMasterHeader();

  dbzField = nullptr;
  velField = nullptr;
  convField = nullptr;

  dbzField = mdvx.getField(_params.reflectivity_field_name);
  
  // check for dbz field
  
  if (dbzField == nullptr) {
    cerr << "ERROR - InputMdv::read()" << endl;
    cerr << "  Cannot find reflectivity field: "
         << _params.reflectivity_field_name << endl;
    return -1;
  }

  convField = mdvx.getField(_params.convectivity_field_name);

  // set the volume pointers and missing values from the fields
  
  _setFieldPointers();

  // negate reflectivity field if requested
  // this applies to e.g. sat IR temps used as dbz
  
  if (_params.negate_reflectivity_field) {
    dbzField->negate();
  }

  // create composite grid for reflectivity

  _computeDbzComposite();

  // check that the vertical levels are evenly spaced, since TITAN
  // requires that

  if (!dbzField->isDzConstant()) {
    _setDzConstant();
  }

  // reset the field pointers - they may have been updated by _setDzConstant()
  
  _setFieldPointers();

  // if required, find the convective regions

  if (_params.apply_convectivity_threshold) {
    _applyConvectivityThreshold();
  }

  // set up the projection coordinate grid

  proj.init(mdvx);
  coord = proj.getCoord();
  
  // make sure dz is not zero - if it is, set to 1.0
  
  if (coord.dz <= 0) {
    coord.dz = 1.0;
  }

  // copy to titan grid

  _copyCoord2Grid(coord, grid);

  // set number of fields

  nFields = mhdr.n_fields;

  // set min cartesian layer
  
  minValidLayer =
    (int) ((_params.base_threshold - coord.minz) / coord.dz + 0.5);
  
  if(minValidLayer < 0) {
    minValidLayer = 0;
  } else if(minValidLayer > coord.nz - 1) {
    minValidLayer = coord.nz - 1;
  }
  
  // set max cartesian layer at which data is considered valid
  
  maxValidLayer =
    (int) ((_params.top_threshold - coord.minz) / coord.dz + 0.5);
  
  if(maxValidLayer < 0) {
    maxValidLayer = 0;
  } else if(maxValidLayer > coord.nz - 1) {
    maxValidLayer = coord.nz - 1;
  }
  
  nPlanes = maxValidLayer - minValidLayer + 1;
  
  // set precip layer limits
  
  minPrecipLayer =
    (int) ((_params.precip_min_ht - coord.minz) / coord.dz + 0.5);
  if(minPrecipLayer < 0) {
    minPrecipLayer = 0;
  } else if(minPrecipLayer > coord.nz - 1) {
    minPrecipLayer = coord.nz - 1;
  }
  
  maxPrecipLayer =
    (int) ((_params.precip_max_ht - coord.minz) / coord.dz + 0.5);
  if(maxPrecipLayer < 0) {
    maxPrecipLayer = 0;
  } else if(maxPrecipLayer > coord.nz - 1) {
    maxPrecipLayer = coord.nz - 1;
  }
  
  // set specified precip layer
  
  specifiedPrecipLayer = minValidLayer;
  if (_params.precip_computation_mode == Params::PRECIP_AT_SPECIFIED_HT) {
    specifiedPrecipLayer =
      (int) ((_params.precip_plane_ht - coord.minz) / coord.dz + 0.5);
  }
  
  if(specifiedPrecipLayer < 0) {
    specifiedPrecipLayer = 0;
  } else if(specifiedPrecipLayer > coord.nz - 1) {
    specifiedPrecipLayer = coord.nz - 1;
  }
  
  // reset the field pointers
  
  _setFieldPointers();

  // the ancillary fields, after the vertical remap, checked against the
  // reflectivity grid

  if (dpFields.anyNeeded()) {
    dpFields.setFields(mdvx, *dbzField);
  }

  // The velocity is an ancillary field, so it is used only if it is
  // listed, in this volume and on the reflectivity grid. Otherwise
  // velVol stays null for the scan, and Props leaves out the vorticity.

  if (dpFields.data(DpFields::kVelocity).vol != nullptr) {
    velField = mdvx.getField(dpFields.fieldName(DpFields::kVelocity).c_str());
    _setFieldPointers();
  }

  // The temperature levels per column, once per scan, for the
  // temperature properties. Without a temperature field on the
  // reflectivity grid the TempGrid stays invalid for the scan, and
  // those properties are missing.

  const DpFields::Data &temp = dpFields.data(DpFields::kModelTemp);
  // the PID group's charging-region volume, the depth of the ZDR and
  // KDP columns above the freezing level, and the regions of the field
  // statistics need the levels too
  if ((_params.compute_temp_props || _params.compute_pid_props ||
       _params.compute_zdr_kdp_columns || _params.compute_storm_stats) &&
      temp.vol != nullptr) {
    tempGrid.setDivergenceTempC(_params.divergence_level_temp_c);
    tempGrid.compute(temp, grid.nx, grid.ny, grid.nz, grid.minz, grid.dz);
  }

  return 0;
  
}

/////////////////////////////////////////////////////////////
// _findDpFields()
//
// Read the headers of the volume for data_time, and find which of the
// ancillary fields it holds. Called only after a read that asked for
// every needed field has failed.
//
// Returns 0 on success, -1 if the headers cannot be read or a
// required field is missing.

int InputMdv::_findDpFields(time_t data_time)

{

  mdvx.clearRead();
  mdvx.setReadTime(Mdvx::READ_FIRST_BEFORE,
                   _params.input_url,
                   0, data_time);
  if (mdvx.readAllHeaders()) {
    cerr << "ERROR - " << _progName << ": InputMdv::_findDpFields" << endl;
    cerr << "  Cannot read headers for time: " << utimstr(data_time) << endl;
    cerr << mdvx.getErrStr();
    return -1;
  }

  return dpFields.findPresent(mdvx, data_time);

}

//////////////////////////////////////////////////////////////////////
// reset the field pointers

void InputMdv::_setFieldPointers()

{

  // A field missing from this volume gets a null pointer, never the
  // previous volume's (freed) data.

  dbzVol = velVol = convVol = nullptr;

  if (dbzField) {
    dbzVol = (fl32 *) dbzField->getVol();
    const Mdvx::field_header_t &dbzFhdr = dbzField->getFieldHeader();
    dbzMiss = dbzFhdr.missing_data_value;
  }

  if (velField) {
    velVol = (fl32 *) velField->getVol();
    const Mdvx::field_header_t &velFhdr = velField->getFieldHeader();
    velMiss = velFhdr.missing_data_value;
  }

  if (convField) {
    convVol = (fl32 *) convField->getVol();
    const Mdvx::field_header_t &convFhdr = convField->getFieldHeader();
    convMiss = convFhdr.missing_data_value;
  }

}

///////////////////////////////////////////////////////////
// Ensure dz is constant between vert levels

void InputMdv::_setDzConstant()

{

  if (_params.remap_z_to_constant_grid) {

    // remap from parameters

    if (_params.debug) {
      cerr << "NOTE: InputMdv::_setDzConstant() - remapping to constant deltaZ" << endl;
      cerr << "  Remapping to specified vert levels, nz, minz, dz: "
           << _params.remap_z_grid.nz << ", "
           << _params.remap_z_grid.minz << ", "
           << _params.remap_z_grid.dz << endl;
    }
    
    for (size_t ii = 0; ii < mdvx.getNFields(); ii++) {
      MdvxField *field = mdvx.getField(ii);
      field->remapVlevels(_params.remap_z_grid.nz,
                          _params.remap_z_grid.minz,
                          _params.remap_z_grid.dz);
    } // ii

  } else {
    
    // remap automatically
    
    dbzField->setDzConstant();
    const Mdvx::field_header_t &dbzFhdr = dbzField->getFieldHeader();

    if (_params.debug) {
      cerr << "NOTE: InputMdv::_setDzConstant() - remapping to constant deltaZ" << endl;
      cerr << "  Auto remapping to vert levels, nz, minz, dz: "
           << dbzFhdr.nz << ", "
           << dbzFhdr.grid_minz << ", "
           << dbzFhdr.grid_dz << endl;
    }

    for (size_t ii = 0; ii < mdvx.getNFields(); ii++) {
      MdvxField *field = mdvx.getField(ii);
      if (field != dbzField) {
        field->remapVlevels(dbzFhdr.nz,
                            dbzFhdr.grid_minz,
                            dbzFhdr.grid_dz);
      }
    } // ii
    
  } // if (_params.remap_z_to_constant_grid)

}

/////////////////////////////////
// _copyCoord2Grid
//

void InputMdv::_copyCoord2Grid(const Mdvx::coord_t &coord,
			       titan_grid_t &grid)

{

  MEM_zero(grid);

  grid.proj_origin_lat = coord.proj_origin_lat;
  grid.proj_origin_lon = coord.proj_origin_lon;
  
  grid.minx = coord.minx;
  grid.miny = coord.miny;
  grid.minz = coord.minz;

  grid.dx = coord.dx;
  grid.dy = coord.dy;
  grid.dz = coord.dz;

  grid.sensor_x = coord.sensor_x;
  grid.sensor_y = coord.sensor_y;
  grid.sensor_z = coord.sensor_z;

  grid.sensor_lat = coord.sensor_lat;
  grid.sensor_lon = coord.sensor_lon;

  grid.proj_type = coord.proj_type;
  grid.dz_constant = coord.dz_constant;

  grid.nx = coord.nx;
  grid.ny = coord.ny;
  grid.nz = coord.nz;
  
  grid.nbytes_char = 3 * TITAN_GRID_UNITS_LEN;

  memcpy(grid.unitsx, coord.unitsx,
	 MIN(TITAN_GRID_UNITS_LEN, MDV_COORD_UNITS_LEN));
  memcpy(grid.unitsy, coord.unitsy,
	 MIN(TITAN_GRID_UNITS_LEN, MDV_COORD_UNITS_LEN));
  memcpy(grid.unitsz, coord.unitsz,
	 MIN(TITAN_GRID_UNITS_LEN, MDV_COORD_UNITS_LEN));
  
  if (coord.proj_type == Mdvx::PROJ_FLAT) {
    grid.proj_params.flat.rotation = coord.proj_params.flat.rotation;
  } else if (coord.proj_type == Mdvx::PROJ_LAMBERT_CONF) {
    grid.proj_params.lc2.lat1 = coord.proj_params.lc2.lat1;
    grid.proj_params.lc2.lat2 = coord.proj_params.lc2.lat2;
  }

}

/////////////////////////////////////////////
// create composite grid

void InputMdv::_computeDbzComposite()

{

  const Mdvx::field_header_t &fhdr = dbzField->getFieldHeader();
  int nxy = fhdr.nx * fhdr.ny;

  if (compDbz) {
    delete[] compDbz;
  }
  compDbz = new fl32[nxy];
  
  for (int ii = 0; ii < nxy; ii++) {
    compDbz[ii] = -9999.0;
  }
  
  const fl32 *dbz = (fl32 *) dbzField->getVol();
  for (int iz = 0; iz < fhdr.nz; iz++) {
    fl32 *comp = compDbz;
    for (int iy = 0; iy < fhdr.ny; iy++) {
      for (int ix = 0; ix < fhdr.nx; ix++, dbz++, comp++) {
        if (*dbz != dbzMiss && *dbz > *comp) {
          *comp = *dbz;
        }
      } // ix
    } // iy
  } // iz

}

/////////////////////////////////////////////
// apply convectivity threshold to dbz field

void InputMdv::_applyConvectivityThreshold()

{

  if (convVol == nullptr) {
    cerr << "WARNING - InputMdv::_applyConvectivityThreshold()" << endl;
    cerr << "  Convectivity field is missing." << endl;
    cerr << "  Thresholding on convectivity will not be performed" << endl;
    return;
  }
  
  const Mdvx::field_header_t &fhdr = dbzField->getFieldHeader();
  fl32 *dbz = dbzVol;
  fl32 *conv = convVol;

  double minConv = _params.low_convectivity_threshold;
  double maxConv = _params.high_convectivity_threshold;
  
  for (int iz = 0; iz < fhdr.nz; iz++) {
    for (int iy = 0; iy < fhdr.ny; iy++) {
      for (int ix = 0; ix < fhdr.nx; ix++, dbz++, conv++) {
        fl32 convValue = *conv;
        if (convValue == convMiss || convValue < minConv || convValue > maxConv) {
          *dbz = dbzMiss;
        }
      } // ix
    } // iy
  } // iz

}

/////////////////////////////////////////////
// clear the memory in the mdvx cbject

void InputMdv::clear()

{

  dpFields.clearScan();
  mdvx.clear();
  
}


