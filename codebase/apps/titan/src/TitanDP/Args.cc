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
//////////////////////////////////////////////////////////
// Args.cc : command line args
//
// Mike Dixon, RAP, NCAR,
// P.O.Box 3000, Boulder, CO, 80307-3000, USA
//
// April 1999
//
//////////////////////////////////////////////////////////

#include "Args.hh"
#include "Params.hh"
#include <cstring>
#include <toolsa/umisc.h>
using namespace std;

// Constructor

Args::Args (const string &prog_name)

{
  _progName = prog_name;
  startTime = 0;
  endTime = 0;
  genTime = 0;
}


// Destructor

Args::~Args ()

{
  TDRP_free_override(&override);
}

// Parse command line
// Returns 0 on success, -1 on failure

int Args::parse (const int argc, const char **argv)

{

  char tmp_str[BUFSIZ];

  // intialize

  int iret = 0;
  bool modeGiven = false;
  TDRP_init_override(&override);

  // loop through args
  
  for (int i =  1; i < argc; i++) {

    if (!strcmp(argv[i], "--") ||
	!strcmp(argv[i], "-h") ||
	!strcmp(argv[i], "-help") ||
	!strcmp(argv[i], "-man")) {
      
      _usage(cout);
      exit (0);
      
    } else if (!strcmp(argv[i], "-d") ||
               !strcmp(argv[i], "-debug")) {
      
      sprintf(tmp_str, "debug = DEBUG_NORM;");
      TDRP_add_override(&override, tmp_str);
      
    } else if (!strcmp(argv[i], "-v") ||
               !strcmp(argv[i], "-verbose")) {
      
      sprintf(tmp_str, "debug = DEBUG_VERBOSE;");
      TDRP_add_override(&override, tmp_str);
      
    } else if (!strcmp(argv[i], "-vv") ||
               !strcmp(argv[i], "-extra")) {
      
      sprintf(tmp_str, "debug = DEBUG_EXTRA;");
      TDRP_add_override(&override, tmp_str);
      
    } else if (!strcmp(argv[i], "-mode")) {
      
      modeGiven = true;
      if (i < argc - 1) {
	sprintf(tmp_str, "mode = %s;", argv[i+1]);
	TDRP_add_override(&override, tmp_str);
      } else {
	iret = -1;
      }
	
    } else if (!strcmp(argv[i], "-instance")) {
      
      if (i < argc - 1) {
	sprintf(tmp_str, "instance = %s;", argv[i+1]);
	TDRP_add_override(&override, tmp_str);
      } else {
	iret = -1;
      }
	
    } else if (!strcmp(argv[i], "-tag")) {
      
      if (i < argc - 1) {
	sprintf(tmp_str, "retrack_tag = \"%s\";", argv[i+1]);
	TDRP_add_override(&override, tmp_str);
      } else {
	iret = -1;
      }
	
    } else if (!strcmp(argv[i], "-tracks_dir")) {
      
      if (i < argc - 1) {
	sprintf(tmp_str, "retrack_output_dir = \"%s\";", argv[i+1]);
	TDRP_add_override(&override, tmp_str);
      } else {
	iret = -1;
      }
	
    } else if (!strcmp(argv[i], "-f")) {

      // the storms files: every argument up to the next option
      while (i + 1 < argc && argv[i + 1][0] != '-') {
	stormsPaths.push_back(argv[++i]);
      }
      if (stormsPaths.empty()) {
	iret = -1;
      }
	
    } else if (!strcmp(argv[i], "-odir")) {
      
      if (i < argc - 1) {
	sprintf(tmp_str, "storm_data_dir = %s;", argv[i+1]);
	TDRP_add_override(&override, tmp_str);
      } else {
	iret = -1;
      }
	
    } else if (!strcmp(argv[i], "-start")) {
      
      if (i < argc - 1) {
	date_time_t start;
	if (sscanf(argv[++i], "%d %d %d %d %d %d",
		   &start.year, &start.month, &start.day,
		   &start.hour, &start.min, &start.sec) != 6) {
	  iret = -1;
	} else {
	  uconvert_to_utime(&start);
	  startTime = start.unix_time;
	}
      } else {
	iret = -1;
      }
	
    } else if (!strcmp(argv[i], "-end")) {
      
      if (i < argc - 1) {
	date_time_t end;
	if (sscanf(argv[++i], "%d %d %d %d %d %d",
		   &end.year, &end.month, &end.day,
		   &end.hour, &end.min, &end.sec) != 6) {
	  iret = -1;
	} else {
	  uconvert_to_utime(&end);
	  endTime = end.unix_time;
	}
      } else {
	iret = -1;
      }
	
    } else if (!strcmp(argv[i], "-gen")) {
      
      if (i < argc - 1) {
	date_time_t gen;
	if (sscanf(argv[++i], "%d %d %d %d %d %d",
		   &gen.year, &gen.month, &gen.day,
		   &gen.hour, &gen.min, &gen.sec) != 6) {
	  iret = -1;
	} else {
	  uconvert_to_utime(&gen);
	  genTime = gen.unix_time;
          sprintf(tmp_str, "mode = FORECAST;");
          TDRP_add_override(&override, tmp_str);
	}
      } else {
	iret = -1;
      }
	
    } // if
    
  } // i

  // -start or -end alone imply ARCHIVE mode. They used to set it
  // wherever they appeared, so "-mode RETRACK -start ... -end ..."
  // ran ARCHIVE mode and reprocessed the day, rewriting its storms
  // file. Now an explicit -mode, or -gen (FORECAST), wins.

  if ((startTime != 0 || endTime != 0) && !modeGiven && genTime == 0) {
    sprintf(tmp_str, "mode = ARCHIVE;");
    TDRP_add_override(&override, tmp_str);
  }

  if (iret) {
    _usage(cerr);
  }

  return (iret);
    
}

void Args::_usage(ostream &out)

{

  out << "Usage: " << _progName << " [options as below]\n"
      << "options:\n"
      << "       [ --, -h, -help, -man ] produce this list.\n"
      << "       [ -d, -debug ] print debug messages\n"
      << "       [ -end \"yyyy mm dd hh mm ss\"] end time\n"
      << "          ARCHIVE and RETRACK modes only\n"
      << "       [ -f storms_file ... ] RETRACK mode: retrack these\n"
      << "          storms files, instead of the days from -start to -end\n"
      << "       [ -gen \"yyyy mm dd hh mm ss\"] model generate time\n"
      << "          Forces FORECAST mode\n"
      << "       [ -instance ?] specify the instance\n"
      << "       [ -odir ?] specify output directory for storm/track files\n"
      << "       [ -mode ?] ARCHIVE, REALTIME or RETRACK\n"
      << "       [ -start \"yyyy mm dd hh mm ss\"] start time\n"
      << "          ARCHIVE and RETRACK modes only\n"
      << "       [ -tag ?] RETRACK mode: tracks file tag (retrack_tag);\n"
      << "          the files are named YYYYMMDD.tracks.<tag>.nc\n"
      << "       [ -tracks_dir ?] RETRACK mode: tracks file directory\n"
      << "          (retrack_output_dir)\n"
      << "       [ -v, -verbose ] print verbose debug messages\n"
      << "       [ -vv, -extra ] print extra verbose debug messages\n"
      << endl;

  out << "NOTE: for ARCHIVE mode and retracking, you must specify the \n"
      << "analysis times using -start and -end, or for retracking the\n"
      << "storms files with -f.\n"
      << endl;

  Params::usage(out);

}







