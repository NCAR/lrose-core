// *=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=* 
// ** Copyright UCAR (c) 1990 - 2016                                         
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
///////////////////////////////////////////////////////////////
// SimMoments2Ts.cc
//
// See SimMoments2Ts.hh.
//
///////////////////////////////////////////////////////////////

#include "SimMoments2Ts.hh"
#include <cmath>
#include <cerrno>
#include <cstring>
#include <complex>
#include <iostream>
#include <toolsa/DateTime.hh>
#include <toolsa/Path.hh>
#include <radar/IwrfTsPulse.hh>
#include <radar/iwrf_functions.hh>
#include <Radx/RadxRay.hh>
#include <Radx/RadxFile.hh>
using namespace std;

SimMoments2Ts::SimMoments2Ts(int argc, char **argv) :
        _out(NULL),
        _fileNum(0),
        _nPulsesInFile(0),
        _startSecs(0),
        _pulseSeqNum(0),
        _nPulsesWritten(0),
        _pktSeqNum(0),
        _wavelengthM(0.1),
        _scanNanos(0),
        _metaSweepNum(-1),
        _prevIntervalNanos(0),
        _prevPulseSegNum(-1)
{

  isOK = true;
  _progName = "SimMoments2Ts";

  if (_args.parse(argc, argv, _progName)) {
    cerr << "ERROR: " << _progName << endl;
    cerr << "Problem with command line args" << endl;
    isOK = false;
    return;
  }

  _paramsPath = (char *) "unknown";
  if (_params.loadFromArgs(argc, argv, _args.override.list, &_paramsPath)) {
    cerr << "ERROR: " << _progName << endl;
    cerr << "Problem with TDRP parameters" << endl;
    isOK = false;
    return;
  }

  if (_params.sweeps_n < 1 || _params.blocks_n < 1) {
    cerr << "ERROR: " << _progName << endl;
    cerr << "  Need at least one sweep and one block" << endl;
    isOK = false;
    return;
  }

  _startSecs = DateTime::parseDateTime(_params.start_time);
  if (_startSecs == DateTime::NEVER) {
    cerr << "ERROR: " << _progName << endl;
    cerr << "  Cannot parse start_time: " << _params.start_time << endl;
    isOK = false;
    return;
  }

  // the calibration of every block

  for (int ii = 0; ii < _params.blocks_n; ii++) {
    if (_getCal(_params._blocks[ii].cal_file_path) == NULL) {
      isOK = false;
      return;
    }
  }

  if (_loadScanSegments()) {
    isOK = false;
    return;
  }

  _wavelengthM = _params.wavelength_cm / 100.0;
  _sim.setSeed(_params.random_seed);

}

SimMoments2Ts::~SimMoments2Ts()
{
  if (_out != NULL) {
    fclose(_out);
  }
}

//////////////////////////////////////////////////
// Run

int SimMoments2Ts::Run()
{

  Path outPath(_params.output_path);
  if (outPath.makeDirRecurse()) {
    cerr << "ERROR - SimMoments2Ts::Run" << endl;
    cerr << "  Cannot make dir for: " << _params.output_path << endl;
    return -1;
  }

  // radar info, constant for the run

  _info.set_radar_name(_params.radar_name);
  _info.set_radar_site_name(_params.radar_name);
  _info.set_radar_latitude_deg(_params.radar_latitude_deg);
  _info.set_radar_longitude_deg(_params.radar_longitude_deg);
  _info.set_radar_altitude_m(_params.radar_altitude_m);
  _info.set_radar_wavelength_cm(_params.wavelength_cm);
  _info.set_radar_beamwidth_deg_h(_params.beamwidth_deg);
  _info.set_radar_beamwidth_deg_v(_params.beamwidth_deg);
  _info.setRadarInfoActive(true);

  // count the groups of blocks that fit in the scan, then write them
  // a group is one block, or the blocks that are interleaved

  int nInGroup = _params.interleave_n_blocks;
  vector<BlockPlan> plans;
  si64 groupNanos = 0, durationNanos = 0;
  si64 nGroups = 0;
  while (true) {
    if (_planGroup(nGroups * nInGroup, groupNanos, plans, durationNanos)) {
      return -1;
    }
    if (groupNanos + durationNanos > _scanNanos) {
      break;
    }
    groupNanos += durationNanos;
    nGroups++;
  }

  groupNanos = 0;
  for (si64 igroup = 0; igroup < nGroups; igroup++) {

    _planGroup(igroup * nInGroup, groupNanos, plans, durationNanos);
    for (size_t ii = 0; ii < plans.size(); ii++) {
      _simulateBlock(plans[ii]);
    }

    // the pulses of the group in time order: one of each block in turn

    size_t nPulses = plans[0].pulses.size();
    for (size_t ipulse = 0; ipulse < nPulses; ipulse++) {
      for (size_t ii = 0; ii < plans.size(); ii++) {
        bool isLast = (igroup == nGroups - 1 &&
                       ipulse == nPulses - 1 && ii == plans.size() - 1);
        if (_writePulse(plans[ii], (int) ipulse, isLast)) {
          return -1;
        }
      }
    }

    if (strlen(_params.truth_dir) > 0) {
      for (size_t ii = 0; ii < plans.size(); ii++) {
        _addTruthRay(plans[ii]);
      }
    }
    groupNanos += durationNanos;

  }

  if (_out != NULL) {
    fclose(_out);
    _out = NULL;
  }

  if (_params.debug) {
    cerr << "Wrote " << _nPulsesWritten << " pulses to " << _params.output_path << endl;
  }

  if (strlen(_params.truth_dir) > 0) {
    if (_writeTruth()) {
      return -1;
    }
  }

  return 0;

}

//////////////////////////////////////////////////
// calibration from a file, read once
// an empty path is the default calibration
// returns NULL on failure

const SimMoments2Ts::Cal *SimMoments2Ts::_getCal(const string &path)
{

  string calPath = path.empty() ? _params.cal_file_path : path;
  map<string, Cal>::iterator it = _cals.find(calPath);
  if (it != _cals.end()) {
    return &it->second;
  }

  Cal &cal = _cals[calPath];
  string errStr;
  if (cal.calib.readFromXmlFile(calPath, errStr)) {
    cerr << "ERROR - SimMoments2Ts::_getCal" << endl;
    cerr << "  Cannot read cal file: " << calPath << endl;
    cerr << errStr << endl;
    _cals.erase(calPath);
    return NULL;
  }
  cal.noisePowerHc = pow(10.0, cal.calib.getNoiseDbmHc() / 10.0);
  cal.noisePowerVc = pow(10.0, cal.calib.getNoiseDbmVc() / 10.0);
  cal.noisePowerHx = pow(10.0, cal.calib.getNoiseDbmHx() / 10.0);
  cal.noisePowerVx = pow(10.0, cal.calib.getNoiseDbmVx() / 10.0);
  return &cal;

}

//////////////////////////////////////////////////
// times of the pulses of a group of blocks starting at groupNanos
// the group is one block, or interleave_n_blocks blocks
// returns 0 on success, -1 if the blocks cannot be simulated

int SimMoments2Ts::_planGroup(si64 firstBlockNum, si64 groupNanos,
                              vector<BlockPlan> &plans, si64 &groupDurationNanos)
{

  int nInGroup = _params.interleave_n_blocks;
  bool isAlternating = (_params.xmit_rcv_mode == Params::DP_ALT_HV_CO_CROSS);
  plans.clear();
  plans.resize(nInGroup);

  const Params::block_t &first = _params._blocks[firstBlockNum % _params.blocks_n];
  si64 prtNanos = (si64) floor(first.prt_secs * 1.0e9 + 0.5);

  for (int ii = 0; ii < nInGroup; ii++) {

    const Params::block_t &block = _params._blocks[(firstBlockNum + ii) % _params.blocks_n];
    BlockPlan &plan = plans[ii];
    plan.block = &block;
    plan.cal = _getCal(block.cal_file_path);
    plan.nGates = (block.n_gates > 0) ? block.n_gates : _params.n_gates;
    plan.pulses.resize(block.n_pulses > 0 ? block.n_pulses : 0);

    si64 blockPrtNanos = (si64) floor(block.prt_secs * 1.0e9 + 0.5);
    if (block.n_pulses < 2 || block.stagger_m < 1 || block.stagger_n < 1 ||
        blockPrtNanos < block.stagger_m || blockPrtNanos % block.stagger_m != 0) {
      cerr << "ERROR - SimMoments2Ts::_planGroup" << endl;
      cerr << "  Bad block, id: " << block.block_id << endl;
      cerr << "  Need n_pulses >= 2, stagger_m and stagger_n >= 1," << endl;
      cerr << "  and prt_secs in nanoseconds a multiple of stagger_m" << endl;
      return -1;
    }

    if (nInGroup == 1) {

      // times and intervals in units of prt_secs / stagger_m

      si64 unitNanos = blockPrtNanos / block.stagger_m;
      si64 units = 0;
      for (int ipulse = 0; ipulse < block.n_pulses; ipulse++) {
        PulsePlan &pulse = plan.pulses[ipulse];
        si64 intervalUnits = (ipulse % 2 == 0) ? block.stagger_m : block.stagger_n;
        pulse.nanos = groupNanos + units * unitNanos;
        pulse.nextNanos = pulse.nanos + intervalUnits * unitNanos;
        pulse.prtNanos = -1;
        pulse.prtNextNanos = intervalUnits * unitNanos;
        pulse.sampleNum = (int) units;
        pulse.isH = (!isAlternating || (_pulseSeqNum + ipulse) % 2 == 0);
        units += intervalUnits;
      }
      plan.nSamples = plan.pulses.back().sampleNum + 1;
      plan.sampleSecs = unitNanos * 1.0e-9;
      plan.prtSecs = block.prt_secs;
      groupDurationNanos = units * unitNanos;

    } else {

      if (block.n_pulses != first.n_pulses || blockPrtNanos != prtNanos ||
          block.stagger_m != block.stagger_n) {
        cerr << "ERROR - SimMoments2Ts::_planGroup" << endl;
        cerr << "  Interleaved blocks must have the same n_pulses" << endl;
        cerr << "  and the same fixed PRT, block id: " << block.block_id << endl;
        return -1;
      }
      for (int ipulse = 0; ipulse < block.n_pulses; ipulse++) {
        PulsePlan &pulse = plan.pulses[ipulse];
        pulse.nanos = groupNanos + ((si64) ipulse * nInGroup + ii) * prtNanos;
        pulse.nextNanos = pulse.nanos + prtNanos;
        pulse.prtNanos = prtNanos * nInGroup;
        pulse.prtNextNanos = prtNanos * nInGroup;
        pulse.sampleNum = ipulse;
        pulse.isH = (!isAlternating || ipulse % 2 == 0);
      }
      plan.nSamples = block.n_pulses;
      plan.sampleSecs = prtNanos * nInGroup * 1.0e-9;
      plan.prtSecs = plan.sampleSecs;
      groupDurationNanos = (si64) block.n_pulses * nInGroup * prtNanos;

    }

    if (plan.nSamples > RadarTimeSeriesSim::NSA) {
      cerr << "ERROR - SimMoments2Ts::_planGroup" << endl;
      cerr << "  Block too long for the simulator, id: " << block.block_id << endl;
      cerr << "  It spans " << plan.nSamples - 1
           << " sample intervals, max is " << RadarTimeSeriesSim::NSA - 1 << endl;
      return -1;
    }

  }

  return 0;

}

//////////////////////////////////////////////////
// scene and IQ samples of one block

void SimMoments2Ts::_simulateBlock(BlockPlan &plan)
{

  int nPulses = (int) plan.pulses.size();
  int nGates = plan.nGates;
  const Cal &cal = *plan.cal;
  Params::xmit_rcv_mode_t mode = _params.xmit_rcv_mode;

  // scene at the middle pulse

  plan.midNanos = plan.pulses[nPulses / 2].nanos;
  _antennaAt(plan.midNanos, plan.midAnt);
  plan.midAnt.el += plan.block->el_offset_deg;
  plan.midAnt.az = fmod(plan.midAnt.az + plan.block->az_offset_deg + 360.0, 360.0);
  _loadSceneMoments(plan.midAnt.el, plan.midAnt.az, nGates, plan.gates);

  // noise amplitudes of channels 0 and 1, for H and for V transmitted

  double noiseAmp0H, noiseAmp1H, noiseAmp0V, noiseAmp1V;
  if (mode == Params::DP_ALT_HV_CO_CROSS) {
    noiseAmp0H = sqrt(cal.noisePowerHc);
    noiseAmp1H = sqrt(cal.noisePowerVx);
    noiseAmp0V = sqrt(cal.noisePowerVc);
    noiseAmp1V = sqrt(cal.noisePowerHx);
  } else if (mode == Params::DP_V_ONLY_FIXED_HV) {
    noiseAmp0H = noiseAmp0V = sqrt(cal.noisePowerHx);
    noiseAmp1H = noiseAmp1V = sqrt(cal.noisePowerVc);
  } else {
    noiseAmp0H = noiseAmp0V = sqrt(cal.noisePowerHc);
    noiseAmp1H = noiseAmp1V = sqrt(cal.noisePowerVc);
  }

  plan.iq.assign(nPulses, vector<fl32>(nGates * 4));
  vector<RadarComplex_t> noise0, noise1;
  GateSignal signal;

  for (int igate = 0; igate < nGates; igate++) {
    double rangeKm = _params.start_range_km + igate * _params.gate_spacing_km;
    _sim.gaussianNoise(noise0, nPulses);
    _sim.gaussianNoise(noise1, nPulses);
    bool hasEcho = plan.gates[igate].hasEcho;
    if (hasEcho) {
      _simulateGate(plan.gates[igate], cal, rangeKm, plan.nSamples, plan.sampleSecs, signal);
    }
    for (int ii = 0; ii < nPulses; ii++) {
      const PulsePlan &pulse = plan.pulses[ii];
      int isamp = pulse.sampleNum;
      double noiseAmp0 = pulse.isH ? noiseAmp0H : noiseAmp0V;
      double noiseAmp1 = pulse.isH ? noiseAmp1H : noiseAmp1V;
      double re0 = noise0[ii].re * noiseAmp0, im0 = noise0[ii].im * noiseAmp0;
      double re1 = noise1[ii].re * noiseAmp1, im1 = noise1[ii].im * noiseAmp1;
      if (hasEcho) {
        if (mode == Params::DP_ALT_HV_CO_CROSS) {
          const RadarComplex_t &co = pulse.isH ? signal.h[isamp] : signal.v[isamp];
          double crossAmp = pulse.isH ? signal.crossAmpH : signal.crossAmpV;
          re0 += co.re; im0 += co.im;
          re1 += signal.cross[isamp].re * crossAmp;
          im1 += signal.cross[isamp].im * crossAmp;
        } else if (mode == Params::DP_V_ONLY_FIXED_HV) {
          re0 += signal.cross[isamp].re * signal.crossAmpV;
          im0 += signal.cross[isamp].im * signal.crossAmpV;
          re1 += signal.v[isamp].re; im1 += signal.v[isamp].im;
        } else {
          re0 += signal.h[isamp].re; im0 += signal.h[isamp].im;
          re1 += signal.v[isamp].re; im1 += signal.v[isamp].im;
        }
      }
      fl32 *pulseIq = plan.iq[ii].data();
      pulseIq[igate * 2] = re0;
      pulseIq[igate * 2 + 1] = im0;
      pulseIq[(nGates + igate) * 2] = re1;
      pulseIq[(nGates + igate) * 2 + 1] = im1;
    }
  }

}

//////////////////////////////////////////////////
// write one pulse of a block, and the metadata if due

int SimMoments2Ts::_writePulse(const BlockPlan &plan, int pulseNum, bool isLastInFileSet)
{

  const Params::block_t &block = *plan.block;
  const PulsePlan &pp = plan.pulses[pulseNum];
  int nPulses = (int) plan.pulses.size();
  bool isDropped = _isDropped(_pulseSeqNum);

  AntennaState ant, nextAnt;
  _antennaAt(pp.nanos, ant);
  _antennaAt(pp.nextNanos, nextAnt);
  const Params::sweep_t &sweep = _params._sweeps[ant.sweepNum];

  double el, az;
  if (_params.hold_angles_in_block) {
    el = plan.midAnt.el;
    az = plan.midAnt.az;
  } else {
    el = ant.el + block.el_offset_deg;
    az = fmod(ant.az + block.az_offset_deg + 360.0, 360.0);
  }

  // the first pulse has no interval before it

  if (_pulseSeqNum == 0) {
    _prevIntervalNanos = pp.nextNanos - pp.nanos;
  }

  if (!isDropped) {
    if (_out == NULL ||
        (_params.pulses_per_file > 0 && _nPulsesInFile >= _params.pulses_per_file)) {
      if (_openNextFile()) {
        return -1;
      }
    }
    if (ant.sweepNum != _metaSweepNum) {
      if (_writeMetadata(plan, ant.sweepNum, pp.nanos)) {
        return -1;
      }
      _metaSweepNum = ant.sweepNum;
    }
  }

  time_t secs;
  int nanoSecs;
  _nanosToTime(pp.nanos, secs, nanoSecs);

  IwrfTsPulse pulse(_info);
  pulse.setTime(secs, nanoSecs);
  pulse.setPktSeqNum(++_pktSeqNum);
  pulse.set_pulse_seq_num(_pulseSeqNum);
  pulse.set_scan_mode(_info.get_scan_mode());
  pulse.set_volume_num(_params.volume_num);
  pulse.set_sweep_num(ant.sweepNum);
  pulse.set_elevation(el);
  pulse.set_azimuth(az);
  if (sweep.scan_mode == Params::SCAN_RHI) {
    pulse.set_fixed_az(sweep.fixed_angle_deg);
  } else {
    pulse.set_fixed_el(sweep.fixed_angle_deg);
  }
  si64 prtNanos = (pp.prtNanos < 0) ? _prevIntervalNanos : pp.prtNanos;
  pulse.set_prt(prtNanos * 1.0e-9);
  pulse.set_prt_next(pp.prtNextNanos * 1.0e-9);
  pulse.set_pulse_width_us(block.pulse_width_us);
  if (_params.xmit_rcv_mode == Params::DP_V_ONLY_FIXED_HV) {
    pulse.set_hv_flag(0);
  } else {
    pulse.set_hv_flag(pp.isH ? 1 : 0);
  }
  pulse.set_phase_cohered(1);
  pulse.set_antenna_transition(ant.isTransition ? 1 : 0);
  pulse.set_start_range_m(_params.start_range_km * 1000.0);
  pulse.set_gate_spacing_m(_params.gate_spacing_km * 1000.0);

  // sweep flags, on the pulses of the sweep itself

  if (!ant.isTransition) {
    if (ant.segNum != _prevPulseSegNum) {
      pulse.set_start_of_sweep();
    }
    if (nextAnt.segNum != ant.segNum || isLastInFileSet) {
      pulse.set_end_of_sweep();
      if (ant.sweepNum == _params.sweeps_n - 1) {
        pulse.set_end_of_volume();
      }
    }
  }

  if (_params.set_block_flags) {
    pulse.set_block_id(block.block_id);
    if (pulseNum == 0) {
      pulse.set_start_of_block();
    }
    if (pulseNum == nPulses - 1) {
      pulse.set_end_of_block();
    }
  }

  pulse.setIqFloats(plan.nGates, 2, plan.iq[pulseNum].data());

  if (!isDropped) {
    if (pulse.writeToFile(_out)) {
      cerr << "ERROR - SimMoments2Ts::_writePulse" << endl;
      cerr << "  Cannot write pulse: " << _pulseSeqNum << endl;
      return -1;
    }
    _nPulsesWritten++;
    _nPulsesInFile++;
  }
  _pulseSeqNum++;
  _prevIntervalNanos = pp.nextNanos - pp.nanos;
  _prevPulseSegNum = ant.segNum;

  return 0;

}

//////////////////////////////////////////////////
// close the current file and open the next

int SimMoments2Ts::_openNextFile()
{

  if (_out != NULL) {
    fclose(_out);
    _out = NULL;
  }

  string path = _params.output_path;
  if (_params.pulses_per_file > 0) {
    char suffix[32];
    snprintf(suffix, sizeof(suffix), "_%03d", _fileNum);
    size_t dot = path.rfind('.');
    size_t slash = path.rfind('/');
    if (dot == string::npos || (slash != string::npos && dot < slash)) {
      path += suffix;
    } else {
      path.insert(dot, suffix);
    }
  }

  if ((_out = fopen(path.c_str(), "w")) == NULL) {
    int errNum = errno;
    cerr << "ERROR - SimMoments2Ts::_openNextFile" << endl;
    cerr << "  Cannot open output file: " << path << endl;
    cerr << "  " << strerror(errNum) << endl;
    return -1;
  }
  _fileNum++;
  _nPulsesInFile = 0;

  // each file starts with the metadata
  _metaSweepNum = -1;

  return 0;

}

//////////////////////////////////////////////////
// write the metadata packets for a sweep,
// with the processing info of the block it starts in

int SimMoments2Ts::_writeMetadata(const BlockPlan &plan, int sweepNum, si64 nanos)
{

  const Params::block_t &block = *plan.block;
  const Params::sweep_t &sweep = _params._sweeps[sweepNum];
  switch (sweep.scan_mode) {
    case Params::SCAN_RHI:
      _info.set_scan_mode(IWRF_SCAN_MODE_RHI);
      break;
    case Params::SCAN_SURVEILLANCE:
      _info.set_scan_mode(IWRF_SCAN_MODE_AZ_SUR_360);
      break;
    default:
      _info.set_scan_mode(IWRF_SCAN_MODE_SECTOR);
  }
  _info.set_scan_volume_num(_params.volume_num);
  _info.set_scan_sweep_num(sweepNum);
  _info.set_scan_rate(sweep.rate_deg_per_sec);
  _info.set_scan_current_fixed_angle(sweep.fixed_angle_deg);
  _info.set_scan_segment_name(sweep.scan_name);
  _info.setScanSegmentActive(true);

  switch (_params.xmit_rcv_mode) {
    case Params::DP_ALT_HV_CO_CROSS:
      _info.set_proc_xmit_rcv_mode(IWRF_ALT_HV_CO_CROSS);
      _info.set_proc_pol_mode(IWRF_POL_MODE_HV_ALT);
      break;
    case Params::DP_V_ONLY_FIXED_HV:
      _info.set_proc_xmit_rcv_mode(IWRF_V_ONLY_FIXED_HV);
      _info.set_proc_pol_mode(IWRF_POL_MODE_V);
      break;
    default:
      _info.set_proc_xmit_rcv_mode(IWRF_SIM_HV_FIXED_HV);
      _info.set_proc_pol_mode(IWRF_POL_MODE_HV_SIM);
  }
  _info.set_proc_prt_usec(plan.prtSecs * 1.0e6);
  if (block.stagger_m == block.stagger_n) {
    _info.set_proc_prf_mode(IWRF_PRF_MODE_FIXED);
    _info.set_proc_prt2_usec(plan.prtSecs * 1.0e6);
  } else {
    if (block.stagger_m == 2 && block.stagger_n == 3) {
      _info.set_proc_prf_mode(IWRF_PRF_MODE_STAGGERED_2_3);
    } else if (block.stagger_m == 3 && block.stagger_n == 4) {
      _info.set_proc_prf_mode(IWRF_PRF_MODE_STAGGERED_3_4);
    } else if (block.stagger_m == 4 && block.stagger_n == 5) {
      _info.set_proc_prf_mode(IWRF_PRF_MODE_STAGGERED_4_5);
    } else {
      _info.set_proc_prf_mode(IWRF_PRF_MODE_NOT_SET);
    }
    _info.set_proc_prt2_usec(plan.prtSecs * 1.0e6 * block.stagger_n / block.stagger_m);
  }
  _info.set_proc_pulse_width_us(block.pulse_width_us);
  _info.set_proc_start_range_m(_params.start_range_km * 1000.0);
  _info.set_proc_gate_spacing_m(_params.gate_spacing_km * 1000.0);
  _info.setTsProcessingActive(true);

  time_t secs;
  int nanoSecs;
  _nanosToTime(nanos, secs, nanoSecs);
  _info.setRadarInfoTime(secs, nanoSecs);
  _info.setScanSegmentTime(secs, nanoSecs);
  _info.setTsProcessingTime(secs, nanoSecs);
  _info.setRadarInfoPktSeqNum(++_pktSeqNum);
  _info.setScanSegmentPktSeqNum(++_pktSeqNum);
  _info.setTsProcessingPktSeqNum(++_pktSeqNum);

  // IwrfTsInfo::writeMetaToFile() stamps its sync packet with the wall clock,
  // so write the packets here to keep the file repeatable

  iwrf_sync_t sync;
  iwrf_sync_init(sync);
  sync.packet.time_secs_utc = secs;
  sync.packet.time_nano_secs = nanoSecs;
  if (fwrite(&sync, sizeof(sync), 1, _out) != 1 ||
      fwrite(&_info.getRadarInfo(), sizeof(iwrf_radar_info_t), 1, _out) != 1 ||
      fwrite(&_info.getScanSegment(), sizeof(iwrf_scan_segment_t), 1, _out) != 1 ||
      fwrite(&_info.getTsProcessing(), sizeof(iwrf_ts_processing_t), 1, _out) != 1) {
    cerr << "ERROR - SimMoments2Ts::_writeMetadata" << endl;
    cerr << "  Cannot write metadata" << endl;
    return -1;
  }

  return 0;

}

//////////////////////////////////////////////////
// lay out the sweeps and the transitions between them in time

int SimMoments2Ts::_loadScanSegments()
{

  si64 nanos = 0;
  double prevEl = 0.0, prevAz = 0.0;

  for (int isweep = 0; isweep < _params.sweeps_n; isweep++) {

    const Params::sweep_t &sweep = _params._sweeps[isweep];
    if (sweep.rate_deg_per_sec <= 0.0) {
      cerr << "ERROR - SimMoments2Ts::_loadScanSegments" << endl;
      cerr << "  rate_deg_per_sec must be positive, sweep: " << isweep << endl;
      return -1;
    }

    ScanSegment seg;
    seg.sweepNum = isweep;
    seg.isTransition = false;
    if (sweep.scan_mode == Params::SCAN_RHI) {
      seg.startEl = sweep.start_angle_deg;
      seg.endEl = sweep.end_angle_deg;
      seg.startAz = seg.endAz = sweep.fixed_angle_deg;
    } else {
      seg.startAz = sweep.start_angle_deg;
      seg.endAz = sweep.end_angle_deg;
      seg.startEl = seg.endEl = sweep.fixed_angle_deg;
    }

    // transition from the end of the previous sweep, azimuth by the shorter way

    if (isweep > 0 && _params.transition_rate_deg_per_sec > 0.0) {
      ScanSegment trans;
      trans.sweepNum = isweep;
      trans.isTransition = true;
      trans.startEl = prevEl;
      trans.startAz = prevAz;
      trans.endEl = seg.startEl;
      double deltaAz = fmod(seg.startAz - prevAz + 540.0, 360.0) - 180.0;
      trans.endAz = prevAz + deltaAz;
      double moveDeg = max(fabs(trans.endEl - trans.startEl), fabs(deltaAz));
      trans.startNanos = nanos;
      nanos += (si64) floor(moveDeg / _params.transition_rate_deg_per_sec * 1.0e9 + 0.5);
      trans.endNanos = nanos;
      if (trans.endNanos > trans.startNanos) {
        _segments.push_back(trans);
      }
    }

    double sweepDeg = max(fabs(seg.endEl - seg.startEl), fabs(seg.endAz - seg.startAz));
    seg.startNanos = nanos;
    nanos += (si64) floor(sweepDeg / sweep.rate_deg_per_sec * 1.0e9 + 0.5);
    seg.endNanos = nanos;
    _segments.push_back(seg);
    prevEl = seg.endEl;
    prevAz = seg.endAz;

  }

  _scanNanos = nanos;
  return 0;

}

//////////////////////////////////////////////////
// antenna at a time since the first pulse

void SimMoments2Ts::_antennaAt(si64 nanos, AntennaState &state) const
{

  int segNum = (int) _segments.size() - 1;
  for (int ii = 0; ii < (int) _segments.size(); ii++) {
    if (nanos < _segments[ii].endNanos) {
      segNum = ii;
      break;
    }
  }
  const ScanSegment &seg = _segments[segNum];
  double fraction = (double) (nanos - seg.startNanos) / (double) (seg.endNanos - seg.startNanos);

  state.segNum = segNum;
  state.sweepNum = seg.sweepNum;
  state.isTransition = seg.isTransition;
  state.el = seg.startEl + fraction * (seg.endEl - seg.startEl);
  state.az = fmod(seg.startAz + fraction * (seg.endAz - seg.startAz), 360.0);
  if (state.az < 0) {
    state.az += 360.0;
  }

}

//////////////////////////////////////////////////
// is this pulse left out of the file?

bool SimMoments2Ts::_isDropped(si64 pulseSeqNum) const
{
  for (int ii = 0; ii < _params.dropped_pulses_n; ii++) {
    const Params::pulse_range_t &range = _params._dropped_pulses[ii];
    if (range.first_pulse >= 0 && pulseSeqNum >= range.first_pulse &&
        pulseSeqNum < range.first_pulse + range.n_pulses) {
      return true;
    }
  }
  return false;
}

//////////////////////////////////////////////////
// time since the first pulse to absolute time

void SimMoments2Ts::_nanosToTime(si64 nanos, time_t &secs, int &nanoSecs) const
{
  secs = _startSecs + (time_t) (nanos / 1000000000LL);
  nanoSecs = (int) (nanos % 1000000000LL);
}

//////////////////////////////////////////////////
// moments of the scene at each gate of a ray

void SimMoments2Ts::_loadSceneMoments(double el, double az, int nGates,
                                      vector<GateMoments> &gates) const
{

  gates.resize(nGates);
  double phidp = 0.0;

  for (int igate = 0; igate < nGates; igate++) {

    double rangeKm = _params.start_range_km + igate * _params.gate_spacing_km;
    GateMoments &mom = gates[igate];
    mom.hasEcho = false;
    mom.kdp = 0.0;

    for (int ii = 0; ii < _params.regions_n; ii++) {
      const Params::region_t &region = _params._regions[ii];
      if (rangeKm < region.range_min_km || rangeKm > region.range_max_km ||
          el < region.el_min_deg || el > region.el_max_deg) {
        continue;
      }
      // azimuth limits go clockwise from min to max
      double azSpan = region.az_max_deg - region.az_min_deg;
      if (azSpan < 360.0) {
        double azFromMin = fmod(az - region.az_min_deg + 720.0, 360.0);
        if (azFromMin > fmod(azSpan + 720.0, 360.0)) {
          continue;
        }
      }
      mom.hasEcho = true;
      mom.dbz = region.dbz;
      mom.vel = region.vel_mps;
      mom.width = region.width_mps;
      mom.zdr = region.zdr_db;
      mom.rhohv = region.rhohv;
      mom.kdp = region.kdp_deg_per_km;
      mom.ldr = region.ldr_db;
    }

    // two-way phase to the center of the gate

    phidp += mom.kdp * _params.gate_spacing_km;
    mom.phidp = phidp;
    phidp += mom.kdp * _params.gate_spacing_km;

  }

}

//////////////////////////////////////////////////
// simulate the echo at one gate, without noise,
// nSamples spaced sampleSecs apart

void SimMoments2Ts::_simulateGate(const GateMoments &mom, const Cal &cal, double rangeKm,
                                  int nSamples, double sampleSecs, GateSignal &signal)
{

  const IwrfCalib &calib = cal.calib;
  bool isVOnly = (_params.xmit_rcv_mode == Params::DP_V_ONLY_FIXED_HV);

  // powers that Ts2Moments turns back into the dbz, zdr and ldr of the scene

  double rangeCorr = 20.0 * log10(rangeKm);
  double powerDbH = 10.0 * log10(cal.noisePowerHc) +
    mom.dbz - calib.getBaseDbz1kmHc() - rangeCorr;
  double powerDbV = powerDbH - (mom.zdr - calib.getZdrCorrectionDb());
  if (isVOnly) {
    powerDbV = 10.0 * log10(cal.noisePowerVc) +
      mom.dbz - calib.getBaseDbz1kmVc() - rangeCorr;
    powerDbH = powerDbV;
  }

  double phidpDeg = mom.phidp + calib.getSystemPhidpDeg();
  if (_params.change_phidp_sign) {
    phidpDeg *= -1.0;
  }
  // the simulator's velocity sign is opposite to that of RadarMoments
  double vel = _params.change_velocity_sign ? mom.vel : -mom.vel;

  vector<RadarComplex_t> &h = signal.h;
  vector<RadarComplex_t> &v = signal.v;
  _sim.simulate(h, v, mom.width, nSamples, complex<double>(mom.rhohv, 0.0), 1.0,
                _wavelengthM, sampleSecs);
  RadarTimeSeriesSim::phaseShiftV(v, phidpDeg * M_PI / 180.0);
  RadarTimeSeriesSim::scaleDb(h, v, powerDbH);
  RadarTimeSeriesSim::scaleVelocity(h, v, sampleSecs, _wavelengthM, vel);

  double vScale = pow(10.0, (powerDbV - powerDbH) / 20.0);
  for (size_t ii = 0; ii < v.size(); ii++) {
    v[ii].re *= vScale;
    v[ii].im *= vScale;
  }

  if (_params.xmit_rcv_mode == Params::DP_SIM_HV_FIXED_HV) {
    return;
  }

  // cross-polar: LDRH is V received over H co-polar, LDRV is H received over V co-polar

  vector<RadarComplex_t> unused;
  _sim.simulate(signal.cross, unused, mom.width, nSamples, complex<double>(0.0, 0.0), 1.0,
                _wavelengthM, sampleSecs);
  RadarTimeSeriesSim::scaleDb(signal.cross, unused, 0.0);
  RadarTimeSeriesSim::scaleVelocity(signal.cross, unused, sampleSecs, _wavelengthM, vel);
  signal.crossAmpH = pow(10.0, (powerDbH + mom.ldr - calib.getLdrCorrectionDbH()) / 20.0);
  signal.crossAmpV = pow(10.0, (powerDbV + mom.ldr - calib.getLdrCorrectionDbV()) / 20.0);

}

//////////////////////////////////////////////////
// add the scene of a block to the truth volume

void SimMoments2Ts::_addTruthRay(const BlockPlan &plan)
{

  const Params::block_t &block = *plan.block;
  const AntennaState &ant = plan.midAnt;
  const vector<GateMoments> &gates = plan.gates;
  const Params::sweep_t &sweep = _params._sweeps[ant.sweepNum];
  time_t secs;
  int nanoSecs;
  _nanosToTime(plan.midNanos, secs, nanoSecs);

  RadxRay *ray = new RadxRay;
  ray->setTime(secs, nanoSecs);
  ray->setVolumeNumber(_params.volume_num);
  ray->setSweepNumber(ant.sweepNum);
  ray->setElevationDeg(ant.el);
  ray->setAzimuthDeg(ant.az);
  ray->setFixedAngleDeg(sweep.fixed_angle_deg);
  ray->setAntennaTransition(ant.isTransition);
  switch (sweep.scan_mode) {
    case Params::SCAN_RHI:
      ray->setSweepMode(Radx::SWEEP_MODE_RHI);
      break;
    case Params::SCAN_SURVEILLANCE:
      ray->setSweepMode(Radx::SWEEP_MODE_AZIMUTH_SURVEILLANCE);
      break;
    default:
      ray->setSweepMode(Radx::SWEEP_MODE_SECTOR);
  }
  ray->setScanName(sweep.scan_name);
  ray->setNSamples(block.n_pulses);
  ray->setPrtSec(plan.prtSecs);
  ray->setPulseWidthUsec(block.pulse_width_us);
  ray->setNyquistMps(_wavelengthM / (4.0 * plan.prtSecs));
  ray->setRangeGeom(_params.start_range_km, _params.gate_spacing_km);

  size_t nGates = gates.size();
  const Radx::fl32 missing = Radx::missingFl32;
  vector<Radx::fl32> dbz(nGates, missing), vel(nGates, missing), width(nGates, missing);
  vector<Radx::fl32> zdr(nGates, missing), rhohv(nGates, missing);
  vector<Radx::fl32> phidp(nGates, missing), kdp(nGates, missing), ldr(nGates, missing);
  for (size_t igate = 0; igate < nGates; igate++) {
    const GateMoments &mom = gates[igate];
    if (!mom.hasEcho) {
      continue;
    }
    dbz[igate] = mom.dbz;
    vel[igate] = mom.vel;
    width[igate] = mom.width;
    zdr[igate] = mom.zdr;
    rhohv[igate] = mom.rhohv;
    kdp[igate] = mom.kdp;
    ldr[igate] = mom.ldr;
    double wrapped = fmod(mom.phidp + 180.0, 360.0);
    if (wrapped < 0) {
      wrapped += 360.0;
    }
    phidp[igate] = wrapped - 180.0;
  }
  ray->addField("DBZ", "dBZ", nGates, missing, dbz.data(), true);
  ray->addField("VEL", "m/s", nGates, missing, vel.data(), true);
  ray->addField("WIDTH", "m/s", nGates, missing, width.data(), true);
  if (_params.xmit_rcv_mode != Params::DP_V_ONLY_FIXED_HV) {
    ray->addField("ZDR", "dB", nGates, missing, zdr.data(), true);
    ray->addField("RHOHV", "", nGates, missing, rhohv.data(), true);
    ray->addField("PHIDP", "deg", nGates, missing, phidp.data(), true);
    ray->addField("KDP", "deg/km", nGates, missing, kdp.data(), true);
  }
  if (_params.xmit_rcv_mode != Params::DP_SIM_HV_FIXED_HV) {
    ray->addField("LDR", "dB", nGates, missing, ldr.data(), true);
  }

  _truthVol.addRay(ray);

}

//////////////////////////////////////////////////
// write the truth volume

int SimMoments2Ts::_writeTruth()
{

  _truthVol.setInstrumentName(_params.radar_name);
  _truthVol.setSiteName(_params.radar_name);
  _truthVol.setScanName(_params._sweeps[0].scan_name);
  _truthVol.setVolumeNumber(_params.volume_num);
  _truthVol.setLatitudeDeg(_params.radar_latitude_deg);
  _truthVol.setLongitudeDeg(_params.radar_longitude_deg);
  _truthVol.setAltitudeKm(_params.radar_altitude_m / 1000.0);
  _truthVol.setWavelengthCm(_params.wavelength_cm);
  _truthVol.loadSweepInfoFromRays();
  _truthVol.loadVolumeInfoFromRays();

  RadxFile file;
  file.setFileFormat(RadxFile::FILE_FORMAT_CFRADIAL);
  if (file.writeToDir(_truthVol, _params.truth_dir, true, false)) {
    cerr << "ERROR - SimMoments2Ts::_writeTruth" << endl;
    cerr << file.getErrStr() << endl;
    return -1;
  }
  if (_params.debug) {
    cerr << "Wrote truth file: " << file.getPathInUse() << endl;
  }

  return 0;

}
