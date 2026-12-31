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
// DpAccumulator.hh
//
// Accumulates the enhanced storm properties over a storm's grid
// cells, and fills the storm's titan_dp::DpProps (storm properties
// plan §5). Not to be confused with titan_dp::DpProps, the struct in
// the storms file that it fills.
//
// EOL, NCAR, Boulder CO
//
// Dec 2026
//
// Mike Dixon
//
/////////////////////////////////////////////////////////////
//
// Props calls it alongside the v5 computations, which it leaves
// unchanged:
//
//   initStorm()     before the storm's first pass
//   addInterval()   for each run of cells in the first pass
//   finish()        after the first pass, to fill the storm's DpProps
//
// Properties so far (plan §9):
//
//   S3a  compute_temp_props: the freezing level, -20 C and divergence
//        level heights, as means over the storm's projected-area
//        columns (plan §5.2, D5); the storm's top, base and height of
//        max dBZ relative to the freezing level; and the fractions
//        and volumes of the storm in the temperature regions (§5.3),
//        from InputMdv's TempGrid.
//
//   S4   dp_precip_flux, with precip_rate_mean and precip_rate_max,
//        from the field dp_precip_flux_source selects, over the
//        projected-area columns (§5.1); no switch: computed when the
//        field is present. compute_terrain_props: the terrain height
//        under the storm, base and top above it, the lowest beam
//        height, and the fractions of the storm volume with radar
//        coverage and with the beam blocked (§5.11).
//
//   S3b  store_model_winds: the steering-layer mean wind, the shear
//        over 0-6 km above the terrain (as the grid allows), and the U and V
//        profiles at every grid level, from the model winds in the
//        input volume, in the column at the storm's projected-area
//        centroid (§5.2). Done in finishWinds(), after Area has set
//        the centroid; the profiles go in gprops extension columns.
//
//   S5a  compute_pid_props: the fractions of the storm volume with a
//        weather PID class, another code and no PID, in each group
//        and in each weather class (pid_classes), the graupel and hail
//        volume in the charging region (freezing to divergence level,
//        from the TempGrid), and the top of the hail (§5.4).
//
//   S5b  compute_echo_type_props: the fractions of the storm volume in
//        each ECCO echo type (echo_types), convective, stratiform and
//        with no type, and the same for the projected area, with one
//        type per grid column, the largest code in the column (§5.5).
//
//   S6a  compute_zdr_kdp_columns: the ZDR and KDP columns, the largest
//        3-D clump of candidate cells within the storm, by DpColumns
//        in finish() (§5.6).
//
//   S6b  compute_layer_props: per-layer columns of the layers table for
//        the groups that are on (temperature mean, PID fractions, ZDR
//        and KDP means; §5.9), in finishLayers(). The fractions are of
//        the storm volume in the layer.
//
//   S6c  compute_histograms: fixed-bin histograms of the fields in
//        dp_histograms, the fraction of the storm volume in each bin,
//        as 2-D gprops extension columns (§5.10).
//
//   S6d  compute_storm_stats: statistics of the fields in
//        dp_storm_stats over the storm's cells in a region (all, below
//        or above the freezing level, the mixed-phase layer), as gprops
//        extension columns (§5.6). The values are kept per storm, for
//        the percentiles. S5b adds the CONVECTIVE and STRATIFORM
//        regions, by the cell's echo type.
//
// The per-column properties (the levels, precip, terrain and beam
// height) are computed in finish(), from the list of projected-area
// columns; the volume fractions are summed cell by cell as the
// intervals arrive.
// Volumes are weighted as v5 weights them: each cell counts by the
// cell volume at the storm centroid for its layer
// (ClumpProps::dVolAtCentroid), so the fractions are of the same
// volume as gprops volume.
//
// The S2 skeleton, which visits every needed field at every cell and
// counts the valid values, now runs only at DEBUG_EXTRA, for its
// debug print.
//
// It reads the fields through InputMdv's DpFields and TempGrid, valid
// for the scan being processed.
//
/////////////////////////////////////////////////////////////

#ifndef DpAccumulator_HH
#define DpAccumulator_HH

#include <titan/dp/Rows.hh>
#include <cstdint>
#include <vector>
#include "Params.hh"
#include "DpFields.hh"
#include "DpColumns.hh"

class InputMdv;
class ClumpProps;

// Values for a storm's gprops extension columns: one value for a 1-D
// column (dimName empty), or one per index along dimName for a 2-D
// column. Props collects them per storm, and Identify stores them in
// the Dataset once the storm's row exists.

struct GpropsExtValues {
  std::string name;
  std::string dimName;
  std::string units;
  std::string longName;
  std::vector<float> values;
};

class DpAccumulator {

public:

  DpAccumulator(const std::string &progName, const Params &params,
                const InputMdv &inputMdv);

  // true if any enhanced property is enabled; if not, Props need not
  // call the other methods
  bool active() const;

  // Start a storm. cprops must stay valid until finish().
  void initStorm(const ClumpProps &cprops);

  // A run of len cells along x in grid plane iz (counted from the
  // bottom of the grid, not of the valid layers), starting at
  // planeOffset = iy * nx + ix in the plane.
  void addInterval(int iz, int64_t planeOffset, int len);

  // Fill the storm's enhanced properties, in gprops.dp, and its
  // extension column values, in ext. Reads the v5 members of gprops
  // that the first pass has set (top, base, ht_of_dbz_max). stormNum
  // is for debug printing only. Not const: the columns reuse a work
  // grid from storm to storm.
  void finish(int stormNum, titan_dp::GpropsRow &gprops,
              std::vector<GpropsExtValues> &ext);

  // The model winds (store_model_winds), into gprops.dp and, for the
  // profiles, ext. Called after the v5 properties are loaded into
  // gprops, since it needs proj_area_centroid_x/y. Does not need
  // initStorm() or addInterval().
  void finishWinds(titan_dp::GpropsRow &gprops,
                   std::vector<GpropsExtValues> &ext) const;

  // The per-layer values (compute_layer_props), into the dp member of
  // the layer rows, one per storm layer from baseLayer to topLayer
  // (planes counted from the lowest valid layer, as Props counts them;
  // layer 0 of the layers table is baseLayer). Sets only what it
  // computes: the caller resets the dp members first. Call after the
  // first pass.
  void finishLayers(int baseLayer, int topLayer,
                    std::vector<titan_dp::LayerRow> &layers) const;

  // the depth of the bulk shear layer: its top is this far above the
  // terrain, or above the layer's base without the terrain (km)
  static constexpr double kShearDepthKm = 6.0;

private:

  std::string _progName;
  const Params &_params;
  const InputMdv &_inputMdv;
  const ClumpProps *_cprops;

  // The storm's projected-area columns: a flag per grid column, and
  // the list of those set, so that the flags can be cleared at the
  // next storm without clearing the whole plane. Sized per scan.
  std::vector<uint8_t> _colFlag;
  std::vector<int64_t> _cols;

  // temperature regions (S3a): storm volume, and the volume in each
  // region (km3); cells in columns with no temperature are counted in
  // _volTempMissing and in no region
  double _vol;
  double _volWarm;          // below the freezing level
  double _volCold;          // at or above the freezing level
  double _volMixedPhase;    // freezing level to divergence level
  double _volAboveDiv;      // at or above the divergence level
  double _volTempMissing;

  // data quality (S4): storm volume with radar coverage, and with the
  // beam blocked (km3)
  double _volCovered;
  double _volBlocked;

  // PID (S5a). The weather classes of pid_classes, in its order, with
  // their group flags, and the class of each code (-1: not a weather
  // class), set once from the params.
  struct PidClass {
    int code;
    bool liquid, ice, mixed, graupel, hail;
  };
  std::vector<PidClass> _pidClasses;
  std::vector<int> _pidClassOfCode;   // indexed by code, 0 to 255
  // per storm: the volume in each weather class, with another code
  // and with no PID; the graupel and hail volume in the charging
  // region, with a flag for whether the levels were known; and the
  // highest grid level with a hail class (-1 if none)
  std::vector<double> _volPidClass;
  double _volPidNonWeather;
  double _volPidMissing;
  double _volGraupelHailMixed;
  bool _pidTempKnown;
  int _hailTopIz;

  // Echo type (S5b). The index of each code in DpFields::echoTypes()
  // (-1: not in the table), set once. Per storm: the volume in each
  // type and with no type; and per grid column, the largest echo type
  // code among the storm's cells in it (0: none yet), for the area
  // fractions, cleared through _cols at the next storm.
  std::vector<int> _echoTypeOfCode;   // indexed by code, 0 to 255
  std::vector<double> _volEchoType;
  double _volEchoMissing;
  std::vector<int16_t> _colEchoMax;

  // ZDR and KDP columns (S6a)
  DpColumns _columns;

  // Per-layer sums (S6b), indexed by plane from the lowest valid layer.
  // Every cell in a layer has the same volume (dVolAtCentroid is per
  // layer), so the per-layer fractions are ratios of cell counts.
  enum PidGroup { kLiquid = 0, kIce, kMixed, kGraupel, kHail, kNPidGroups };
  struct LayerSums {
    int64_t n = 0;
    int64_t pidWeather = 0, pidNonWeather = 0, pidMissing = 0;
    int64_t pidGroup[kNPidGroups] = {0, 0, 0, 0, 0};
    int64_t echoConv = 0, echoStrat = 0, echoMissing = 0;
    double tempSum = 0.0, zdrSum = 0.0, kdpSum = 0.0;
    int64_t tempN = 0, zdrN = 0, kdpN = 0;
  };
  std::vector<LayerSums> _layerSums;
  // and the cells in each weather PID class, per layer, for the
  // dominant class: [layer * nClasses + class], class as _pidClasses
  std::vector<int64_t> _layerPidClass;

  // Histograms (S6c), in the order of DpFields::histograms(): per
  // storm, the volume in each bin, and with no valid value (km3)
  std::vector<std::vector<double>> _histVol;
  std::vector<double> _histMissing;

  // Field statistics (S6d), in the order of DpFields::stormStats():
  // per storm, each valid value in the entry's region, with its cell
  // volume as the weight
  struct WeightedValue {
    float value;
    float weight;
  };
  std::vector<std::vector<WeightedValue>> _statValues;

  // S2 skeleton, at DEBUG_EXTRA only: cells visited, and valid values
  // per role
  int64_t _nCells;
  int64_t _nValid[DpFields::kNRoles];

  // true if a property needs the projected-area columns
  bool _needColumns() const;

  void _addColumns(int64_t planeOffset, int len);
  void _addTemp(int iz, int64_t planeOffset, int len, double dVol);
  void _addQuality(int iz, int64_t planeOffset, int len, double dVol);
  void _addPid(int iz, int64_t planeOffset, int len, double dVol);
  void _addEcho(int iz, int64_t planeOffset, int len, double dVol);
  void _finishEcho(titan_dp::GpropsRow &gprops,
                   std::vector<GpropsExtValues> &ext) const;
  // the echo type index of a cell's value (-1: not in the table), or
  // -2 for no echo type (no value, or code 0)
  int _echoTypeIndex(const DpFields::Data &echo, fl32 val) const;
  void _addLayer(int iz, int64_t planeOffset, int len);
  void _addHist(int iz, int64_t planeOffset, int len, double dVol);
  void _finishHist(std::vector<GpropsExtValues> &ext) const;
  void _addStats(int iz, int64_t planeOffset, int len, double dVol);
  void _finishStats(std::vector<GpropsExtValues> &ext);
  void _setPidClasses();
  void _countValid(int iz, int64_t planeOffset, int len);
  void _finishTemp(titan_dp::GpropsRow &gprops) const;
  void _finishPrecip(titan_dp::GpropsRow &gprops) const;
  void _finishTerrain(titan_dp::GpropsRow &gprops) const;
  void _finishPid(titan_dp::GpropsRow &gprops,
                  std::vector<GpropsExtValues> &ext) const;

  // the precip rate (mm/hr) for a column, from the field
  // dp_precip_flux_source selects; false if missing
  bool _columnRate(const DpFields::Data &data, int64_t col,
                   double &rate) const;

};

#endif
