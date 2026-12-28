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
// Args.cc: command line args for Mdv2Image
//
// EOL, NCAR, P.O.Box 3000, Boulder, CO, 80307-3000, USA
//
// Dec 2026
//
/////////////////////////////////////////////////////////////

#include "Args.hh"
#include "Params.hh"
#include <cstring>
#include <cstdio>
#include <cstdlib>
using namespace std;

Args::Args()
{
  TDRP_init_override(&override);
}

Args::~Args()
{
  TDRP_free_override(&override);
}

// parse the command line
//
// returns 0 on success, -1 on failure  

int Args::parse(int argc, char **argv, const string &prog_name)

{

  _progName = prog_name;
  char tmp_str[BUFSIZ];
  bool OK = true;
  vector<string> fieldNames;
  
  for (int i = 1; i < argc; i++) {
    
    if (!strcmp(argv[i], "--") ||
        !strcmp(argv[i], "-h") ||
        !strcmp(argv[i], "-help") ||
        !strcmp(argv[i], "-man")) {
      
      _usage(cout);
      exit(0);
      
    } else if (!strcmp(argv[i], "-d") ||
               !strcmp(argv[i], "-debug")) {
      
      snprintf(tmp_str, sizeof(tmp_str), "debug = DEBUG_NORM;");
      TDRP_add_override(&override, tmp_str);
      
    } else if (!strcmp(argv[i], "-v") ||
               !strcmp(argv[i], "-verbose")) {
      
      snprintf(tmp_str, sizeof(tmp_str), "debug = DEBUG_VERBOSE;");
      TDRP_add_override(&override, tmp_str);
      
    } else if (!strcmp(argv[i], "-f")) {

      // the file list runs up to the next arg starting with '-'
      int j = i + 1;
      for (; j < argc && argv[j][0] != '-'; j++) {
        inputFileList.push_back(argv[j]);
      }
      if (j == i + 1) {
        OK = false;
      }
      i = j - 1;
      snprintf(tmp_str, sizeof(tmp_str), "specify_file_by_time = FALSE;");
      TDRP_add_override(&override, tmp_str);
      
    } else if (!strcmp(argv[i], "-path")) {

      // one file, as in the earlier Mdv2Image
      if (i < argc - 1) {
        snprintf(tmp_str, sizeof(tmp_str), "path = \"%s\";", argv[++i]);
        TDRP_add_override(&override, tmp_str);
        snprintf(tmp_str, sizeof(tmp_str), "specify_file_by_time = FALSE;");
        TDRP_add_override(&override, tmp_str);
      } else {
        OK = false;
      }
      
    } else if (!strcmp(argv[i], "-url")) {
      
      if (i < argc - 1) {
        snprintf(tmp_str, sizeof(tmp_str), "url = \"%s\";", argv[++i]);
        TDRP_add_override(&override, tmp_str);
        snprintf(tmp_str, sizeof(tmp_str), "specify_file_by_time = TRUE;");
        TDRP_add_override(&override, tmp_str);
      } else {
        OK = false;
      }
      
    } else if (!strcmp(argv[i], "-time")) {
      
      if (i < argc - 1) {
        snprintf(tmp_str, sizeof(tmp_str),
                 "read_search_time = \"%s\";", argv[++i]);
        TDRP_add_override(&override, tmp_str);
        snprintf(tmp_str, sizeof(tmp_str), "specify_file_by_time = TRUE;");
        TDRP_add_override(&override, tmp_str);
      } else {
        OK = false;
      }
      
    } else if (!strcmp(argv[i], "-margin")) {
      
      if (i < argc - 1) {
        snprintf(tmp_str, sizeof(tmp_str),
                 "read_search_margin = %s;", argv[++i]);
        TDRP_add_override(&override, tmp_str);
      } else {
        OK = false;
      }
      
    } else if (!strcmp(argv[i], "-field")) {
      
      if (i < argc - 1) {
        fieldNames.push_back(argv[++i]);
      } else {
        OK = false;
      }
      
    } else if (!strcmp(argv[i], "-height")) {
      
      if (i < argc - 1) {
        snprintf(tmp_str, sizeof(tmp_str), "height = %s;", argv[++i]);
        TDRP_add_override(&override, tmp_str);
      } else {
        OK = false;
      }
      
    } else if (!strcmp(argv[i], "-type")) {
      
      if (i < argc - 1) {
        snprintf(tmp_str, sizeof(tmp_str), "image_type = \"%s\";", argv[++i]);
        TDRP_add_override(&override, tmp_str);
      } else {
        OK = false;
      }
      
    } else if (!strcmp(argv[i], "-outdir")) {
      
      if (i < argc - 1) {
        snprintf(tmp_str, sizeof(tmp_str), "output_dir = \"%s\";", argv[++i]);
        TDRP_add_override(&override, tmp_str);
      } else {
        OK = false;
      }
      
    } else if (argv[i][0] == '-' && !tdrpIsArgValid(argv[i])) {
      
      cerr << "====>> WARNING - invalid command line argument: '"
           << argv[i] << "' <<====" << endl;
      OK = false;
      
    }
    
  } // i

  // -field may be repeated; all go into one array override

  if (fieldNames.size() > 0) {
    string names = "read_field_names = {";
    for (size_t ii = 0; ii < fieldNames.size(); ii++) {
      if (ii > 0) {
        names += ", ";
      }
      names += "\"" + fieldNames[ii] + "\"";
    }
    names += "};";
    TDRP_add_override(&override, names.c_str());
    TDRP_add_override(&override, "read_set_field_names = TRUE;");
  }
  
  if (!OK) {
    _usage(cerr);
    return -1;
  }
  
  return 0;
    
}

void Args::_usage(ostream &out)
{

  out << "Usage: " << _progName << " [args as below]\n"
      << "\n"
      << "Writes MDV fields as images, one per field and plane.\n"
      << "\n"
      << "Options:\n"
      << "\n"
      << "  [ -h ] produce this list.\n"
      << "\n"
      << "  [ -d, -debug ] print debug messages\n"
      << "\n"
      << "  [ -f ? ? ... ] MDV files to convert\n"
      << "\n"
      << "  [ -field ? ] field to convert; may be repeated.\n"
      << "     Default: all fields\n"
      << "\n"
      << "  [ -height ? ] image height in pixels; 0 for one per cell\n"
      << "\n"
      << "  [ -margin ? ] search margin (secs), for -url and -time\n"
      << "\n"
      << "  [ -outdir ? ] output directory\n"
      << "\n"
      << "  [ -path ? ] one MDV file to convert\n"
      << "\n"
      << "  [ -time \"yyyy mm dd hh mm ss\" ] search time, with -url\n"
      << "\n"
      << "  [ -type ? ] image type: png, jpg, bmp, tif\n"
      << "\n"
      << "  [ -url ? ] URL or directory to search by time\n"
      << "\n"
      << "  [ -v, -verbose ] print verbose debug messages\n"
      << endl;
  
  Params::usage(out);

}
