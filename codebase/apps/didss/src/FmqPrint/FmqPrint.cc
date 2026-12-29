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
// ** WARRANTIES OF MERCHANTIBILITY AND FITNESS FOR A PARTICULAR PURPOSE.
// *=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*
/////////////////////////////////////////////////////////////////////////
// FmqPrint.cc
//
// Prints the status, and optionally the slots, of a file message queue
// (FMQ), in either on-disk layout (32-bit or 64-bit).
//
// Replaces fmq_print, which used the toolsa FMQ C code and could read
// only the 32-bit layout.
//
// Usage: FmqPrint [-stats | -slots] fmq_path
//
// Mike Dixon, EOL, NCAR, Boulder, CO, USA
// Dec 2026
/////////////////////////////////////////////////////////////////////////

#include <didss/Fmq.hh>
#include <toolsa/Path.hh>
#include <cstdio>
#include <cstring>
#include <iostream>
#include <string>
using namespace std;

static void usage(const string &progName, ostream &out)
{
  out << "Usage: " << progName << " [options as below] fmq_path" << endl
      << "  Prints the status of a file message queue (FMQ)." << endl
      << "  fmq_path: the queue path, without the .stat or .buf extension."
      << endl
      << "options:" << endl
      << "  [ -h, -help ] produce this list" << endl
      << "  [ -stats ] status, layout and usage (default)" << endl
      << "  [ -slots ] status and every slot" << endl;
}

int main(int argc, char **argv)

{

  Path progPath(argv[0]);
  string progName = progPath.getFile();

  // parse the command line: options, then the queue path last

  bool printSlots = false;
  string fmqPath;
  for (int ii = 1; ii < argc; ii++) {
    if (!strcmp(argv[ii], "-h") || !strcmp(argv[ii], "-help") ||
        !strcmp(argv[ii], "--help") || !strcmp(argv[ii], "-man")) {
      usage(progName, cout);
      return 0;
    } else if (!strcmp(argv[ii], "-slots")) {
      printSlots = true;
    } else if (!strcmp(argv[ii], "-stats")) {
      printSlots = false;
    } else if (argv[ii][0] == '-') {
      cerr << "ERROR - " << progName << ": unknown option: "
           << argv[ii] << endl;
      usage(progName, cerr);
      return -1;
    } else if (ii == argc - 1) {
      fmqPath = argv[ii];
    } else {
      cerr << "ERROR - " << progName << ": the queue path must be last"
           << endl;
      usage(progName, cerr);
      return -1;
    }
  }
  if (fmqPath.empty()) {
    usage(progName, cerr);
    return -1;
  }

  // slots: the library's debug printout opens the queue itself

  if (printSlots) {
    return Fmq::print_debug(fmqPath.c_str(), progName.c_str(), stdout);
  }

  // status, layout and usage

  Fmq fmq;
  fmq.setHeartbeat(NULL);
  if (fmq.initReadOnly(fmqPath.c_str(), progName.c_str())) {
    cerr << "ERROR - " << progName << endl;
    cerr << "  Cannot open queue: " << fmqPath << endl;
    cerr << fmq.getErrStr() << endl;
    return -1;
  }

  fmq.FmqPrintStat(stdout);

  const char *layout = "unknown";
  if (fmq.getFormat() == Fmq::FmqFormat::V32) {
    layout = "32-bit";
  } else if (fmq.getFormat() == Fmq::FmqFormat::V64) {
    layout = "64-bit";
  }

  double slotsUsed = 0.0, bufferUsed = 0.0;
  if (fmq.fractionUsed(&slotsUsed, &bufferUsed)) {
    cerr << "ERROR - " << progName << endl;
    cerr << "  Cannot compute usage for queue: " << fmqPath << endl;
    return -1;
  }

  fprintf(stdout, "\n");
  fprintf(stdout, "Layout:              %s\n", layout);
  fprintf(stdout, "Percent slots  used: %5.1f %%\n", slotsUsed * 100.0);
  fprintf(stdout, "Percent buffer used: %5.1f %%\n", bufferUsed * 100.0);
  fprintf(stdout, "\n");

  return 0;

}
