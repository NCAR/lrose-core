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
// StormIdent.hh
//
// StormIdent object
//
// Mike Dixon, RAP, NCAR, P.O.Box 3000, Boulder, CO, 80307-3000, USA
//
// Sept 1998
//
///////////////////////////////////////////////////////////////

#ifndef StormIdent_H
#define StormIdent_H

#include <titan/dp/CommitInfo.hh>
#include <titan/dp/Dataset.hh>
#include <titan/dp/StormsFile.hh>
#include "Worker.hh"
#include "InputMdv.hh"
#include "ModelProfile.hh"
#include "StormTrack.hh"
#include "Identify.hh"
using namespace std;
class DsMdvxTimes;

////////////////////////
// This class

class StormIdent : public Worker {
  
public:

  // constructor

  StormIdent (const string &prog_name,
	      const Params &params);

  // destructor
  
  ~StormIdent();

  // run 

  int runRealtime();

  int runArchive(time_t overlap_start_time,
		 time_t start_time,
		 time_t end_time);


  // data members
  
  bool OK;
  static const int maxEigDim;
  static const float missingVal;

protected:
  
private:

  InputMdv _inputMdv;

  // model temperature and winds; declared before _identify, which
  // holds a reference to it. Lives for the whole run, so model files
  // are not reread every scan.
  ModelProfile _modelProfile;

  // The day's storms, and the storms file they are written to; both
  // declared before _identify, which holds references to them.
  // _fileTime names the day's files: as in v5, the restart day, so
  // the files start with the overlap scans from the day before.
  titan_dp::Dataset _dataset;
  titan_dp::StormsFileWriter _stormsWriter;
  string _stormsPath;
  time_t _fileTime;
  titan_dp::CommitInfo _readCommit;  // storms file state when read

  Identify _identify;

  bool _fatalError;

  void _loadStormParams(titan_dp::StormParams &sparams);
  titan_dp::DpParams _loadDpParams() const;
  int _processScan(int scan_num, time_t scan_time,
		   StormTrack &tracking);

  int _writeLdataInfo();

  // the storms (NetCDF) file

  void _setFileTime(time_t file_time);
  int _prepareNew(const titan_dp::StormParams &sparams);
  int _openAndCheck(const titan_dp::StormParams &expected);
  int _findCurrentScan(const DsMdvxTimes &time_list,
                       int &current_scan, time_t &current_time);
  const titan_dp::CommitInfo &_stormsCommit() const;
 
};

#endif

