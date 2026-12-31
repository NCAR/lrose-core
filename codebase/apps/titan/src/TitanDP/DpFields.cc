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
// DpFields.cc
//
// The input fields of the enhanced storm properties, by role
// (storm properties plan §3.1). See DpFields.hh.
//
// EOL, NCAR, Boulder CO
//
// Dec 2026
//
// Mike Dixon
//
/////////////////////////////////////////////////////////////

#include "DpFields.hh"
#include "DpAccumulator.hh"
#include <Mdv/MdvxField.hh>
#include <titan/dp/DpParams.hh>
#include <cctype>
#include <cmath>
#include <iostream>
using namespace std;

DpFields::DpFields(const string &progName, const Params &params) :
        _progName(progName),
        _params(params)
{
  for (int ii = 0; ii < kNRoles; ii++) {
    _needed[ii] = false;
    _required[ii] = false;
    _present[ii] = false;
    _foundPresent[ii] = false;
  }
  _setHistograms();
  _setStormStats();
  _setEchoTypes();
  _setNeeded();
}

/////////////////////////////////////////////////////////////
// The echo types of echo_types, once from the params, when something
// uses them (after _setStormStats, for its regions).

void DpFields::_setEchoTypes()
{

  _echoTypesUsed = _params.compute_echo_type_props;
  for (const StatEntry &entry : _stats) {
    if (entry.region == Params::REGION_CONVECTIVE ||
        entry.region == Params::REGION_STRATIFORM) {
      _echoTypesUsed = true;
    }
  }
  if (!_echoTypesUsed) {
    return;
  }

  set<int> used;
  for (int ii = 0; ii < _params.echo_types_n; ii++) {
    const Params::echo_type_t &pe = _params._echo_types[ii];
    if (pe.code < 1 || pe.code > 255) {
      cerr << "WARNING - " << _progName << ": DpFields" << endl;
      cerr << "  echo_types: code " << pe.code
           << " is outside 1 to 255, left out" << endl;
      continue;
    }
    if (!used.insert(pe.code).second) {
      cerr << "WARNING - " << _progName << ": DpFields" << endl;
      cerr << "  echo_types: code " << pe.code
           << " is listed more than once; using the first" << endl;
      continue;
    }
    EchoType et;
    et.code = pe.code;
    et.label = (pe.label == nullptr ? "" : pe.label);
    et.convective = pe.is_convective;
    et.stratiform = pe.is_stratiform;
    _echoTypes.push_back(et);
  }

}

/////////////////////////////////////////////////////////////
// The field statistics of dp_storm_stats, once from the params.

void DpFields::_setStormStats()
{

  if (!_params.compute_storm_stats) {
    return;
  }

  static const struct {
    const char *token;
    const char *name;
    Stat stat;
  } kStats[] = {
    { "MEAN", "mean", kMean }, { "SD", "sd", kSd },
    { "MIN", "min", kMin }, { "MAX", "max", kMax },
    { "P10", "p10", kP10 }, { "P50", "p50", kP50 }, { "P90", "p90", kP90 },
  };

  set<string> used;
  for (int ii = 0; ii < _params.dp_storm_stats_n; ii++) {

    const Params::dp_storm_stat_t &ps = _params._dp_storm_stats[ii];
    StatEntry entry;
    switch (ps.field) {
      case Params::STATS_ZDR:
        entry.role = kZdr; entry.units = "dB"; break;
      case Params::STATS_KDP:
        entry.role = kKdp; entry.units = "deg/km"; break;
      case Params::STATS_RHOHV:
        entry.role = kRhohv; entry.units = ""; break;
      case Params::STATS_CONVECTIVITY:
      default:
        entry.role = kConvectivity; entry.units = ""; break;
    }
    entry.prefix = roleLabel(entry.role);
    entry.region = ps.region;
    const char *suffix = "";
    switch (ps.region) {
      case Params::REGION_BELOW_FREEZING: suffix = "_below_frz"; break;
      case Params::REGION_ABOVE_FREEZING: suffix = "_above_frz"; break;
      case Params::REGION_MIXED_PHASE_LAYER: suffix = "_mixed_phase"; break;
      case Params::REGION_CONVECTIVE: suffix = "_conv"; break;
      case Params::REGION_STRATIFORM: suffix = "_strat"; break;
      default: break;
    }

    // the comma-separated statistics, any case, spaces ignored
    string list(ps.stats == nullptr ? "" : ps.stats);
    size_t pos = 0;
    while (pos <= list.size()) {
      size_t comma = list.find(',', pos);
      if (comma == string::npos) {
        comma = list.size();
      }
      string token;
      for (size_t jj = pos; jj < comma; jj++) {
        if (!isspace((unsigned char) list[jj])) {
          token += (char) toupper((unsigned char) list[jj]);
        }
      }
      pos = comma + 1;
      if (token.empty()) {
        continue;
      }
      int found = -1;
      for (size_t kk = 0; kk < sizeof(kStats) / sizeof(kStats[0]); kk++) {
        if (token == kStats[kk].token) {
          found = (int) kk;
        }
      }
      if (found < 0) {
        cerr << "WARNING - " << _progName << ": DpFields" << endl;
        cerr << "  dp_storm_stats entry " << ii << ": unknown statistic '"
             << token << "', left out" << endl;
        continue;
      }
      string column = entry.prefix + "_" + kStats[found].name + suffix;
      if (!used.insert(column).second) {
        cerr << "WARNING - " << _progName << ": DpFields" << endl;
        cerr << "  dp_storm_stats entry " << ii << ": column " << column
             << " is already given by an earlier entry, left out" << endl;
        continue;
      }
      entry.stats.push_back(kStats[found].stat);
      entry.columns.push_back(column);
    }

    if (!entry.stats.empty()) {
      _stats.push_back(entry);
    }

  }

}

/////////////////////////////////////////////////////////////
// The histograms of dp_histograms, once from the params.

void DpFields::_setHistograms()
{
  if (!_params.compute_histograms) {
    return;
  }
  for (int ii = 0; ii < _params.dp_histograms_n; ii++) {
    const Params::dp_hist_t &ph = _params._dp_histograms[ii];
    Hist hist;
    switch (ph.field) {
      case Params::HIST_ZDR:
        hist.role = kZdr; hist.units = "dB"; break;
      case Params::HIST_KDP:
        hist.role = kKdp; hist.units = "deg/km"; break;
      case Params::HIST_RHOHV:
        hist.role = kRhohv; hist.units = ""; break;
      case Params::HIST_TEMP:
        hist.role = kModelTemp; hist.units = "C"; break;
      case Params::HIST_CONVECTIVITY:
      default:
        hist.role = kConvectivity; hist.units = ""; break;
    }
    hist.prefix = (hist.role == kModelTemp ? "temp" : roleLabel(hist.role));
    hist.start = ph.bin_start;
    hist.width = ph.bin_width;
    hist.nBins = ph.n_bins;
    bool dup = false;
    for (const Hist &hh : _hists) {
      dup = dup || (hh.role == hist.role);
    }
    if (dup || hist.width <= 0.0 || hist.nBins < 1) {
      cerr << "WARNING - " << _progName << ": DpFields" << endl;
      cerr << "  dp_histograms entry " << ii << " (" << hist.prefix << ") is left out: "
           << (dup ? "the field is already listed" :
               "bin_width must be > 0 and n_bins >= 1") << endl;
      continue;
    }
    _hists.push_back(hist);
  }
}

const char *DpFields::roleLabel(Role role)
{
  switch (role) {
    case kZdr: return "zdr";
    case kKdp: return "kdp";
    case kRhohv: return "rhohv";
    case kPid: return "pid";
    case kPrecipRate3D: return "precip_rate_3d";
    case kQpe2D: return "qpe_2d";
    case kEchoType3D: return "echo_type_3d";
    case kVelocity: return "velocity";
    case kAzShear: return "az_shear";
    case kTerrainHt: return "terrain_ht";
    case kCoverage: return "coverage";
    case kBeamHt: return "beam_ht";
    case kExtinction: return "extinction";
    case kConvectivity: return "convectivity";
    case kModelTemp: return "model_temp";
    case kModelU: return "model_u";
    case kModelV: return "model_v";
    default: return "unknown";
  }
}

bool DpFields::is2DRole(Role role)
{
  return role == kQpe2D || role == kTerrainHt;
}

/////////////////////////////////////////////////////////////
// Work out the needed roles and their field names from the params.
// Called once: the params do not change during a run.

void DpFields::_setNeeded()

{

  // field names: from the table, and the roles with their own params

  for (int ii = 0; ii < _params.ancillary_input_fields_n; ii++) {
    const Params::ancillary_input_field_t &entry =
      _params._ancillary_input_fields[ii];
    Role role = kNRoles;
    switch (entry.role) {
      case Params::FIELD_ZDR: role = kZdr; break;
      case Params::FIELD_KDP: role = kKdp; break;
      case Params::FIELD_RHOHV: role = kRhohv; break;
      case Params::FIELD_PID: role = kPid; break;
      case Params::FIELD_PRECIP_RATE_3D: role = kPrecipRate3D; break;
      case Params::FIELD_QPE_2D: role = kQpe2D; break;
      case Params::FIELD_ECHO_TYPE_3D: role = kEchoType3D; break;
      case Params::FIELD_VELOCITY: role = kVelocity; break;
      case Params::FIELD_AZ_SHEAR: role = kAzShear; break;
      case Params::FIELD_TERRAIN_HT: role = kTerrainHt; break;
      case Params::FIELD_COVERAGE: role = kCoverage; break;
      case Params::FIELD_BEAM_HT: role = kBeamHt; break;
      case Params::FIELD_EXTINCTION: role = kExtinction; break;
    }
    if (role == kNRoles) {
      continue;
    }
    if (!_names[role].empty()) {
      cerr << "WARNING - " << _progName << ": DpFields" << endl;
      cerr << "  ancillary_input_fields lists role " << roleLabel(role)
           << " more than once; using the last entry" << endl;
    }
    _names[role] = entry.name;
    _required[role] = entry.required;
  }
  _names[kConvectivity] = _params.convectivity_field_name;

  // The model fields are roles only when they come from the input
  // volume; from model_data_url they are remapped to the radar grid
  // later (plan §3.2, step S9).

  if (_params.use_model_data_from_input_volume) {
    _names[kModelTemp] = _params.model_temp_field_name;
    _names[kModelU] = _params.model_u_field_name;
    _names[kModelV] = _params.model_v_field_name;
  }

  // The velocity (v5 vorticity) and the DP precip flux source have no
  // switch: listing the field is what turns them on, so a role that is
  // not listed is simply not used, without a warning.

  _anyNeeded = false;
  Role fluxRole = dpPrecipFluxRole();
  for (Role role : { kVelocity, fluxRole }) {
    if (!_names[role].empty()) {
      _needed[role] = true;
      _anyNeeded = true;
    }
  }

  // The model winds use the terrain, when it is listed, for the shear
  // layer above ground; without it they fall back to the lowest
  // valid wind (DpAccumulator::finishWinds), so it is optional here.

  if (_params.store_model_winds && !_names[kTerrainHt].empty()) {
    _needed[kTerrainHt] = true;
  }

  // roles needed by the enabled property groups (plan §6.3)

  vector<Role> roles;
  if (_params.compute_temp_props) {
    roles.push_back(kModelTemp);
  }
  if (_params.compute_pid_props) {
    roles.push_back(kPid);
    roles.push_back(kModelTemp);
  }
  if (_params.compute_echo_type_props) {
    roles.push_back(kEchoType3D);
  }
  if (_params.compute_zdr_kdp_columns) {
    roles.push_back(kZdr);
    roles.push_back(kKdp);
    roles.push_back(kModelTemp);
  }
  if (_params.compute_rotation) {
    roles.push_back(kAzShear);
    roles.push_back(kTerrainHt);
  }
  if (_params.compute_terrain_props) {
    roles.push_back(kTerrainHt);
    roles.push_back(kCoverage);
    roles.push_back(kBeamHt);
    roles.push_back(kExtinction);
  }
  if (_params.store_model_winds) {
    roles.push_back(kModelU);
    roles.push_back(kModelV);
  }
  for (const Hist &hist : _hists) {
    roles.push_back(hist.role);
  }
  for (const StatEntry &entry : _stats) {
    roles.push_back(entry.role);
    switch (entry.region) {
      case Params::REGION_ALL:
        break;
      case Params::REGION_CONVECTIVE:
      case Params::REGION_STRATIFORM:
        roles.push_back(kEchoType3D);
        break;
      default:
        roles.push_back(kModelTemp);
        break;
    }
  }

  for (Role role : roles) {
    if (_names[role].empty()) {
      _warnOnce(role, "no field name is set for it (ancillary_input_fields, or the"
                " model fields with use_model_data_from_input_volume FALSE)");
      continue;
    }
    _needed[role] = true;
    _anyNeeded = true;
  }

}

void DpFields::choosePresent(time_t dataTime)
{
  bool trustCheck = (_checked && dataTime >= _checkTime &&
                     dataTime - _checkTime < kRecheckSecs);

  // A required field the last check did not find must still be asked
  // for, so that a volume without it fails the read and the scan,
  // rather than being processed without it.
  for (int ii = 0; ii < kNRoles; ii++) {
    if (_needed[ii] && _required[ii] && !_foundPresent[ii]) {
      trustCheck = false;
    }
  }

  for (int ii = 0; ii < kNRoles; ii++) {
    _present[ii] = trustCheck ? _foundPresent[ii] : _needed[ii];
  }
}

/////////////////////////////////////////////////////////////
// Find which needed fields the volume to be read holds.

int DpFields::findPresent(const DsMdvx &headers, time_t dataTime)

{

  set<string> inFile;
  for (size_t ii = 0; ii < headers.getNFieldsFile(); ii++) {
    inFile.insert(headers.getFieldHeaderFile(ii).field_name);
  }

  int iret = 0;
  for (int ii = 0; ii < kNRoles; ii++) {
    Role role = (Role) ii;
    _present[role] = false;
    if (!_needed[role]) {
      continue;
    }
    if (inFile.count(_names[role])) {
      _present[role] = true;
    } else if (_required[role]) {
      cerr << "ERROR - " << _progName << ": DpFields" << endl;
      cerr << "  Required field " << _names[role] << " (role "
           << roleLabel(role) << ") is not in the input volume" << endl;
      iret = -1;
    } else {
      _warnOnce(role, "it is not in the input volume");
    }
  }

  for (int ii = 0; ii < kNRoles; ii++) {
    _foundPresent[ii] = _present[ii];
  }
  _checked = true;
  _checkTime = dataTime;

  return iret;

}

/////////////////////////////////////////////////////////////
// Add the present fields to the read.

void DpFields::addReadFields(DsMdvx &mdvx,
                             const set<string> &alreadyRead) const

{
  set<string> added(alreadyRead);
  for (int ii = 0; ii < kNRoles; ii++) {
    if (_present[ii] && added.count(_names[ii]) == 0) {
      mdvx.addReadField(_names[ii]);
      added.insert(_names[ii]);
    }
  }
}

/////////////////////////////////////////////////////////////
// Check the grids and set the data pointers.

void DpFields::setFields(const DsMdvx &mdvx, const MdvxField &dbzField)

{

  const Mdvx::field_header_t &dfh = dbzField.getFieldHeader();
  const Mdvx::vlevel_header_t &dvh = dbzField.getVlevelHeader();

  // Tolerances for comparing grid geometry written as floats.
  auto close = [](double aa, double bb) {
    return fabs(aa - bb) <= 1.0e-4 * max(1.0, max(fabs(aa), fabs(bb)));
  };

  for (int ii = 0; ii < kNRoles; ii++) {

    Role role = (Role) ii;
    _data[role] = Data();
    if (!_present[role]) {
      continue;
    }

    MdvxField *field = mdvx.getField(_names[role].c_str());
    if (field == nullptr) {
      _warnOnce(role, "it was not read from the input volume");
      continue;
    }
    const Mdvx::field_header_t &fh = field->getFieldHeader();
    const Mdvx::vlevel_header_t &vh = field->getVlevelHeader();

    bool sameGrid = (fh.nx == dfh.nx && fh.ny == dfh.ny &&
                     fh.proj_type == dfh.proj_type &&
                     close(fh.grid_minx, dfh.grid_minx) &&
                     close(fh.grid_miny, dfh.grid_miny) &&
                     close(fh.grid_dx, dfh.grid_dx) &&
                     close(fh.grid_dy, dfh.grid_dy));
    if (!sameGrid) {
      _warnOnce(role, "its horizontal grid differs from the reflectivity's");
      continue;
    }

    bool is2D = is2DRole(role);
    if (is2D) {
      if (fh.nz != 1) {
        _warnOnce(role, "it is a 2-D role, but the field has more than one level");
        continue;
      }
    } else {
      bool sameLevels = (fh.nz == dfh.nz);
      for (int iz = 0; sameLevels && iz < fh.nz; iz++) {
        sameLevels = close(vh.level[iz], dvh.level[iz]);
      }
      if (!sameLevels) {
        _warnOnce(role, "its vertical levels differ from the reflectivity's");
        continue;
      }
    }

    double scale = 1.0, offset = 0.0;
    if (!_unitsScale(role, fh.units, scale, offset)) {
      _warnOnce(role, string("its units '") + fh.units +
                "' are not acceptable for the role (heights: m or km;"
                " precip rates: mm/hr)");
      continue;
    }

    // InputMdv reads every field as uncompressed fl32
    Data &data = _data[role];
    data.vol = (const fl32 *) field->getVol();
    data.missing = fh.missing_data_value;
    data.bad = fh.bad_data_value;
    data.scale = scale;
    data.offset = offset;
    data.is2D = is2D;

  } // ii

}

void DpFields::clearScan()
{
  for (int ii = 0; ii < kNRoles; ii++) {
    _present[ii] = false;
    _data[ii] = Data();
  }
}

/////////////////////////////////////////////////////////////
// Settings for the storms file (plan §4.2).

void DpFields::loadSettings(titan_dp::DpParams &dpParams) const

{

  Role fluxRole = dpPrecipFluxRole();
  bool anyGroup = (_needed[fluxRole] ||
                   _params.compute_temp_props ||
                   _params.compute_pid_props ||
                   _params.compute_echo_type_props ||
                   _params.compute_zdr_kdp_columns ||
                   _params.compute_rotation ||
                   _params.compute_terrain_props ||
                   _params.store_model_winds ||
                   !_hists.empty() || !_stats.empty());
  if (!anyGroup) {
    return;
  }

  dpParams.setInt("compute_temp_props", _params.compute_temp_props);
  dpParams.setInt("compute_pid_props", _params.compute_pid_props);
  dpParams.setInt("compute_echo_type_props", _params.compute_echo_type_props);
  dpParams.setInt("compute_zdr_kdp_columns", _params.compute_zdr_kdp_columns);
  dpParams.setInt("compute_rotation", _params.compute_rotation);
  dpParams.setInt("compute_terrain_props", _params.compute_terrain_props);
  dpParams.setInt("store_model_winds", _params.store_model_winds);
  dpParams.setInt("compute_layer_props", _params.compute_layer_props);
  dpParams.setInt("compute_histograms", _params.compute_histograms);
  dpParams.setInt("compute_storm_stats", _params.compute_storm_stats);
  // the statistics computed, one entry per column, so a file says
  // what each column is
  if (!_stats.empty()) {
    static const char *kStatNames[] = { "MEAN", "SD", "MIN", "MAX",
                                        "P10", "P50", "P90" };
    static const char *kRegionNames[] = { "ALL", "BELOW_FREEZING",
                                          "ABOVE_FREEZING", "MIXED_PHASE_LAYER",
                                          "CONVECTIVE", "STRATIFORM" };
    vector<string> cols, fieldNames, stats, regions;
    for (const StatEntry &entry : _stats) {
      for (size_t is = 0; is < entry.stats.size(); is++) {
        cols.push_back(entry.columns[is]);
        fieldNames.push_back(entry.prefix);
        stats.push_back(kStatNames[entry.stats[is]]);
        regions.push_back(kRegionNames[entry.region]);
      }
    }
    dpParams.setStrings("storm_stats_column", "n_storm_stats", cols,
                        "gprops column of each field statistic");
    dpParams.setStrings("storm_stats_field", "n_storm_stats", fieldNames,
                        "field of each statistic (its field_ entry names the input field)");
    dpParams.setStrings("storm_stats_stat", "n_storm_stats", stats,
                        "statistic: MEAN, SD, MIN, MAX, P10, P50 or P90");
    dpParams.setStrings("storm_stats_region", "n_storm_stats", regions,
                        "region: ALL, BELOW_FREEZING, ABOVE_FREEZING, MIXED_PHASE_LAYER,"
                        " CONVECTIVE or STRATIFORM");
  }
  // the bins of each histogram: the lower edges label the column's
  // dimension (the first and last bins are open-ended)
  for (const Hist &hist : _hists) {
    vector<double> lower(hist.nBins);
    for (int ib = 0; ib < hist.nBins; ib++) {
      lower[ib] = hist.start + ib * hist.width;
    }
    string dim = "n_" + hist.prefix + "_hist_bins";
    dpParams.setDoubles(hist.prefix + "_hist_bin_lower", dim, lower, hist.units,
                        "lower edge of each bin; the first and last bins are open-ended");
    dpParams.setDouble(hist.prefix + "_hist_bin_width", hist.width, hist.units,
                       "width of each bin");
  }
  if (_params.compute_temp_props || _params.compute_pid_props) {
    dpParams.setDouble("divergence_level_temp_c",
                       _params.divergence_level_temp_c,
                       "C", "divergence level temperature");
  }
  if (_params.compute_pid_props) {
    _loadPidClasses(dpParams);
  }
  if (_echoTypesUsed && !_echoTypes.empty()) {
    vector<int32_t> codes, conv, strat;
    vector<string> labels;
    for (const EchoType &et : _echoTypes) {
      codes.push_back(et.code);
      labels.push_back(et.label);
      conv.push_back(et.convective);
      strat.push_back(et.stratiform);
    }
    const string dim = "n_echo_types";
    dpParams.setInts("echo_type_code", dim, codes, "", "ECCO category of each echo type");
    dpParams.setStrings("echo_type_label", dim, labels, "echo type label");
    dpParams.setInts("echo_type_is_convective", dim, conv, "", "echo type is convective");
    dpParams.setInts("echo_type_is_stratiform", dim, strat, "", "echo type is stratiform");
  }
  if (_params.store_model_winds) {
    // the steering layer of model_u_mean and model_v_mean, and the
    // depth of the shear layer (DpAccumulator::finishWinds)
    dpParams.setDouble("model_winds_min_altitude_km",
                       _params.model_winds_min_altitude_km,
                       "km", "bottom of the steering layer");
    dpParams.setDouble("model_winds_max_altitude_km",
                       _params.model_winds_max_altitude_km,
                       "km", "top of the steering layer");
    dpParams.setDouble("shear_layer_depth_km", DpAccumulator::kShearDepthKm,
                       "km", "shear layer top above the terrain, or above its base");
  }
  if (_params.compute_zdr_kdp_columns) {
    const struct {
      const char *prefix;
      const Params::dp_column_t &col;
      const char *units;
    } cols[] = {
      { "zdr_col", _params.zdr_column, "dB" },
      { "kdp_col", _params.kdp_column, "deg/km" },
    };
    for (const auto &cc : cols) {
      string pre(cc.prefix);
      dpParams.setDouble(pre + "_threshold", cc.col.threshold, cc.units,
                         "column cells: value at or above this");
      dpParams.setDouble(pre + "_max_temp_c", cc.col.max_temp_c, "C",
                         "column cells: temperature below this");
      dpParams.setInt(pre + "_min_overlap", cc.col.min_overlap, "",
                      "grid overlap for joining column cells into clumps");
      dpParams.setDouble(pre + "_min_vol_km3", cc.col.min_vol_km3, "km3",
                         "min volume of a column clump");
    }
  }
  if (_params.compute_terrain_props) {
    dpParams.setDouble("blockage_extinction_threshold",
                       _params.blockage_extinction_threshold,
                       "", "extinction above which a cell is blocked");
  }
  if (_needed[fluxRole]) {
    dpParams.setString("dp_precip_flux_source",
                       fluxRole == kPrecipRate3D ? "3D_RATE" : "2D_QPE");
    // the 3-D rate's levels; the v5 storm params store
    // precip_computation_mode and precip_plane_ht, not these
    if (fluxRole == kPrecipRate3D) {
      dpParams.setDouble("precip_min_ht", _params.precip_min_ht,
                         "km", "min height of the precip layers");
      dpParams.setDouble("precip_max_ht", _params.precip_max_ht,
                         "km", "max height of the precip layers");
    }
  }

  // the field read for each needed role, so a file says what its
  // properties were computed from
  for (int ii = 0; ii < kNRoles; ii++) {
    if (_needed[ii] && ii != kVelocity) {
      dpParams.setString(string("field_") + roleLabel((Role) ii), _names[ii],
                         "input field name");
    }
  }

}

/////////////////////////////////////////////////////////////
// The PID weather classes, which label the pid_vol_frac column, with
// their group flags, in the order of pid_classes (DpAccumulator uses
// the same order). The non-weather codes need no entry: every code
// that is not a weather class counts as non-weather.

void DpFields::_loadPidClasses(titan_dp::DpParams &dpParams) const
{
  vector<int32_t> codes, liquid, ice, mixed, graupel, hail;
  vector<string> labels;
  for (int ii = 0; ii < _params.pid_classes_n; ii++) {
    const Params::pid_class_t &pc = _params._pid_classes[ii];
    if (!pc.is_weather) {
      continue;
    }
    codes.push_back(pc.pid_code);
    labels.push_back(pc.label);
    liquid.push_back(pc.is_liquid);
    ice.push_back(pc.is_ice);
    mixed.push_back(pc.is_mixed);
    graupel.push_back(pc.is_graupel);
    hail.push_back(pc.is_hail);
  }
  if (codes.empty()) {
    // a dimension of length 0 cannot be written
    return;
  }
  const string dim = "n_pid_classes";
  dpParams.setInts("pid_class_code", dim, codes, "", "PID code of each class");
  dpParams.setStrings("pid_class_label", dim, labels, "PID class label");
  dpParams.setInts("pid_class_is_liquid", dim, liquid, "", "class is liquid");
  dpParams.setInts("pid_class_is_ice", dim, ice, "", "class is ice");
  dpParams.setInts("pid_class_is_mixed", dim, mixed, "", "class is mixed phase");
  dpParams.setInts("pid_class_is_graupel", dim, graupel, "", "class is graupel");
  dpParams.setInts("pid_class_is_hail", dim, hail, "", "class is hail");
  // the groups, numbered as the layers' pid_dominant_group
  const string groupDim = "n_pid_groups";
  dpParams.setInts("pid_group_code", groupDim, { 1, 2, 3, 4, 5 }, "",
                   "PID group number, as pid_dominant_group");
  dpParams.setStrings("pid_group_label", groupDim,
                      { "liquid", "ice", "mixed", "graupel", "hail" },
                      "PID group label");
}

/////////////////////////////////////////////////////////////
// Units. A precip rate must be a rate, so that an accumulation field
// given by mistake is rejected (plan §5.1). The model temperature is
// in C unless its units say K, as ModelProfile reads it.

bool DpFields::_unitsScale(Role role, const string &units,
                           double &scale, double &offset)
{
  scale = 1.0;
  offset = 0.0;
  switch (role) {
    case kModelTemp:
      if (units == "K" || units == "degK" || units == "deg_K" ||
          units == "Kelvin" || units == "kelvin") {
        offset = -273.15;
      }
      return true;
    case kTerrainHt:
    case kBeamHt:
      if (units == "km") {
        return true;
      }
      if (units == "m") {
        scale = 0.001;
        return true;
      }
      return false;
    case kQpe2D:
    case kPrecipRate3D:
      return (units == "mm/hr" || units == "mm/h" || units == "mm hr-1" ||
              units == "mm h-1" || units == "mm/hour");
    default:
      return true;
  }
}

DpFields::Role DpFields::dpPrecipFluxRole() const
{
  return (_params.dp_precip_flux_source == Params::PRECIP_FLUX_FROM_3D_RATE ?
          kPrecipRate3D : kQpe2D);
}

void DpFields::_warnOnce(Role role, const string &why)
{
  string key = string(roleLabel(role)) + ":" + _names[role] + ":" + why;
  if (_warned.insert(key).second) {
    cerr << "WARNING - " << _progName << ": DpFields" << endl;
    cerr << "  Field " << (_names[role].empty() ? "(none)" : _names[role])
         << " for role " << roleLabel(role) << " is not used: " << why << endl;
    cerr << "  The properties that need it are missing while this lasts;"
         << " reported once per run" << endl;
  }
}
