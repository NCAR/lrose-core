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
/////////////////////////////////////////////////////////////
// SimMoments2Ts.hh
//
// Writes an IWRF time series file for a described scene and scan.
//
/////////////////////////////////////////////////////////////

#ifndef SimMoments2Ts_HH
#define SimMoments2Ts_HH

#include <string>
#include <vector>
#include <map>
#include <cstdio>
#include "Args.hh"
#include "Params.hh"
#include <radar/IwrfCalib.hh>
#include <radar/IwrfTsInfo.hh>
#include <radar/RadarTimeSeriesSim.hh>
#include <Radx/RadxVol.hh>
using namespace std;

class SimMoments2Ts {
  
public:

  SimMoments2Ts(int argc, char **argv);
  ~SimMoments2Ts();

  // returns 0 on success, -1 on failure

  int Run();

  bool isOK;

private:

  // moments of the scene at one gate

  struct GateMoments {
    bool hasEcho;
    double dbz, vel, width, zdr, rhohv, kdp, ldr;
    double phidp; // deg, without the system PHIDP
  };

  // simulated echo at one gate, without noise

  struct GateSignal {
    vector<RadarComplex_t> h, v; // co-polar
    vector<RadarComplex_t> cross; // mean power 1, not in simultaneous mode
    double crossAmpH, crossAmpV; // for the pulses with H and V transmitted
  };

  // a calibration, with its noise powers in the units of I*I + Q*Q

  struct Cal {
    IwrfCalib calib;
    double noisePowerHc, noisePowerVc, noisePowerHx, noisePowerVx;
  };

  // a sweep, or the antenna movement to the next sweep

  struct ScanSegment {
    int sweepNum;
    bool isTransition;
    si64 startNanos, endNanos; // since the first pulse
    double startEl, startAz, endEl, endAz; // azimuth not wrapped
  };

  // where the antenna is at the time of a pulse

  struct AntennaState {
    int segNum;
    int sweepNum;
    bool isTransition;
    double el, az;
  };

  // one pulse of a block

  struct PulsePlan {
    si64 nanos;         // since the first pulse of the file
    si64 nextNanos;     // time of the next pulse in the file
    si64 prtNanos;      // PRT for the header, -1: interval from the previous pulse in the file
    si64 prtNextNanos;
    int sampleNum;      // which simulated sample it takes
    bool isH;           // H transmitted, in alternating mode
  };

  // one block of pulses, simulated together

  struct BlockPlan {
    const Params::block_t *block;
    const Cal *cal;
    int nGates;
    int nSamples;       // simulated samples
    double sampleSecs;  // spacing of the simulated samples
    double prtSecs;     // first PRT of the block's own pulses
    vector<PulsePlan> pulses;
    si64 midNanos;
    AntennaState midAnt; // at the middle pulse, with the block's offsets
    vector<GateMoments> gates;
    vector<vector<fl32> > iq; // per pulse: channel 0 gates, then channel 1 gates
  };

  string _progName;
  char *_paramsPath;
  Args _args;
  Params _params;

  map<string, Cal> _cals;
  RadarTimeSeriesSim _sim;
  IwrfTsInfo _info;
  FILE *_out;
  int _fileNum;
  si64 _nPulsesInFile;
  RadxVol _truthVol;

  time_t _startSecs;
  si64 _pulseSeqNum;
  si64 _nPulsesWritten;
  si64 _pktSeqNum;
  double _wavelengthM;

  vector<ScanSegment> _segments;
  si64 _scanNanos;
  int _metaSweepNum;
  si64 _prevIntervalNanos;
  int _prevPulseSegNum;

  int _loadScanSegments();
  void _antennaAt(si64 nanos, AntennaState &state) const;
  const Cal *_getCal(const string &path);

  int _planGroup(si64 firstBlockNum, si64 groupNanos,
                 vector<BlockPlan> &plans, si64 &groupDurationNanos);
  void _simulateBlock(BlockPlan &plan);
  int _writePulse(const BlockPlan &plan, int pulseNum, bool isLastInFileSet);
  int _openNextFile();
  int _writeMetadata(const BlockPlan &plan, int sweepNum, si64 nanos);
  bool _isDropped(si64 pulseSeqNum) const;
  void _nanosToTime(si64 nanos, time_t &secs, int &nanoSecs) const;

  void _loadSceneMoments(double el, double az, int nGates,
                         vector<GateMoments> &gates) const;
  void _simulateGate(const GateMoments &mom, const Cal &cal, double rangeKm,
                     int nSamples, double sampleSecs, GateSignal &signal);

  void _addTruthRay(const BlockPlan &plan);
  int _writeTruth();

};

#endif
