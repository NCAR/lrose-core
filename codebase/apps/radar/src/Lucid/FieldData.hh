// *=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*
// ** Copyright UCAR (c) 1990 - 2026
// ** University Corporation for Atmospheric Research (UCAR)
// ** National Center for Atmospheric Research (NCAR)
// ** Boulder, Colorado, USA
// ** BSD licence applies - see the LICENSE file for details.
// *=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*
///////////////////////////////////////////////////////////////
// FieldData.hh
//
// Plain inputs for the renderers: installed field data, shared and
// immutable, and the settings to draw them with. MdvReader installs the
// data; WorldPlot and VertView draw from these types alone, without
// reading an MdvReader.
///////////////////////////////////////////////////////////////

#ifndef FIELD_DATA_HH
#define FIELD_DATA_HH

#include <memory>
#include <string>
#include <vector>

#include <Mdv/Mdvx.hh>
#include <Mdv/MdvxProj.hh>
#include <rapformats/DsRadarParams.hh>
#include <qtplot/ColorMap.hh>

#include "GlobalData.hh" // wind_marker_t
#include "WayPts.hh"

using std::string;
using std::vector;

// Lucid permits interactive color-scale edits while retaining the detailed
// spacing defined by the source color map.  ColorMap's standard range setters
// rebuild equal-width entries, so this specialization exposes that distinct
// rescaling operation while keeping its lookup-table internals encapsulated.
class LucidColorMap : public ColorMap {
public:
  LucidColorMap() :
          _originalRangeSet(false),
          _originalRangeMin(0.0),
          _originalRangeMax(0.0) {}

  bool saveOriginalRange();
  bool rescaleRange(double rangeMin, double rangeMax);
  bool resetRange();
  bool hasOriginalRange() const { return _originalRangeSet; }

private:
  bool _originalRangeSet;
  double _originalRangeMin;
  double _originalRangeMax;
};

// An installed vertical section. Immutable once installed: the reader
// keeps the latest, and a view drawing it shares it, so the view never
// sees a later request's headers or data. The returned geometry can
// differ slightly from the requested route; it is kept with the data.

struct VertSection {
  Mdvx::master_header_t mhdr;
  Mdvx::field_header_t fhdr;
  Mdvx::vlevel_header_t vhdr;
  vector<fl32> data; // empty for image fields (not drawn in sections)
  WayPts wayPts;
  vector<Mdvx::vsect_segment_t> segments;
  double sampleSpacingKm = 0.0;
  double totalLengthKm = 0.0;

  bool isImage() const {
    return fhdr.encoding_type == Mdvx::ENCODING_RGBA32;
  }
};

using VertSectionPtr = std::shared_ptr<const VertSection>;

// An installed horizontal plane. Immutable once installed: the reader
// keeps the latest, and a rendering shares it.

struct HorizPlane {
  Mdvx::field_header_t fhdr;
  Mdvx::vlevel_header_t vhdr;
  MdvxProj proj;
  vector<fl32> fl32Data;    // gridded fields
  vector<ui32> rgba32Data;  // image fields (RGBA32); fl32Data is empty
  bool isRadar = false;
  DsRadarParams radarParams;

  bool isImage() const {
    return fhdr.encoding_type == Mdvx::ENCODING_RGBA32;
  }
};

using HorizPlanePtr = std::shared_ptr<const HorizPlane>;

// A field's presentation settings, copied for one rendering. The colour
// map is shared and never modified: an edit to the reader's map makes a
// new copy at the next fieldStyle().

struct FieldStyle {
  std::shared_ptr<const LucidColorMap> colorMap;
  int renderMethod = 0;
  bool overlayLineContours = false;
  double contLow = 0.0;
  double contHigh = 0.0;
  double contInterv = 0.0;
};

// One gridded layer to render: a plane and the field's settings.

struct HorizGrid {
  HorizPlanePtr plane;
  FieldStyle style;
};

// A wind layer's display settings.

struct WindStyle {
  wind_marker_t markerType = ARROWS;
  int lineWidth = 0;
  double unitsScaleFactor = 0.0;
  double dataUnitsScaleToMps = 1.0;
  double referenceSpeed = 0.0;
  string colorName;
  string unitsLabel;
  string legendName;
};

// One wind layer to render in plan view: the U and V planes (same grid).

struct WindLayerDisplay {
  HorizPlanePtr u;
  HorizPlanePtr v;
  WindStyle style;
};

// One wind layer to render in a vertical section: the U and V sections
// (same route and grid).

struct VertWindLayerDisplay {
  VertSectionPtr u;
  VertSectionPtr v;
  WindStyle style;
};

#endif
