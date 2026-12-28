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
// titan/dp/Dataset.hh
//
// The in-memory storms data for one day (design doc §3.1): the
// identification params, the scans, the storm global properties
// (gprops) with their extension columns, and the per-storm detail
// tables (layers, dbz histograms, runs, projected-area runs).
//
// Scans and gprops are held for the whole day. The detail tables are
// large (runs dominate), and tracking needs them only for the current
// and previous scans, so they are held for a window of recent scans
// only (design doc §3.1). Details leave memory once their scan is both
// outside the window and committed to the storms file: a scan the
// writer has not managed to write yet (for example while a reader
// holds the file lock, design doc §4.3) keeps its details until it is
// written.
//
// Identification fills a scan with beginScan(), addStorm() per storm,
// endScan(). Readers (and retracking) add whole scans the same way, and
// may load the details of a past scan with setScanDetails().
//
// Navigation is by index, replacing the v5 file seeks and cursors:
// scan(i), storms(i), stormIndex(scan, storm), layers(stormIndex), ...
// A storm's index is its row in gprops, and also its row in the track
// entries.
//
// Not thread safe. Spans returned by the navigation methods are
// invalidated by any call that adds or removes rows (Span.hh).
//
// Errors: misuse (an index out of range, details asked for a scan
// whose details are not held, a scan begun twice) is a programming
// error and throws std::out_of_range or std::logic_error, rather than
// asserting, so it is caught in optimized builds too.
//
// Mike Dixon, EOL, NCAR, Boulder, CO, USA
// Dec 2026
//
////////////////////////////////////////////////////////////////

#ifndef TITANDP_DATASET_HH
#define TITANDP_DATASET_HH

#include <cstdint>
#include <deque>
#include <vector>
#include <titan/dp/Constants.hh>
#include <titan/dp/ExtColumns.hh>
#include <titan/dp/Rows.hh>
#include <titan/dp/Span.hh>

namespace titan_dp {

// Detail rows of all storms in one scan. The base values are the
// global row index, in the day's table, of the first row held here.

struct ScanDetails {
  int scanNum = -1;
  int64_t layersBase = 0;
  int64_t histBase = 0;
  int64_t runsBase = 0;
  int64_t projRunsBase = 0;
  std::vector<LayerRow> layers;
  std::vector<HistRow> hist;
  std::vector<RunRow> runs;
  std::vector<RunRow> projRuns;
};

class Dataset {

public:

  explicit Dataset(int detailWindowScans = kDetailWindowScansDefault);

  // Remove all data, keeping the params, the file time and the
  // window size.

  void clear();

  /////////////////////////////////////////////////////////
  // the time that names the day's files (YYYYMMDD.storms.nc and
  // .tracks.nc). By default (0) it is the first scan's time, and the
  // scans must all be on that UTC day. A writer that sets it, as
  // TitanDP does to follow v5, may start the day's files with scans
  // from before that day: the restart overlap period.

  void setFileTime(int64_t fileTime) { _fileTime = fileTime; }
  int64_t fileTime() const;
  bool fileTimeSet() const { return _fileTime != 0; }

  /////////////////////////////////////////////////////////
  // identification params, stored with the day's storms data

  StormParams &params() { return _params; }
  const StormParams &params() const { return _params; }

  /////////////////////////////////////////////////////////
  // building a scan

  // Start a new scan. scan_num, gprops_offset and nstorms are set
  // here; the rest of hdr is copied.

  void beginScan(const ScanRow &hdr);

  // Add a storm to the scan in progress, with its detail rows.
  // storm_num, the offsets and the counts (n_layers, n_dbz_intervals,
  // n_runs, n_proj_runs) are set from the arguments; the rest of gp is
  // copied. Extension columns get a missing value for the new row.
  // Returns the storm's index (its gprops row).

  int64_t addStorm(const GpropsRow &gp,
                   const std::vector<LayerRow> &layers,
                   const std::vector<HistRow> &hist,
                   const std::vector<RunRow> &runs,
                   const std::vector<RunRow> &projRuns);

  // Finish the scan in progress, and drop details that have left the
  // window (if committed).

  void endScan();

  bool scanInProgress() const { return _inScan; }

  // Add a completed scan read from a file (readers). The storms keep
  // their detail counts; scan_num, storm_num, gprops_offset, nstorms
  // and the detail offsets are set compact, as addStorm() would. No
  // detail rows are held for the scan: load them with
  // setScanDetails(). Extension columns get missing values for the new
  // rows. Returns the index of the scan's first storm.

  int64_t addScan(const ScanRow &hdr, const std::vector<GpropsRow> &storms);

  /////////////////////////////////////////////////////////
  // sizes

  // number of completed scans (not counting a scan in progress)

  int nScans() const;

  // number of storms (gprops rows), including any in a scan in
  // progress

  int64_t nStorms() const { return (int64_t) _gprops.size(); }

  // total rows in each detail table over the day (the sum_* values),
  // including rows no longer held in memory

  int64_t sumLayers() const { return _sumLayers; }
  int64_t sumHist() const { return _sumHist; }
  int64_t sumRuns() const { return _sumRuns; }
  int64_t sumProjRuns() const { return _sumProjRuns; }

  /////////////////////////////////////////////////////////
  // navigation. Scan indexes include a scan in progress.

  ScanRow &scan(int iscan);
  const ScanRow &scan(int iscan) const;

  // gprops rows of the storms in a scan

  Span<GpropsRow> storms(int iscan);
  Span<const GpropsRow> storms(int iscan) const;

  // one storm, by index

  GpropsRow &storm(int64_t stormIndex);
  const GpropsRow &storm(int64_t stormIndex) const;

  // index of storm stormNum in scan iscan, and the reverse

  int64_t stormIndex(int iscan, int stormNum) const;
  int scanOfStorm(int64_t stormIndex) const;

  // detail rows of one storm; the storm's scan must have its details
  // in memory (hasDetails())

  bool hasDetails(int iscan) const;
  Span<const LayerRow> layers(int64_t stormIndex) const;
  Span<const HistRow> hist(int64_t stormIndex) const;
  Span<const RunRow> runs(int64_t stormIndex) const;
  Span<const RunRow> projRuns(int64_t stormIndex) const;

  // all detail rows held for a scan, or nullptr (for the writer)

  const ScanDetails *details(int iscan) const;

  /////////////////////////////////////////////////////////
  // extension columns of the gprops table

  ExtColumnSet &gpropsExt() { return _gpropsExt; }
  const ExtColumnSet &gpropsExt() const { return _gpropsExt; }

  /////////////////////////////////////////////////////////
  // commit state and the detail window

  // Number of scans written to the storms file, set by the writer.
  // Committed scans outside the window have their details dropped.

  int nScansCommitted() const { return _nScansCommitted; }
  void setScansCommitted(int nScans);

  int detailWindowScans() const { return _window; }

  // Load the details of a past scan (readers, retracking, printing).
  // The details must match the scan's gprops offsets and counts. Scans
  // outside the window (relative to this one) are dropped if
  // committed.

  void setScanDetails(ScanDetails &&details);

  // Remove scans from nScans on, with their storms and details, so
  // that the dataset holds the first nScans scans (restart, design doc
  // §4.3). No scan may be in progress.

  void truncateToScans(int nScans);

private:

  StormParams _params;
  int _window;
  int64_t _fileTime = 0;

  std::vector<ScanRow> _scans;
  std::vector<GpropsRow> _gprops;
  std::vector<int32_t> _stormScan;   // scan index of each storm
  ExtColumnSet _gpropsExt;

  std::deque<ScanDetails> _details;  // ordered by scanNum

  int64_t _sumLayers = 0;
  int64_t _sumHist = 0;
  int64_t _sumRuns = 0;
  int64_t _sumProjRuns = 0;

  bool _inScan = false;
  int _nScansCommitted = 0;

  ScanDetails *_findDetails(int iscan);
  const ScanDetails *_findDetails(int iscan) const;
  void _dropOldDetails();
  void _checkScan(int iscan) const;
  void _checkStorm(int64_t stormIndex) const;

};

} // namespace titan_dp

#endif
