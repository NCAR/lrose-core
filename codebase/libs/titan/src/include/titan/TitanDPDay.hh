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
// TitanDPDay.hh
//
// Mike Dixon, EOL, NCAR, P.O.Box 3000, Boulder, CO, 80307-3000, USA
//
// Dec 2026
//
/////////////////////////////////////////////////////////////
//
// One day of TitanDP files, YYYYMMDD.titandp.storms.nc and YYYYMMDD.titandp.tracks.nc,
// read for TitanServer, which serves them to the DsTitan clients as
// v5 structs (docs/titan/TitanDP_v5_server_design.md, §3.2).
//
// The pair is read with titan_dp::PairReader, which uses only the
// scans both files cover, and retries while a writer is between the
// storms append and the tracks rewrite. The scans, storms and tracks
// are read whole; the details (layers, histograms, runs) of a scan
// are read when first asked for, and then kept.
//
// The lock waits and retries are short, since a display waits on the
// read: a pair that stays inconsistent fails the read, as a locked v5
// file does.
//
// Not thread safe. conv() refers to this object's data, so it is
// valid while the object lives, and only after a successful read().
//
/////////////////////////////////////////////////////////////

#ifndef TitanDPDay_HH
#define TitanDPDay_HH

#include <ctime>
#include <memory>
#include <string>
#include <vector>
#include <titan/dp/Dataset.hh>
#include <titan/dp/TrackSet.hh>
#include <titan/TitanDPToV5.hh>

class TitanDPDay {

public:

  TitanDPDay();
  ~TitanDPDay();

  // The storms file path for day iday (days since 1970) in dir, as
  // TitanDP names it. Used to tell a TitanDP day from a v5 one.

  static std::string stormsPath(const std::string &dir, int iday);

  // Read the day's pair from dir. Returns 0 on success, -1 on error
  // (in errStr()).

  int read(const std::string &dir, int iday);

  const std::string &stormsPath() const { return _stormsPath; }
  const std::string &tracksPath() const { return _tracksPath; }

  const titan_dp::Dataset &dataset() const { return _ds; }
  const titan_dp::TrackSet &trackSet() const { return _ts; }
  const TitanDPToV5 &conv() const { return *_conv; }

  int nScans() const { return _ds.nScans(); }
  time_t scanTime(int iscan) const { return (time_t) _ds.scan(iscan).time; }

  // Load the details of scan iscan, if not loaded yet. Returns 0 on
  // success, -1 on error (in errStr()).

  int loadDetails(int iscan);

  // The same for several scans, read with one open of the file.

  int loadDetails(const std::vector<int> &scans);

  const std::string &errStr() const { return _errStr; }

private:

  titan_dp::Dataset _ds;
  titan_dp::TrackSet _ts;
  std::unique_ptr<TitanDPToV5> _conv;
  std::string _stormsPath;
  std::string _tracksPath;
  std::string _errStr;

  TitanDPDay(const TitanDPDay &) = delete;
  TitanDPDay &operator=(const TitanDPDay &) = delete;

};

#endif
