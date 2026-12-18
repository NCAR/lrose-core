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
// Model data for TitanDP: the temperature profile used for the
// freezing level and hail metrics, and the layer-mean model wind used
// for the early motion of young storms.
//
// EOL, NCAR, Boulder CO
//
// Dec 2026
//
// Mike Dixon
//
//////////////////////////////////////////////////////////////////////////
//
// The model fields come from one of two places:
//
//   use_model_data_from_input_volume TRUE:  the input Cartesian volume
//   use_model_data_from_input_volume FALSE: model_data_url
//
// For the scan being processed (real time or archive), the input
// volume is in memory, and StormIdent lends it with setInputVolume().
// Scans that are tracked again (restart, retrack) have no volume in
// memory, so the winds are read from input_url for the scan time.
// The temperature is only needed at identification, when the volume
// is always in memory.
//
// The model data must have heights in km MSL (VERT_TYPE_Z).
//
// Temperature: with use_model_temperature off, or if the model
// temperature is not available, the profile is the ICAO standard
// atmosphere, which is what Titan v5 uses by default.
//
//////////////////////////////////////////////////////////////////////////

#ifndef ModelProfile_HH
#define ModelProfile_HH

#include "Worker.hh"
#include <Mdv/DsMdvx.hh>
#include <Mdv/MdvxProj.hh>
#include <Mdv/MdvxField.hh>
#include <radar/TempProfile.hh>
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

  ////////////////////////////////////////////////////////////////
  // Temperature

  // Load the temperature for a new scan, at identification, and set
  // the scan profile: the mean model temperature per level over the
  // model grid points inside the radar grid (radarProj). Falls back to
  // the standard atmosphere. Always succeeds.

  void loadTemp(time_t scanTime, const MdvxProj &radarProj);

  // The scan profile, from loadTemp().

  const TempProfile &getScanTempProfile() const { return _scanProfile; }

  // The temperature profile in the model column closest to (lat, lon).
  // Falls back to the scan profile if the column is outside the grid,
  // or does not give the freezing level and the -20 C height.
  // The reference is valid until the next call.

  const TempProfile &getTempProfile(double lat, double lon);

  // The ICAO standard atmosphere

  static void loadStandardAtmosphere(TempProfile &profile);

  ////////////////////////////////////////////////////////////////
  // Winds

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

  // data read from a URL, and the file it came from, so a model file
  // is only read again when the closest file changes

  DsMdvx _readMdvx;
  string _readUrl;
  time_t _readTime;
  bool _readOk;

  // winds in use, in _inputMdvx or _readMdvx

  const MdvxField *_uField;
  const MdvxField *_vField;
  bool _windsFromInput;
  MdvxProj _windProj;
  vector<int> _windLayerIndexes;

  // temperature in use, in _inputMdvx or _readMdvx

  const MdvxField *_tempField;
  bool _tempFromInput;
  bool _tempIsKelvin;
  MdvxProj _tempProj;
  TempProfile _scanProfile;
  TempProfile _columnProfile;

  // data access

  bool _wantWinds() const;
  bool _wantTemp() const;
  const DsMdvx *_getInputData(time_t scanTime) const;
  const DsMdvx *_readModelData(time_t scanTime);
  const DsMdvx *_readInputWinds(time_t scanTime);
  void _matchInputVlevels(MdvxField *uField, MdvxField *vField);
  void _dropReadFields();
  int _checkField(const DsMdvx &mdvx, const MdvxField *field,
                  const string &name);

  // winds

  void _clearWinds();
  int _setWinds(const DsMdvx &mdvx, bool fromInput);

  // temperature

  void _clearTemp();
  int _setTemp(const DsMdvx &mdvx, bool fromInput);
  bool _profileUsable(const TempProfile &profile) const;
  int _loadColumnProfile(int ix, int iy, TempProfile &profile) const;
  int _computeScanProfile(const MdvxProj &radarProj);

};

#endif
