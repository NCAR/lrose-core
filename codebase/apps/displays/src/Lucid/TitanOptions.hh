// *=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*
// ** Copyright UCAR (c) 1990 - 2026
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
// TitanOptions.hh
//
// How the TITAN storms and tracks are drawn in the plan view
// (docs/titan/TitanDP_plan.md §4.4, §4.5). A plain value: it starts from
// the titan_* params, the Titan settings windows edit the copy TitanManager
// holds, and the renderer takes it as an input, so the renderer needs
// neither Params nor the dialog.
//
// EOL, NCAR, Boulder CO
//
// Dec 2026
//
/////////////////////////////////////////////////////////////

#ifndef TitanOptions_HH
#define TitanOptions_HH

#include <memory>
#include <string>
#include <vector>
#include <QColor>

class ColorMap;
class Params;

struct TitanDisplayOptions {

  enum class Shape { kEllipse, kPolygon, kRuns, kNode };
  enum class Extent { kOff, kLimited, kAll };
  enum class TrackType { kComplex, kSimple, kPartial };
  enum class TracksShown { kAll, kSelected };

  bool show = true;
  int scanSearchSecs = 600;

  Shape shape = Shape::kPolygon;
  bool fill = false;
  double fillOpacity = 0.35;

  bool plotCurrent = true;
  Extent past = Extent::kLimited;
  int pastPeriodSecs = 1800;
  Extent future = Extent::kOff;
  int futurePeriodSecs = 1800;

  Extent forecast = Extent::kOff;
  int nForecastSteps = 5;
  int forecastIntervalSecs = 360;

  bool trackVectors = true;
  bool forecastVectors = true;

  // Annotation of the current storms: empty for none, kTrackNumbers,
  // kSpeed, or a storm column of the catalog, with annotationIndex the
  // index of a 2-D column.
  std::string annotation;
  size_t annotationIndex = 0;
  static constexpr const char *kTrackNumbers = "track_numbers";
  static constexpr const char *kSpeed = "speed";

  // the annotation choices offered first (titan_annotation_choices):
  // spec as titan_annotation spells it, and the label shown (empty:
  // the name, with units)
  struct AnnotationChoice {
    std::string spec;
    std::string label;
  };
  std::vector<AnnotationChoice> annotationChoices;

  int annotationFontSize = 9;
  int nodeIconSize = 8;
  int arrowHeadSize = 8;

  QColor currentColor{"cyan"};
  QColor pastColor{"yellow"};
  QColor futureColor{"seagreen"};
  QColor forecastColor{"red"};
  QColor pastVectorColor{"magenta"};
  QColor futureVectorColor{"seagreen"};
  QColor annotationColor{"yellow"};
  int currentLineWidth = 2;
  int lineWidth = 1;

  // selection (§4.5.2, §4.5.3): what a selected track includes, how it is
  // picked, and how it is shown
  TrackType trackType = TrackType::kComplex;
  int partialPastSecs = 1800;
  int partialFutureSecs = 1800;
  bool clickToSelect = true;
  TracksShown tracksShown = TracksShown::kAll;
  double unselectedOpacity = 0.6;
  int selectedExtraWidth = 1;

  static TitanDisplayOptions fromParams(const Params &params);

  // The annotation as the param titan_annotation spells it: the
  // name, with "[index]" for a 2-D column; and back.
  std::string annotationSpec(bool is2D) const;
  void setAnnotationSpec(const std::string &spec);

  // a spec split into the name and the index; index -1 if none given
  static void splitAnnotationSpec(const std::string &spec,
                                  std::string &name, long &index);

};

// The time-history window's panels and view settings (§4.7): from the
// params at the start, then as its menus set them. Held by the window.

struct TitanHistOptions {

  enum class PanelType { kTimeSeries, kTimeHeight, kDistribution };
  enum class Branches { kSimple, kTotal, kBoth };

  struct Panel {
    PanelType type = PanelType::kTimeSeries;
    // time series: storm columns, "name" or "name[k]"; time-height:
    // the layer column; distribution: the 2-D column or dbz_hist
    std::vector<std::string> columns;
    bool logScale = false;              // time series
    std::vector<std::string> traces;    // time-height: storm columns
    // time series y range, time-height colour range; equal: automatic
    double scaleMin = 0.0;
    double scaleMax = 0.0;
    bool autoScale() const { return !(scaleMax > scaleMin); }
  };

  std::vector<Panel> panels;
  Branches branches = Branches::kBoth;
  bool forecast = true;
  bool legend = true;
  int width = 700;
  int height = 800;

  // colour maps from the main window's fields
  // (titan_hist_pid_color_field, titan_hist_dbz_color_field), set by
  // GuiManager when the window opens; null for Lucid's own colours
  std::shared_ptr<const ColorMap> pidColors;
  std::shared_ptr<const ColorMap> dbzColors;

  static TitanHistOptions fromParams(const Params &params);

  // a comma-separated column list, as the params spell it, and back
  static std::vector<std::string> splitColumns(const std::string &list);
  static std::string joinColumns(const std::vector<std::string> &columns);

};

#endif
