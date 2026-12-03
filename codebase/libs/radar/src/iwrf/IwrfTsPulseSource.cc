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
// IwrfTsPulseSource.cc
//
// See IwrfTsPulseSource.hh.
//
/////////////////////////////////////////////////////////////

#include <radar/IwrfTsPulseSource.hh>
#include <cmath>
#include <mutex>

/////////////////////////////////////////////////////////////
// Thread-safe recycle pool for IwrfTsPulse objects.

class IwrfTsPulseSource::PulsePool :
  public enable_shared_from_this<IwrfTsPulseSource::PulsePool> {
public:
  PulsePool(IwrfTsInfo &info) : _info(info) {}
  shared_ptr<IwrfTsPulse> alloc() {
    IwrfTsPulse *pulse = NULL;
    {
      lock_guard<mutex> lock(_mutex);
      if (!_free.empty()) {
        pulse = _free.back().release();
        _free.pop_back();
      }
    }
    if (pulse == NULL) {
      pulse = new IwrfTsPulse(_info);
    }
    weak_ptr<PulsePool> weakPool = shared_from_this();
    return shared_ptr<IwrfTsPulse>(pulse, [weakPool](IwrfTsPulse *p) {
      shared_ptr<PulsePool> pool = weakPool.lock();
      if (pool) {
        lock_guard<mutex> lock(pool->_mutex);
        pool->_free.push_back(unique_ptr<IwrfTsPulse>(p));
      } else {
        delete p;
      }
    });
  }
private:
  IwrfTsInfo &_info;
  mutex _mutex;
  vector<unique_ptr<IwrfTsPulse>> _free;
};

/////////////////////////////////////////////////////////////
// constructor / destructor

IwrfTsPulseSource::IwrfTsPulseSource(IwrfTsReader &reader,
                                     const Options &options) :
        _reader(reader),
        _options(options),
        _pool(make_shared<PulsePool>(reader.getOpsInfo())),
        _latestInfoCount(-1)
{
}

IwrfTsPulseSource::~IwrfTsPulseSource()
{
}

/////////////////////////////////////////////////////////////
// Read the next accepted pulse. Returns false at end of data.

bool IwrfTsPulseSource::readPulse(shared_ptr<IwrfTsPulse> &pulse,
                                  shared_ptr<const IwrfTsInfo> &info)
{
  while (true) {
    if (!_readPulseFromReader(pulse, info)) {
      if (!_options.restartAtEndOfData) {
        return false;
      }
      _reader.reset();
      if (!_readPulseFromReader(pulse, info)) {
        return false;
      }
    }
    if (_options.checkPulses &&
        (!info->isRadarInfoActive() || !info->isTsProcessingActive())) {
      continue;
    }
    if (_options.checkPulses && _options.endTime > 0) {
      time_t pulseTime = pulse->getTime();
      if (pulseTime < _options.startTime || pulseTime > _options.endTime) {
        continue;
      }
    }
    if (_filter && !_filter(pulse, info)) {
      continue;
    }
    return true;
  }
}

/////////////////////////////////////////////////////////////
// Read next pulse with one-pulse look-ahead for PRT adjustments.

bool IwrfTsPulseSource::_readPulseFromReader(shared_ptr<IwrfTsPulse> &pulse,
                                             shared_ptr<const IwrfTsInfo> &info)
{

  if (!_aheadPulse) {
    if (!_readRawPulse(_aheadPulse)) {
      _aheadPulse.reset();
      return false;
    }
    _aheadInfo = _snapshotInfo();
  }

  shared_ptr<IwrfTsPulse> latest;
  if (!_readRawPulse(latest)) {
    // end of data: flush buffered pulse
    pulse = _aheadPulse;
    info = _aheadInfo;
    _aheadPulse.reset();
    _aheadInfo.reset();
    return true;
  }
  shared_ptr<const IwrfTsInfo> latestInfo = _snapshotInfo();

  if (!_options.prtIsForPreviousInterval) {
    latest->swapPrtValues();
  }

  if (_options.computePrtFromInterpulsePeriods) {
    double dSecs =
      (double) latest->getTime() - (double) _aheadPulse->getTime();
    double dNanoSecs =
      (double) latest->getNanoSecs() - (double) _aheadPulse->getNanoSecs();
    dSecs += dNanoSecs / 1.0e9;
    if (_options.prtIsForPreviousInterval) {
      _aheadPulse->set_prt_next(dSecs);
      latest->set_prt(dSecs);
    } else {
      latest->set_prt_next(dSecs);
      _aheadPulse->set_prt(dSecs);
    }
  }

  pulse = _aheadPulse;
  info = _aheadInfo;
  _aheadPulse = latest;
  _aheadInfo = latestInfo;
  return true;

}

/////////////////////////////////////////////////////////////
// read one pulse into a pooled object

bool IwrfTsPulseSource::_readRawPulse(shared_ptr<IwrfTsPulse> &pulse)
{
  pulse = _pool->alloc();
  if (_reader.getNextPulse(_options.convertToFloats, pulse.get()) == NULL) {
    pulse.reset();
    return false;
  }
  return true;
}

/////////////////////////////////////////////////////////////
// return current ops info snapshot, copying only when updated

shared_ptr<const IwrfTsInfo> IwrfTsPulseSource::_snapshotInfo()
{
  const IwrfTsInfo &info = _reader.getOpsInfo();
  if (!_latestInfo || info.getUpdateCount() != _latestInfoCount) {
    shared_ptr<IwrfTsInfo> copy = make_shared<IwrfTsInfo>();
    copy->copyExceptMetadataQueue(info);
    _latestInfo = copy;
    _latestInfoCount = info.getUpdateCount();
  }
  return _latestInfo;
}
