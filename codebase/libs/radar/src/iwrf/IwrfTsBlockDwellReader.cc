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
// IwrfTsBlockDwellReader.cc
//
// See IwrfTsBlockDwellReader.hh.
//
/////////////////////////////////////////////////////////////

#include <radar/IwrfTsBlockDwellReader.hh>
#include <algorithm>
#include <cmath>

/////////////////////////////////////////////////////////////
// IwrfTsDwell

string IwrfTsDwell::statusToStr(status_t status)
{
  switch (status) {
    case DWELL_OK: return "ok";
    case DWELL_NO_END_OF_BLOCK: return "no end of block";
    case DWELL_TOO_LONG: return "too long";
    case DWELL_INCONSISTENT: return "pulse width changed, or prts neither constant nor alternating";
    case DWELL_MISSING_PULSES: return "missing pulses";
    case DWELL_BLOCK_NOT_ALLOWED: return "block id not allowed";
    case DWELL_TOO_SHORT: return "too short";
  }
  return "unknown";
}

/////////////////////////////////////////////////////////////
// constructor

IwrfTsBlockDwellReader::IwrfTsBlockDwellReader(IwrfTsPulseSource &source,
                                               const Options &options) :
        _options(options),
        _source(source),
        _blockStartCount(0)
{
}

/////////////////////////////////////////////////////////////
// Read the next dwell. Returns false at end of data.

bool IwrfTsBlockDwellReader::readNextDwell(IwrfTsDwell &dwell)
{

  while (_readyDwells.empty()) {

    shared_ptr<IwrfTsPulse> pulse;
    shared_ptr<const IwrfTsInfo> info;
    if (!_source.readPulse(pulse, info)) {
      // end of data; discard any unfinished blocks
      _openBlocks.clear();
      dwell.clear();
      return false;
    }

    si32 blockId = pulse->getBlockId();
    auto it = _openBlocks.find(blockId);

    if (pulse->get_start_of_block()) {
      if (it != _openBlocks.end()) {
        // new start arrived before previous block ended
        it->second.dwell.status = IwrfTsDwell::DWELL_NO_END_OF_BLOCK;
        _readyDwells.push_back(std::move(it->second.dwell));
        _openBlocks.erase(it);
      }
      OpenBlock block;
      block.dwell.blockId = blockId;
      block.startOrder = _blockStartCount++;
      it = _openBlocks.insert(make_pair(blockId, block)).first;
    } else if (it == _openBlocks.end()) {
      continue;
    }

    OpenBlock &block = it->second;
    block.dwell.pulses.push_back(pulse);
    block.dwell.opsInfo.push_back(info);

    if (pulse->get_end_of_block()) {

      // close older open blocks as missing their end-of-block

      si64 startOrder = block.startOrder;
      for (auto jt = _openBlocks.begin(); jt != _openBlocks.end(); ) {
        if (jt->second.startOrder < startOrder) {
          jt->second.dwell.status = IwrfTsDwell::DWELL_NO_END_OF_BLOCK;
          _readyDwells.push_back(std::move(jt->second.dwell));
          jt = _openBlocks.erase(jt);
        } else {
          ++jt;
        }
      }

      it = _openBlocks.find(blockId);
      _finishDwell(it->second.dwell);
      _readyDwells.push_back(std::move(it->second.dwell));
      _openBlocks.erase(it);

    } else if ((int) block.dwell.pulses.size() >= _options.maxPulses) {

      block.dwell.status = IwrfTsDwell::DWELL_TOO_LONG;
      _readyDwells.push_back(std::move(block.dwell));
      _openBlocks.erase(it);

    }

  } // while

  dwell = std::move(_readyDwells.front());
  _readyDwells.pop_front();
  return true;

}

/////////////////////////////////////////////////////////////
// Validate, trim, and populate metadata for a completed block.

void IwrfTsBlockDwellReader::_finishDwell(IwrfTsDwell &dwell)
{

  vector<shared_ptr<IwrfTsPulse>> &pulses = dwell.pulses;

  // pulse width must not change

  for (size_t ii = 1; ii < pulses.size(); ii++) {
    if (fabs(pulses[ii]->get_pulse_width_us() -
             pulses[0]->get_pulse_width_us()) > 1.0e-9) {
      dwell.status = IwrfTsDwell::DWELL_INCONSISTENT;
      return;
    }
  }

  // determine PRT pattern

  bool isStaggered = false;
  double prtFirstPhase = 0.0, prtSecondPhase = 0.0;
  if (!_findPrtPattern(dwell, isStaggered, prtFirstPhase, prtSecondPhase)) {
    dwell.status = IwrfTsDwell::DWELL_INCONSISTENT;
    return;
  }

  if (_options.allowedBlockIds.size() > 0 &&
      _options.allowedBlockIds.count(dwell.blockId) == 0) {
    dwell.status = IwrfTsDwell::DWELL_BLOCK_NOT_ALLOWED;
    return;
  }

  if (pulses.size() < 2) {
    dwell.status = IwrfTsDwell::DWELL_TOO_SHORT;
    return;
  }

  // check for alternating H/V transmit (fixed PRT only)

  bool isAlternating = !isStaggered;
  for (size_t ii = 1; isAlternating && ii < pulses.size(); ii++) {
    if (pulses[ii]->isHoriz() == pulses[ii - 1]->isHoriz()) {
      isAlternating = false;
    }
  }

  // Trim to an even pulse count. Align staggered dwells to start before
  // the short PRT (own PRT is the long one) and alternating dwells to
  // start on H, trimming the trailing pulse if odd. Otherwise drop the
  // first pulse if odd.

  if (isStaggered) {
    if (prtFirstPhase < prtSecondPhase) {
      _dropFirstPulse(dwell);
    }
    if (pulses.size() % 2 == 1) {
      _dropLastPulse(dwell);
    }
  } else if (isAlternating) {
    if (!pulses[0]->isHoriz()) {
      _dropFirstPulse(dwell);
    }
    if (pulses.size() % 2 == 1) {
      _dropLastPulse(dwell);
    }
  } else if (pulses.size() % 2 == 1) {
    _dropFirstPulse(dwell);
  }

  if (pulses.size() < 2) {
    dwell.status = IwrfTsDwell::DWELL_TOO_SHORT;
    return;
  }

  if (_options.checkMissingPulses) {
    for (size_t ii = 1; ii < pulses.size(); ii++) {
      if (pulses[ii]->get_pulse_seq_num() -
          pulses[ii - 1]->get_pulse_seq_num() != 1) {
        dwell.missingPulses = true;
        break;
      }
    }
    if (dwell.missingPulses && _options.discardMissingPulses) {
      dwell.status = IwrfTsDwell::DWELL_MISSING_PULSES;
      return;
    }
  }

  // populate dwell metadata (if staggered, even indices precede short PRT)

  dwell.isStaggeredPrt = isStaggered;
  dwell.isAlternating = isAlternating;
  dwell.pulseWidthUs = pulses[0]->getPulseWidthUs();

  int nGatesEven = pulses[0]->getNGates();
  int nGatesOdd = pulses[1]->getNGates();
  for (size_t ii = 2; ii < pulses.size(); ii++) {
    int &nGates = (ii % 2 == 0) ? nGatesEven : nGatesOdd;
    nGates = min(nGates, (int) pulses[ii]->getNGates());
  }

  if (isStaggered) {
    dwell.prt = min(prtFirstPhase, prtSecondPhase);
    dwell.prtLong = max(prtFirstPhase, prtSecondPhase);
    dwell.nGates = nGatesEven;
    dwell.nGatesPrtLong = nGatesOdd;
  } else {
    dwell.prt = prtSecondPhase;
    dwell.prtLong = prtSecondPhase;
    dwell.nGates = min(nGatesEven, nGatesOdd);
    dwell.nGatesPrtLong = dwell.nGates;
  }

}

/////////////////////////////////////////////////////////////
// Determine the block's PRT pattern, ignoring pulses[0] (its PRT is
// the interval preceding the block).
//
// Fixed: all PRTs within 1 us of the last pulse's PRT.
// Staggered: PRTs alternate between two values >10 us apart (1 us
// tolerance); requires at least 4 pulses. prtFirstPhase is the PRT
// of even indices (0, 2, ...), prtSecondPhase of odd indices (1, 3, ...).
//
// Returns false if neither pattern matches.

bool IwrfTsBlockDwellReader::_findPrtPattern(const IwrfTsDwell &dwell,
                                             bool &isStaggered,
                                             double &prtFirstPhase,
                                             double &prtSecondPhase)
{

  const vector<shared_ptr<IwrfTsPulse>> &pulses = dwell.pulses;
  size_t nPulses = pulses.size();
  isStaggered = false;

  if (nPulses < 2) {
    prtFirstPhase = prtSecondPhase =
      (nPulses == 0) ? 0.0 : pulses[0]->getPrt();
    return true;
  }

  double prtNewest = pulses[nPulses - 1]->getPrt();
  bool isFixed = true;
  for (size_t ii = 1; ii < nPulses; ii++) {
    if (fabs(pulses[ii]->getPrt() - prtNewest) > 1.0e-6) {
      isFixed = false;
      break;
    }
  }
  if (isFixed) {
    prtFirstPhase = prtSecondPhase = prtNewest;
    return true;
  }

  if (nPulses < 4) {
    return false;
  }

  prtSecondPhase = pulses[1]->getPrt();
  prtFirstPhase = pulses[2]->getPrt();
  if (fabs(prtFirstPhase - prtSecondPhase) <= 1.0e-5) {
    return false;
  }
  for (size_t ii = 1; ii < nPulses; ii++) {
    double prtExpected = (ii % 2 == 0) ? prtFirstPhase : prtSecondPhase;
    if (fabs(pulses[ii]->getPrt() - prtExpected) > 1.0e-6) {
      return false;
    }
  }

  isStaggered = true;
  return true;

}

/////////////////////////////////////////////////////////////
// remove first or last pulse from dwell

void IwrfTsBlockDwellReader::_dropFirstPulse(IwrfTsDwell &dwell)
{
  if (!dwell.pulses.empty()) {
    dwell.pulses.erase(dwell.pulses.begin());
    dwell.opsInfo.erase(dwell.opsInfo.begin());
  }
}

void IwrfTsBlockDwellReader::_dropLastPulse(IwrfTsDwell &dwell)
{
  if (!dwell.pulses.empty()) {
    dwell.pulses.pop_back();
    dwell.opsInfo.pop_back();
  }
}

