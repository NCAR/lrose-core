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
// Args.cc: command line args for Image2Mdv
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

    } else if (!strcmp(argv[i], "-instance")) {

      if (i < argc - 1) {
        snprintf(tmp_str, sizeof(tmp_str), "instance = \"%s\";", argv[++i]);
        TDRP_add_override(&override, tmp_str);
      } else {
        OK = false;
      }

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
      snprintf(tmp_str, sizeof(tmp_str), "realtime_mode = FALSE;");
      TDRP_add_override(&override, tmp_str);

    } else if (!strcmp(argv[i], "-i") ||
               !strcmp(argv[i], "-image")) {

      // single image, as in the earlier Image2Mdv
      if (i < argc - 1) {
        inputFileList.push_back(argv[++i]);
        snprintf(tmp_str, sizeof(tmp_str), "realtime_mode = FALSE;");
        TDRP_add_override(&override, tmp_str);
      } else {
        OK = false;
      }

    } else if (!strcmp(argv[i], "-o") ||
               !strcmp(argv[i], "-output")) {

      if (i < argc - 1) {
        outputPath = argv[++i];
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

    } else if (!strcmp(argv[i], "-time")) {

      if (i < argc - 1) {
        snprintf(tmp_str, sizeof(tmp_str),
                 "specified_time = \"%s\";", argv[++i]);
        TDRP_add_override(&override, tmp_str);
        snprintf(tmp_str, sizeof(tmp_str),
                 "data_time_source = SPECIFIED_TIME;");
        TDRP_add_override(&override, tmp_str);
      } else {
        OK = false;
      }

    } else if (argv[i][0] == '-' && !tdrpIsArgValid(argv[i])) {

      cerr << "====>> WARNING - invalid command line argument: '"
           << argv[i] << "' <<====" << endl;
      OK = false;

    } else if (!strcmp(argv[i], "-params") ||
               !strcmp(argv[i], "-print_params")) {

      // TDRP args: skip the value, if any, so it is not taken
      // for another arg
      if (i < argc - 1 && argv[i+1][0] != '-') {
        i++;
      }

    }

  } // i

  if (outputPath.size() > 0 && inputFileList.size() > 1) {
    cerr << "ERROR - -o names one output file, but "
         << inputFileList.size() << " images were given" << endl;
    OK = false;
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
      << "Converts images into MDV files holding an RGBA image field.\n"
      << "\n"
      << "Options:\n"
      << "\n"
      << "  [ -h ] produce this list.\n"
      << "\n"
      << "  [ -d, -debug ] print debug messages\n"
      << "\n"
      << "  [ -f ? ? ... ] image files to convert\n"
      << "     Sets realtime_mode to FALSE\n"
      << "\n"
      << "  [ -i, -image ? ] one image file to convert\n"
      << "     Sets realtime_mode to FALSE\n"
      << "\n"
      << "  [ -instance ? ] specify the instance\n"
      << "\n"
      << "  [ -o, -output ? ] write the MDV file to this path\n"
      << "     (one image only), instead of under output_dir\n"
      << "\n"
      << "  [ -outdir ? ] set output_dir\n"
      << "\n"
      << "  [ -time \"yyyy mm dd hh mm ss\" ] data time for the output\n"
      << "     Sets data_time_source to SPECIFIED_TIME\n"
      << "\n"
      << "  [ -v, -verbose ] print verbose debug messages\n"
      << "\n"
      << "The grid comes from a world file next to the image\n"
      << "(e.g. image.png and image.pgw) if there is one,\n"
      << "or else from the 'grid' parameter.\n"
      << endl;

  Params::usage(out);

}
