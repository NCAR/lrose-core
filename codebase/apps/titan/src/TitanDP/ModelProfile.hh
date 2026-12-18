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
//////////////////////////////////////////////////////////////////////////
// ModelProfile.hh
//
// Model data for TitanDP: the layer-mean model wind at a storm, used
// to set the early motion of young storms.
//
// EOL, NCAR, Boulder CO
//
// Dec 2026
//
// Mike Dixon
//
//////////////////////////////////////////////////////////////////////////
//
// The U/V wind fields come from one of two places:
//
//   use_model_winds_from_input_volume TRUE:  the input Cartesian volume
//   use_model_winds_from_input_volume FALSE: model_winds_url
//
// For a scan being processed in real time or archive mode, the input
// volume is already in memory, and StormIdent hands it over with
// setInputVolume(). Scans that are tracked again (on restart, or in
// retrack mode) have no volume in memory, so U/V are read from
// input_url for the scan time. Either way, a scan is tracked with the
// same winds.
//
// The model data is expected to have heights in km MSL
// (VERT_TYPE_Z). The model temperature will be added here when the
// Sounding class is removed.
//
//////////////////////////////////////////////////////////////////////////

#ifndef ModelProfile_HH
#define ModelProfile_HH

#include "Worker.hh"
#include <Mdv/DsMdvx.hh>
#include <Mdv/MdvxProj.hh>
#include <Mdv/MdvxField.hh>
#include <string>
#include <vector>
using namespace std;

class ModelProfile : public Worker {

public:

  ModelProfile(const string &prog_name, const Params &params);
  virtual ~ModelProfile();

  // Set the input volume for the scan being processed, or nullptr
  // when that scan is done. The volume is not copied: the caller must
  // keep it alive, and unset it before clearing or rereading it.

  void setInputVolume(const DsMdvx *inputMdvx);

  // Load the U/V winds for a scan time.
  // Returns 0 on success, -1 if the winds are not available.

  int loadWinds(time_t scanTime);

  // Mean U and V (m/s) over the layer from model_winds_min_altitude_km
  // to model_winds_max_altitude_km, at the grid point closest to
  // (lat, lon). Requires a successful loadWinds().
  // Returns 0 on success, -1 if the point is outside the grid or the
  // winds in the layer are all missing.

  int getLayerMeanWind(double lat, double lon,
                       double &uu, double &vv) const;

private:

  // in-memory input volume, not owned

  const DsMdvx *_inputMdvx;

  // winds read from a URL, and the file they came from, so a model
  // file is only read again when the closest file changes

  DsMdvx _readMdvx;
  string _readUrl;
  time_t _readTime;
  bool _readOk;

  // the fields in use, in _inputMdvx or _readMdvx

  const MdvxField *_uField;
  const MdvxField *_vField;
  bool _fieldsFromInput;
  MdvxProj _proj;
  vector<int> _layerIndexes;

  void _clearFields();
  int _readInputWinds(time_t scanTime);
  int _readModelWinds(time_t scanTime);
  void _matchInputVlevels(MdvxField *uField, MdvxField *vField);
  int _setFields(const DsMdvx &mdvx, bool fromInput);

};

#endif
