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
// *=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=* 
////////////////////////////////////////////////////////////////
// Main.cc
//
// TitanDPTest: unit tests of the TitanDP classes in libs/titan
// (docs/titan/TitanDP_implementation_plan.md, M3 and R8).
//
// Runs the tests named on the command line, or all of them, in a
// fresh work directory, and exits non-zero if any check failed. The
// work directory is removed after a clean run, and kept after a
// failure (or with -keep) for inspection.
//
// Mike Dixon, EOL, NCAR, Boulder, CO, USA
// Dec 2026
//
////////////////////////////////////////////////////////////////

#include "TestSupport.hh"
#include "Tests.hh"

#include <cstdlib>
#include <cstring>
#include <ftw.h>
#include <stdexcept>
#include <unistd.h>
#include <vector>

// The checkout this program was built from, for T7; set by the build.
#ifndef TITANDP_TEST_SOURCE_TOP
#define TITANDP_TEST_SOURCE_TOP ""
#endif

namespace tdtest {

/////////////////////////////////////////////////////////////
// T7. The include check on the TitanDP library and app code (design §3.0)

void testIncludes(const Options &opts)
{
  std::string script = opts.sourceTop + "/codebase/libs/titan/src/TitanDP/check_includes.sh";
  TDPT_CHECK_MSG(access(script.c_str(), R_OK) == 0,
                 "no " + script + "; give the checkout with -src");
  if (access(script.c_str(), R_OK) != 0) {
    return;
  }
  std::string log = opts.workDir + "/check_includes.log";
  std::string cmd = "bash '" + script + "' > '" + log + "' 2>&1";
  int status = system(cmd.c_str());
  TDPT_CHECK_MSG(status == 0, "check_includes.sh failed, see " + log);
  if (status != 0 || opts.verbose) {
    std::string show = "sed 's/^/    /' '" + log + "'";
    if (system(show.c_str())) {
      printf("    (cannot show %s)\n", log.c_str());
    }
  }
}

} // namespace tdtest

namespace {

struct Test {
  const char *name;
  const char *title;
  void (*run)(const tdtest::Options &);
};

const std::vector<Test> &allTests()
{
  static const std::vector<Test> tests = {
    {"T0", "in-memory model", tdtest::testModel},
    {"T1", "round trip, restart", tdtest::testRoundTrip},
    {"T2", "tolerant reader", tdtest::testTolerantReader},
    {"T3", "field coverage", tdtest::testFieldCoverage},
    {"T4", "interrupted write", tdtest::testInterruptedWrite},
    {"T5", "non-compact files", tdtest::testNonCompact},
    {"T6", "file locking", tdtest::testLocking},
    {"T7", "include check", tdtest::testIncludes},
    {"T8", "storms/tracks pair reader", tdtest::testPairReader},
    {"T9", "extension columns and DP settings", tdtest::testExtAndDpParams},
    {"T10", "DP settings in the storms file", tdtest::testDpSettingsFile},
    {"R1", "real data (needs -titan_nc)", tdtest::testRealData},
  };
  return tests;
}

void usage(const char *prog)
{
  printf("Usage: %s [options] [test ...]\n"
         "Runs the TitanDP library tests named (default: all).\n"
         "Options:\n"
         "  -h               this help\n"
         "  -dir <dir>       work directory (default: a new one under $TMPDIR or /tmp)\n"
         "  -keep            keep the work directory after a clean run\n"
         "  -src <dir>       lrose-core checkout, for T7 (default: %s)\n"
         "  -titan_nc <file> TitanData-layout file (from Tstorms2NetCDF) for R1;\n"
         "                   R1 is skipped without it\n"
         "  -v               verbose\n"
         "Measurements (plan M5), instead of the tests; needs -titan_nc, whose\n"
         "rows are used as templates:\n"
         "  -synthetic <scans> <storms>  write a synthetic day, scans x storms per scan\n"
         "  -interval <secs>    scan interval (default 300)\n"
         "  -lifetime <secs>    mean simple-track lifetime (default 2400)\n"
         "  -runs_frac <f>      keep this fraction of each storm's runs (default 1)\n"
         "  -tracks_every <n>   rewrite the tracks file every n scans (default scans/24)\n"
         "  -tile <storms_file> <nx> <ny>  write a day of nx x ny copies of each scan\n"
         "                      of a TitanDP storms file, side by side, into the work\n"
         "                      directory (kept), for timing retracking (plan M9)\n"
         "Run it from the build tree with that tree's libraries: an LD_LIBRARY_PATH\n"
         "holding an installed lrose overrides the build's RUNPATH.\n"
         "Tests:\n", prog,
         *TITANDP_TEST_SOURCE_TOP ? TITANDP_TEST_SOURCE_TOP : "none");
  for (const Test &t : allTests()) {
    printf("  %s  %s\n", t.name, t.title);
  }
}

int removeEntry(const char *path, const struct stat *, int, struct FTW *)
{
  return remove(path);
}

} // namespace

int main(int argc, char **argv)
{
  setvbuf(stdout, nullptr, _IOLBF, 0);
  tdtest::Options opts;
  opts.sourceTop = TITANDP_TEST_SOURCE_TOP;
  bool keep = false;
  std::vector<std::string> names;
  bool measure = false;
  tdtest::MeasureOptions mopts;
  bool tile = false;
  tdtest::TileOptions topts;

  for (int i = 1; i < argc; i++) {
    std::string arg = argv[i];
    bool hasValue = i + 1 < argc;
    if (arg == "-h" || arg == "--help") {
      usage(argv[0]);
      return 0;
    } else if (arg == "-dir" && hasValue) {
      opts.workDir = argv[++i];
    } else if (arg == "-keep") {
      keep = true;
    } else if (arg == "-src" && hasValue) {
      opts.sourceTop = argv[++i];
    } else if (arg == "-titan_nc" && hasValue) {
      opts.titanNc = argv[++i];
    } else if (arg == "-v") {
      opts.verbose = true;
    } else if (arg == "-synthetic" && i + 2 < argc) {
      measure = true;
      mopts.nScans = atoi(argv[++i]);
      mopts.nStorms = atoi(argv[++i]);
    } else if (arg == "-tile" && i + 3 < argc) {
      tile = true;
      topts.stormsPath = argv[++i];
      topts.ntx = atoi(argv[++i]);
      topts.nty = atoi(argv[++i]);
    } else if (arg == "-interval" && hasValue) {
      mopts.intervalSecs = atoi(argv[++i]);
    } else if (arg == "-lifetime" && hasValue) {
      mopts.lifetimeSecs = atoi(argv[++i]);
    } else if (arg == "-runs_frac" && hasValue) {
      mopts.runsFrac = atof(argv[++i]);
    } else if (arg == "-tracks_every" && hasValue) {
      mopts.tracksEvery = atoi(argv[++i]);
    } else if (!arg.empty() && arg[0] != '-') {
      names.push_back(arg);
    } else {
      usage(argv[0]);
      return 2;
    }
  }
  for (const std::string &name : names) {
    bool known = false;
    for (const Test &t : allTests()) {
      known = known || name == t.name;
    }
    if (!known) {
      fprintf(stderr, "Unknown test: %s\n", name.c_str());
      return 2;
    }
  }

  // a fresh work directory, unless one is given
  bool madeDir = false;
  if (opts.workDir.empty()) {
    const char *tmp = getenv("TMPDIR");
    std::string tmpl = std::string(tmp && *tmp ? tmp : "/tmp") + "/TitanDPTest.XXXXXX";
    std::vector<char> buf(tmpl.begin(), tmpl.end());
    buf.push_back('\0');
    if (mkdtemp(buf.data()) == nullptr) {
      perror("mkdtemp");
      return 2;
    }
    opts.workDir = buf.data();
    madeDir = true;
  }

  // a tiled day, kept for retracking (TitanDP -mode RETRACK)
  if (tile) {
    int ret = 2;
    if (topts.ntx < 1 || topts.nty < 1) {
      fprintf(stderr, "-tile needs a storms file, and nx and ny >= 1\n");
    } else {
      try {
        ret = tdtest::runTile(opts, topts);
      } catch (const std::exception &e) {
        fprintf(stderr, "exception: %s\n", e.what());
        ret = 1;
      }
    }
    printf("Work directory: %s\n", opts.workDir.c_str());
    return ret;
  }

  // measurements instead of the tests; the (large) files are removed
  // afterwards unless -keep
  if (measure) {
    int ret = 2;
    if (opts.titanNc.empty() || mopts.nScans < 1 || mopts.nStorms < 1 ||
        mopts.intervalSecs < 1 || mopts.lifetimeSecs < 1 ||
        mopts.runsFrac < 0.0 || mopts.runsFrac > 1.0) {
      fprintf(stderr, "-synthetic needs -titan_nc, scans and storms >= 1, "
              "interval and lifetime >= 1, and runs_frac in 0..1\n");
    } else {
      try {
        ret = tdtest::runMeasure(opts, mopts);
      } catch (const std::exception &e) {
        fprintf(stderr, "exception: %s\n", e.what());
        ret = 1;
      }
    }
    if (madeDir && !keep) {
      nftw(opts.workDir.c_str(), removeEntry, 16, FTW_DEPTH | FTW_PHYS);
    } else {
      printf("Work directory: %s\n", opts.workDir.c_str());
    }
    return ret;
  }

  int nRun = 0, nFailedTests = 0;
  for (const Test &t : allTests()) {
    bool selected = names.empty();
    for (const std::string &name : names) {
      selected = selected || name == t.name;
    }
    if (!selected) {
      continue;
    }
    if (std::string(t.name) == "R1" && opts.titanNc.empty()) {
      printf("%s  %-28s skipped (no -titan_nc)\n", t.name, t.title);
      continue;
    }
    printf("%s  %s\n", t.name, t.title);
    int failuresBefore = tdtest::nFailures;
    int checksBefore = tdtest::nChecks;
    try {
      t.run(opts);
    } catch (const std::exception &e) {
      tdtest::reportFailure(__FILE__, __LINE__, std::string("exception: ") + e.what());
    }
    bool ok = tdtest::nFailures == failuresBefore;
    printf("%s  %s: %s (%d checks)\n", t.name, t.title, ok ? "ok" : "FAILED",
           tdtest::nChecks - checksBefore);
    nRun++;
    nFailedTests += ok ? 0 : 1;
  }

  printf("TitanDPTest: %d tests run, %d failed, %d checks, %d failed checks\n",
         nRun, nFailedTests, tdtest::nChecks, tdtest::nFailures);
  if (madeDir && !keep && tdtest::nFailures == 0) {
    nftw(opts.workDir.c_str(), removeEntry, 16, FTW_DEPTH | FTW_PHYS);
  } else {
    printf("Work directory: %s\n", opts.workDir.c_str());
  }
  return tdtest::nFailures == 0 ? 0 : 1;
}
