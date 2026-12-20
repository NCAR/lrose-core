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
/////////////////////////////////////////////////////////////
// V5Printer.cc
//
// Mike Dixon, EOL, NCAR, P.O.Box 3000, Boulder, CO, 80307-3000, USA
//
// Dec 2026
//
/////////////////////////////////////////////////////////////
//
// The v5 output format of PrintTitanDP. See V5Printer.hh.
//
// The printing functions follow PrintTitanFiles::_printStormsNc(),
// _printTracksNc(), _printTrackFullNc() and _printTrackSummaryNc()
// line for line, so that the outputs can be diffed. Keep them in
// step if PrintTitanFiles changes.
//
/////////////////////////////////////////////////////////////

#include "V5Printer.hh"
#include "PrintTitanDP.hh"

#include <toolsa/utim.h>
#include <algorithm>
#include <cstring>
#include <stdexcept>
#include <string>

using namespace titan_dp;


V5Printer::V5Printer(PrintTitanDP &app, const Params &params,
                     const Dataset &ds, const TrackSet &ts) :
        _app(app),
        _params(params),
        _ds(ds),
        _ts(ts),
        _conv(ds, ts),
        _stormParams(_conv.stormParams())
{
}

/////////////////////////////////////////////////////////////
// storms, as PrintTitanFiles::_printStormsNc()

int V5Printer::printStorms(FILE *out)
{

  fprintf(out, "STORM FILE\n");
  fprintf(out, "==========\n");
  fprintf(out, "\n");
  _conv.stormHeader().print(out, "  ");

  bool full = (_params.print_level == Params::LEVEL_FULL);

  for (int iscan = 0; iscan < _ds.nScans(); iscan++) {

    if (!_app.scanSelected(iscan)) {
      continue;
    }
    TitanData::ScanHeader scan = _conv.scanHeader(iscan);

    if (_params.print_level == Params::LEVEL_SUMMARY) {

      fprintf(out, "Scan, time, nstorms : %4d %s %4d\n",
              scan.scan_num, utimstr(scan.time), scan.nstorms);

    } else {

      scan.print(out, "    ");

      if (full) {
        if (_app.loadDetails(iscan)) {
          return -1;
        }
        for (int istorm = 0; istorm < scan.nstorms; istorm++) {
          if (_params.storm_num >= 0 && istorm != _params.storm_num) {
            continue;
          }
          if (_printStorm(out, _ds.stormIndex(iscan, istorm))) {
            return -1;
          }
        } // istorm
      } // if (full)

    }

  } // iscan

  return 0;

}

// One storm, with its details, as PrintTitanFiles prints it in full.

int V5Printer::_printStorm(FILE *out, int64_t stormIndex)
{

  int iscan = _ds.scanOfStorm(stormIndex);
  if (_app.loadDetails(iscan)) {
    return -1;
  }
  TitanData::ScanHeader scan = _conv.scanHeader(iscan);
  TitanData::StormGprops gprops = _conv.gprops(stormIndex);

  gprops.print(out, "      ", _stormParams, scan);
  TitanData::StormLprops::print(out, "      ", scan, gprops, _conv.lprops(stormIndex));
  TitanData::StormDbzHist::print(out, "      ", _stormParams, gprops, _conv.hist(stormIndex));
  if (_params.print_runs) {
    TitanData::StormRun::printRuns(out, "      ", gprops, _conv.runs(_ds.runs(stormIndex)));
    TitanData::StormRun::printProjRuns(out, "      ", gprops,
                                       _conv.runs(_ds.projRuns(stormIndex)));
  }

  return 0;

}

/////////////////////////////////////////////////////////////
// tracks, as PrintTitanFiles::_printTracksNc()

int V5Printer::printTracks(FILE *out)
{

  TitanData::TrackHeader header = _conv.trackHeader();

  fprintf(out, "TRACK FILE\n");
  fprintf(out, "==========\n");
  fprintf(out, "\n");
  
  header.print(out, "  ");
  
  if (_params.print_level == Params::LEVEL_FULL) {
    _printTrackArrays(out, header);
    return _printTracksFull(out);
  } else if (_params.print_level == Params::LEVEL_SUMMARY) {
    return _printTracksSummary(out);
  }

  return 0;

}

// as PrintTitanFiles::_printTrackFullNc()

int V5Printer::_printTracksFull(FILE *out)
{

  // TitanDP holds no verification results (plan D4)
  bool printVerification = false;

  for (int complexNum : _ts.complexTrackNums()) {

    if (_params.track_num >= 0 && _params.track_num != complexNum) {
      continue;
    }

    TitanData::ComplexTrackParams ct = _conv.complex(complexNum);
    ct.print(out, "    ", printVerification, _simplesForComplex(complexNum));

    for (int32_t simpleNum : _ts.simplesForComplex(complexNum)) {

      TitanData::SimpleTrackParams st = _conv.simple(simpleNum);
      st.print(out, "      ");

      // PrintTitanFiles reads duration_in_scans entries
      Span<const int64_t> entries = _ts.stormsForSimple(simpleNum);
      int nEntries = std::min<int>(st.duration_in_scans, (int) entries.size());

      for (int ientry = 0; ientry < nEntries; ientry++) {

        int64_t stormIndex = entries[ientry];
        TitanData::TrackEntry entry = _conv.entry(stormIndex);
        entry.print(out, "        ", ientry);

        if (_params.track_num >= 0) {
          int iscan = _ds.scanOfStorm(stormIndex);
          _conv.scanHeader(iscan).print(out, "    ");
          if (_printStorm(out, stormIndex)) {
            return -1;
          }
        }

      } // ientry

    } // simpleNum

    fprintf(out, "\n");

  } // complexNum

  return 0;

}

// as PrintTitanFiles::_printTrackSummaryNc(), with no minimum duration

int V5Printer::_printTracksSummary(FILE *out)
{

  bool printVerification = false;

  if (_ts.nComplex() > 0) {
    fprintf(out, "COMPLEX TRACKS\n\n");
  }

  for (int complexNum : _ts.complexTrackNums()) {

    if (_params.track_num >= 0 && _params.track_num != complexNum) {
      continue;
    }

    TitanData::ComplexTrackParams ct = _conv.complex(complexNum);
    ct.print(out, "    ", printVerification, _simplesForComplex(complexNum));

    for (int32_t simpleNum : _ts.simplesForComplex(complexNum)) {

      TitanData::SimpleTrackParams st = _conv.simple(simpleNum);
      Span<const int64_t> entries = _ts.stormsForSimple(simpleNum);
      int nEntries = std::min<int>(st.duration_in_scans, (int) entries.size());

      fprintf(out, "\nTRACK NUMBER %d/%d\n\n", complexNum, simpleNum);
      
      fprintf(out, "%4s %10s %8s %7s %7s %7s %7s %7s %7s %7s %7s\n",
              "scan", "date", "time", "refl-x", "refl-y", "refl-z", "delta-z",
              "volume", "mass", "av area", "max dbz");
      
      fprintf(out, "%4s %10s %8s %7s %7s %7s %7s %7s %7s %7s %7s\n",
              " ", " ", " ", "(km)", "(km)", "(km)", "(km)",
              "(km3)", "(ktons)", "(km2)", "(dbz)");

      for (int ientry = 0; ientry < nEntries; ientry++) {
        int64_t stormIndex = entries[ientry];
        const GpropsRow &gp = _ds.storm(stormIndex);
        const ScanRow &scan = _ds.scan(_ds.scanOfStorm(stormIndex));
        // the format is PrintTitanFiles', including the missing space
        // before the 6th value
        fprintf(out, 
                "%4d %s "
                "%7.1f %7.1f %7.1f %7.1f %7.1f"
                "%7.1f %7.1f %7.1f\n", 
                scan.scan_num,
                utimstr(scan.time),
                gp.refl_centroid_x,
                gp.refl_centroid_y,
                gp.refl_centroid_z,
                gp.refl_centroid_z - gp.vol_centroid_z,
                gp.volume,
                gp.mass,
                gp.area_mean,
                gp.dbz_max);
      } // ientry

    } // simpleNum

  } // complexNum

  fprintf(out, "\n");

  return 0;

}

// TitanData::printTrackArrays(), with the arrays TitanFile keeps:
// the scan index, and the simple tracks per complex track, indexed by
// complex track number. Offsets are TitanDP's derived row indexes.

void V5Printer::_printTrackArrays(FILE *out, const TitanData::TrackHeader &header)
{

  int nSimple = _ts.nSimple();
  vector<int> complexNums(_ts.complexTrackNums().begin(),
                          _ts.complexTrackNums().end());
  vector<int> nSimplesPerComplex(nSimple, 0);
  vector<int> offsets(nSimple, 0);
  vector<vector<int>> simplesPerComplex(nSimple);
  int offset = 0;
  for (int complexNum : complexNums) {
    simplesPerComplex[complexNum] = _simplesForComplex(complexNum);
    nSimplesPerComplex[complexNum] = (int) simplesPerComplex[complexNum].size();
    offsets[complexNum] = offset;
    offset += nSimplesPerComplex[complexNum];
  }

  // scan index: per scan, the entries of its storms. Storm indexes
  // are entry rows, and a scan's storms are consecutive.

  vector<TitanData::TrackScanIndex> scanIndex(_ds.nScans());
  for (int iscan = 0; iscan < _ds.nScans(); iscan++) {
    const ScanRow &scan = _ds.scan(iscan);
    TitanData::TrackScanIndex &index = scanIndex[iscan];
    index.utime = (time_t) scan.time;
    index.n_entries = 0;
    index.first_entry_offset = -1;
    for (int istorm = 0; istorm < scan.nstorms; istorm++) {
      int64_t stormIndex = scan.gprops_offset + istorm;
      if (stormIndex < _ts.nEntries() && _ts.hasEntry(stormIndex)) {
        if (index.n_entries == 0) {
          index.first_entry_offset = stormIndex;
        }
        index.n_entries++;
      }
    }
  }

  TitanData::printTrackArrays(out, "  ", header, complexNums,
                              nSimplesPerComplex, offsets,
                              simplesPerComplex, scanIndex);

}

vector<int> V5Printer::_simplesForComplex(int complexNum) const
{
  Span<const int32_t> simples = _ts.simplesForComplex(complexNum);
  return vector<int>(simples.begin(), simples.end());
}
