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
// Identify.hh
//
// Identify class
//
// Mike Dixon, RAP, NCAR, P.O.Box 3000, Boulder, CO, 80307-3000, USA
//
// November 1998
//
///////////////////////////////////////////////////////////////

#ifndef Identify_HH
#define Identify_HH

#include "Worker.hh"
#include "InputMdv.hh"
#include "ModelProfile.hh"
#include "NcStormsOutput.hh"
#include <euclid/ClumpingMgr.hh>
#include <titan/TitanStormFile.hh>
using namespace std;

class Verify;
class Props;
class ClumpProps;

////////////////////////////////
// Identify

class Identify : public Worker {
  
public:

  // constructor
  
  Identify(const string &prog_name, const Params &params,
           const InputMdv &input_mdv, TitanStormFile &storm_file,
           ModelProfile &model_profile);

  // destructor
  
  virtual ~Identify();

  // perform identification

  int run(int scan_num);

protected:
  
private:

  const InputMdv &_inputMdv;
  TitanStormFile &_sfile;
  ModelProfile &_modelProfile;
  ClumpingMgr _clumping;
  PjgGridGeom _gridGeom;

  int _nClumps;
  int _nStorms;

  Props *_props;
  Verify *_verify;

  // NetCDF storms output, written alongside the v5 storm file (M6)

  NcStormsOutput _ncStorms;
  
  int _processClumps(int scan_num,
                     vector<ClumpProps> &clumpVec);
  int _processThisClump(const ClumpProps &cprops);
  int _writeDualThreshMdv();

};

#endif



