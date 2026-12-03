// *=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*
// ** Copyright UCAR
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
// ** DISCLAIMER: THIS SOFTWARE IS PROVIDED 'AS IS' AND WITHOUT ANY EXPRESS
// ** OR IMPLIED WARRANTIES, INCLUDING, WITHOUT LIMITATION, THE IMPLIED
// ** WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE.
// *=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*
/////////////////////////////////////////////////////////////
// IwrfTsPulseSource.hh
//
// Reads pulses from an IwrfTsReader with one-pulse look-ahead for
// PRT calculation, attaching an ops info snapshot to each pulse.
// Pulses are allocated from a thread-safe recycle pool.
//
/////////////////////////////////////////////////////////////

#ifndef IwrfTsPulseSource_hh
#define IwrfTsPulseSource_hh

#include <functional>
#include <memory>
#include <radar/IwrfTsInfo.hh>
#include <radar/IwrfTsPulse.hh>
#include <radar/IwrfTsReader.hh>
using namespace std;

class IwrfTsPulseSource {

public:

  class Options {
  public:
    Options() :
      prtIsForPreviousInterval(true),
      computePrtFromInterpulsePeriods(false),
      convertToFloats(true),
      checkPulses(true),
      startTime(0),
      endTime(0),
      restartAtEndOfData(false) {}
    // if false, swap prt and prt_next on each pulse
    bool prtIsForPreviousInterval;
    // compute PRT from pulse timestamps instead of header
    bool computePrtFromInterpulsePeriods;
    bool convertToFloats;
    // if true, skip pulses lacking active radar/proc info or outside [startTime, endTime]
    bool checkPulses;
    time_t startTime;
    time_t endTime;
    // loop input at end of data (simulate mode)
    bool restartAtEndOfData;
  };

  // reader must outlive this object

  IwrfTsPulseSource(IwrfTsReader &reader, const Options &options);
  ~IwrfTsPulseSource();

  // Optional per-pulse filter called after built-in checks (return false to skip).

  typedef function<bool(const shared_ptr<IwrfTsPulse> &pulse,
                        const shared_ptr<const IwrfTsInfo> &info)> PulseFilter;

  void setPulseFilter(PulseFilter filter) { _filter = filter; }

  // Read the next pulse and its ops info snapshot. Returns false at end of data.

  bool readPulse(shared_ptr<IwrfTsPulse> &pulse,
                 shared_ptr<const IwrfTsInfo> &info);

  IwrfTsReader &getReader() { return _reader; }

private:

  IwrfTsReader &_reader;
  Options _options;
  PulseFilter _filter;

  class PulsePool;
  shared_ptr<PulsePool> _pool;

  // one-pulse look-ahead buffer for PRT calculation
  shared_ptr<IwrfTsPulse> _aheadPulse;
  shared_ptr<const IwrfTsInfo> _aheadInfo;

  // cached ops info snapshot shared until reader metadata updates
  shared_ptr<const IwrfTsInfo> _latestInfo;
  si64 _latestInfoCount;

  bool _readPulseFromReader(shared_ptr<IwrfTsPulse> &pulse,
                            shared_ptr<const IwrfTsInfo> &info);
  bool _readRawPulse(shared_ptr<IwrfTsPulse> &pulse);
  shared_ptr<const IwrfTsInfo> _snapshotInfo();

};

#endif
