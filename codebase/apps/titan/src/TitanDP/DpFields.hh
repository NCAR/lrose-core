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
// DpFields.hh
//
// The input fields of the enhanced storm properties, by role
// (storm properties plan §3.1).
//
// EOL, NCAR, Boulder CO
//
// Dec 2026
//
// Mike Dixon
//
// DpFields handles the ancillary input fields: every field but the
// reflectivity. From the params it works out which roles are needed:
// the velocity, used for the v5 vorticity, and the source of the DP
// precip flux whenever they are listed, and the other roles when an
// enabled property group uses them. Per scan, InputMdv first asks for
// the needed fields that the last header check found (all of them,
// before the first check, and again once an hour of data time, so a
// field that appears later is picked up); only if that read fails
// does it ask DpFields, from a header read, which of them the volume
// holds, and read again with those. After the read and the vertical remap it hands DpFields
// the volume, so it can check each field's grid against the
// reflectivity and record where its data is.
//
// Lifetime: the data pointers point into the fields of InputMdv's
// DsMdvx, so they are valid only until that object is read again or
// cleared. InputMdv calls clearScan() before every read.
//
// A needed role whose field is missing, or on another grid, is absent
// for the scan: its data pointer is null and the properties that use
// it stay missing. Each such field is warned about once per run, not
// per scan. A missing field whose table entry is 'required' fails the
// read instead.
//
// The convectivity, model temperature and model winds are roles too,
// but their names come from their own params, which InputMdv and
// ModelProfile also use; DpFields only adds them to the read if
// nothing else does.
//
/////////////////////////////////////////////////////////////

#ifndef DpFields_HH
#define DpFields_HH

#include <Mdv/DsMdvx.hh>
#include <set>
#include <string>
#include <vector>
#include "Params.hh"

namespace titan_dp {
class DpParams;
}

class DpFields {

public:

  enum Role {
    kZdr = 0,
    kKdp,
    kRhohv,
    kPid,
    kPrecipRate3D,
    kQpe2D,
    kEchoType3D,
    kVelocity,
    kAzShear,
    kTerrainHt,
    kCoverage,
    kBeamHt,
    kExtinction,
    // roles named by their own params
    kConvectivity,
    kModelTemp,
    kModelU,
    kModelV,
    kNRoles
  };

  // A field's data for the scan. A value is valid unless it equals
  // the field's missing or bad value. For a 3-D field the data is
  // indexed as the reflectivity volume; for a 2-D field by the
  // position in the plane.

  // value * scale + offset is in the role's canonical units: km for
  // the heights (FIELD_TERRAIN_HT, FIELD_BEAM_HT, which may be in m or
  // km), mm/hr for the precip rates, C for the model temperature
  // (which may be in K: offset -273.15). For the other roles scale is
  // 1 and offset 0, and the values are used as they are.

  struct Data {
    const fl32 *vol = nullptr;
    fl32 missing = 0;
    fl32 bad = 0;
    double scale = 1.0;
    double offset = 0.0;
    bool is2D = false;
    bool valid(fl32 val) const { return val != missing && val != bad; }
  };

  DpFields(const std::string &progName, const Params &params);

  // true if any role is needed
  bool anyNeeded() const { return _anyNeeded; }

  // true if this role is needed: listed, and used
  bool needed(Role role) const { return _needed[role]; }

  // field name of a role, empty if the role is not configured
  const std::string &fieldName(Role role) const { return _names[role]; }

  static const char *roleLabel(Role role);
  static bool is2DRole(Role role);

  // Per scan, before the first read: choose the fields the first read
  // asks for, from the last header check (see above).
  void choosePresent(time_t dataTime);

  // Per scan, if that read failed. From the headers of the volume to
  // be read (mdvx after readAllHeaders()), find which needed fields it
  // holds, and remember it for the next scans. Returns -1 if a
  // required field is missing.
  int findPresent(const DsMdvx &headers, time_t dataTime);

  // Add the needed fields that are present to the read, except the
  // names in alreadyRead (requested by InputMdv for its own use).
  void addReadFields(DsMdvx &mdvx,
                     const std::set<std::string> &alreadyRead) const;

  // After the read and the vertical remap: check each needed field's
  // grid against the reflectivity field, and set its data. Missing or
  // mismatched fields are left absent.
  void setFields(const DsMdvx &mdvx, const MdvxField &dbzField);

  // a role's data for the scan; data(role).vol is null if absent
  const Data &data(Role role) const { return _data[role]; }

  // forget the scan's data, before the volume is read again
  void clearScan();

  // Store the settings that define the enhanced properties in the
  // storms file's DP settings: the property groups enabled, the DP
  // precip flux source and the fields they read. Left empty if no
  // enhanced property is computed, so files written without them are
  // as before. The velocity is not stored here: the storm params
  // record it (vel_available).
  void loadSettings(titan_dp::DpParams &dpParams) const;

  // the role dp_precip_flux_source selects
  Role dpPrecipFluxRole() const;

  // The histograms of dp_histograms (compute_histograms), checked once
  // from the params: an entry with a bad width or bin count, or a
  // field already listed, is left out with a warning. prefix names the
  // columns (<prefix>_hist_vol); units are the field's canonical units.
  struct Hist {
    Role role;
    std::string prefix;
    std::string units;
    double start;
    double width;
    int nBins;
  };
  const std::vector<Hist> &histograms() const { return _hists; }

  // The field statistics of dp_storm_stats (compute_storm_stats),
  // checked once from the params. Each entry is one field and region,
  // with its statistics and their column names
  // (<prefix>_<stat>[<regionSuffix>]); an unknown statistic, or a
  // column an earlier entry already gives, is left out with a warning,
  // and an entry left with no statistic is dropped.
  enum Stat { kMean = 0, kSd, kMin, kMax, kP10, kP50, kP90 };
  struct StatEntry {
    Role role;
    std::string prefix;
    std::string units;
    Params::stats_region_t region;
    std::vector<Stat> stats;
    std::vector<std::string> columns;   // one per stat
  };
  const std::vector<StatEntry> &stormStats() const { return _stats; }

  // The ECCO echo types of echo_types, checked once from the params: a
  // code outside 1 to 255, or listed again, is left out with a
  // warning. The order is that of the echo_type_vol_frac and
  // echo_type_area_frac columns and of the table in dp_params. Used by
  // compute_echo_type_props and the CONVECTIVE and STRATIFORM regions
  // of dp_storm_stats.
  struct EchoType {
    int code;
    std::string label;
    bool convective;
    bool stratiform;
  };
  const std::vector<EchoType> &echoTypes() const { return _echoTypes; }
  // true if the echo types are used: the group, or a statistic over an
  // echo type region
  bool echoTypesUsed() const { return _echoTypesUsed; }

private:

  std::string _progName;
  const Params &_params;

  bool _anyNeeded;
  bool _needed[kNRoles];
  bool _required[kNRoles];
  std::string _names[kNRoles];

  bool _present[kNRoles];
  Data _data[kNRoles];

  // what the last header check found, and the data time it was made
  // for; a check older than kRecheckSecs is not trusted
  static const int kRecheckSecs = 3600;
  bool _checked = false;
  time_t _checkTime = 0;
  bool _foundPresent[kNRoles];

  // fields already warned about, so each is reported once per run
  std::set<std::string> _warned;

  std::vector<Hist> _hists;
  std::vector<StatEntry> _stats;
  std::vector<EchoType> _echoTypes;
  bool _echoTypesUsed = false;

  void _setNeeded();
  void _setHistograms();
  void _setStormStats();
  void _setEchoTypes();
  void _warnOnce(Role role, const std::string &why);

  // store the PID weather classes and their groups in dp_params
  void _loadPidClasses(titan_dp::DpParams &dpParams) const;

  // the scale and offset to the role's canonical units, from the
  // field's units; false if the units are not acceptable for the role
  static bool _unitsScale(Role role, const std::string &units,
                          double &scale, double &offset);

};

#endif
