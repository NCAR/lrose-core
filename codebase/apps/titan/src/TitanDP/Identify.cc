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
// Identify.cc
//
// Identify class
//
// Mike Dixon, RAP, NCAR, P.O.Box 3000, Boulder, CO, 80307-3000, USA
//
// November 1998
//
///////////////////////////////////////////////////////////////

#include "Identify.hh"
#include "Props.hh"
#include "Verify.hh"
#include "OutputMdv.hh"

#include <euclid/ClumpProps.hh>

#include <iostream>
#include <toolsa/umisc.h>
#include <toolsa/str.h>
#include <toolsa/pmu.h>
using namespace std;

//////////////
// constructor
//

Identify::Identify(const string &prog_name, const Params &params,
		   const InputMdv &input_mdv,
		   ModelProfile &model_profile,
                   titan_dp::Dataset &dataset,
                   titan_dp::StormsFileWriter &storms_writer):
  Worker(prog_name, params),
  _inputMdv(input_mdv),
  _modelProfile(model_profile),
  _dataset(dataset),
  _stormsWriter(storms_writer),
  _clumping()

{

  _props = nullptr;
  _verify = nullptr;
  
  if (_params.create_verification_files) {
    _verify = new Verify(_progName, _params, _inputMdv);
  }

  _props = new Props(_progName, _params, _inputMdv, _verify,
                     _modelProfile);

}

/////////////
// destructor
//

Identify::~Identify()

{

  if (_verify) {
    delete (_verify);
  }
  if (_props) {
    delete (_props);
  }

}

//////////////////////////////////////////////////////
// run()
//
// Perform storm identification for given scan number
//
// Returns 0 on success, -1 on failure.

int Identify::run(int scan_num)

{

  PMU_auto_register("Identifying storms");
    
  // initialize

  _nStorms = 0;
  _fatalError = false;
  const titan_grid_t &tgrid = _inputMdv.grid;
  int nBytesPlane = tgrid.nx * tgrid.ny;

  // prepare verification and morphology objects as required

  if (_verify) {
    _verify->prepareGrids();
  }

  // initialize grid geometry
  
  _gridGeom.setNx(tgrid.nx);
  _gridGeom.setNy(tgrid.ny);
  _gridGeom.setDx(tgrid.dx);
  _gridGeom.setDy(tgrid.dy);
  _gridGeom.setMinx(tgrid.minx);
  _gridGeom.setMiny(tgrid.miny);
  
  _gridGeom.clearZKm();
  for (int ii = _inputMdv.minValidLayer; ii < tgrid.nz; ii++) {
    _gridGeom.addZKm(tgrid.minz + ii * tgrid.dz);
  }

  _gridGeom.setIsLatLon(false);
  switch (tgrid.proj_type) {
    case TITAN_PROJ_LATLON:
      _gridGeom.setProjType(PjgTypes::PROJ_LATLON);
      _gridGeom.setIsLatLon(true);
      break;
    case TITAN_PROJ_FLAT:
      _gridGeom.setProjType(PjgTypes::PROJ_FLAT);
      break;
    case TITAN_PROJ_STEREOGRAPHIC:
      _gridGeom.setProjType(PjgTypes::PROJ_STEREOGRAPHIC);
      break;
    case TITAN_PROJ_LAMBERT_CONF:
      _gridGeom.setProjType(PjgTypes::PROJ_LAMBERT_CONF);
      break;
    case TITAN_PROJ_MERCATOR:
      _gridGeom.setProjType(PjgTypes::PROJ_MERCATOR);
      break;
    case TITAN_PROJ_POLAR_STEREO:
      _gridGeom.setProjType(PjgTypes::PROJ_POLAR_STEREO);
      break;
    case TITAN_PROJ_POLAR_ST_ELLIP:
      _gridGeom.setProjType(PjgTypes::PROJ_POLAR_ST_ELLIP);
      break;
    case TITAN_PROJ_CYL_EQUIDIST:
      _gridGeom.setProjType(PjgTypes::PROJ_CYL_EQUIDIST);
      break;
    case TITAN_PROJ_OBLIQUE_STEREO:
      _gridGeom.setProjType(PjgTypes::PROJ_OBLIQUE_STEREO);
      break;
    case TITAN_PROJ_TRANS_MERCATOR:
      _gridGeom.setProjType(PjgTypes::PROJ_TRANS_MERCATOR);
      break;
    case TITAN_PROJ_ALBERS:
      _gridGeom.setProjType(PjgTypes::PROJ_ALBERS);
      break;
    case TITAN_PROJ_LAMBERT_AZIM:
      _gridGeom.setProjType(PjgTypes::PROJ_LAMBERT_AZIM);
      break;
  }
  
  // set the parameters and input data for dual threshold object

  if (_params.use_dual_threshold) {
    _clumping.setUseDualThresholds(_params.dual_threshold.dbz_threshold,
                                   _params.dual_threshold.min_fraction_all_parts,
                                   _params.dual_threshold.min_fraction_each_part,
                                   _params.dual_threshold.min_area_each_part,
                                   _params.min_storm_size,
                                   _params.max_storm_size,
                                   (_params.debug >= Params::DEBUG_VERBOSE));
  }

  // perform clumping
  
  fl32 *startDbz = _inputMdv.dbzVol + _inputMdv.minValidLayer * nBytesPlane;
  vector<ClumpProps> clumpVec;
  _clumping.loadClumpVector(_gridGeom, startDbz, 
                            _params.low_dbz_threshold,
                            _params.min_grid_overlap,
                            clumpVec);

  if (_params.debug >= Params::DEBUG_VERBOSE) {
    fprintf(stderr, "Number of clumps  =  %ld\n", clumpVec.size());
  }

  // update the verification grid

  if (_verify) {
    const Clump_order *clump = _clumping.getClumps();
    for (int i = 0; i < _clumping.getNClumps(); i++, clump++) {
      _verify->updateAllStormsGrid(*clump);
    }
  }
  
  // process the clumps found

  if (_processClumps(scan_num, clumpVec)) {
    return (-1);
  }

  if (_verify) {
    _verify->writeOutputMdv();
  }
  
  if (_params.create_dual_threshold_files) {
    _writeDualThreshMdv();
  }

  return (0);

}

////////////////////
// _processClumps()
//
//
// Checks storm props
// If necessary splits storms.
// Passes clumps to props_compute for computations of storm properties.
//
// Returns 0 on success, -1 on failure
//

int Identify::_processClumps(int scan_num,
                             vector<ClumpProps> &clumpVec)
     
{

  // the dataset adds this scan as scan number nScans()

  if (scan_num != _dataset.nScans()) {
    cerr << "ERROR - " << _progName << "Identify::_processClumps" << endl;
    cerr << "  Scan number " << scan_num << " does not follow the "
         << _dataset.nScans() << " scans in the storms dataset" << endl;
    return -1;
  }

  // initialize the computation module for storm props
  
  _props->init();
  _pending.clear();

  // loop through the clumps, computing the props of each storm

  for (size_t ii = 0; ii < clumpVec.size(); ii++) {
    if (_processThisClump(clumpVec[ii])) {
      return (-1);
    }
  }
  
  // the scan header
  
  titan_dp::ScanRow scanRow;
  scanRow.time = _inputMdv.mdvx.getMasterHeader().time_centroid;
  scanRow.grid = _convertGrid(_inputMdv.coord);
  scanRow.min_z = _props->getMinValidZ();
  scanRow.delta_z = _inputMdv.grid.dz;

  // freezing level for the scan: from the domain-mean model
  // temperature, or the standard atmosphere. To be retired, since the
  // hail metrics use the freezing level at each storm.

  scanRow.ht_of_freezing =
    _modelProfile.getScanTempProfile().getFreezingLevel();

  // add the scan, with its storms, to the dataset
  
  _dataset.beginScan(scanRow);
  for (size_t ii = 0; ii < _pending.size(); ii++) {
    const StormRows &storm = _pending[ii];
    int64_t stormIndex =
      _dataset.addStorm(storm.gprops, storm.layers, storm.hist,
                        storm.runs, storm.projRuns);
    _storeGpropsExt(stormIndex, storm.gpropsExt);
    _storeLayersExt(stormIndex, storm.layersExt);
  }
  _dataset.endScan();
  _pending.clear();

  // Append it to the storms file. A failed append (for example the
  // file held locked by a reader) leaves the scan uncommitted in the
  // dataset, and the next append writes it; tracking goes ahead from
  // the dataset.

  int appendStatus = _stormsWriter.append(_dataset);
  if (appendStatus && _stormsWriter.lastFailureWasSettings()) {
    // The file was written with other settings of the enhanced
    // properties. Retrying every scan would only keep more scans in
    // memory, so this is fatal: the realtime loop starts again, and
    // the restart check (StormIdent::_openAndCheck) starts the day's
    // files again with the current settings.
    cerr << "ERROR - " << _progName << "Identify::_processClumps" << endl;
    cerr << "  " << _stormsWriter.errStr() << endl;
    _fatalError = true;
    return -1;
  } else if (appendStatus) {
    cerr << "WARNING - " << _progName << "Identify::_processClumps" << endl;
    cerr << "  Cannot append to storms file: " << _stormsWriter.path() << endl;
    cerr << "  " << _stormsWriter.errStr() << endl;
    cerr << "  The scan is kept, and written with the next one" << endl;
  } else if (_params.debug >= Params::DEBUG_VERBOSE) {
    cerr << "Appended scan to storms file: " << _stormsWriter.path() << endl;
  }

  // printout

  if (_params.debug) {
    fprintf(stderr, "========== identification ========\n");
    fprintf(stderr, "Scan number %d\n", scan_num);
    fprintf(stderr, "  nstorms : %d\n", _nStorms);
    fprintf(stderr, "  Time: %s\n", utimstr(scanRow.time));
  }
    
  return (0);
  
}

/////////////////////////////////
// _processThisClump()
//

int Identify::_processThisClump(const ClumpProps &cprops)

{

  // check size

  if (cprops.clumpSize() < _params.min_storm_size ||
      cprops.clumpSize() > _params.max_storm_size) {
    return(0);
  }

  if (_params.debug >= Params::DEBUG_EXTRA) {
    fprintf(stderr,
	    "Clump: size, startIx, startIy, nx, ny, offsetx, offsety: "
	    "%g, %d, %d, %d, %d, %g, %g\n",
	    cprops.clumpSize(),
	    cprops.minIx(), cprops.minIy(),
	    cprops.nXLocal(), cprops.nYLocal(),
	    cprops.offsetX(), cprops.offsetY());
  }
  
  StormRows rows;
  if (_props->compute(cprops, _nStorms, rows) == 0) {
    
    // success - keep the storm for the scan

    _pending.push_back(std::move(rows));
    _nStorms++;

  }

  return (0);

}

/////////////////////////////////////////////////////////
// writeDualThreshMdv()
//
// Write out debug fields for dual threshold clumps

int Identify::_writeDualThreshMdv()
  
{

  if (_clumping.getDualThreshDbzCompOutputGrid() == nullptr) {
    return -1;
  }

  // set info str
  
  char info[256];
  
  sprintf(info,
	  "\n"
	  "  Dual threshold analysis: \n"
 	  "    dbz_threshold: %g\n"
 	  "    min_fraction_all_parts: %g\n"
 	  "    min_fraction_each_part: %g\n",
	  _params.dual_threshold.dbz_threshold,
	  _params.dual_threshold.min_fraction_all_parts,
	  _params.dual_threshold.min_fraction_each_part);
  
  // create output MDV object
  
  OutputMdv out(_progName, _params,
		_inputMdv, info,
		"TITAN dual thresholds",
		_params.dual_threshold_url);
  
  // Add the fields

  out.addField("Composite reflectivity", "CompDbz", "dBZ", "dBZ", 
               _clumping.getDualThreshDbzCompOutputGrid());
  out.addField("Large clumps", "LargeClumps", "count", "none", 1.0, 0.0, 
               _clumping.getDualThreshLargeClumpsOutputGrid());
  out.addField("All subclumps", "AllSubclumps", "count", "none", 1.0, 0.0, 
               _clumping.getDualThreshAllSubclumpsOutputGrid());
  out.addField("Valid subclumps", "ValidSubclumps", "count", "none", 1.0, 0.0, 
               _clumping.getDualThreshValidSubclumpsOutputGrid());
  out.addField("Grown subclumps", "GrownSubclumps", "count", "none", 1.0, 0.0, 
               _clumping.getDualThreshGrownSubclumpsOutputGrid());

  // write out file
  
  if (out.writeVol()) {
    cerr << "ERROR - Identify::writeDualThreshMdv()" << endl;
    return -1;
  }
  
  return 0;

}

/////////////////////////////////////////////////////////
// _convertGrid()
//
// The input grid as a titan_dp::Grid, with the projection params for
// the projection type

titan_dp::Grid Identify::_convertGrid(const Mdvx::coord_t &in)
{

  titan_dp::Grid out;
  out.nx = in.nx;
  out.ny = in.ny;
  out.nz = in.nz;
  out.minx = in.minx;
  out.miny = in.miny;
  out.minz = in.minz;
  out.dx = in.dx;
  out.dy = in.dy;
  out.dz = in.dz;
  out.dz_constant = in.dz_constant;
  out.sensor_x = in.sensor_x;
  out.sensor_y = in.sensor_y;
  out.sensor_z = in.sensor_z;
  out.sensor_lat = in.sensor_lat;
  out.sensor_lon = in.sensor_lon;
  out.proj_type = in.proj_type;
  out.proj_origin_lat = in.proj_origin_lat;
  out.proj_origin_lon = in.proj_origin_lon;

  switch (in.proj_type) {
    case Mdvx::PROJ_FLAT:
      out.proj_rotation = in.proj_params.flat.rotation;
      break;
    case Mdvx::PROJ_LAMBERT_CONF:
      out.proj_lat1 = in.proj_params.lc2.lat1;
      out.proj_lat2 = in.proj_params.lc2.lat2;
      break;
    case Mdvx::PROJ_POLAR_STEREO:
      out.proj_tangent_lon = in.proj_params.ps.tan_lon;
      out.proj_pole_type = in.proj_params.ps.pole_type;
      out.proj_central_scale = in.proj_params.ps.central_scale;
      break;
    case Mdvx::PROJ_OBLIQUE_STEREO:
      out.proj_tangent_lat = in.proj_params.os.tan_lat;
      out.proj_tangent_lon = in.proj_params.os.tan_lon;
      out.proj_central_scale = in.proj_params.os.central_scale;
      break;
    case Mdvx::PROJ_TRANS_MERCATOR:
      out.proj_central_scale = in.proj_params.tmerc.central_scale;
      break;
    case Mdvx::PROJ_ALBERS:
      out.proj_lat1 = in.proj_params.albers.lat1;
      out.proj_lat2 = in.proj_params.albers.lat2;
      break;
    default: {}
  }

  return out;

}

/////////////////////////////////////////////////////////////////////
// Store a storm's gprops extension values (DpAccumulator), creating
// the columns at their first use; earlier rows are missing.
//
// A 2-D column's width is fixed by its first use, for the day file.
// The grid profiles are as wide as the grid has levels, so a later
// scan on a grid with another number of levels would not fit: its
// values are cut or padded with missing, with one warning per column.

void Identify::_storeGpropsExt(int64_t stormIndex,
                               const vector<GpropsExtValues> &extValues)
{

  titan_dp::ExtColumnSet &ext = _dataset.gpropsExt();
  for (const GpropsExtValues &ev : extValues) {

    int found = ext.findColumn(ev.name);
    size_t icol;
    if (found >= 0) {
      icol = (size_t) found;
    } else if (ev.dimName.empty()) {
      icol = ext.addColumn(ev.name, ev.units, ev.longName);
    } else {
      icol = ext.addColumn2D(ev.name, ev.values.size(), ev.dimName,
                             ev.units, ev.longName);
    }

    size_t width = ext.column(icol).width;
    if (ev.values.size() != width && _extWidthWarned.insert(ev.name).second) {
      cerr << "WARNING - " << _progName << "Identify::_storeGpropsExt" << endl;
      cerr << "  Column " << ev.name << " has " << width
           << " values per storm in this day file, but this scan gives "
           << ev.values.size() << " (another grid?)" << endl;
      cerr << "  The values are cut or padded with missing." << endl;
    }
    for (size_t kk = 0; kk < width && kk < ev.values.size(); kk++) {
      ext.value(icol, (size_t) stormIndex, kk) = ev.values[kk];
    }

  }

}

/////////////////////////////////////////////////////////////
// Store a storm's layer extension values in the Dataset, after
// addStorm(), while its scan's details are held. A column new to the
// day file is added to the schema, with missing values for the storms
// already held. Each column has one value per storm layer, as Props
// computes the layers; a count that differs from the storm's layers
// (which would be a bug) is cut or padded with missing.

void Identify::_storeLayersExt(int64_t stormIndex,
                               const vector<GpropsExtValues> &extValues)
{

  int nLayers = _dataset.storm(stormIndex).n_layers;
  for (const GpropsExtValues &ev : extValues) {
    int found = _dataset.layersExtSchema().findColumn(ev.name);
    size_t icol = (found >= 0) ? (size_t) found :
      _dataset.addLayersExtColumn(ev.name, ev.units, ev.longName);
    if ((int) ev.values.size() != nLayers &&
        _extWidthWarned.insert("layers:" + ev.name).second) {
      cerr << "WARNING - " << _progName << "Identify::_storeLayersExt" << endl;
      cerr << "  Layer column " << ev.name << " has " << ev.values.size()
           << " values for a storm with " << nLayers << " layers" << endl;
    }
    for (int il = 0; il < nLayers && il < (int) ev.values.size(); il++) {
      _dataset.layerExtValue(icol, stormIndex, il) = ev.values[il];
    }
  }

}
