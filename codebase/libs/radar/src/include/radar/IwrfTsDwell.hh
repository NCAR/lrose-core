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
// IwrfTsDwell.hh
//
// A block dwell of pulses and associated ops info, along with
// derived PRT, polarization, pulse width, and gate counts.
// Produced by IwrfTsBlockDwellReader.
//
/////////////////////////////////////////////////////////////

#ifndef IwrfTsDwell_hh
#define IwrfTsDwell_hh

#include <memory>
#include <string>
#include <vector>
#include <radar/IwrfTsInfo.hh>
#include <radar/IwrfTsPulse.hh>
using namespace std;

class IwrfTsDwell {

public:

  // dwell validation status

  typedef enum {
    DWELL_OK = 0,
    DWELL_NO_END_OF_BLOCK,     // restarted or superseded before end-of-block
    DWELL_TOO_LONG,            // exceeded maxPulses without end-of-block
    DWELL_INCONSISTENT,        // pulse width changed or irregular PRT
    DWELL_MISSING_PULSES,      // pulse sequence number gap
    DWELL_BLOCK_NOT_ALLOWED,   // block ID not in allowedBlockIds
    DWELL_TOO_SHORT            // fewer than 2 pulses
  } status_t;

  IwrfTsDwell() { clear(); }

  void clear() {
    pulses.clear();
    opsInfo.clear();
    blockId = 0;
    status = DWELL_OK;
    missingPulses = false;
    isStaggeredPrt = false;
    prt = 0.0;
    prtLong = 0.0;
    isAlternating = false;
    pulseWidthUs = 0.0;
    nGates = 0;
    nGatesPrtLong = 0;
  }

  bool isOk() const { return status == DWELL_OK; }
  size_t size() const { return pulses.size(); }

  // ops info from the latest pulse in the dwell

  const IwrfTsInfo &getOpsInfo() const { return *opsInfo.back(); }

  static string statusToStr(status_t status);

  // pulses in chronological order (trimmed to an even count if valid)

  vector<shared_ptr<IwrfTsPulse>> pulses;

  // ops info snapshot per pulse (parallel to pulses; shared across unchanged updates)

  vector<shared_ptr<const IwrfTsInfo>> opsInfo;

  si32 blockId;
  status_t status;

  // true if a pulse sequence gap was detected (discarded only if configured)

  bool missingPulses;

  // derived dwell properties (populated when status == DWELL_OK)

  // true if staggered PRT (pulses[0] precedes the short PRT)

  bool isStaggeredPrt;

  // PRT in seconds (short/long if staggered, equal otherwise)

  double prt;
  double prtLong;

  // true if alternating H/V transmit (pulses[0] is H; false when staggered)

  bool isAlternating;

  double pulseWidthUs;

  // min gate count across pulses (short/long PRT subsets if staggered, equal otherwise)

  int nGates;
  int nGatesPrtLong;

};

#endif
