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
// PrintTitanDP.cc
//
// Mike Dixon, EOL, NCAR, P.O.Box 3000, Boulder, CO, 80307-3000, USA
//
// Dec 2026
//
/////////////////////////////////////////////////////////////
//
// PrintTitanDP prints TitanDP storms and tracks files as text.
// See PrintTitanDP.hh.
//
/////////////////////////////////////////////////////////////

#include "PrintTitanDP.hh"
#include "FieldsPrint.hh"
#include "V5Printer.hh"

#include <titan/dp/PairReader.hh>
#include <titan/dp/StormsFile.hh>
#include <titan/dp/TracksFile.hh>
#include <toolsa/port.h>
#include <toolsa/umisc.h>

#include <algorithm>
#include <cstring>
#include <stdexcept>

using namespace titan_dp;
using fields_print::printBlock;
using fields_print::printTable;
using fields_print::timeStr;

namespace {
const std::string kStormsSuffix = std::string(".") + titan_dp::kStormsFileExt;
const std::string kTracksSuffix = std::string(".") + titan_dp::kTracksFileExt;
}

// Constructor

PrintTitanDP::PrintTitanDP(int argc, char **argv) :
        _ds(1),
        _haveTracks(false),
        _startScan(0),
        _endScan(-1)

{

  OK = true;

  // set programe name

  _progName = "PrintTitanDP";
  ucopyright((char *) _progName.c_str());
  
  // parse command line args
  
  if (_args.parse(argc, argv, _progName)) {
    cerr << "ERROR: " << _progName << endl;
    cerr << "Problem with command line args." << endl;
    OK = false;
    return;
  }
  
  // get TDRP params
  
  _paramsPath = (char *) "unknown";
  if (_params.loadFromArgs(argc, argv,
                           _args.override.list, &_paramsPath)) {
    cerr << "ERROR: " << _progName << endl;
    cerr << "Problem with TDRP parameters." << endl;
    OK = false;
    return;
  }

  // check params

  if (strlen(_params.storms_path) == 0) {
    cerr << "ERROR: " << _progName << endl;
    cerr << "  No storms file given: use -f or set storms_path." << endl;
    OK = false;
  }
  if (_params.start_scan >= 0 && _params.end_scan >= 0 &&
      _params.end_scan < _params.start_scan) {
    cerr << "ERROR: " << _progName << endl;
    cerr << "  end_scan is before start_scan." << endl;
    OK = false;
  }

}

// destructor

PrintTitanDP::~PrintTitanDP()

{

}

//////////////////////////////////////////////////
// Run

int PrintTitanDP::Run()
{

  if (_setPaths() || _read()) {
    return -1;
  }

  // Errors in the model API (an index out of range, details missing)
  // are exceptions; they mean a bad file or a bug here, so report and
  // stop.

  try {

    bool printStorms = (_params.data_choice != Params::PRINT_TRACKS);
    bool printTracks = (_params.data_choice != Params::PRINT_STORMS);
    
    if (_params.output_format == Params::FORMAT_V5) {
      V5Printer printer(*this, _params, _ds, _ts);
      if (printStorms && printer.printStorms(stdout)) {
        return -1;
      }
      if (printTracks && printer.printTracks(stdout)) {
        return -1;
      }
    } else {
      if (printStorms) {
        if (_params.print_level == Params::LEVEL_SUMMARY) {
          _printScanSummary(stdout);
        } else {
          _printStormsFields(stdout);
        }
      }
      if (printTracks) {
        if (_params.print_level == Params::LEVEL_SUMMARY) {
          _printTrackSummary(stdout);
        } else {
          _printTracksFields(stdout);
        }
      }
    }

  } catch (const std::exception &e) {
    cerr << "ERROR - " << _progName << endl;
    cerr << "  " << e.what() << endl;
    return -1;
  }

  return 0;

}

//////////////////////////////////////////////////
// Set the file paths from the params.
// A storms path ending in .titandp.storms.nc has its tracks file next
// to it;
// any other path is taken to be a TitanFile file holding both.

int PrintTitanDP::_setPaths()
{

  _stormsPath = _params.storms_path;
  _tracksPath = _params.tracks_path;
  if (_tracksPath.empty()) {
    string suffix = kStormsSuffix;
    if (_stormsPath.size() > suffix.size() &&
        _stormsPath.compare(_stormsPath.size() - suffix.size(),
                            suffix.size(), suffix) == 0) {
      _tracksPath = _stormsPath.substr(0, _stormsPath.size() - suffix.size()) +
        kTracksSuffix;
    } else {
      _tracksPath = _stormsPath;
    }
  }

  if (_params.debug) {
    cerr << "Storms file: " << _stormsPath << endl;
    if (_params.data_choice != Params::PRINT_STORMS) {
      cerr << "Tracks file: " << _tracksPath << endl;
    }
  }

  return 0;

}

//////////////////////////////////////////////////
// Read the files. With tracks, the two are read as a consistent pair
// (design doc §4.5), so the storms of every track entry are present.

int PrintTitanDP::_read()
{

  if (_params.data_choice == Params::PRINT_STORMS) {
    StormsFileReader reader;
    StormsFileReader::Options opt;
    opt.lockWaitSecs = _params.lock_wait_secs;
    opt.details = StormsFileReader::Details::kNone;
    if (reader.read(_stormsPath, _ds, opt)) {
      cerr << "ERROR - " << _progName << endl;
      cerr << "  " << reader.errStr() << endl;
      return -1;
    }
    _stormsCommit = reader.commitInfo();
  } else {
    PairReader::Options opt;
    opt.lockWaitSecs = _params.lock_wait_secs;
    PairReader reader(opt);
    if (reader.read(_stormsPath, _tracksPath, _ds, _ts)) {
      cerr << "ERROR - " << _progName << endl;
      cerr << "  " << reader.errStr() << endl;
      return -1;
    }
    _stormsCommit = reader.stormsCommitInfo();
    _tracksCommit = reader.tracksCommitInfo();
    _haveTracks = true;
    if (_params.debug && _ds.nScans() < reader.nScansInStormsFile()) {
      cerr << "Storms file has " << reader.nScansInStormsFile()
           << " scans, tracks cover " << _ds.nScans()
           << ": printing " << _ds.nScans() << endl;
    }
  }

  // resolve the scan range

  _startScan = std::max(0, (int) _params.start_scan);
  _endScan = _ds.nScans() - 1;
  if (_params.end_scan >= 0) {
    _endScan = std::min(_endScan, (int) _params.end_scan);
  }

  if (_params.debug) {
    cerr << "Read " << _ds.nScans() << " scans, " << _ds.nStorms()
         << " storms";
    if (_haveTracks) {
      cerr << ", " << _ts.nSimple() << " simple and " << _ts.nComplex()
           << " complex tracks";
    }
    cerr << endl;
  }

  return 0;

}

//////////////////////////////////////////////////
// Load the detail rows of a scan, if not held

int PrintTitanDP::loadDetails(int iscan)
{
  if (_ds.hasDetails(iscan)) {
    return 0;
  }
  StormsFileReader reader;
  if (reader.readScanDetails(_stormsPath, _ds, iscan, _params.lock_wait_secs)) {
    cerr << "ERROR - " << _progName << endl;
    cerr << "  " << reader.errStr() << endl;
    return -1;
  }
  return 0;
}

//////////////////////////////////////////////////
// fields format: storms

void PrintTitanDP::_printStormsFields(FILE *out)
{

  fprintf(out, "STORMS FILE\n");
  fprintf(out, "===========\n\n");
  fprintf(out, "  path = %s\n", _stormsPath.c_str());
  fprintf(out, "  n_scans_committed = %d\n", _stormsCommit.nScansCommitted);
  fprintf(out, "  write_in_progress = %d\n", _stormsCommit.writeInProgress);
  fprintf(out, "  modify_code = %lld\n", (long long) _stormsCommit.modifyCode);
  fprintf(out, "  n_scans = %d\n", _ds.nScans());
  fprintf(out, "  n_storms = %lld\n", (long long) _ds.nStorms());
  fprintf(out, "  sum_layers = %lld\n", (long long) _ds.sumLayers());
  fprintf(out, "  sum_hist = %lld\n", (long long) _ds.sumHist());
  fprintf(out, "  sum_runs = %lld\n", (long long) _ds.sumRuns());
  fprintf(out, "  sum_proj_runs = %lld\n", (long long) _ds.sumProjRuns());
  const ExtColumnSet &ext = _ds.gpropsExt();
  for (size_t icol = 0; icol < ext.nColumns(); icol++) {
    fprintf(out, "  gprops extension column: %s\n", ext.column(icol).name.c_str());
  }
  const ExtColumnSet &layersExt = _ds.layersExtSchema();
  for (size_t icol = 0; icol < layersExt.nColumns(); icol++) {
    fprintf(out, "  layers extension column: %s\n",
            layersExt.column(icol).name.c_str());
  }
  fprintf(out, "\n");

  // the params have no grid-dependent units, so any grid will do

  fprintf(out, "  STORM PARAMS\n");
  printBlock(out, "    ", _ds.params(), Grid());
  fprintf(out, "\n");

  if (!_ds.dpParams().empty()) {
    fprintf(out, "  DP PARAMS\n");
    fields_print::printDpParams(out, "    ", _ds.dpParams());
    fprintf(out, "\n");
  }

  bool full = (_params.print_level == Params::LEVEL_FULL);
  for (int iscan = _startScan; iscan <= _endScan; iscan++) {
    _printScanFields(out, iscan);
    if (!full && _params.storm_num < 0) {
      continue;
    }
    if (full && loadDetails(iscan)) {
      throw std::runtime_error("cannot load details of scan " +
                               std::to_string(iscan));
    }
    const ScanRow &scan = _ds.scan(iscan);
    for (int istorm = 0; istorm < scan.nstorms; istorm++) {
      if (_params.storm_num >= 0 && istorm != _params.storm_num) {
        continue;
      }
      _printStormFields(out, _ds.stormIndex(iscan, istorm), full);
    }
  }

}

void PrintTitanDP::_printScanFields(FILE *out, int iscan)
{
  const ScanRow &scan = _ds.scan(iscan);
  fprintf(out, "  SCAN %d: %s, %d storms\n", scan.scan_num,
          timeStr(scan.time).c_str(), scan.nstorms);
  printBlock(out, "    ", scan, scan.grid);
  fprintf(out, "\n");
}

void PrintTitanDP::_printStormFields(FILE *out, int64_t stormIndex, bool details)
{

  const GpropsRow &gp = _ds.storm(stormIndex);
  int iscan = _ds.scanOfStorm(stormIndex);
  const Grid &grid = _ds.scan(iscan).grid;

  fprintf(out, "    STORM %d, scan %d (storm index %lld)\n",
          gp.storm_num, iscan, (long long) stormIndex);
  printBlock(out, "      ", gp, grid);

  // extension columns, after the compiled fields

  const ExtColumnSet &ext = _ds.gpropsExt();
  for (size_t icol = 0; icol < ext.nColumns(); icol++) {
    const ExtColumn &col = ext.column(icol);
    string units = resolveUnits(col.units, grid);
    fprintf(out, "      %s = %s%s%s\n", col.name.c_str(),
            fields_print::extValueStr(ext, icol, (size_t) stormIndex).c_str(),
            units.empty() ? "" : " ", units.c_str());
  }
  fprintf(out, "\n");

  if (!details) {
    return;
  }
  if (!_ds.hasDetails(iscan) && loadDetails(iscan)) {
    throw std::runtime_error("cannot load details of scan " +
                             std::to_string(iscan));
  }
  printTable(out, "      ", "LAYERS", _ds.layers(stormIndex), grid);
  _printLayersExt(out, stormIndex, grid);
  printTable(out, "      ", "DBZ HISTOGRAM", _ds.hist(stormIndex), grid);
  if (_params.print_runs) {
    printTable(out, "      ", "RUNS", _ds.runs(stormIndex), grid);
    printTable(out, "      ", "PROJ RUNS", _ds.projRuns(stormIndex), grid);
  }
  fprintf(out, "\n");

}

// The layer extension columns of a storm, one line per layer, after
// the LAYERS table. Nothing is printed if the file has none.

void PrintTitanDP::_printLayersExt(FILE *out, int64_t stormIndex, const Grid &grid)
{
  const ExtColumnSet &schema = _ds.layersExtSchema();
  if (schema.nColumns() == 0) {
    return;
  }
  int nLayers = _ds.storm(stormIndex).n_layers;
  fprintf(out, "      LAYER EXTENSION COLUMNS: %d rows\n", nLayers);
  for (int ilayer = 0; ilayer < nLayers; ilayer++) {
    fprintf(out, "      %6d", ilayer);
    for (size_t icol = 0; icol < schema.nColumns(); icol++) {
      const ExtColumn &col = schema.column(icol);
      std::string text;
      for (size_t k = 0; k < col.width; k++) {
        if (k > 0) {
          text += " ";
        }
        text += fields_print::valueStr(_ds.layerExtValue(icol, stormIndex, ilayer, k));
      }
      if (!col.dimName.empty()) {
        text = "[" + text + "]";
      }
      std::string units = resolveUnits(col.units, grid);
      fprintf(out, "  %s = %s%s%s", col.name.c_str(), text.c_str(),
              units.empty() ? "" : " ", units.c_str());
    }
    fprintf(out, "\n");
  }
}

//////////////////////////////////////////////////
// fields format: tracks

void PrintTitanDP::_printTracksFields(FILE *out)
{

  // grid of the first scan, for the units of positions and speeds

  Grid grid;
  if (_ds.nScans() > 0) {
    grid = _ds.scan(0).grid;
  }

  fprintf(out, "TRACKS FILE\n");
  fprintf(out, "===========\n\n");
  fprintf(out, "  path = %s\n", _tracksPath.c_str());
  fprintf(out, "  n_scans_committed = %d\n", _tracksCommit.nScansCommitted);
  fprintf(out, "  write_in_progress = %d\n", _tracksCommit.writeInProgress);
  fprintf(out, "  modify_code = %lld\n", (long long) _tracksCommit.modifyCode);
  fprintf(out, "  n_simple_tracks = %d\n", _ts.nSimple());
  fprintf(out, "  n_complex_tracks = %d\n", _ts.nComplex());
  fprintf(out, "  n_entries = %lld\n", (long long) _ts.nEntries());
  fprintf(out, "  complex_track_nums = %s\n",
          fields_print::listStr(Span<const int32_t>
                                (_ts.complexTrackNums().data(),
                                 _ts.complexTrackNums().size())).c_str());
  fprintf(out, "\n");

  fprintf(out, "  TRACKING PARAMS\n");
  printBlock(out, "    ", _ts.params(), grid);
  fprintf(out, "\n");

  if (_params.print_level != Params::LEVEL_FULL && _params.track_num < 0) {
    return;
  }

  for (int complexNum : _ts.complexTrackNums()) {
    if (_params.track_num >= 0 && complexNum != _params.track_num) {
      continue;
    }
    _printComplexFields(out, complexNum);
  }

}

void PrintTitanDP::_printComplexFields(FILE *out, int complexNum)
{

  Grid grid;
  if (_ds.nScans() > 0) {
    grid = _ds.scan(0).grid;
  }

  fprintf(out, "  COMPLEX TRACK %d\n", complexNum);
  printBlock(out, "    ", _ts.complex(complexNum), grid);
  fprintf(out, "    simple_tracks = %s\n\n",
          fields_print::listStr(_ts.simplesForComplex(complexNum)).c_str());

  if (_params.print_level != Params::LEVEL_FULL) {
    return;
  }
  for (int32_t simpleNum : _ts.simplesForComplex(complexNum)) {
    _printSimpleFields(out, simpleNum);
  }

}

void PrintTitanDP::_printSimpleFields(FILE *out, int simpleNum)
{

  Grid grid;
  if (_ds.nScans() > 0) {
    grid = _ds.scan(0).grid;
  }

  fprintf(out, "    SIMPLE TRACK %d\n", simpleNum);
  printBlock(out, "      ", _ts.simple(simpleNum), grid);
  fprintf(out, "      parents = %s\n",
          fields_print::listStr(_ts.parentsOf(simpleNum)).c_str());
  fprintf(out, "      children = %s\n",
          fields_print::listStr(_ts.childrenOf(simpleNum)).c_str());
  fprintf(out, "      entry storm indexes = %s\n\n",
          fields_print::listStr(_ts.stormsForSimple(simpleNum)).c_str());

  Span<const int64_t> entries = _ts.stormsForSimple(simpleNum);
  for (size_t ientry = 0; ientry < entries.size(); ientry++) {
    int64_t stormIndex = entries[ientry];
    fprintf(out, "      ENTRY %zu (storm index %lld)\n", ientry,
            (long long) stormIndex);
    printBlock(out, "        ", _ts.entry(stormIndex), grid);
    fprintf(out, "\n");
    // with one track selected, print each entry's storm, as
    // PrintTitanFiles -tn does
    if (_params.track_num >= 0) {
      _printStormFields(out, stormIndex, true);
    }
  }

}

//////////////////////////////////////////////////
// summaries, fields format

void PrintTitanDP::_printScanSummary(FILE *out)
{
  fprintf(out, "STORMS FILE %s: %d scans, %lld storms\n\n", _stormsPath.c_str(),
          _ds.nScans(), (long long) _ds.nStorms());
  fprintf(out, "%5s %19s %7s\n", "scan", "time", "nstorms");
  for (int iscan = _startScan; iscan <= _endScan; iscan++) {
    const ScanRow &scan = _ds.scan(iscan);
    fprintf(out, "%5d %19s %7d\n", scan.scan_num,
            timeStr(scan.time).c_str(), scan.nstorms);
  }
  fprintf(out, "\n");
}

// One table per simple track: the storm properties of its entries.

void PrintTitanDP::_printTrackSummary(FILE *out)
{

  fprintf(out, "TRACKS FILE %s: %d simple, %d complex tracks\n\n",
          _tracksPath.c_str(), _ts.nSimple(), _ts.nComplex());

  for (int complexNum : _ts.complexTrackNums()) {
    if (_params.track_num >= 0 && complexNum != _params.track_num) {
      continue;
    }
    const ComplexTrackRow &ct = _ts.complex(complexNum);
    fprintf(out, "COMPLEX TRACK %d: %s to %s, %d simple tracks\n",
            complexNum, timeStr(ct.start_time).c_str(),
            timeStr(ct.end_time).c_str(), ct.n_simple_tracks);
    for (int32_t simpleNum : _ts.simplesForComplex(complexNum)) {
      fprintf(out, "\n  TRACK %d/%d, parents: %s, children: %s\n\n",
              complexNum, simpleNum,
              fields_print::listStr(_ts.parentsOf(simpleNum)).c_str(),
              fields_print::listStr(_ts.childrenOf(simpleNum)).c_str());
      fprintf(out, "  %5s %19s %5s %9s %9s %9s %9s %9s %9s\n",
              "scan", "time", "storm", "refl_x", "refl_y", "refl_z",
              "volume", "mass", "dbz_max");
      for (int64_t stormIndex : _ts.stormsForSimple(simpleNum)) {
        const GpropsRow &gp = _ds.storm(stormIndex);
        int iscan = _ds.scanOfStorm(stormIndex);
        fprintf(out, "  %5d %19s %5d %9.2f %9.2f %9.2f %9.2f %9.2f %9.2f\n",
                iscan, timeStr(_ds.scan(iscan).time).c_str(), gp.storm_num,
                gp.refl_centroid_x, gp.refl_centroid_y, gp.refl_centroid_z,
                gp.volume, gp.mass, gp.dbz_max);
      }
    }
    fprintf(out, "\n");
  }

}
