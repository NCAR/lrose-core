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
// Args.cc
//
// Command line args
//
//////////////////////////////////////////////////////////

#include "Args.hh"
#include "Params.hh"
#include <cstring>
using namespace std;

Args::Args()
{
  TDRP_init_override(&override);
}

Args::~Args()
{
  TDRP_free_override(&override);
}

int Args::parse(int argc, char **argv, string &prog_name)
{

  char tmp_str[4096];
  int iret = 0;

  for (int i = 1; i < argc; i++) {

    if (!strcmp(argv[i], "--") ||
        !strcmp(argv[i], "-h") ||
        !strcmp(argv[i], "-help") ||
        !strcmp(argv[i], "-man")) {

      _usage(prog_name, cout);
      exit (0);

    } else if (!strcmp(argv[i], "-d") ||
               !strcmp(argv[i], "-debug")) {

      TDRP_add_override(&override, "debug = DEBUG_NORM;");

    } else if (!strcmp(argv[i], "-v") ||
               !strcmp(argv[i], "-verbose")) {

      TDRP_add_override(&override, "debug = DEBUG_VERBOSE;");

    } else if (!strcmp(argv[i], "-out")) {

      if (i < argc - 1) {
        snprintf(tmp_str, sizeof(tmp_str), "output_path = \"%s\";", argv[++i]);
        TDRP_add_override(&override, tmp_str);
      } else {
        iret = -1;
      }

    } else if (!strcmp(argv[i], "-seed")) {

      if (i < argc - 1) {
        snprintf(tmp_str, sizeof(tmp_str), "random_seed = %s;", argv[++i]);
        TDRP_add_override(&override, tmp_str);
      } else {
        iret = -1;
      }

    }

  }

  if (iret) {
    _usage(prog_name, cerr);
  }

  return iret;

}

void Args::_usage(string &prog_name, ostream &out)
{

  out << "Usage: " << prog_name << " [options as below]\n"
      << "options:\n"
      << "       [ --, -h, -help, -man ] produce this list.\n"
      << "       [ -d, -debug ] print debug messages\n"
      << "       [ -out ? ] path of the time series file to write\n"
      << "       [ -seed ? ] seed for the random numbers\n"
      << "       [ -v, -verbose ] print verbose debug messages\n"
      << endl;

  Params::usage(out);

}
