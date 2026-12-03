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
// IwrfTsBlockDwellReader.hh
//
// Reads pulses from an IwrfTsPulseSource and groups them into
// block dwells delimited by start-of-block and end-of-block flags
// with matching block IDs.
//
// Multiple blocks may be open simultaneously (interleaved pulses);
// completed dwells are returned in the order they close. Valid
// dwells are checked for constant pulse width and PRT pattern
// (fixed or staggered), checked for alternating H/V transmit, and
// trimmed to an even pulse count aligned to the short PRT or H pulse.
//
/////////////////////////////////////////////////////////////

#ifndef IwrfTsBlockDwellReader_hh
#define IwrfTsBlockDwellReader_hh

#include <deque>
#include <map>
#include <set>
#include <radar/IwrfTsDwell.hh>
#include <radar/IwrfTsReader.hh>
#include <radar/IwrfTsPulseSource.hh>
using namespace std;

class IwrfTsBlockDwellReader {

public:

  class Options {
  public:
    Options() :
      maxPulses(1024),
      checkMissingPulses(false),
      discardMissingPulses(false) {}
    // max pulses before closing a block as DWELL_TOO_LONG
    int maxPulses;
    // allowed block IDs (empty = allow all)
    set<si32> allowedBlockIds;
    // check for gaps in pulse sequence numbers
    bool checkMissingPulses;
    // return dwells that have gaps as DWELL_MISSING_PULSES
    bool discardMissingPulses;
  };

  // source must outlive this object

  IwrfTsBlockDwellReader(IwrfTsPulseSource &source, const Options &options);

  // Optional filter called per pulse before dwell assembly (return false to skip).

  typedef IwrfTsPulseSource::PulseFilter PulseFilter;

  void setPulseFilter(PulseFilter filter) { _source.setPulseFilter(filter); }

  // Read the next dwell (valid or error). Returns false at end of data.

  bool readNextDwell(IwrfTsDwell &dwell);

  IwrfTsReader &getReader() { return _source.getReader(); }

private:

  Options _options;
  IwrfTsPulseSource &_source;

  // open blocks keyed by block ID

  class OpenBlock {
  public:
    OpenBlock() : startOrder(0) {}
    IwrfTsDwell dwell;
    si64 startOrder;
  };
  map<si32, OpenBlock> _openBlocks;
  si64 _blockStartCount;

  // completed dwells awaiting return
  deque<IwrfTsDwell> _readyDwells;

  void _finishDwell(IwrfTsDwell &dwell);
  bool _findPrtPattern(const IwrfTsDwell &dwell, bool &isStaggered,
                       double &prtFirstPhase, double &prtSecondPhase);
  void _dropFirstPulse(IwrfTsDwell &dwell);
  void _dropLastPulse(IwrfTsDwell &dwell);

};

#endif
