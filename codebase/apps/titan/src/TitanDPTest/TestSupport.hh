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
// TestSupport.hh
//
// Shared helpers for TitanDPTest: check counting, deterministic
// filling of rows through the field tables, field-by-field
// comparison, a synthetic day of storms and tracks, and netCDF edits
// that put a file into states the writers never produce (interrupted
// writes, non-compact tables).
//
// Mike Dixon, EOL, NCAR, Boulder, CO, USA
// Dec 2026
//
////////////////////////////////////////////////////////////////

#ifndef TITANDPTEST_SUPPORT_HH
#define TITANDPTEST_SUPPORT_HH

#include <cstdint>
#include <cstdio>
#include <type_traits>
#include <string>
#include <titan/dp/Dataset.hh>
#include <titan/dp/Fields.hh>
#include <titan/dp/TrackSet.hh>

namespace tdtest {

using namespace titan_dp;

/////////////////////////////////////////////////////////////
// options, from the command line

struct Options {
  std::string workDir;     // tests write their files under here
  std::string sourceTop;   // lrose-core checkout, for T7
  std::string titanNc;     // TitanData-layout file for R1, optional
  bool verbose = false;
};

/////////////////////////////////////////////////////////////
// checks: a failed check is reported and counted, and the test
// carries on, so one run shows every failure

extern int nChecks;
extern int nFailures;

void reportFailure(const char *file, int line, const std::string &what);

#define TDPT_CHECK(cond)                                                \
  do {                                                                  \
    tdtest::nChecks++;                                                  \
    if (!(cond)) tdtest::reportFailure(__FILE__, __LINE__, #cond);      \
  } while (0)

#define TDPT_CHECK_MSG(cond, msg)                                       \
  do {                                                                  \
    tdtest::nChecks++;                                                  \
    if (!(cond)) tdtest::reportFailure(__FILE__, __LINE__,              \
                                       std::string(#cond) + ": " + (msg)); \
  } while (0)

// a test's own directory under the work dir, created empty
std::string testDir(const Options &opts, const std::string &name);

void copyFile(const std::string &from, const std::string &to);

/////////////////////////////////////////////////////////////
// rows

// Set every field of a row, through its field table, to a value
// derived from seed and the field's position, so that any field lost
// or swapped on a round trip shows up.
template <class Row>
void fillRow(Row &row, uint32_t seed)
{
  uint32_t k = seed * 7919u;
  forEachField<Row>([&](const FieldInfo &, auto acc) {
    using V = typename decltype(acc)::value_type;
    auto next = [&]() { k = k * 1103515245u + 12345u; return (k >> 8) & 0xffff; };
    if constexpr (std::is_same_v<V, float>) {
      acc(row) = (float) next() * 0.125f - 1000.0f;
    } else if constexpr (std::is_same_v<V, double>) {
      acc(row) = (double) next() * 0.001 + 0.000123;
    } else if constexpr (std::is_same_v<V, int32_t>) {
      acc(row) = (int32_t) next();
    } else if constexpr (std::is_same_v<V, int64_t>) {
      acc(row) = (int64_t) next() * 100003;
    } else {
      for (auto &x : acc(row)) {
        x = (float) next() * 0.25f;
      }
    }
  });
}

// Count the fields that differ (exactly) between two rows, printing
// the first few under label.
template <class Row>
int diffRows(const Row &a, const Row &b, const std::string &label)
{
  int nd = 0;
  forEachField<Row>([&](const FieldInfo &info, auto acc) {
    if (!(acc(a) == acc(b))) {
      if (nd < 3) {
        printf("    differs: %s.%s\n", label.c_str(), info.name.c_str());
      }
      nd++;
    }
  });
  return nd;
}

// Differences between two datasets: params, scans, gprops, extension
// columns, sums, and (if details) the detail rows of every storm,
// which both must hold. Returns the number of differences.
int compareStorms(const Dataset &a, const Dataset &b, bool details);

// Differences between two track sets: params, simple and complex
// rows, links, complex lists, entry lists and entries.
int compareTracks(const TrackSet &a, const TrackSet &b);

// Add scans [from, to) of src to dst as identification would
// (beginScan, addStorm with the details, endScan), copying the DP
// settings and the gprops and layer extension values. A column is
// added to dst only at its first non-missing value, so a column that
// starts mid-day in src does so in dst.
void replay(const Dataset &src, Dataset &dst, int from, int to);

/////////////////////////////////////////////////////////////
// the synthetic day (design doc §5.1 example, plus edge cases)
//
// scans 0..5, 2015-06-26 from 00:00 UTC every 5 min:
//   scan 0: tracks 0, 3
//   scan 1: track 0 has split into 1 and 2; 3 continues
//   scan 2: 1, 2, 3
//   scan 3: 1 and 3 have merged into 4; 2 continues
//   scan 4: 2, 4, and a new track 5 (its own complex track); one storm
//           has no runs, layers or histogram
//   scan 5: no storms
// Complex track 0 holds 0, 1, 2, 3, 4 (3 was a complex track until the
// merge); complex track 5 holds 5. Every field of every row is filled
// with distinct values. Gprops extension columns: zdr_mean from the
// start, kdp_max from scan 3, and the 2-D pid_vol_frac (n_pid_classes
// 4) in every scan but scan 1. Layer extension columns: rhohv_mean and
// the 2-D pid_vol_frac, in every scan but scan 1. DP settings: a PID
// class table on n_pid_classes, and int, double and string scalars.

inline constexpr int64_t kDayStart = 1435276800;   // 2015-06-26 00:00 UTC

void buildSynthetic(Dataset &ds, TrackSet &ts);

/////////////////////////////////////////////////////////////
// netCDF edits

// Copy rows [start, start + count) of every variable on the row
// dimension of a group (all of their other dimensions too) to
// newStart, extending the dimension if needed.
void relocateRows(int grp, const std::string &rowDim,
                  size_t start, size_t count, size_t newStart);

// set one element of a 1-D (or scalar, index 0) int64 or int variable
void putInt64(int grp, const std::string &var, size_t index, long long value);
long long getInt64(int grp, const std::string &var, size_t index);

// a group by path from the root, such as "storms/gprops"
int groupByPath(int ncid, const std::string &path);

// throw std::runtime_error on a netCDF error
void ncCheck(int status, const std::string &what);

} // namespace tdtest

#endif
