// *=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=* 
// ** Copyright UCAR (c) 1990 - 2026                                         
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
//////////////////////////////////////////////////////////
// Args.cc : command line args
//
// Mike Dixon, EOL, NCAR, P.O.Box 3000, Boulder, CO, 80307-3000, USA
//
// Dec 2026
//
//////////////////////////////////////////////////////////
//
// Most options set TDRP params, as overrides.
//
//////////////////////////////////////////////////////////

#include "Args.hh"
#include "Params.hh"
#include <cstring>
#include <cstdlib>
using namespace std;

// Constructor

Args::Args()
{
  TDRP_init_override(&override);
  tdrpDebug = false;
}

// Destructor

Args::~Args()
{
  TDRP_free_override(&override);
}

void Args::_addOverride(const string &text)
{
  TDRP_add_override(&override, text.c_str());
}

// parse the command line
//
// returns 0 on success, -1 on failure  

int Args::parse(int argc, char **argv, const string &prog_name)

{

  _progName = prog_name;
  bool OK = true;

  // options with values: true if the value is there
  auto haveValues = [&](int i, int n) {
    if (i + n < argc) {
      return true;
    }
    cerr << "ERROR - " << _progName << ": option " << argv[i]
         << " needs " << n << " value(s)" << endl;
    OK = false;
    return false;
  };
  
  for (int i = 1; i < argc; i++) {

    string arg = argv[i];
    
    if (arg == "--" || arg == "-h" || arg == "-help" || arg == "-man") {
      
      _usage(cout);
      exit(0);
      
    } else if (arg == "-d" || arg == "-debug") {
      
      _addOverride("debug = DEBUG_NORM;");
      
    } else if (arg == "-v" || arg == "-verbose") {
      
      _addOverride("debug = DEBUG_VERBOSE;");
      
    } else if (arg == "-f") {

      if (haveValues(i, 1)) {
        _addOverride("storms_path = \"" + string(argv[++i]) + "\";");
      }

    } else if (arg == "-tf") {

      if (haveValues(i, 1)) {
        _addOverride("tracks_path = \"" + string(argv[++i]) + "\";");
      }

    } else if (arg == "-storms") {

      _addOverride("data_choice = PRINT_STORMS;");

    } else if (arg == "-tracks") {

      _addOverride("data_choice = PRINT_TRACKS;");

    } else if (arg == "-both") {

      _addOverride("data_choice = PRINT_BOTH;");

    } else if (arg == "-summary") {

      _addOverride("print_level = LEVEL_SUMMARY;");

    } else if (arg == "-full") {

      _addOverride("print_level = LEVEL_FULL;");

    } else if (arg == "-v5") {

      _addOverride("output_format = FORMAT_V5;");

    } else if (arg == "-fields") {

      _addOverride("output_format = FORMAT_FIELDS;");

    } else if (arg == "-no_runs") {

      _addOverride("print_runs = FALSE;");

    } else if (arg == "-scans") {

      if (haveValues(i, 2)) {
        _addOverride("start_scan = " + string(argv[i + 1]) + ";");
        _addOverride("end_scan = " + string(argv[i + 2]) + ";");
        i += 2;
      }

    } else if (arg == "-storm") {

      if (haveValues(i, 1)) {
        _addOverride("storm_num = " + string(argv[++i]) + ";");
      }

    } else if (arg == "-tn") {

      if (haveValues(i, 1)) {
        _addOverride("track_num = " + string(argv[++i]) + ";");
      }

    } else if (arg == "-lock_wait") {

      if (haveValues(i, 1)) {
        _addOverride("lock_wait_secs = " + string(argv[++i]) + ";");
      }

    } // if
    
  } // i

  if (!OK) {
    _usage(cerr);
    return -1;
  }

  return 0;
    
}

void Args::_usage(ostream &out)
{

  out << "Usage: " << _progName << " [options as below]\n"
      << "options:\n"
      << "       [ --, -h, -help, -man ] produce this list.\n"
      << "       [ -d, -debug ] print debug messages\n"
      << "       [ -v, -verbose ] print verbose debug messages\n"
      << "       [ -f path ] storms file (sets storms_path)\n"
      << "       [ -tf path ] tracks file (sets tracks_path)\n"
      << "         default: the storms path with .titandp.storms.nc changed\n"
      << "         to .titandp.tracks.nc, or the storms path itself for a\n"
      << "         TitanFile file\n"
      << "       [ -storms | -tracks | -both ] what to print (default both)\n"
      << "       [ -summary | -full ] level of detail (default normal)\n"
      << "       [ -fields | -v5 ] output format (default fields)\n"
      << "         -v5: as PrintTitanFiles prints a TitanFile NetCDF file\n"
      << "       [ -no_runs ] leave out the runs in -full\n"
      << "       [ -scans first last ] scan range\n"
      << "       [ -storm n ] only storm number n, in each scan\n"
      << "       [ -tn n ] only complex track n\n"
      << "       [ -lock_wait secs ] max wait for a file held by a writer\n"
      << endl;
  
  Params::usage(out);

}
