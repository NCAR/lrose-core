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
///////////////////////////////////////////////////////////////
// RadxConvert.cc
//
// Mike Dixon, RAP, NCAR, P.O.Box 3000, Boulder, CO, 80307-3000, USA
//
// Jan 2010
//
///////////////////////////////////////////////////////////////

#include "RadxConvert.hh"
#include "VarTransform.hh"
#include <Radx/Radx.hh>
#include <Radx/RadxVol.hh>
#include <Radx/RadxSweep.hh>
#include <Radx/RadxRay.hh>
#include <Radx/RadxField.hh>
#include <Mdv/GenericRadxFile.hh>
#include <Radx/RadxGeoref.hh>
#include <Radx/RadxTime.hh>
#include <Radx/RadxTimeList.hh>
#include <Radx/RadxPath.hh>
#include <Radx/RadxCfactors.hh>
#include <dsserver/DsLdataInfo.hh>
#include <didss/DsInputPath.hh>
#include <toolsa/TaXml.hh>
#include <toolsa/TaStr.hh>
#include <toolsa/TaFile.hh>
#include <toolsa/pmu.h>
#include <toolsa/umisc.h>
#include <cerrno>
#include <cmath>
#include <map>
#include <set>
using namespace std;

// Constructor

RadxConvert::RadxConvert(int argc, char **argv)
  
{

  OK = TRUE;
  _nWarnCensorPrint = 0;
  _volNum = 1;

  // set programe name

  _progName = "RadxConvert";
  ucopyright((char *) _progName.c_str());
  
  // parse command line args
  
  if (_args.parse(argc, argv, _progName)) {
    cerr << "ERROR: " << _progName << endl;
    cerr << "Problem with command line args." << endl;
    OK = FALSE;
    return;
  }
  
  // get TDRP params
  
  _paramsPath = (char *) "unknown";
  if (_params.loadFromArgs(argc, argv,
			   _args.override.list, &_paramsPath)) {
    cerr << "ERROR: " << _progName << endl;
    cerr << "Problem with TDRP parameters." << endl;
    OK = FALSE;
    return;
  }

  // read params for FM301

  if (strstr(_params.FM301_params_file_path, "use-defaults") == NULL) {
    // not using defaults
    if (_fm301Params.load(_params.FM301_params_file_path,
                          nullptr, true, _args.tdrpDebug)) {
      cerr << "ERROR: " << _progName << endl;
      cerr << "Cannot load params file for FM301: "
           << _params.FM301_params_file_path << endl;
      OK = FALSE;
      return;
    }
  }

  // override WSI and ID if set
  if (_args.wmoWsi.size() > 0) {
    TDRP_str_replace(&_fm301Params.wmo__wsi, _args.wmoWsi.c_str());
    _fm301Params.sync();
  }
  if (_args.wmoId.size() > 0) {
    TDRP_str_replace(&_fm301Params.wmo__id, _args.wmoId.c_str());
    _fm301Params.sync();
  }

  // print params for KDP then exit

  if (_args.printParamsFm301) {
    _printParamsFm301();
    exit(0);
  }

  // check on overriding radar location

  if (_params.override_radar_location) {
    if (_params.radar_latitude_deg < -900 ||
        _params.radar_longitude_deg < -900 ||
        _params.radar_altitude_meters < -900) {
      cerr << "ERROR: " << _progName << endl;
      cerr << "  Problem with command line or TDRP parameters." << endl;
      cerr << "  You have chosen to override radar location" << endl;
      cerr << "  You must override latitude, longitude and altitude" << endl;
      cerr << "  You must override all 3 values." << endl;
      OK = FALSE;
    }
  }

  // set up variable transforms

  if (_params.apply_variable_transforms) {
    for (int ii = 0; ii < _params.variable_transform_fields_n; ii++) {
      const Params::variable_transform_field_t &tf =
        _params._variable_transform_fields[ii];
      VarTransform *trans = new VarTransform(tf.input_field_name,
                                             tf.control,
                                             tf.xml_tag,
                                             tf.lookup_table);
      if (trans->isOK()) {
        if (_params.debug >= Params::DEBUG_VERBOSE) {
          trans->print(cerr);
        }
        _varTrans.push_back(trans);
      } else {
        delete trans;
      }
    }
  }

  // volume number

  if (_params.override_volume_number ||
      _params.autoincrement_volume_number) {
    _volNum = _params.starting_volume_number;
  }

  // override missing values

  if (_params.override_missing_metadata_values) {
    Radx::setMissingMetaDouble(_params.missing_metadata_double);
    Radx::setMissingMetaFloat(_params.missing_metadata_float);
    Radx::setMissingMetaInt(_params.missing_metadata_int);
    Radx::setMissingMetaChar(_params.missing_metadata_char);
  }
  if (_params.override_missing_field_values) {
    Radx::setMissingFl64(_params.missing_field_fl64);
    Radx::setMissingFl32(_params.missing_field_fl32);
    Radx::setMissingSi32(_params.missing_field_si32);
    Radx::setMissingSi16(_params.missing_field_si16);
    Radx::setMissingSi08(_params.missing_field_si08);
  }

}

// destructor

RadxConvert::~RadxConvert()

{

  for (size_t ii = 0; ii < _varTrans.size(); ii++) {
    delete _varTrans[ii];
  }
  _varTrans.clear();

  // unregister process

  PMU_auto_unregister();

}

//////////////////////////////////////////////////
// Print params for FM301

void RadxConvert::_printParamsFm301()
{

  if (_params.debug) {
    cerr << "Reading FM301 params from file: " << _params.FM301_params_file_path << endl;
  }

  // do we need to expand environment variables?
  
  bool expandEnvVars = false;
  if (_args.printParamsFm301Mode.find("expand") != string::npos) {
    expandEnvVars = true;
  }

  // read in FM301 params if applicable
  
  if (strstr(_params.FM301_params_file_path, "use-defaults") == NULL) {
    // not using defaults
    if (_fm301Params.load(_params.FM301_params_file_path,
                          nullptr,
                          expandEnvVars, _args.tdrpDebug)) {
      cerr << "ERROR: " << _progName << endl;
      cerr << "Cannot read params file for Fm301Filt: "
           << _params.FM301_params_file_path << endl;
      OK = FALSE;
      return;
    }
  }

  // override WSI and ID if set
  if (_args.wmoWsi.size() > 0) {
    TDRP_str_replace(&_fm301Params.wmo__wsi, _args.wmoWsi.c_str());
    _fm301Params.sync();
  }
  if (_args.wmoId.size() > 0) {
    TDRP_str_replace(&_fm301Params.wmo__id, _args.wmoId.c_str());
    _fm301Params.sync();
  }

  // set print mode

  tdrp_print_mode_t printMode = PRINT_LONG;
  if (_args.printParamsFm301Mode.find("short") == 0) {
    printMode = PRINT_SHORT;
  } else if (_args.printParamsFm301Mode.find("norm") == 0) {
    printMode = PRINT_NORM;
  } else if (_args.printParamsFm301Mode.find("verbose") == 0) {
    printMode = PRINT_VERBOSE;
  }
  
  // do the print to stdout

  _fm301Params.print(stdout, printMode);
  
}

//////////////////////////////////////////////////
// Run

int RadxConvert::Run()
{

  if (_params.mode == Params::ARCHIVE) {
    return _runArchive();
  } else if (_params.mode == Params::FILELIST) {
    return _runFilelist();
  } else {
    if (_params.latest_data_info_avail) {
      return _runRealtimeWithLdata();
    } else {
      return _runRealtimeNoLdata();
    }
  }
}

//////////////////////////////////////////////////
// Run in filelist mode

int RadxConvert::_runFilelist()
{
  
  int iret = 0;

  if (_params.debug) {
    cerr << "Running RadxConvert" << endl;
    cerr << "  n input files: " << _args.inputFileList.size() << endl;
  }

  int nGood = 0;
  int nError = 0;
  
  if (!_params.aggregate_all_files_on_read) {

    // loop through the input file list
    
    RadxVol vol;
    if (_params.debug >= Params::DEBUG_VERBOSE) {
      vol.setDebug(true);
    }
    for (int ii = 0; ii < (int) _args.inputFileList.size(); ii++) {
      string inputPath = _args.inputFileList[ii];
      // read input file
      int jret = _readFile(inputPath, vol);
      if (jret == 0) {
        // write the volume out
        if (_writeVol(vol)) {
          cerr << "ERROR - RadxConvert::_runFileList" << endl;
          cerr << "  Cannot write volume to file" << endl;
          iret = -1;
          nError++;
          if (_params.debug) {
            cerr << "  ====>> n errors so far: " << nError << endl;
          }
        } else {
          nGood++;
          if (_params.debug) {
            cerr << "  ====>> n good files so far: " << nGood << endl;
            cerr << "  ====>> n errors     so far: " << nError << endl;
            cerr << "  ====>> sum          so far: " << nGood + nError << endl;
          }
        }
      } else if (jret < 0) {
        iret = -1;
        nError++;
        if (_params.debug) {
          cerr << "  ====>> n errors so far: " << nError << endl;
        }
      }
      // free up
      vol.clear();
    }

  } else {
    
    // aggregate the files into a single volume on read
    
    RadxVol vol;
    GenericRadxFile inFile;
    _setupRead(inFile);
    vector<string> paths = _args.inputFileList;
    if (inFile.aggregateFromPaths(paths, vol)) {
      cerr << "ERROR - RadxConvert::_runFileList" << endl;
      cerr << "  paths: " << endl;
      for (size_t ii = 0; ii < paths.size(); ii++) {
        cerr << "         " << paths[ii] << endl;
      }
      return -1;
    }
    if (_params.debug >= Params::DEBUG_VERBOSE) {
      for (size_t ii = 0; ii < paths.size(); ii++) {
        cerr << "==>> read in file: " << paths[ii] << endl;
      }
    }
    
    // write the volume out
    if (_writeVol(vol)) {
      cerr << "ERROR - RadxConvert::_runFileList" << endl;
      cerr << "  Cannot write aggregated volume to file" << endl;
      iret = -1;
    }

    nGood++;
    
  } // if (!_params.aggregate_all_files_on_read) {

  if (_params.debug) {
    cerr << "RadxConvert done" << endl;
    cerr << "====>> n good files processed: " << nGood << endl;
  }

  return iret;

}

//////////////////////////////////////////////////
// Run in archive mode

int RadxConvert::_runArchive()
{

  // get the files to be processed

  RadxTimeList tlist;
  tlist.setDir(_params.input_dir);
  tlist.setModeInterval(_args.startTime, _args.endTime);
  if (_params.aggregate_sweep_files_on_read) {
    tlist.setReadAggregateSweeps(true);
  }
  if (tlist.compile()) {
    cerr << "ERROR - RadxConvert::_runArchive()" << endl;
    cerr << "  Cannot compile time list, dir: " << _params.input_dir << endl;
    cerr << "  Start time: " << RadxTime::strm(_args.startTime) << endl;
    cerr << "  End time: " << RadxTime::strm(_args.endTime) << endl;
    cerr << tlist.getErrStr() << endl;
    return -1;
  }

  const vector<string> &paths = tlist.getPathList();
  if (paths.size() < 1) {
    cerr << "ERROR - RadxConvert::_runArchive()" << endl;
    cerr << "  No files found, dir: " << _params.input_dir << endl;
    return -1;
  }
  
  // loop through the input file list

  RadxVol vol;
  int iret = 0;
  for (size_t ii = 0; ii < paths.size(); ii++) {
    // read input file
    int jret = _readFile(paths[ii], vol);
    if (jret == 0) {
      // write the volume out
      if (_writeVol(vol)) {
        cerr << "ERROR - RadxConvert::_runArchive" << endl;
        cerr << "  Cannot write volume to file" << endl;
        return -1;
      }
    } else if (jret < 0) {
      iret = -1;
    }
    // free up
    vol.clear();
  }

  return iret;

}

//////////////////////////////////////////////////
// Run in realtime mode with latest data info

int RadxConvert::_runRealtimeWithLdata()
{

  // init process mapper registration

  PMU_auto_init(_progName.c_str(), _params.instance,
                PROCMAP_REGISTER_INTERVAL);

  // watch for new data to arrive

  LdataInfo ldata(_params.input_dir,
                  _params.debug >= Params::DEBUG_VERBOSE);
  if (strlen(_params.search_ext) > 0) {
    ldata.setDataFileExt(_params.search_ext);
  }

  RadxVol vol;
  int iret = 0;
  int msecsWait = _params.wait_between_checks * 1000;
  while (true) {
    ldata.readBlocking(_params.max_realtime_data_age_secs,
                       msecsWait, PMU_auto_register);
    const string path = ldata.getDataPath();
    // read input file
    int jret = _readFile(path, vol);
    if (jret == 0) {
      // write the volume out
      if (_writeVol(vol)) {
        cerr << "ERROR - RadxConvert::_runRealtimeWithLdata" << endl;
        cerr << "  Cannot write volume to file" << endl;
        return -1;
      }
    } else if (jret < 0) {
      iret = -1;
    }
    // free up
    vol.clear();
  }

  return iret;

}

//////////////////////////////////////////////////
// Run in realtime mode without latest data info

int RadxConvert::_runRealtimeNoLdata()
{

  // init process mapper registration

  PMU_auto_init(_progName.c_str(), _params.instance,
                PROCMAP_REGISTER_INTERVAL);
  
  // Set up input path

  DsInputPath input(_progName,
		    _params.debug >= Params::DEBUG_VERBOSE,
		    _params.input_dir,
		    _params.max_realtime_data_age_secs,
		    PMU_auto_register,
		    _params.latest_data_info_avail,
		    false);

  input.setFileQuiescence(_params.file_quiescence);
  input.setSearchExt(_params.search_ext);
  input.setRecursion(_params.search_recursively);
  input.setMaxRecursionDepth(_params.max_recursion_depth);
  input.setMaxDirAge(_params.max_realtime_data_age_secs);

  int iret = 0;
  RadxVol vol;

  while(true) {

    // check for new data
    
    char *path = input.next(false);
    
    if (path == NULL) {
      
      // sleep a bit
      
      PMU_auto_register("Waiting for data");
      umsleep(_params.wait_between_checks * 1000);

    } else {

      // read the input file
      
      int jret = _readFile(path, vol);
      if (jret == 0) {
        // write the volume out
        if (_writeVol(vol)) {
          cerr << "ERROR - RadxConvert::_runRealtimeNoLdata" << endl;
          cerr << "  Cannot write volume to file" << endl;
          return -1;
        }
      } else if (jret < 0) {
        iret = -1;
      }

      // free up
      vol.clear();
  
    }

  } // while

  return iret;

}

//////////////////////////////////////////////////
// Read in a file
// accounting for special cases such as gematronik
// Returns 0 on success
//         1 if already read,
//         -1 on failure

int RadxConvert::_readFile(const string &readPath,
                           RadxVol &vol)
{
  
  PMU_auto_register("Processing file");

  // clear all data on volume object

  vol.clear();

  // check file name
  
  if (strlen(_params.search_ext) > 0) {
    RadxPath rpath(readPath);
    if (strcmp(rpath.getExt().c_str(), _params.search_ext)) {
      if (_params.debug) {
        cerr << "WARNING - ignoring file: " << readPath << endl;
        cerr << "  Does not have correct extension: "
             << _params.search_ext << endl;
      }
      return -1;
    }
  }
  
  if (strlen(_params.search_substr) > 0) {
    RadxPath rpath(readPath);
    if (rpath.getFile().find(_params.search_substr)
        == string::npos) {
      if (_params.debug) {
        cerr << "WARNING - ignoring file: " << readPath << endl;
        cerr << "  Does not contain required substr: "
             << _params.search_substr << endl;
      }
      return -1;
    }
  }

  // check we have not already processed this file
  // in the file aggregation step
  // if not clear _readPaths

  RadxPath rpath(readPath);
  for (auto ii = _readPaths.begin(); ii != _readPaths.end(); ii++) {
    RadxPath tpath(*ii);
    if (rpath.getFile() == tpath.getFile()) {
      if (_params.debug >= Params::DEBUG_EXTRA) {
        cerr << "Skipping file: " << readPath << endl;
        cerr << "  Previously processed" << endl;
      }
      return 1;
    }
  }
  
  _readPaths.clear();

  if (_params.debug) {
    cerr << "INFO - RadxConvert::Run" << endl;
    cerr << "  Input path: " << readPath << endl;
  }
  
  // if we are reading gematronik files in realtime mode, we need to wait
  // for all fields to be written before proceeding
  
  if (_params.mode == Params::REALTIME && _params.gematronik_realtime_mode) {
    if (_params.debug) {
      cerr << "Waiting for all Gematronik fields, sleeping for secs: "
           << _params.gematronik_realtime_wait_secs << endl;
    }
    for (int ii = 0; ii < _params.gematronik_realtime_wait_secs; ii++) {
      PMU_auto_register("Waiting for Gematronik files");
      umsleep(1000);
    }
    PMU_force_register("Got Gematronik files");
  }
  
  GenericRadxFile inFile;
  _setupRead(inFile);
  
  // read in file

  int iret = 0;
  if (inFile.readFromPath(readPath, vol)) {
    cerr << "ERROR - RadxConvert::_readFile" << endl;
    cerr << "  path: " << readPath << endl;
    cerr << inFile.getErrStr() << endl;
    iret = -1;
  }
  
  // save read paths used

  vector<string> rpaths = inFile.getReadPaths();
  for (size_t ii = 0; ii < rpaths.size(); ii++) {
    if (_params.debug >= Params::DEBUG_VERBOSE) {
      cerr << "  ==>> used file: " << rpaths[ii] << endl;
    }
    _readPaths.insert(rpaths[ii]);
  }

  if (iret) {
    return -1;
  }

  // if requested, change some of the characteristics

  if (_params.override_instrument_type) {
    vol.setInstrumentType((Radx::InstrumentType_t) _params.instrument_type);
  }
  if (_params.override_platform_type) {
    vol.setPlatformType((Radx::PlatformType_t) _params.platform_type);
  }
  if (_params.override_primary_axis) {
    vol.setPrimaryAxis((Radx::PrimaryAxis_t) _params.primary_axis);
    // if we change the primary axis, we need to reapply the georefs
    if (_params.apply_georeference_corrections) {
      vol.applyGeorefs(true);
    }
  }
  if (_params.read_georeference_corrections) {
    _readGeorefCorrections(vol);
    // if we change the corrections, we need to reapply the georefs
    if (_params.apply_georeference_corrections) {
      vol.applyGeorefs(true);
    }
  }
  if (_params.override_beam_width || _params.override_antenna_gain) {
    RadxPlatform platform = vol.getPlatform();
    if (_params.override_beam_width) {
      platform.setRadarBeamWidthDegH(_params.beam_width_deg_h);
      platform.setRadarBeamWidthDegV(_params.beam_width_deg_v);
    }
    if (_params.override_antenna_gain) {
      platform.setRadarAntennaGainDbH(_params.antenna_gain_db_h);
      platform.setRadarAntennaGainDbV(_params.antenna_gain_db_v);
    }
    vol.setPlatform(platform);
  }
  if (_params.reverse_sweep_order_in_vol) {
    vol.reverseSweepOrder();
  }

  return 0;

}

//////////////////////////////////////////////////
// Read in the georef corrections
// Returns 0 on success, -1 on failure

int RadxConvert::_readGeorefCorrections(RadxVol &vol)
  
{

  // open the file
  
  TaFile taFile;
  FILE *inFile = taFile.fopen(_params.georeference_corrections_path, "r");
  if (inFile == NULL) {
    int errNum = errno;
    cerr << "ERROR - RadxConvert::_readGeorefCorrections" << endl;
    cerr << "  path: " << _params.georeference_corrections_path << endl;
    cerr << "  " << strerror(errNum) << endl;
    return -1;
  }

  // read in the data line by line

  RadxCfactors cfac;

  int iret = 0;
  while (!feof(inFile)) {

    char line[1024];
    if (fgets(line, 1024, inFile) == NULL) {
      continue;
    }

    // tokenize the line
    
    vector<string> toks;
    TaStr::tokenize(line, " ", toks);
    
    if (toks.size() >= 3) {
      // retrieve the correction value
      double val = strtod(toks[2].c_str(), NULL);
      if (errno == ERANGE) {
        cerr << "ERROR - RadxConvert::_readGeorefCorrections" << endl;
        cerr << "  reading file: "
             << _params.georeference_corrections_path << endl;
        cerr << "  line: " << line;
        iret = -1;
      }
      // store in cfac
      if (toks[0].find("azimuth") != string::npos) {
        cfac.setAzimuthCorr(val);
      } else if (toks[0].find("elevation") != string::npos) {
        cfac.setElevationCorr(val);
      } else if (toks[0].find("range") != string::npos) {
        cfac.setRangeCorr(val);
      } else if (toks[0].find("longitude") != string::npos) {
        cfac.setLongitudeCorr(val);
      } else if (toks[0].find("latitude") != string::npos) {
        cfac.setLatitudeCorr(val);
      } else if (toks[0].find("pressure_alt") != string::npos) {
        cfac.setPressureAltCorr(val);
      } else if (toks[0].find("radar_alt") != string::npos) {
        cfac.setAltitudeCorr(val);
      } else if (toks[0].find("ew_gndspd") != string::npos) {
        cfac.setEwVelCorr(val);
      } else if (toks[0].find("ns_gndspd") != string::npos) {
        cfac.setNsVelCorr(val);
      } else if (toks[0].find("vert_vel") != string::npos) {
        cfac.setVertVelCorr(val);
      } else if (toks[0].find("heading") != string::npos) {
        cfac.setHeadingCorr(val);
      } else if (toks[0].find("roll") != string::npos) {
        cfac.setRollCorr(val);
      } else if (toks[0].find("pitch") != string::npos) {
        cfac.setPitchCorr(val);
      } else if (toks[0].find("drift") != string::npos) {
        cfac.setDriftCorr(val);
      } else if (toks[0].find("rot_angle") != string::npos) {
        cfac.setRotationCorr(val);
      } else if (toks[0].find("tilt") != string::npos) {
        cfac.setTiltCorr(val);
      }
    }
    
  } // while (!feof ...

  if (_params.debug) {
    cerr << "=================================================" << endl;
    cerr << "Read in georef corrections from file: "
         << _params.georeference_corrections_path << endl;
    cfac.print(cerr);
    cerr << "=================================================" << endl;
  }
  
  vol.setCfactors(cfac);
  return iret;
  
}

//////////////////////////////////////////////////
// Finalize the volume based on parameters
// Returns 0 on success, -1 on failure

void RadxConvert::_finalizeVol(RadxVol &vol)
  
{

  // remove unwanted fields
  
  if (_params.exclude_specified_fields) {
    for (int ii = 0; ii < _params.excluded_fields_n; ii++) {
      if (_params.debug) {
        cerr << "Removing field name: " << _params._excluded_fields[ii] << endl;
      }
      vol.removeField(_params._excluded_fields[ii]);
    }
  }

  if (_params.set_output_fields && !_params.write_other_fields_unchanged) {
    vector<string> uniqueFields = vol.getUniqueFieldNameList();
    for (size_t jj = 0; jj < uniqueFields.size(); jj++) {
      string fname = uniqueFields[jj]; 
      bool keep = false;
      for (int ii = 0; ii < _params.output_fields_n; ii++) {
        if (fname == _params._output_fields[ii].input_field_name) {
          keep = true;
          break;
        }
      } // ii
      if (!keep) {
        vol.removeField(fname);
      }
    } // jj
  }

  // override start range and/or gate spacing

  if (_params.override_start_range || _params.override_gate_spacing) {
    vol.remapRangeGeom(_params.start_range_km, _params.gate_spacing_km);
  }

  // remap geometry as applicable

  if (_params.remap_to_predominant_range_geometry) {
    vol.remapToPredomGeom();
  }
  if (_params.remap_to_finest_range_geometry) {
    vol.remapToFinestGeom();
  }

  // override radar location if requested
  
  if (_params.override_radar_location) {
    vol.overrideLocation(_params.radar_latitude_deg,
                         _params.radar_longitude_deg,
                         _params.radar_altitude_meters / 1000.0);
  }
    
  // override radar altitude if requested
  
  if (_params.override_altitude_only) {
    vol.overrideAltitude(_params.radar_altitude_meters / 1000.0);
  }

  if (_params.override_height_agl) {
    vol.overrideSensorHtAglM(_params.radar_height_agl_meters);
  }

  // override radar name and site name if requested
  
  if (_params.override_instrument_name) {
    vol.setInstrumentName(_params.instrument_name);
  }
  if (_params.override_site_name) {
    vol.setSiteName(_params.site_name);
  }
  if (_params.override_scan_name) {
    vol.setScanName(_params.scan_name);
  }
    
  // apply time offset

  if (_params.apply_time_offset) {
    if (_params.debug) {
      cerr << "NOTE: applying time offset (secs): " 
           << _params.time_offset_secs << endl;
    }
    vol.applyTimeOffsetSecs(_params.time_offset_secs);
  }

  // set nyquist
  
  if (_params.set_nyquist_velocity) {
    set<string> fieldSet = vol.getUniqueFieldNameSet();
    int count = 0;
    for (int ii = 0; ii < _params.nyquist_fields_n; ii++) {
      const Params::nyquist_field_t &nField = _params._nyquist_fields[ii];
      string fieldName = nField.field_name;
      if (fieldSet.find(fieldName) != fieldSet.end()) {
        if (count == 0) {
          vol.setNyquistMps(nField.nyquist_mps);
        }
        vol.setFieldFolds(fieldName, true,
                          -1.0 * nField.nyquist_mps, nField.nyquist_mps);
        count++;
      } else {
        cerr << "WARNING: field not found for setting nyquist: " << fieldName << endl;
      }
    } // ii
  }

  // apply angle offsets

  if (_params.apply_azimuth_offset) {
    if (_params.debug) {
      cerr << "NOTE: applying azimuth offset (deg): " 
           << _params.azimuth_offset << endl;
    }
    vol.applyAzimuthOffset(_params.azimuth_offset);
  }
  if (_params.apply_elevation_offset) {
    if (_params.debug) {
      cerr << "NOTE: applying elevation offset (deg): " 
           << _params.elevation_offset << endl;
    }
    vol.applyElevationOffset(_params.elevation_offset);
  }

  // sweep angles

  if (_params.recompute_sweep_fixed_angles) {
    if (_params.debug) {
      cerr << "DEBUG - recomputing sweep fixed angles from ray data" << endl;
    }
    vol.computeFixedAnglesFromRays();
  }

  // sweep limits
  
  if (_params.adjust_sweep_limits_using_angles) {
    if (_params.debug) {
      cerr << "DEBUG - adjusting sweep limits using angles" << endl;
    }
    vol.adjustSweepLimitsUsingAngles();
  }

  // regroup rays into one sweep per elevation

  if (_params.regroup_sweeps_by_ray_elevation) {
    if (_params.debug) {
      cerr << "DEBUG - regrouping sweeps by ray elevation, resolution: "
           << _params.regroup_elevation_resolution_deg << endl;
    }
    _regroupSweepsByRayElevation(vol);
  }

  // sweep mode

  if (_params.override_sweep_mode) {
    vector<RadxRay *> &rays = vol.getRays();
    for (size_t ii = 0; ii < rays.size(); ii++) {
      rays[ii]->setSweepMode((Radx::SweepMode_t) _params.sweep_mode);
    }
    vector<RadxSweep *> &sweeps = vol.getSweeps();
    for (size_t ii = 0; ii < sweeps.size(); ii++) {
      sweeps[ii]->setSweepMode((Radx::SweepMode_t) _params.sweep_mode);
    }
  } else if (_params.set_sweep_mode_from_ray_angles) {
    vol.setSweepScanModeFromRayAngles();
  }

  // set number of gates constant if requested

  if (_params.set_ngates_constant) {
    if (_params.debug) {
      cerr << "DEBUG - setting nGates constant" << endl;
    }
    vol.setNGatesConstant();
  }

  // optimize transitions in surveillance mode

  if (_params.optimize_surveillance_transitions) {
    vol.optimizeSurveillanceTransitions(_params.optimized_transitions_max_elev_error);
  }

  // trim to 360s if requested

  if (_params.trim_surveillance_sweeps_to_360deg) {
    if (_params.debug) {
      cerr << "DEBUG - trimming surveillance sweeps to 360 deg" << endl;
    }
    vol.trimSurveillanceSweepsTo360Deg();
  }

  // clear antenna transition flags if requested
  
  if (_params.clear_transition_flag_on_all_rays) {
    if (_params.debug) {
      cerr << "DEBUG - clearing transition flag on all rays" << endl;
    }
    vol.clearTransitionFlagOnAllRays();
  }
  
  // remove transitions if requested
  
  if (_params.remove_rays_with_antenna_transitions) {
    if (_params.debug) {
      cerr << "DEBUG - removing transitions" << endl;
    }
    vol.removeTransitionRays(_params.transition_nrays_margin);
  }

  // reorder sweeps if requested

  if (_params.sort_sweeps_by_fixed_angle) {
    if (_params.debug) {
      cerr << "DEBUG - sorting sweeps by fixed angle" << endl;
    }
    vol.sortSweepsByFixedAngle();
  }
  
  // combine sweeps if requested

  if (_params.combine_sweeps_by_fixed_angle) {
    if (_params.debug) {
      cerr << "DEBUG - combining sweeps by fixed angle, max diff: "
           << _params.combined_sweep_max_fixed_angle_diff << endl;
    }
    vol.combineSweepsByFixedAngle(_params.combined_sweep_max_fixed_angle_diff);
  }
  
  // reorder rays by time if requested

  if (_params.sort_rays_by_time) {
    if (_params.debug) {
      cerr << "DEBUG - sorting rays by increasing time order" << endl;
    }
    vol.sortRaysByTime();
  } else if (_params.sort_rays_by_time_decreasing) {
    if (_params.debug) {
      cerr << "DEBUG - sorting rays by decreasing time order" << endl;
    }
    vol.sortRaysByTimeDecreasing();
  }
  
  // add SNR field if required

  if (_params.add_SNR_field) {
    if (_params.debug) {
      cerr << "DEBUG - adding estimated SNR field based on DBZ" << endl;
    }
    _addSnrField(vol);
  }

  // censor as needed

  if (_params.apply_censoring) {
    if (_params.debug) {
      cerr << "DEBUG - applying censoring" << endl;
    }
    _censorFields(vol);
  }

  if (_params.censor_test_pulse_ring) {
    if (_params.debug) {
      cerr << "DEBUG - censoring the test pulse ring" << endl;
    }
    bool censorAllFields = !_params.specify_fields_to_be_censored;
    vector<string> fieldNames;
    for (int ii = 0; ii < _params.fields_to_be_censored_n; ii++) {
      fieldNames.push_back(_params._fields_to_be_censored[ii]);
    }
    vol.censorRangeRing(_params.test_pulse_min_range_km,
                        _params.test_pulse_max_range_km,
                        true,
                        _params.test_pulse_field_name,
                        _params.test_pulse_margin_km,
                        censorAllFields, fieldNames);
  } // if (_params.censor_test_pulse_ring) {

  // linear transform on fields as required

  if (_params.apply_linear_transforms) {
    if (_params.debug) {
      cerr << "DEBUG - applying linear transforms" << endl;
    }
    _applyLinearTransform(vol);
  }

  if (_params.apply_variable_transforms) {
    if (_params.debug) {
      cerr << "DEBUG - applying variable transforms" << endl;
    }
    _applyVariableTransform(vol);
  }

  // set field type, names, units etc
  
  _convertFields(vol);

  if (_params.set_output_encoding_for_all_fields) {
    _convertAllFields(vol);
  }

  // reload sweep and/or volume info from rays

  if (_params.reload_sweep_info_from_rays) {
    vol.loadSweepInfoFromRays();
  }
  if (_params.reload_volume_info_from_rays) {
    vol.loadVolumeInfoFromRays();
  }

  // volume number
  
  if (_params.override_volume_number ||
      _params.autoincrement_volume_number) {
    vol.setVolumeNumber(_volNum);
  }
  if (_params.autoincrement_volume_number) {
    _volNum++;
  }

  if (_params.combine_rhi) {
    vol.combineRhi();
  }

  // override sweep type labels

  if (_params.override_sweep_mode_labels) {
    vol.setSweepModeSectorLabel(_params.sweep_mode_labels.sector_label);
    vol.setSweepModeCoplaneLabel(_params.sweep_mode_labels.coplane_label);
    vol.setSweepModeRhiLabel(_params.sweep_mode_labels.rhi_label);
    vol.setSweepModeVertLabel(_params.sweep_mode_labels.vert_label);
    vol.setSweepModeIdleLabel(_params.sweep_mode_labels.idle_label);
    vol.setSweepModeAzSurLabel(_params.sweep_mode_labels.az_sur_label);
    vol.setSweepModeElSurLabel(_params.sweep_mode_labels.el_sur_label);
    vol.setSweepModeSectorLabel(_params.sweep_mode_labels.sector_label);
    vol.setSweepModeSectorLabel(_params.sweep_mode_labels.sector_label);
    vol.setSweepModeSectorLabel(_params.sweep_mode_labels.sector_label);
    vol.setSweepModeSectorLabel(_params.sweep_mode_labels.sector_label);
    vol.setSweepModeSectorLabel(_params.sweep_mode_labels.sector_label);
    vol.setSweepModeSectorLabel(_params.sweep_mode_labels.sector_label);
    vol.setSweepModeSectorLabel(_params.sweep_mode_labels.sector_label);
    vol.setSweepModeSectorLabel(_params.sweep_mode_labels.sector_label);
    vol.setSweepModeSectorLabel(_params.sweep_mode_labels.sector_label);
    vol.setSweepModeSectorLabel(_params.sweep_mode_labels.sector_label);
  }
  
  // set global attributes

  _setGlobalAttr(vol);

}

//////////////////////////////////////////////////
// set up read

void RadxConvert::_setupRead(RadxFile &file)
{

  if (_params.debug >= Params::DEBUG_VERBOSE) {
    file.setDebug(true);
  }
  if (_params.debug >= Params::DEBUG_EXTRA) {
    file.setVerbose(true);
  }

  if (_params.set_fixed_angle_limits) {
    file.setReadFixedAngleLimits(_params.lower_fixed_angle_limit,
                                 _params.upper_fixed_angle_limit);
    if (_params.lower_fixed_angle_limit == _params.upper_fixed_angle_limit) {
      // relax strict angle checking since only a single angle is specified
      // which means the user wants the closest angle
      file.setReadStrictAngleLimits(false);
    }
  } else if (_params.set_sweep_num_limits) {
    file.setReadSweepNumLimits(_params.lower_sweep_num,
                               _params.upper_sweep_num);
  }

  if (!_params.apply_strict_angle_limits) {
    file.setReadStrictAngleLimits(false);
  }

  if (!_params.write_other_fields_unchanged) {

    if (_params.set_output_fields) {
      for (int ii = 0; ii < _params.output_fields_n; ii++) {
        file.addReadField(_params._output_fields[ii].input_field_name);
      }
    }

    if (_params.apply_linear_transforms) {
      for (int ii = 0; ii < _params.transform_fields_n; ii++) {
        file.addReadField(_params._transform_fields[ii].input_field_name);
      }
    }
    
    if (_params.apply_censoring) {
      for (int ii = 0; ii < _params.censoring_fields_n; ii++) {
        file.addReadField(_params._censoring_fields[ii].name);
      }
      if (_params.specify_fields_to_be_censored) {
        for (int ii = 0; ii < _params.fields_to_be_censored_n; ii++) {
          file.addReadField(_params._fields_to_be_censored[ii]);
        }
      }
    }
    
  }

  if (_params.aggregate_sweep_files_on_read) {
    file.setReadAggregateSweeps(true);
  } else {
    file.setReadAggregateSweeps(false);
  }

  if (_params.ignore_idle_scan_mode_on_read) {
    file.setReadIgnoreIdleMode(true);
  } else {
    file.setReadIgnoreIdleMode(false);
  }

  if (_params.remove_rays_with_all_data_missing) {
    file.setReadRemoveRaysAllMissing(true);
  } else {
    file.setReadRemoveRaysAllMissing(false);
  }

  if (_params.preserve_sweeps) {
    file.setReadPreserveSweeps(true);
  } else {
    file.setReadPreserveSweeps(false);
  }

  if (_params.preserve_rays) {
    file.setReadPreserveRays(true);
  } else {
    file.setReadPreserveRays(false);
  }

  if (_params.remove_long_range_rays) {
    file.setReadRemoveLongRange(true);
  } else {
    file.setReadRemoveLongRange(false);
  }

  if (_params.remove_short_range_rays) {
    file.setReadRemoveShortRange(true);
  } else {
    file.setReadRemoveShortRange(false);
  }

  if (_params.set_max_range) {
    file.setReadMaxRangeKm(_params.max_range_km);
  }

  if (_params.change_radar_latitude_sign) {
    file.setChangeLatitudeSignOnRead(true);
  }

  if (_params.apply_georeference_corrections &&
      !_params.override_primary_axis &&
      !_params.read_georeference_corrections) {
    file.setApplyGeorefsOnRead(true);
  }

  if (_params.read_set_radar_num) {
    file.setRadarNumOnRead(_params.read_radar_num);
  }
  
  if (_params.debug >= Params::DEBUG_EXTRA) {
    file.printReadRequest(cerr);
  }

}

//////////////////////////////////////////////////
// apply linear transform to fields as required

void RadxConvert::_applyLinearTransform(RadxVol &vol)
{

  for (int ii = 0; ii < _params.transform_fields_n; ii++) {
    const Params::transform_field_t &tfld = _params._transform_fields[ii];
    string iname = tfld.input_field_name;
    double scale = tfld.transform_scale;
    double offset = tfld.transform_offset;
    bool fieldFolds = tfld.field_folds;
    double foldingValue = tfld.folding_value;
    vol.applyLinearTransform(iname, scale, offset,
                             fieldFolds, foldingValue);
  } // ii

}

/////////////////////////////////////////////////////////
// apply variable linear transforms to fields as required

void RadxConvert::_applyVariableTransform(RadxVol &vol)
{

  for (size_t itrans = 0; itrans < _varTrans.size(); itrans++) {

    // get transform details
    
    const VarTransform *trans = _varTrans[itrans];
    string iname = trans->getFieldName();

    if (trans->getControl() == Params::STATUS_XML_FIELD) {

      // get metadataVal

      string tag = trans->getXmlTag();
      const string &statusXml = vol.getStatusXml();
      double metadataVal = 0.0;
      if (TaXml::readDouble(statusXml, tag, metadataVal) == 0) {
      
        // get scale and offset
        
        double scale, offset;
        trans->getCoeffs(metadataVal, scale, offset);

        if (_params.debug >= Params::DEBUG_VERBOSE) {
          cerr << "NOTE - applying  variable scale and offset" << endl;
          cerr << "    field: " << iname << endl;
          cerr << "    xmlTag: " << tag << endl;
          cerr << "    xmlVal: " << metadataVal << endl;
          cerr << "    scale: " << scale << endl;
          cerr << "    offset: " << offset << endl;
        }
        
        // apply transform
        
        vector<RadxRay *> &rays = vol.getRays();
        for (size_t ii = 0; ii < rays.size(); ii++) {
          RadxRay *ray = rays[ii];
          ray->applyLinearTransform(iname, scale, offset);
        }

      } // if (TaXml::readDouble( ...
      
    } else if (trans->getControl() == Params::ELEVATION_DEG) {

      vector<RadxRay *> &rays = vol.getRays();
      for (size_t ii = 0; ii < rays.size(); ii++) {
        RadxRay *ray = rays[ii];
        double elevDeg = ray->getElevationDeg();
        // get scale and offset
        double scale, offset;
        trans->getCoeffs(elevDeg, scale, offset);
        ray->applyLinearTransform(iname, scale, offset);
      }

    } else if (trans->getControl() == Params::PULSE_WIDTH_US) {

      vector<RadxRay *> &rays = vol.getRays();
      for (size_t ii = 0; ii < rays.size(); ii++) {
        RadxRay *ray = rays[ii];
        double pulseWidthUs = ray->getPulseWidthUsec();
        // get scale and offset
        double scale, offset;
        trans->getCoeffs(pulseWidthUs, scale, offset);
        ray->applyLinearTransform(iname, scale, offset);
      }

    } // if (trans->getControl() ...

  } // itrans

}

//////////////////////////////////////////////////
// rename fields as required

void RadxConvert::_convertFields(RadxVol &vol)
{

  if (!_params.set_output_fields) {
    return;
  }

  for (int ii = 0; ii < _params.output_fields_n; ii++) {

    const Params::output_field_t &ofld = _params._output_fields[ii];
    
    string iname = ofld.input_field_name;
    string oname = ofld.output_field_name;
    string lname = ofld.long_name;
    string sname = ofld.standard_name;
    string ounits = ofld.output_units;
    
    Radx::DataType_t dtype = Radx::ASIS;
    switch(ofld.encoding) {
      case Params::OUTPUT_ENCODING_FLOAT32:
        dtype = Radx::FL32;
        break;
      case Params::OUTPUT_ENCODING_INT32:
        dtype = Radx::SI32;
        break;
      case Params::OUTPUT_ENCODING_INT16:
        dtype = Radx::SI16;
        break;
      case Params::OUTPUT_ENCODING_INT08:
        dtype = Radx::SI08;
        break;
      case Params::OUTPUT_ENCODING_ASIS:
        dtype = Radx::ASIS;
      default: {}
    }

    if (ofld.output_scaling == Params::SCALING_DYNAMIC) {
      vol.convertField(iname, dtype, 
                       oname, ounits, sname, lname);
    } else {
      vol.convertField(iname, dtype, 
                       ofld.output_scale, ofld.output_offset,
                       oname, ounits, sname, lname);
    }
    
  }

}

//////////////////////////////////////////////////
// convert all fields to specified output encoding

void RadxConvert::_convertAllFields(RadxVol &vol)
{

  switch(_params.output_encoding) {
    case Params::OUTPUT_ENCODING_FLOAT32:
      vol.convertToFl32();
      return;
    case Params::OUTPUT_ENCODING_INT32:
      vol.convertToSi32();
      return;
    case Params::OUTPUT_ENCODING_INT16:
      vol.convertToSi16();
      return;
    case Params::OUTPUT_ENCODING_INT08:
      vol.convertToSi08();
      return;
    case Params::OUTPUT_ENCODING_ASIS:
    default:
      return;
  }

}

//////////////////////////////////////////////////
// set up write

void RadxConvert::_setupWrite(RadxFile &file)
{

  if (_params.debug) {
    file.setDebug(true);
  }
  if (_params.debug >= Params::DEBUG_EXTRA) {
    file.setVerbose(true);
  }

  if (_params.output_filename_mode == Params::START_TIME_ONLY) {
    file.setWriteFileNameMode(RadxFile::FILENAME_WITH_START_TIME_ONLY);
  } else if (_params.output_filename_mode == Params::END_TIME_ONLY) {
    file.setWriteFileNameMode(RadxFile::FILENAME_WITH_END_TIME_ONLY);
  } else {
    file.setWriteFileNameMode(RadxFile::FILENAME_WITH_START_AND_END_TIMES);
  }

  if (_params.output_compressed) {
    file.setWriteCompressed(true);
    file.setCompressionLevel(_params.compression_level);
  } else {
    file.setWriteCompressed(false);
  }

  if (_params.output_native_byte_order) {
    file.setWriteNativeByteOrder(true);
  } else {
    file.setWriteNativeByteOrder(false);
  }

  // set output format

  switch (_params.output_format) {
    case Params::OUTPUT_FORMAT_UF:
      file.setFileFormat(RadxFile::FILE_FORMAT_UF);
      break;
    case Params::OUTPUT_FORMAT_DORADE:
      file.setFileFormat(RadxFile::FILE_FORMAT_DORADE);
      break;
    case Params::OUTPUT_FORMAT_FORAY:
      file.setFileFormat(RadxFile::FILE_FORMAT_FORAY_NC);
      break;
    case Params::OUTPUT_FORMAT_NEXRAD:
      file.setFileFormat(RadxFile::FILE_FORMAT_NEXRAD_AR2);
      break;
    case Params::OUTPUT_FORMAT_MDV_RADIAL:
      file.setFileFormat(RadxFile::FILE_FORMAT_MDV_RADIAL);
      break;
    case Params::OUTPUT_FORMAT_NSSL_MRD:
      file.setFileFormat(RadxFile::FILE_FORMAT_NSSL_MRD);
      break;
    case Params::OUTPUT_FORMAT_ODIM_HDF5:
      file.setFileFormat(RadxFile::FILE_FORMAT_ODIM_HDF5);
      break;
    case Params::OUTPUT_FORMAT_CFRADIAL2:
      file.setFileFormat(RadxFile::FILE_FORMAT_CFRADIAL2);
      break;
    case Params::OUTPUT_FORMAT_FM301:
      file.setFileFormat(RadxFile::FILE_FORMAT_FM301);
      break;
    default:
    case Params::OUTPUT_FORMAT_CFRADIAL:
      file.setFileFormat(RadxFile::FILE_FORMAT_CFRADIAL);
  }

  // set netcdf format - used for CfRadial

  switch (_params.netcdf_style) {
    case Params::NETCDF4_CLASSIC:
      file.setNcFormat(RadxFile::NETCDF4_CLASSIC);
      break;
    case Params::NC64BIT:
      file.setNcFormat(RadxFile::NETCDF_OFFSET_64BIT);
      break;
    case Params::NETCDF4:
      file.setNcFormat(RadxFile::NETCDF4);
      break;
    default:
      file.setNcFormat(RadxFile::NETCDF_CLASSIC);
  }

  if (_params.write_individual_sweeps) {
    file.setWriteIndividualSweeps(true);
  }

  if (_params.output_force_ngates_vary) {
    file.setWriteForceNgatesVary(true);
  }

  if (strlen(_params.output_filename_prefix) > 0) {
    file.setWriteFileNamePrefix(_params.output_filename_prefix);
  }
  if (strlen(_params.output_filename_suffix) > 0) {
    file.setWriteFileNameSuffix(_params.output_filename_suffix);
  }

  file.setWriteInstrNameInFileName(_params.include_instrument_name_in_file_name);
  file.setWriteSiteNameInFileName(_params.include_site_name_in_file_name);
  file.setWriteSubsecsInFileName(_params.include_subsecs_in_file_name);
  file.setWriteScanTypeInFileName(_params.include_scan_type_in_file_name);
  file.setWriteScanNameInFileName(_params.include_scan_name_in_file_name);
  file.setWriteScanIdInFileName(_params.include_scan_id_in_file_name);
  file.setWriteRangeResolutionInFileName(_params.include_range_resolution_in_file_name);
  file.setWriteVolNumInFileName(_params.include_vol_num_in_file_name);
  file.setWriteHyphenInDateTime(_params.use_hyphen_in_file_name_datetime_part);

  if (_params.write_using_proposed_standard_name_attr) {
    file.setWriteProposedStdNameInNcf(true);
  }

}

//////////////////////////////////////////////////
// set selected global attributes

void RadxConvert::_setGlobalAttr(RadxVol &vol)
{

  vol.setDriver("RadxConvert(NCAR)");

  if (strlen(_params.convention_override) > 0) {
    vol.setConvention(_params.convention_override);
  }

  if (strlen(_params.subconvention_override) > 0) {
    vol.setSubConventions(_params.subconvention_override);
  }

  vol.setFm301Params(&_fm301Params);
  
  if (strlen(_fm301Params.wmo__wsi) > 0) {
    vol.setWmoWsi(_fm301Params.wmo__wsi);
  }

  if (strlen(_fm301Params.wmo__id) > 0) {
    vol.setWmoId(_fm301Params.wmo__id);
  }

  if (strlen(_fm301Params.wmo__cf_profile) > 0) {
    vol.setWmoCfProfile(_fm301Params.wmo__cf_profile);
  }

  if (strlen(_fm301Params.wmo__data_category) > 0) {
    vol.setWmoDataCategory(_fm301Params.wmo__data_category);
  }
  
  if (strlen(_fm301Params.wmo__data_policy) > 0) {
    vol.setWmoDataPolicy(_fm301Params.wmo__data_policy);
  }

  if (strlen(_fm301Params.wmo__originating_centre) > 0) {
    vol.setWmoOriginatingCentre(_fm301Params.wmo__originating_centre);
  }

  if (strlen(_fm301Params.wmo__originating_sub_centre) > 0) {
    vol.setWmoOriginatingCentre(_fm301Params.wmo__originating_sub_centre);
  }

  if (strlen(_params.version_override) > 0) {
    vol.setVersion(_params.version_override);
  }

  if (strlen(_params.title_override) > 0) {
    vol.setTitle(_params.title_override);
  }

  if (strlen(_params.institution_override) > 0) {
    vol.setInstitution(_params.institution_override);
  }

  if (strlen(_params.references_override) > 0) {
    vol.setReferences(_params.references_override);
  }

  if (strlen(_params.source_override) > 0) {
    vol.setSource(_params.source_override);
  }

  if (strlen(_params.history_override) > 0) {
    vol.setHistory(_params.history_override);
  }

  if (strlen(_params.author_override) > 0) {
    vol.setAuthor(_params.author_override);
  }

  if (strlen(_params.comment_override) > 0) {
    vol.setComment(_params.comment_override);
  }

  RadxTime now(RadxTime::NOW);
  vol.setCreated(now.asString());

  if (_params.add_user_specified_global_attributes) {
    for (int ii = 0; ii < _params.user_defined_global_attributes_n; ii++) {
      Params::attr_t attr = _params._user_defined_global_attributes[ii];
      RadxVol::UserGlobAttr::attr_type_t attrType = 
        RadxVol::UserGlobAttr::ATTR_STRING;
      switch (attr.attrType) {
        case Params::ATTR_STRING:
          attrType = RadxVol::UserGlobAttr::ATTR_STRING;
          break;
        case Params::ATTR_INT:
          attrType = RadxVol::UserGlobAttr::ATTR_INT;
          break;
        case Params::ATTR_DOUBLE:
          attrType = RadxVol::UserGlobAttr::ATTR_DOUBLE;
          break;
        case Params::ATTR_INT_ARRAY:
          attrType = RadxVol::UserGlobAttr::ATTR_INT_ARRAY;
          break;
        case Params::ATTR_DOUBLE_ARRAY:
          attrType = RadxVol::UserGlobAttr::ATTR_DOUBLE_ARRAY;
          break;
      } // switch
      vol.addUserGlobAttr(attr.name, attrType, attr.val);
    } // ii
  } // if (_params.add_user_specified_global_attributes) {

}

//////////////////////////////////////////////////
// write out the volume

int RadxConvert::_writeVol(RadxVol &vol)
{

  // finalize the volume metadata
  
  _finalizeVol(vol);
  
  // output file

  GenericRadxFile outFile;
  _setupWrite(outFile);

  string outputDir = _params.output_dir;

  if (_params.separate_output_dirs_by_scan_type) {
    outputDir += PATH_DELIM;
    Radx::SweepMode_t sweepMode = vol.getPredomSweepMode();
    switch (sweepMode) {
      case Radx::SWEEP_MODE_RHI:
        outputDir += _params.rhi_subdir;
        break;
      case Radx::SWEEP_MODE_SECTOR:
        outputDir += _params.sector_subdir;
        break;
      case Radx::SWEEP_MODE_VERTICAL_POINTING:
        outputDir += _params.vert_subdir;
        break;
      case Radx::SWEEP_MODE_SUNSCAN:
      case Radx::SWEEP_MODE_SUNSCAN_RHI:
        outputDir += _params.sun_subdir;
        break;
      default:
        outputDir += _params.surveillance_subdir;
    }
  }
    
  if (_params.output_filename_mode == Params::SPECIFY_FILE_NAME) {
    
    string outPath = outputDir;
    outPath += PATH_DELIM;
    outPath += _params.output_filename;

    // write to path
  
    if (outFile.writeToPath(vol, outPath)) {
      cerr << "ERROR - RadxConvert::_writeVol" << endl;
      cerr << "  Cannot write file to path: " << outPath << endl;
      cerr << outFile.getErrStr() << endl;
      return -1;
    }
    
  } else {

    // write to dir
  
    if (outFile.writeToDir(vol, outputDir,
                           _params.append_day_dir_to_output_dir,
                           _params.append_year_dir_to_output_dir)) {
      cerr << "ERROR - RadxConvert::_writeVol" << endl;
      cerr << "  Cannot write file to dir: " << outputDir << endl;
      cerr << outFile.getErrStr() << endl;
      return -1;
    }

  }

  string outputPath = outFile.getPathInUse();

  // write latest data info file if requested 
  
  if (_params.write_latest_data_info) {
    DsLdataInfo ldata(outputDir);
    if (_params.debug >= Params::DEBUG_VERBOSE) {
      ldata.setDebug(true);
    }
    string relPath;
    RadxPath::stripDir(outputDir, outputPath, relPath);
    ldata.setRelDataPath(relPath);
    ldata.setWriter(_progName);
    if (ldata.write(vol.getStartTimeSecs())) {
      cerr << "WARNING - RadxConvert::_writeVol" << endl;
      cerr << "  Cannot write latest data info file to dir: "
           << outputDir << endl;
    }
  }

  return 0;

}

////////////////////////////////////////////////////////////////////
// censor fields in vol

void RadxConvert::_censorFields(RadxVol &vol)

{

  vector<RadxRay *> &rays = vol.getRays();
  for (size_t ii = 0; ii < rays.size(); ii++) {
    _censorRay(rays[ii]);
  }

}

////////////////////////////////////////////////////////////////////
// censor fields in a ray

void RadxConvert::_censorRay(RadxRay *ray)

{

  if (!_params.apply_censoring) {
    return;
  }

  if (_params.censoring_limit_elev_angles) {
    if (ray->getElevationDeg() < _params.censoring_min_elev_deg ||
        ray->getElevationDeg() > _params.censoring_max_elev_deg) {
      return;
    }
  }

  // convert fields to floats

  vector<Radx::DataType_t> fieldTypes;
  vector<RadxField *> fields = ray->getFields();
  for (size_t ii = 0; ii < fields.size(); ii++) {
    RadxField *field = fields[ii];
    Radx::DataType_t dtype = field->getDataType();
    fieldTypes.push_back(dtype);
    if (_checkFieldForCensoring(field)) {
      field->convertToFl32();
    }
  }

  // initialize censoring flags to true to
  // turn censoring ON everywhere
  
  vector<int> censorFlag;
  size_t nGates = ray->getNGates();
  for (size_t igate = 0; igate < nGates; igate++) {
    censorFlag.push_back(1);
  }

  // check OR fields
  // if any of these have VALID data, we turn censoring OFF

  int orFieldCount = 0;

  for (int ifield = 0; ifield < _params.censoring_fields_n; ifield++) {

    const Params::censoring_field_t &cfld = _params._censoring_fields[ifield];
    if (cfld.combination_method != Params::LOGICAL_OR) {
      continue;
    }

    RadxField *field = ray->getField(cfld.name);
    if (field == NULL) {
      // field missing, do not censor
      if (_nWarnCensorPrint % 360 == 0) {
        cerr << "WARNING - censoring field missing: " << cfld.name << endl;
        cerr << "  Censoring will not be applied for this field." << endl;
      }
      _nWarnCensorPrint++;
      for (size_t igate = 0; igate < nGates; igate++) {
        censorFlag[igate] = 0;
      }
      continue;
    }
    
    orFieldCount++;
    
    double minValidVal = cfld.min_valid_value;
    double maxValidVal = cfld.max_valid_value;

    const Radx::fl32 *fdata = (const Radx::fl32 *) field->getData();
    for (size_t igate = 0; igate < nGates; igate++) {
      double val = fdata[igate];
      if (val >= minValidVal && val <= maxValidVal) {
        censorFlag[igate] = 0;
      }
    }
    
  } // ifield

  // if no OR fields were found, turn off ALL censoring at this stage

  if (orFieldCount == 0) {
    for (size_t igate = 0; igate < nGates; igate++) {
      censorFlag[igate] = 0;
    }
  }

  // check AND fields
  // if any of these have INVALID data, we turn censoring ON

  for (int ifield = 0; ifield < _params.censoring_fields_n; ifield++) {
    
    const Params::censoring_field_t &cfld = _params._censoring_fields[ifield];
    if (cfld.combination_method != Params::LOGICAL_AND) {
      continue;
    }

    RadxField *field = ray->getField(cfld.name);
    if (field == NULL) {
      continue;
    }
    
    double minValidVal = cfld.min_valid_value;
    double maxValidVal = cfld.max_valid_value;

    const Radx::fl32 *fdata = (const Radx::fl32 *) field->getData();
    for (size_t igate = 0; igate < nGates; igate++) {
      double val = fdata[igate];
      if (val < minValidVal || val > maxValidVal) {
        censorFlag[igate] = 1;
      }
    }
    
  } // ifield

  // check that uncensored runs meet the minimum length
  // those which do not are censored

  int minValidRun = _params.censoring_min_valid_run;
  if (minValidRun > 1) {
    int runLength = 0;
    bool doCheck = false;
    for (int igate = 0; igate < (int) nGates; igate++) {
      if (censorFlag[igate] == 0) {
        doCheck = false;
        runLength++;
      } else {
        doCheck = true;
      }
      // last gate?
      if (igate == (int) nGates - 1) doCheck = true;
      // check run length
      if (doCheck) {
        if (runLength < minValidRun) {
          // clear the run which is too short
          for (int jgate = igate - runLength; jgate < igate; jgate++) {
            censorFlag[jgate] = 1;
          } // jgate
        }
        runLength = 0;
      } // if (doCheck ...
    } // igate
  }

  // apply censoring by setting censored gates to missing for all fields

  for (size_t ifield = 0; ifield < fields.size(); ifield++) {
    RadxField *field = fields[ifield];
    if (_checkFieldForCensoring(field)) {
      Radx::fl32 *fdata = (Radx::fl32 *) field->getData();
      Radx::fl32 fmiss = field->getMissingFl32();
      for (size_t igate = 0; igate < nGates; igate++) {
        if (censorFlag[igate] == 1) {
          fdata[igate] = fmiss;
        }
      } // igate
    } // if (_checkFieldForCensoring(field))
  } // ifield

  // convert back to original types
  
  for (size_t ii = 0; ii < fields.size(); ii++) {
    RadxField *field = fields[ii];
    if (_checkFieldForCensoring(field)) {
      field->convertToType(fieldTypes[ii]);
    }
  }

}

////////////////////////////////////////////////////////////////////
// check if a field should be censored

bool RadxConvert::_checkFieldForCensoring(const RadxField *field)

{

  if (!_params.apply_censoring) {
    return false;
  }

  if (!_params.specify_fields_to_be_censored) {
    return true;
  }

  string checkName = field->getName();

  for (int ii = 0; ii < _params.fields_to_be_censored_n; ii++) {
    string specifiedName = _params._fields_to_be_censored[ii];
    if (checkName == specifiedName) {
      return true;
    }
  }
    
  return false;

}

////////////////////////////////////////////////////////////////////
// add SNR field based on DBZ

int RadxConvert::_addSnrField(RadxVol &vol)

{

  vector<RadxRay *> &rays = vol.getRays();
  for (size_t ii = 0; ii < rays.size(); ii++) {
    if (_addSnrField(rays[ii])) {
      cerr << "WARNING - SNR field will not be added." << endl;
      return -1;
    }
  }

  return 0;
  
}

////////////////////////////////////////////////////////////////////
// add SNR field in ray

int RadxConvert::_addSnrField(RadxRay *ray)
  
{
  
  // check SNR field does not already exist

  {
    const RadxField *snrField = ray->getField(_params.SNR_field_name);
    if (snrField != NULL) {
      cerr << "WARNING - SNR field already exists." << endl;
      cerr << "  SNR field name: " << _params.SNR_field_name << endl;
      return -1;
    }
  }
  
  // get DBZ field
  
  const RadxField *dbzField = ray->getField(_params.DBZ_field_name);
  if (dbzField == NULL) {
    cerr << "WARNING - DBZ field does not exist." << endl;
    cerr << "  DBZ field name: " << _params.DBZ_field_name << endl;
    return -1;
  }

  // make copy of dbz field, convert to floats

  RadxField *dbzCopy = new RadxField(*dbzField);
  dbzCopy->convertToFl32();
  size_t nGates = dbzCopy->getNPoints();
  Radx::fl32 missingVal = dbzCopy->getMissingFl32();
  
  // create SNR array, fill with missing
  
  vector<Radx::fl32> snr;
  snr.resize(nGates, missingVal);

  // compute SNR
  
  _computeSnrFromDbz(nGates,
                     dbzCopy->getDataFl32(),
                     snr.data(),
                     missingVal,
                     ray->getStartRangeKm(),
                     ray->getGateSpacingKm());
  
  // create SNR field
  
  RadxField *snrField = new RadxField;

  // set properties

  snrField->setName(_params.SNR_field_name);
  snrField->setLongName("signal_to_noise_ratio");
  snrField->setStandardName("signal_to_noise_ratio_co_polar_h");
  snrField->setUnits("dB");
  snrField->setComment("Computed from reflectivity field");
  snrField->setAncillaryVariables(_params.DBZ_field_name);

  // add data
  
  snrField->setTypeFl32(missingVal);
  snrField->addDataFl32(nGates, snr.data());

  // add SNR field to ray - which takes ownership of the memory

  ray->addField(snrField);

  // clean up

  delete dbzCopy;

  // done
  
  return 0;

}

//////////////////////////////////////////////////////////////
// Compute the SNR field from the DBZ field

void RadxConvert::_computeSnrFromDbz(size_t nGates,
                                     const Radx::fl32 *dbz,
                                     Radx::fl32 *snr,
                                     Radx::fl32 missingVal,
                                     double startRangeKm,
                                     double gateSpacingKm)

{

  // compute noise at each gate
  
  vector<double> noiseDbz(nGates);
  double range = startRangeKm;
  if (range == 0) {
    range = gateSpacingKm / 10.0;
  }
  for (size_t igate = 0; igate < nGates; igate++, range += gateSpacingKm) {
    noiseDbz[igate] = _params.noise_dbz_at_100km +
      20.0 * (log10(range) - log10(100.0));
  }

  // compute snr from dbz
  
  for (size_t igate = 0; igate < nGates; igate++, snr++, dbz++) {
    if (*dbz != missingVal) {
      *snr = *dbz - noiseDbz[igate];
    } else {
      *snr = -20;
    }
  }
  
}

//////////////////////////////////////////////////
// regroup the rays into one sweep per ray elevation
//
// Each ray's elevation is rounded to regroup_elevation_resolution_deg.
// Each distinct rounded elevation becomes one sweep, numbered from 0
// in increasing elevation; rays keep their original order within it.

void RadxConvert::_regroupSweepsByRayElevation(RadxVol &vol)
{

  vector<RadxRay *> &rays = vol.getRays();
  if (rays.size() == 0) {
    return;
  }
  double res = _params.regroup_elevation_resolution_deg;

  // rays for each rounded elevation, in increasing elevation

  map<long, vector<RadxRay *> > raysByElev;
  for (size_t ii = 0; ii < rays.size(); ii++) {
    long elevKey = lround(rays[ii]->getElevationDeg() / res);
    raysByElev[elevKey].push_back(rays[ii]);
  }

  // rebuild the ray order and renumber the sweeps

  vector<RadxRay *> regrouped;
  int sweepNum = 0;
  for (map<long, vector<RadxRay *> >::iterator it = raysByElev.begin();
       it != raysByElev.end(); it++, sweepNum++) {
    double fixedAngle = it->first * res;
    vector<RadxRay *> &sweepRays = it->second;
    for (size_t ii = 0; ii < sweepRays.size(); ii++) {
      RadxRay *ray = sweepRays[ii];
      ray->setSweepNumber(sweepNum);
      ray->setFixedAngleDeg(fixedAngle);
      ray->setStartOfSweepFlag(false);
      ray->setEndOfSweepFlag(false);
      ray->setStartOfVolumeFlag(false);
      ray->setEndOfVolumeFlag(false);
      regrouped.push_back(ray);
    }
  }
  rays = regrouped;

  vol.loadSweepInfoFromRays();
  vol.loadVolumeInfoFromRays();

}
