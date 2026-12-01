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
// RadxConvert.hh
//
// RadxConvert object
//
// Mike Dixon, RAP, NCAR, P.O.Box 3000, Boulder, CO, 80307-3000, USA
//
// Jan 2010
//
///////////////////////////////////////////////////////////////

#ifndef RadxConvert_HH
#define RadxConvert_HH

#include "Args.hh"
#include "Params.hh"
#include <string>
#include <set>
#include <Radx/Radx.hh>
#include <Radx/Fm301RadxFileParams.hh>
class RadxVol;
class RadxFile;
class RadxRay;
class RadxField;
class VarTransform;
using namespace std;

class RadxConvert {
  
public:

  // constructor
  
  RadxConvert (int argc, char **argv);

  // destructor
  
  ~RadxConvert();

  // run 

  int Run();

  // data members

  int OK;

protected:
private:

  string _progName;
  char *_paramsPath;
  Args _args;
  Params _params;
  Fm301RadxFileParams _fm301Params;
  set<string> _readPaths;

  vector<VarTransform *> _varTrans;

  int _volNum;
  int _nWarnCensorPrint;

  void _printParamsFm301();
  int _runFilelist();
  int _runArchive();
  int _runRealtimeWithLdata();
  int _runRealtimeNoLdata();
  int _readFile(const string &filePath,
                RadxVol &vol);
  int _readGeorefCorrections(RadxVol &vol);
  void _finalizeVol(RadxVol &vol);
  void _regroupSweepsByRayElevation(RadxVol &vol);
  void _setupRead(RadxFile &file);
  void _applyLinearTransform(RadxVol &vol);
  void _applyVariableTransform(RadxVol &vol);
  void _convertFields(RadxVol &vol);
  void _convertAllFields(RadxVol &vol);
  void _setupWrite(RadxFile &file);
  void _setGlobalAttr(RadxVol &vol);
  int _writeVol(RadxVol &vol);
  void _censorFields(RadxVol &vol);
  void _censorRay(RadxRay *ray);
  bool _checkFieldForCensoring(const RadxField *field);
  int _addSnrField(RadxVol &vol);
  int _addSnrField(RadxRay *ray);
  void _computeSnrFromDbz(size_t nGates,
                          const Radx::fl32 *dbz,
                          Radx::fl32 *snr,
                          Radx::fl32 missingVal,
                          double startRangeKm,
                          double gateSpacingKm);


};

#endif
