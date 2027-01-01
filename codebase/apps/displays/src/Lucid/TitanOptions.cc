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
// TitanOptions.cc
//
// EOL, NCAR, Boulder CO
//
// Dec 2026
//
/////////////////////////////////////////////////////////////

#include "TitanOptions.hh"
#include "Params.hh"

#include <cstdlib>

namespace {

TitanDisplayOptions::Extent extentFrom(Params::titan_extent_t extent)
{
  switch (extent) {
    case Params::TITAN_EXTENT_OFF: return TitanDisplayOptions::Extent::kOff;
    case Params::TITAN_EXTENT_ALL: return TitanDisplayOptions::Extent::kAll;
    default: return TitanDisplayOptions::Extent::kLimited;
  }
}

// a colour param; an unknown name keeps the default
void setColor(QColor &color, const char *name)
{
  QColor cc(name);
  if (cc.isValid()) {
    color = cc;
  }
}

} // namespace

TitanDisplayOptions TitanDisplayOptions::fromParams(const Params &params)
{
  TitanDisplayOptions opts;
  opts.show = params.titan_show;
  opts.scanSearchSecs = params.titan_scan_search_secs;
  switch (params.titan_shape) {
    case Params::TITAN_SHAPE_ELLIPSE: opts.shape = Shape::kEllipse; break;
    case Params::TITAN_SHAPE_RUNS: opts.shape = Shape::kRuns; break;
    case Params::TITAN_SHAPE_NODE: opts.shape = Shape::kNode; break;
    default: opts.shape = Shape::kPolygon; break;
  }
  opts.fill = params.titan_fill_shapes;
  opts.fillOpacity = params.titan_fill_opacity;
  opts.plotCurrent = params.titan_plot_current;
  opts.past = extentFrom(params.titan_past);
  opts.pastPeriodSecs = params.titan_past_period_secs;
  opts.future = extentFrom(params.titan_future);
  opts.futurePeriodSecs = params.titan_future_period_secs;
  opts.forecast = extentFrom(params.titan_forecast);
  opts.nForecastSteps = params.titan_n_forecast_steps;
  opts.forecastIntervalSecs = params.titan_forecast_interval_secs;
  opts.trackVectors = params.titan_plot_track_vectors;
  opts.forecastVectors = params.titan_plot_forecast_vectors;
  opts.setAnnotationSpec(params.titan_annotation);
  for (int ii = 0; ii < params.titan_annotation_choices_n; ii++) {
    const Params::titan_annotation_choice_t &cc =
      params._titan_annotation_choices[ii];
    AnnotationChoice choice;
    choice.spec = cc.name;
    choice.label = cc.label;
    // trimmed, and skipped if empty
    const char *ws = " \t";
    for (std::string *str : { &choice.spec, &choice.label }) {
      size_t first = str->find_first_not_of(ws);
      if (first == std::string::npos) {
        str->clear();
      } else {
        *str = str->substr(first, str->find_last_not_of(ws) - first + 1);
      }
    }
    if (!choice.spec.empty()) {
      opts.annotationChoices.push_back(choice);
    }
  }
  opts.annotationFontSize = params.titan_annotation_font_size;
  opts.nodeIconSize = params.titan_node_icon_size;
  opts.arrowHeadSize = params.titan_arrow_head_size;
  setColor(opts.currentColor, params.titan_current_color);
  setColor(opts.pastColor, params.titan_past_color);
  setColor(opts.futureColor, params.titan_future_color);
  setColor(opts.forecastColor, params.titan_forecast_color);
  setColor(opts.pastVectorColor, params.titan_past_vector_color);
  setColor(opts.futureVectorColor, params.titan_future_vector_color);
  setColor(opts.annotationColor, params.titan_annotation_color);
  opts.currentLineWidth = params.titan_current_line_width;
  opts.lineWidth = params.titan_line_width;
  switch (params.titan_track_type) {
    case Params::TITAN_TRACK_SIMPLE: opts.trackType = TrackType::kSimple; break;
    case Params::TITAN_TRACK_PARTIAL: opts.trackType = TrackType::kPartial; break;
    default: opts.trackType = TrackType::kComplex; break;
  }
  opts.partialPastSecs = params.titan_partial_past_secs;
  opts.partialFutureSecs = params.titan_partial_future_secs;
  opts.clickToSelect = params.titan_click_to_select;
  opts.tracksShown = params.titan_tracks_shown == Params::TITAN_TRACKS_SELECTED ?
    TracksShown::kSelected : TracksShown::kAll;
  opts.unselectedOpacity = params.titan_unselected_opacity;
  opts.selectedExtraWidth = params.titan_selected_extra_width;
  return opts;
}

std::string TitanDisplayOptions::annotationSpec(bool is2D) const
{
  if (!is2D) {
    return annotation;
  }
  return annotation + "[" + std::to_string(annotationIndex) + "]";
}

void TitanDisplayOptions::setAnnotationSpec(const std::string &spec)
{
  long index = -1;
  splitAnnotationSpec(spec, annotation, index);
  annotationIndex = index < 0 ? 0 : (size_t) index;
}

void TitanDisplayOptions::splitAnnotationSpec(const std::string &spec,
                                              std::string &name, long &index)
{
  name = spec;
  index = -1;
  size_t open = spec.find('[');
  if (open != std::string::npos && !spec.empty() && spec.back() == ']') {
    name = spec.substr(0, open);
    index = std::strtol(spec.c_str() + open + 1, nullptr, 10);
    if (index < 0) {
      index = 0;
    }
  }
}

TitanHistOptions TitanHistOptions::fromParams(const Params &params)
{
  TitanHistOptions opts;
  for (int ii = 0; ii < params.titan_hist_panels_n; ii++) {
    const Params::titan_hist_panel_t &pp = params._titan_hist_panels[ii];
    Panel panel;
    switch (pp.type) {
      case Params::TITAN_PANEL_TIME_HEIGHT:
        panel.type = PanelType::kTimeHeight; break;
      case Params::TITAN_PANEL_DISTRIBUTION:
        panel.type = PanelType::kDistribution; break;
      default:
        panel.type = PanelType::kTimeSeries; break;
    }
    panel.columns = splitColumns(pp.columns);
    panel.logScale = pp.log_scale;
    panel.traces = splitColumns(pp.traces);
    panel.scaleMin = pp.scale_min;
    panel.scaleMax = pp.scale_max;
    if (!panel.columns.empty()) {
      opts.panels.push_back(panel);
    }
  }
  switch (params.titan_hist_branches) {
    case Params::TITAN_BRANCHES_SIMPLE: opts.branches = Branches::kSimple; break;
    case Params::TITAN_BRANCHES_TOTAL: opts.branches = Branches::kTotal; break;
    default: opts.branches = Branches::kBoth; break;
  }
  opts.forecast = params.titan_hist_forecast;
  opts.legend = params.titan_hist_legend;
  opts.width = params.titan_hist_width;
  opts.height = params.titan_hist_height;
  return opts;
}

std::vector<std::string> TitanHistOptions::splitColumns(const std::string &list)
{
  std::vector<std::string> columns;
  std::string item;
  auto flush = [&]() {
    size_t aa = item.find_first_not_of(" \t");
    size_t bb = item.find_last_not_of(" \t");
    if (aa != std::string::npos) {
      columns.push_back(item.substr(aa, bb - aa + 1));
    }
    item.clear();
  };
  for (char cc : list) {
    if (cc == ',') {
      flush();
    } else {
      item += cc;
    }
  }
  flush();
  return columns;
}

std::string TitanHistOptions::joinColumns(const std::vector<std::string> &columns)
{
  std::string list;
  for (const auto &col : columns) {
    if (!list.empty()) {
      list += ", ";
    }
    list += col;
  }
  return list;
}
