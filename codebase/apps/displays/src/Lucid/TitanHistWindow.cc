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
// TitanHistWindow.cc
//
// The TITAN time-history window
//
// EOL, NCAR, Boulder CO
//
// Dec 2026
//
/////////////////////////////////////////////////////////////

#include "TitanHistWindow.hh"
#include "TitanManager.hh"
#include "TitanSelection.hh"
#include "TitanSnapshot.hh"

#include <qtplot/ColorMap.hh>

#include <algorithm>
#include <map>
#include <cmath>
#include <cstdlib>
#include <limits>

#include <QContextMenuEvent>
#include <QDialogButtonBox>
#include <QFileDialog>
#include <QInputDialog>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QSignalBlocker>
#include <QStatusBar>
#include <QVBoxLayout>

namespace {

// canvas layout, pixels
const int kHeaderHeight = 22;     // the title line
const int kTimeLabelsHeight = 24; // the time labels under the last panel
const int kPanelTopMargin = 16;   // the panel label
const int kPanelBottomMargin = 4;
const int kLeftMargin = 64;
const int kRightMargin = 12;
// for the colour scales and the class legends of time-height and
// distribution panels; all panels take it, to share the time axis
const int kWideRightMargin = 120;
// a family of more simple tracks than this gets one legend entry for
// them all: their colours repeat, so naming each would not help
const int kMaxLegendSimples = 6;

const char *kBackground = "black";
const char *kAxisColor = "white";
const char *kGridColor = "gray25";
const char *kTextColor = "white";
const char *kCurrentColor = "yellow";
const char *kTotalColor = "white";

std::string fmtTime(time_t tt, const char *format)
{
  struct tm tms;
  gmtime_r(&tt, &tms);
  char text[64];
  strftime(text, sizeof(text), format, &tms);
  return text;
}

// The family trace's legend: what the combining made of it.
std::string familyLabel(TitanCombine rule)
{
  switch (rule) {
    case TitanCombine::kSum: return "complex total";
    case TitanCombine::kMax: return "complex max";
    case TitanCombine::kMin: return "complex min";
    case TitanCombine::kLargest: return "complex: largest storm";
    default: return "complex mean (vol-wtd)";
  }
}

} // namespace

/////////////////////////////////////////////////////////////
// TitanHistCanvas

TitanHistCanvas::TitanHistCanvas(QWidget *parent) :
        QWidget(parent)
{
  setAttribute(Qt::WA_OpaquePaintEvent);
  setMinimumSize(300, 200);
}

void TitanHistCanvas::setHistory(std::shared_ptr<const TitanSnapshot> snap,
                                 const TitanTrackHistory &history,
                                 const std::string &title, time_t currentTime)
{
  // the history first, then the snapshot it points into, so the old
  // snapshot is not released while the old history still refers to it
  _history = history;
  _snap = std::move(snap);
  _title = title;
  _currentTime = currentTime;
  _layout();
  update();
}

void TitanHistCanvas::setOptions(const TitanHistOptions &opts)
{
  _opts = opts;
  _layout();
  update();
}

// One WorldPlot per panel, stacked: each gets the canvas width and an
// equal share of the height, through setWindowGeom's offsets; the last
// one also gets the room for the time labels, so the plot areas are
// the same height. The x limits are common: the track's life, with the
// forecast, padded a little.

void TitanHistCanvas::_layout()
{
  const size_t nPanels = _opts.panels.size();
  while (_plots.size() < nPanels) {
    _plots.push_back(std::make_unique<WorldPlot>());
  }
  _plots.resize(nPanels);
  if (nPanels == 0) {
    return;
  }

  _t0 = _history.empty() ? 0 : _history.startTime();
  double span = _history.empty() ? 3600.0 :
    (double) (_history.endTime() - _history.startTime());
  double pad = std::max(60.0, span * 0.02);
  double xMin = -pad, xMax = span + pad;

  const int width = std::max(1, this->width());
  // the wide right margin holds the colour scales and class legends of
  // the time-height and distribution panels, and the legends of the
  // time series panels, so the legends do not cover the lines
  const bool anyTimeSeries = std::any_of(
          _opts.panels.begin(), _opts.panels.end(),
          [](const TitanHistOptions::Panel &pp) {
            return pp.type == TitanHistOptions::PanelType::kTimeSeries;
          });
  const bool wide = (_opts.legend && anyTimeSeries) || std::any_of(
          _opts.panels.begin(), _opts.panels.end(),
          [](const TitanHistOptions::Panel &pp) {
            return pp.type != TitanHistOptions::PanelType::kTimeSeries;
          });
  _wideMargin = wide;
  const int avail = std::max((int) nPanels,
                             height() - kHeaderHeight - kTimeLabelsHeight);
  const int panelHeight = avail / (int) nPanels;
  for (size_t ii = 0; ii < nPanels; ii++) {
    WorldPlot &plot = *_plots[ii];
    const bool last = (ii == nPanels - 1);
    plot.setName("titan_hist_" + std::to_string(ii));
    plot.setPreserveAspectRatio(false);
    plot.setLeftMargin(kLeftMargin);
    plot.setRightMargin(wide ? kWideRightMargin : kRightMargin);
    plot.setTopMargin(kPanelTopMargin);
    plot.setBottomMargin(kPanelBottomMargin + (last ? kTimeLabelsHeight : 0));
    plot.setAxisTextMargin(4);
    plot.setXAxisTickLen(5);
    plot.setYAxisTickLen(5);
    plot.setYNTicksIdeal(std::max(2, panelHeight / 40));
    plot.setYAxisLabelsInside(false);
    plot.setXAxisLabelsInside(false);
    plot.setAxisLabelFontSize(8);
    plot.setTickValuesFontSize(8);
    plot.setBackgroundColor(kBackground);
    plot.setAxisLineColor(kAxisColor);
    plot.setAxisTextColor(kTextColor);
    plot.setGridColor(kGridColor);
    plot.setWindowGeom(width,
                       panelHeight + (last ? kTimeLabelsHeight : 0),
                       0, kHeaderHeight + (int) ii * panelHeight);
    plot.setWorldLimits(xMin, 0.0, xMax, 1.0);
  }
}

void TitanHistCanvas::resizeEvent(QResizeEvent *event)
{
  QWidget::resizeEvent(event);
  _layout();
}

int TitanHistCanvas::panelAt(const QPoint &pos) const
{
  for (size_t ii = 0; ii < _plots.size(); ii++) {
    const WorldPlot &plot = *_plots[ii];
    if (pos.y() >= plot.getYPixOffset() &&
        pos.y() < plot.getYPixOffset() + plot.getHeightPixels()) {
      return (int) ii;
    }
  }
  return -1;
}

QImage TitanHistCanvas::image()
{
  return grab().toImage();
}

void TitanHistCanvas::paintEvent(QPaintEvent *)
{
  QPainter painter(this);
  painter.fillRect(rect(), QColor(kBackground));
  painter.setRenderHint(QPainter::Antialiasing, true);

  QFont font(painter.font());
  font.setPointSizeF(9);
  font.setBold(true);
  painter.setFont(font);
  painter.setPen(QColor(kTextColor));
  const QRect header(kLeftMargin, 0, width() - kLeftMargin - kRightMargin,
                     kHeaderHeight);

  if (_history.empty() || _plots.empty()) {
    painter.drawText(header, Qt::AlignLeft | Qt::AlignVCenter,
                     _title.empty() ? "No track selected" : _title.c_str());
    if (_plots.empty()) {
      painter.drawText(rect(), Qt::AlignCenter,
                       "No panels: use Panels > Add panel");
    }
    return;
  }
  painter.drawText(header, Qt::AlignLeft | Qt::AlignVCenter, _title.c_str());

  for (size_t ii = 0; ii < _plots.size(); ii++) {
    _drawPanel(painter, ii);
  }

  // the current scan, across every panel
  if (_currentTime != 0) {
    const WorldPlot &top = *_plots.front();
    const WorldPlot &bottom = *_plots.back();
    double xx = top.getXPixel((double) (_currentTime - _t0));
    if (xx >= top.getXMinPixel() && xx <= top.getXMaxPixel()) {
      painter.setPen(QPen(QColor(kCurrentColor), 1));
      painter.drawLine(QLineF(xx, top.getYMaxPixel(), xx,
                              bottom.getYMinPixel()));
    }
  }
}

// One trace as a line through its points, broken at missing values
// (and, on a log scale, at values <= 0), with a dot at each scan.

void TitanHistCanvas::_drawTrace(QPainter &painter, const WorldPlot &plot,
                                 const std::vector<time_t> &times,
                                 const std::vector<double> &values,
                                 bool logScale, const QPen &pen) const
{
  QPainterPath path;
  std::vector<QPointF> points;
  bool penDown = false;
  for (size_t ii = 0; ii < times.size() && ii < values.size(); ii++) {
    double vv = values[ii];
    if (logScale) {
      vv = vv > 0.0 ? log10(vv) : std::numeric_limits<double>::quiet_NaN();
    }
    if (!std::isfinite(vv)) {
      penDown = false;
      continue;
    }
    QPointF pt(plot.getXPixel((double) (times[ii] - _t0)), plot.getYPixel(vv));
    if (penDown) {
      path.lineTo(pt);
    } else {
      path.moveTo(pt);
      penDown = true;
    }
    points.push_back(pt);
  }
  painter.setPen(pen);
  painter.setBrush(Qt::NoBrush);
  painter.drawPath(path);
  if (pen.style() == Qt::SolidLine) {
    painter.setBrush(pen.color());
    painter.setPen(Qt::NoPen);
    const double radius = std::max(1.5, pen.widthF());
    for (const QPointF &pt : points) {
      painter.drawEllipse(pt, radius, radius);
    }
    painter.setBrush(Qt::NoBrush);
  }
}

// A time-series panel: the traces of its columns. With one column, a trace per
// simple track in its own colour and the family in white; with
// several, a colour per column, the simple tracks thin and the family
// thick. Forecasts dashed, in the colour of their trace.

void TitanHistCanvas::_drawTimeSeries(QPainter &painter, size_t index)
{
  WorldPlot &plot = *_plots[index];
  const TitanHistOptions::Panel &panel = _opts.panels[index];
  const bool logScale = panel.logScale;
  const bool lastPanel = (index == _plots.size() - 1);
  const bool multi = _history.nSimples() > 1;
  const bool showSimples =
    !multi || _opts.branches != TitanHistOptions::Branches::kTotal;
  const bool showFamily =
    multi && _opts.branches != TitanHistOptions::Branches::kSimple;
  const bool oneColumn = panel.columns.size() == 1;

  struct Line {
    const std::vector<time_t> *times;
    const std::vector<double> *values;
    QPen pen;
  };
  std::vector<TitanHistorySeries> series;
  for (const std::string &spec : panel.columns) {
    series.push_back(_history.series(spec));
  }
  std::vector<Line> lines;
  std::vector<LegendItem> legend;
  bool anyForecast = false;

  for (size_t icol = 0; icol < series.size(); icol++) {
    const TitanHistorySeries &ser = series[icol];
    if (!ser.found) {
      continue;
    }
    const QColor colColor = _paletteColor(icol);
    auto add = [&](const TitanTrace &trace, QPen pen) {
      lines.push_back({&trace.times, &trace.values, pen});
      if (_opts.forecast && !trace.fcastTimes.empty()) {
        QPen fpen(pen);
        fpen.setStyle(Qt::DashLine);
        lines.push_back({&trace.fcastTimes, &trace.fcastValues, fpen});
        anyForecast = true;
      }
    };
    if (showSimples) {
      int nShown = 0;
      for (const TitanTrace &trace : ser.simples) {
        QColor color = oneColumn ? _simpleColor(trace.simpleNum) : colColor;
        double width = multi ? 1.5 : 2.0;
        if (!oneColumn && multi) {
          color.setAlpha(170);
          width = 1.0;
        }
        add(trace, QPen(color, width));
        nShown++;
      }
      if (oneColumn && multi) {
        if (nShown <= kMaxLegendSimples) {
          for (const TitanTrace &trace : ser.simples) {
            legend.push_back({"simple " + std::to_string(trace.simpleNum),
                              QPen(_simpleColor(trace.simpleNum), 2)});
          }
        } else {
          legend.push_back({std::to_string(nShown) + " simple tracks",
                            QPen(_paletteColor(0), 2)});
        }
      }
    }
    if (showFamily) {
      QColor color = oneColumn ? QColor(kTotalColor) : colColor;
      add(ser.family, QPen(color, 2.5));
      if (oneColumn) {
        legend.push_back({familyLabel(ser.combine), QPen(color, 2.5)});
      }
    }
    if (!oneColumn) {
      std::string label = ser.label;
      if (!ser.units.empty()) {
        label += " (" + ser.units + ")";
      }
      legend.push_back({label, QPen(colColor, 2.5)});
    }
  }
  if (anyForecast) {
    QPen fpen(QColor("gray"), 2, Qt::DashLine);
    legend.push_back({"forecast", fpen});
  }

  // y limits from every value drawn
  double vMin = std::numeric_limits<double>::infinity();
  double vMax = -vMin;
  for (const Line &line : lines) {
    for (double vv : *line.values) {
      if (logScale) {
        if (!(vv > 0.0)) continue;
        vv = log10(vv);
      }
      if (std::isfinite(vv)) {
        vMin = std::min(vMin, vv);
        vMax = std::max(vMax, vv);
      }
    }
  }
  double yMin = 0.0, yMax = 1.0;
  if (!panel.autoScale()) {
    yMin = panel.scaleMin;
    yMax = panel.scaleMax;
    if (logScale) {
      yMin = log10(std::max(1.0e-6, yMin));
      yMax = log10(std::max(1.0e-5, yMax));
      if (yMax <= yMin) yMax = yMin + 1.0;
    }
  } else if (std::isfinite(vMin)) {
    if (logScale) {
      // from the decade below the smallest value, to just above the
      // largest
      yMin = floor(vMin);
      yMax = std::max(yMin + 1.0, vMax + 0.05 * (vMax - yMin));
    } else {
      // all positive and summed or counted: start from zero
      bool fromZero = vMin >= 0.0 && !series.empty() &&
        std::all_of(series.begin(), series.end(), [](const TitanHistorySeries &ss) {
          return ss.combine == TitanCombine::kSum;
        });
      double range = vMax - vMin;
      if (range <= 0.0) {
        range = std::max(1.0, fabs(vMax) * 0.1);
      }
      yMin = fromZero ? 0.0 : vMin - range * 0.05;
      yMax = vMax + range * 0.05;
    }
  }
  plot.setWorldLimitsY(yMin, yMax);

  // axes
  std::string units;
  for (const auto &ser : series) {
    if (ser.found && !ser.units.empty() && units.find(ser.units) == std::string::npos) {
      units += (units.empty() ? "" : ", ") + ser.units;
    }
  }
  if (logScale) {
    plot.drawAxisLeftLog10(painter, "", true);
  } else {
    plot.drawAxisLeft(painter, "", true, true, true, true);
  }
  _drawFrame(painter, plot, lastPanel, true);

  // the traces
  painter.save();
  plot.setClippingOn(painter);
  for (const Line &line : lines) {
    _drawTrace(painter, plot, *line.times, *line.values, logScale, line.pen);
  }
  plot.setClippingOff(painter);
  painter.restore();

  // the panel label, above the plot: the columns, units and rule
  std::string label;
  for (const auto &ser : series) {
    if (!label.empty()) {
      label += ", ";
    }
    label += ser.label;
    if (!ser.found) {
      label += " (not in the files)";
    } else if (oneColumn) {
      if (!ser.units.empty()) {
        label += " (" + ser.units + ")";
      }
      if (multi) {
        label += std::string(" - complex: ") + titanCombineLabel(ser.combine);
      }
    }
  }
  if (!oneColumn && !units.empty()) {
    label += "  [" + units + "]";
  }
  if (logScale) {
    label += "  (log scale)";
  }
  _drawPanelLabel(painter, plot, label);
  if (_opts.legend) {
    _drawLegend(painter, plot, legend, _wideMargin);
  }
}

void TitanHistCanvas::_drawPanel(QPainter &painter, size_t index)
{
  switch (_opts.panels[index].type) {
    case TitanHistOptions::PanelType::kTimeHeight:
      _drawTimeHeight(painter, index);
      break;
    case TitanHistOptions::PanelType::kDistribution:
      _drawDistribution(painter, index);
      break;
    default:
      _drawTimeSeries(painter, index);
      break;
  }
}

// the time axis (labelled under the last panel; grid lines unless
// over an image) and the frame
void TitanHistCanvas::_drawFrame(QPainter &painter, WorldPlot &plot,
                                 bool lastPanel, bool grid)
{
  plot.drawTimeAxisBottom(painter, _t0, lastPanel, grid);
  painter.save();
  painter.setPen(QColor(kAxisColor));
  painter.drawLine(QLineF(plot.getXMinPixel(), plot.getYMaxPixel(),
                          plot.getXMaxPixel(), plot.getYMaxPixel()));
  painter.drawLine(QLineF(plot.getXMaxPixel(), plot.getYMaxPixel(),
                          plot.getXMaxPixel(), plot.getYMinPixel()));
  painter.restore();
}

// the panel's label, above its plot
void TitanHistCanvas::_drawPanelLabel(QPainter &painter, const WorldPlot &plot,
                                      const std::string &label)
{
  painter.save();
  QFont font(painter.font());
  font.setPointSizeF(8);
  font.setBold(true);
  painter.setFont(font);
  painter.setPen(QColor(kTextColor));
  painter.drawText(QRectF(plot.getXMinPixel(), plot.getYPixOffset(),
                          plot.getXMaxPixel() - plot.getXMinPixel(),
                          kPanelTopMargin),
                   Qt::AlignLeft | Qt::AlignVCenter, label.c_str());
  painter.restore();
}

// A legend over a dark box: inside the plot at the top right, or in
// the right margin. A line sample, or a filled swatch for an item
// with a fill colour. Inside the plot it is left out if it would
// cover more than half the plot; in the margin, the items that do not
// fit are left out, and the last line says how many.

void TitanHistCanvas::_drawLegend(QPainter &painter, const WorldPlot &plot,
                                  std::vector<LegendItem> items,
                                  bool inMargin)
{
  if (items.empty()) {
    return;
  }
  painter.save();
  QFont font(painter.font());
  font.setPointSizeF(8);
  font.setBold(false);
  painter.setFont(font);
  QFontMetrics fm(font);
  const int sample = inMargin ? 12 : 18, gap = 4, lineHt = fm.height();
  const double plotHt = plot.getYMinPixel() - plot.getYMaxPixel();
  if (inMargin) {
    // a label too wide for the margin is split before its units,
    // " (...)", which go on a line of their own
    const int textRoom = kWideRightMargin - 5 * gap - sample;
    std::vector<LegendItem> split;
    for (const auto &item : items) {
      size_t pos = item.label.rfind(" (");
      if (fm.horizontalAdvance(item.label.c_str()) > textRoom &&
          pos != std::string::npos && pos > 0) {
        split.push_back({item.label.substr(0, pos), item.pen, item.fill});
        split.push_back({item.label.substr(pos + 1), QPen(Qt::NoPen),
                         QColor()});
      } else {
        split.push_back(item);
      }
    }
    items.swap(split);
    const int maxLines = std::max(1, (int) ((plotHt - 2 * gap) / lineHt));
    if ((int) items.size() > maxLines) {
      const size_t nLeft = items.size() - (maxLines - 1);
      items.resize(maxLines - 1);
      items.push_back({"+ " + std::to_string(nLeft) + " more", QPen(Qt::NoPen),
                       QColor()});
    }
  }
  int textWidth = 0;
  for (const auto &item : items) {
    textWidth = std::max(textWidth, fm.horizontalAdvance(item.label.c_str()));
  }
  const int boxWidth = inMargin ? kWideRightMargin - 2 * gap :
    sample + 3 * gap + textWidth + 4;
  const int boxHeight = (int) items.size() * lineHt + 2 * gap;
  QRectF box(inMargin ? plot.getXMaxPixel() + gap :
             plot.getXMaxPixel() - boxWidth - 4,
             plot.getYMaxPixel() + (inMargin ? 0 : 4), boxWidth, boxHeight);
  if (!inMargin && box.height() >= 0.5 * plotHt) {
    painter.restore();
    return;
  }
  if (!inMargin) {
    QColor fill(kBackground);
    fill.setAlpha(190);
    painter.fillRect(box, fill);
  }
  for (size_t ii = 0; ii < items.size(); ii++) {
    double yy = box.top() + gap + ii * lineHt + lineHt / 2.0;
    if (items[ii].fill.isValid()) {
      painter.fillRect(QRectF(box.left() + gap, yy - lineHt / 2.0 + 1,
                              sample, lineHt - 2), items[ii].fill);
    } else if (items[ii].pen.style() != Qt::NoPen) {
      painter.setPen(items[ii].pen);
      painter.drawLine(QLineF(box.left() + gap, yy,
                              box.left() + gap + sample, yy));
    }
    painter.setPen(QColor(kTextColor));
    painter.drawText(QRectF(box.left() + 2 * gap + sample, yy - lineHt / 2.0,
                            box.width() - 3 * gap - sample, lineHt),
                     Qt::AlignLeft | Qt::AlignVCenter,
                     fm.elidedText(items[ii].label.c_str(), Qt::ElideRight,
                                   (int) box.width() - 3 * gap - sample));
  }
  painter.restore();
}

// The x extent of each scan's column in a time-height or distribution
// panel: halfway to the neighbouring scans, the ends as wide as their
// neighbour's half interval. A gap much longer than usual (a missed
// scan) is not filled: the columns either side keep the usual width.

std::vector<std::pair<double, double>>
  TitanHistCanvas::_cellEdges(const std::vector<time_t> &times) const
{
  std::vector<std::pair<double, double>> edges;
  const size_t nn = times.size();
  if (nn == 0) {
    return edges;
  }
  std::vector<double> diffs;
  for (size_t ii = 1; ii < nn; ii++) {
    diffs.push_back((double) (times[ii] - times[ii - 1]));
  }
  double usual = 300.0;
  if (!diffs.empty()) {
    std::vector<double> sorted = diffs;
    std::nth_element(sorted.begin(), sorted.begin() + sorted.size() / 2,
                     sorted.end());
    usual = sorted[sorted.size() / 2];
  }
  auto halfGap = [&](size_t ii) {   // half the gap after scan ii
    double gap = diffs[ii];
    return gap > 2.5 * usual ? usual / 2.0 : gap / 2.0;
  };
  for (size_t ii = 0; ii < nn; ii++) {
    double xx = (double) (times[ii] - _t0);
    double left = ii > 0 ? halfGap(ii - 1) : (nn > 1 ? halfGap(0) : usual / 2.0);
    double right = ii + 1 < nn ? halfGap(ii) :
      (nn > 1 ? halfGap(nn - 2) : usual / 2.0);
    edges.push_back({xx - left, xx + right});
  }
  return edges;
}

// A colour ramp for values, from dark blue through cyan, green and
// yellow to red and dark red: distinct steps that read as an order,
// and visible on black.

QColor TitanHistCanvas::_rampColor(double frac)
{
  static const QColor stops[] = {
    QColor(48, 18, 140), QColor(40, 90, 230), QColor(30, 180, 230),
    QColor(40, 200, 120), QColor(150, 220, 40), QColor(250, 220, 40),
    QColor(250, 140, 30), QColor(220, 40, 30), QColor(140, 10, 20)
  };
  const int nStops = sizeof(stops) / sizeof(stops[0]);
  frac = std::min(1.0, std::max(0.0, frac));
  double pos = frac * (nStops - 1);
  int i0 = std::min(nStops - 2, (int) floor(pos));
  double ww = pos - i0;
  const QColor &aa = stops[i0], &bb = stops[i0 + 1];
  return QColor((int) (aa.red() + ww * (bb.red() - aa.red())),
                (int) (aa.green() + ww * (bb.green() - aa.green())),
                (int) (aa.blue() + ww * (bb.blue() - aa.blue())));
}

// a colour scale in the right margin, for the values minVal to maxVal
void TitanHistCanvas::_drawColorScale(QPainter &painter, const WorldPlot &plot,
                                      double minVal, double maxVal,
                                      const std::string &units)
{
  painter.save();
  const double top = plot.getYMaxPixel(), bottom = plot.getYMinPixel();
  const double left = plot.getXMaxPixel() + 8, width = 12;
  const int nSteps = 64;
  for (int ii = 0; ii < nSteps; ii++) {
    double y0 = bottom - (bottom - top) * (ii + 1) / nSteps;
    double y1 = bottom - (bottom - top) * ii / nSteps;
    painter.fillRect(QRectF(left, y0, width, y1 - y0 + 0.5),
                     _rampColor((ii + 0.5) / nSteps));
  }
  QFont font(painter.font());
  font.setPointSizeF(8);
  painter.setFont(font);
  painter.setPen(QColor(kTextColor));
  QFontMetrics fm(font);
  int nTicks = std::max(2, (int) ((bottom - top) / (fm.height() * 1.6)));
  std::vector<double> ticks =
    WorldPlot::linearTicks(minVal, maxVal, std::min(nTicks, 7));
  for (double tick : ticks) {
    if (tick < minVal || tick > maxVal) {
      continue;
    }
    double yy = bottom - (bottom - top) * (tick - minVal) / (maxVal - minVal);
    painter.drawLine(QLineF(left + width, yy, left + width + 3, yy));
    QString text = QString::number(tick, 'g', 4);
    painter.drawText(QRectF(left + width + 5, yy - fm.height() / 2.0,
                            kWideRightMargin - width - 14, fm.height()),
                     Qt::AlignLeft | Qt::AlignVCenter, text);
  }
  if (!units.empty()) {
    painter.drawText(QRectF(left, plot.getYPixOffset(), kWideRightMargin - 8,
                            kPanelTopMargin),
                     Qt::AlignLeft | Qt::AlignVCenter, units.c_str());
  }
  painter.restore();
}

// The colour of a value from a field's colour map (as the main window
// draws that field): clamped to the map's range.
QColor TitanHistCanvas::_mapColor(const ColorMap &cmap, double val)
{
  int rr = 0, gg = 0, bb = 0;
  cmap.dataColor(val, rr, gg, bb);
  return QColor(rr, gg, bb);
}

// The dBZ colour map from the main window, for values in dBZ, when
// titan_hist_dbz_color_field names one; else null, for the ramp.
const ColorMap *TitanHistCanvas::_dbzMap(const std::string &units) const
{
  if (_opts.dbzColors && units == "dBZ") {
    return _opts.dbzColors.get();
  }
  return nullptr;
}

// A colour scale in the right margin from a field's colour map: the
// map's entries in order, each its share of the map's range, with
// ticks along it.
void TitanHistCanvas::_drawMapScale(QPainter &painter, const WorldPlot &plot,
                                    const ColorMap &cmap,
                                    const std::string &units)
{
  const double minVal = cmap.rangeMin(), maxVal = cmap.rangeMax();
  if (!(maxVal > minVal)) {
    return;
  }
  painter.save();
  const double top = plot.getYMaxPixel(), bottom = plot.getYMinPixel();
  const double left = plot.getXMaxPixel() + 8, width = 12;
  auto yOf = [&](double val) {
    return bottom - (bottom - top) * (val - minVal) / (maxVal - minVal);
  };
  for (const auto &entry : cmap.getEntries()) {
    double y0 = yOf(std::min(maxVal, entry.maxVal));
    double y1 = yOf(std::max(minVal, entry.minVal));
    if (y1 > y0) {
      painter.fillRect(QRectF(left, y0, width, y1 - y0 + 0.5),
                       QColor(entry.red, entry.green, entry.blue));
    }
  }
  QFont font(painter.font());
  font.setPointSizeF(8);
  painter.setFont(font);
  painter.setPen(QColor(kTextColor));
  QFontMetrics fm(font);
  int nTicks = std::max(2, (int) ((bottom - top) / (fm.height() * 1.6)));
  std::vector<double> ticks =
    WorldPlot::linearTicks(minVal, maxVal, std::min(nTicks, 7));
  for (double tick : ticks) {
    if (tick < minVal || tick > maxVal) {
      continue;
    }
    double yy = yOf(tick);
    if (!units.empty() && yy - fm.height() / 2.0 < top - 2) {
      // would overlap the units, above the scale
      continue;
    }
    painter.drawLine(QLineF(left + width, yy, left + width + 3, yy));
    QString text = QString::number(tick, 'g', 4);
    painter.drawText(QRectF(left + width + 5, yy - fm.height() / 2.0,
                            kWideRightMargin - width - 14, fm.height()),
                     Qt::AlignLeft | Qt::AlignVCenter, text);
  }
  if (!units.empty()) {
    painter.drawText(QRectF(left, plot.getYPixOffset(), kWideRightMargin - 8,
                            kPanelTopMargin),
                     Qt::AlignLeft | Qt::AlignVCenter, units.c_str());
  }
  painter.restore();
}

// A time-height panel: the family's layer column as a colour image of
// time (a column per scan) against height (a cell per layer), with a
// colour scale; traces of storm columns (heights) over it, each with a
// dark edge so it shows on any colour.

void TitanHistCanvas::_drawTimeHeight(QPainter &painter, size_t index)
{
  WorldPlot &plot = *_plots[index];
  const TitanHistOptions::Panel &panel = _opts.panels[index];
  const bool lastPanel = (index == _plots.size() - 1);
  const std::string spec = panel.columns.empty() ? "" : panel.columns[0];
  TitanTimeHeight th = _history.timeHeight(spec);
  std::vector<TitanHistorySeries> traces;
  for (const std::string &tspec : panel.traces) {
    traces.push_back(_history.series(tspec));
  }

  // heights: the layers and the traces
  double zLow = std::numeric_limits<double>::infinity(), zHigh = -zLow;
  if (th.found && th.nLevels > 0) {
    zLow = th.zMin - th.dz / 2.0;
    zHigh = th.zMin + (th.nLevels - 0.5) * th.dz;
  }
  for (const auto &tr : traces) {
    for (double vv : tr.family.values) {
      if (std::isfinite(vv)) {
        zLow = std::min(zLow, vv);
        zHigh = std::max(zHigh, vv);
      }
    }
  }
  if (!std::isfinite(zLow)) {
    zLow = 0.0;
    zHigh = 1.0;
  }
  double zPad = std::max(0.25, (zHigh - zLow) * 0.03);
  plot.setWorldLimitsY(std::max(0.0, zLow - zPad), zHigh + zPad);

  // a column of category codes (pid_dominant, pid_dominant_group):
  // a colour per category, and a legend of the categories that occur,
  // in place of the colour scale
  const bool categorical = !th.categories.empty();
  // a dBZ column, with the main window's dBZ map in place of the ramp
  const ColorMap *dbzMap = categorical ? nullptr : _dbzMap(th.units);
  std::vector<bool> occurs(th.categories.size(), false);
  auto categoryIndex = [&](double vv) -> int {
    const int icode = (int) std::lround(vv);
    for (size_t ic = 0; ic < th.categories.size(); ic++) {
      if (th.categories[ic].code == icode) {
        return (int) ic;
      }
    }
    return -1;
  };

  // the colour range: as set, or the data's
  double vMin = std::numeric_limits<double>::infinity(), vMax = -vMin;
  for (double vv : th.values) {
    if (std::isfinite(vv)) {
      vMin = std::min(vMin, vv);
      vMax = std::max(vMax, vv);
    }
  }
  if (!panel.autoScale()) {
    vMin = panel.scaleMin;
    vMax = panel.scaleMax;
  } else if (!std::isfinite(vMin)) {
    vMin = 0.0;
    vMax = 1.0;
  } else if (vMax <= vMin) {
    vMax = vMin + 1.0;
  }

  plot.drawAxisLeft(painter, "", true, true, true, true);

  painter.save();
  plot.setClippingOn(painter);
  painter.setRenderHint(QPainter::Antialiasing, false);
  std::vector<std::pair<double, double>> edges = _cellEdges(th.times);
  for (size_t it = 0; it < th.times.size(); it++) {
    // whole pixels, the edge shared with the neighbour rounded the
    // same way, so that neighbouring cells meet without a gap
    int x0 = (int) lround(plot.getXPixel(edges[it].first));
    int x1 = (int) lround(plot.getXPixel(edges[it].second));
    for (int iz = 0; iz < th.nLevels; iz++) {
      double vv = th.at(it, iz);
      if (!std::isfinite(vv)) {
        continue;
      }
      double zc = th.zMin + iz * th.dz;
      int y0 = (int) lround(plot.getYPixel(zc + th.dz / 2.0));
      int y1 = (int) lround(plot.getYPixel(zc - th.dz / 2.0));
      QColor color;
      if (categorical) {
        const int ic = categoryIndex(vv);
        if (ic < 0) {
          // a code not in the table: grey
          color = QColor("gray50");
        } else {
          occurs[ic] = true;
          color = _categoryColor(th.categoryKind, th.categories[ic],
                                 (size_t) ic);
        }
      } else if (dbzMap) {
        color = _mapColor(*dbzMap, vv);
      } else {
        color = _rampColor((vv - vMin) / (vMax - vMin));
      }
      painter.fillRect(QRect(x0, y0, std::max(1, x1 - x0), std::max(1, y1 - y0)),
                       color);
    }
  }
  painter.setRenderHint(QPainter::Antialiasing, true);
  static const char *traceColors[] = {
    "white", "#e0e0e0", "magenta", "#80ff80", "#ffd0ff", "black" };
  auto tracePen = [&](size_t itr) {
    QColor color(traceColors[itr % (sizeof(traceColors) / sizeof(traceColors[0]))]);
    Qt::PenStyle style = (itr % 2 == 1) ? Qt::DashLine : Qt::SolidLine;
    return QPen(color, 1.5, style);
  };
  // the traces' legend is drawn before the traces, so that the traces
  // are drawn over it where they cross
  if (_opts.legend) {
    std::vector<LegendItem> legend;
    for (size_t itr = 0; itr < traces.size(); itr++) {
      if (traces[itr].found) {
        legend.push_back({traces[itr].label, tracePen(itr), QColor()});
      }
    }
    _drawLegend(painter, plot, legend, false);
  }
  for (size_t itr = 0; itr < traces.size(); itr++) {
    const TitanHistorySeries &tr = traces[itr];
    if (!tr.found) {
      continue;
    }
    QPen pen = tracePen(itr);
    QPen edge(QColor(0, 0, 0, 200), 3.5, pen.style());
    _drawTrace(painter, plot, tr.family.times, tr.family.values, false, edge);
    _drawTrace(painter, plot, tr.family.times, tr.family.values, false, pen);
  }
  plot.setClippingOff(painter);
  painter.restore();

  _drawFrame(painter, plot, lastPanel, false);
  if (th.found && categorical) {
    // the categories that occur, in table order, top down
    std::vector<LegendItem> classes;
    for (size_t ic = 0; ic < th.categories.size(); ic++) {
      if (occurs[ic]) {
        classes.push_back({ _categoryLabel(th.categoryKind,
                                           th.categories[ic]),
                            QPen(Qt::NoPen),
                            _categoryColor(th.categoryKind,
                                           th.categories[ic], ic) });
      }
    }
    _drawLegend(painter, plot, classes, true);
  } else if (th.found && dbzMap) {
    _drawMapScale(painter, plot, *dbzMap, th.units);
  } else if (th.found) {
    _drawColorScale(painter, plot, vMin, vMax, th.units);
  }

  std::string label = th.label;
  if (!th.found) {
    label += " (no such layer property)";
  } else {
    if (!th.units.empty() && !categorical) {
      label += " (" + th.units + ")";
    }
    label += " by height (km MSL)";
    if (_history.nSimples() > 1) {
      label += std::string(" - complex: ") + titanCombineLabel(th.combine);
    }
  }
  _drawPanelLabel(painter, plot, label);
}

// A stacked-distribution panel: at each scan, a column of the
// fractions of the family's volume in each bin or class, stacked from
// zero. Ordered bins (histograms) take colours from the ramp, low to
// high, with the bin edges in the legend; classes take the qualitative
// palette.

void TitanHistCanvas::_drawDistribution(QPainter &painter, size_t index)
{
  WorldPlot &plot = *_plots[index];
  const TitanHistOptions::Panel &panel = _opts.panels[index];
  const bool lastPanel = (index == _plots.size() - 1);
  const std::string spec = panel.columns.empty() ? "" : panel.columns[0];
  TitanDistribution dist = _history.distribution(spec);
  const size_t nBins = dist.binLabels.size();

  double sumMax = 0.0;
  for (const auto &fr : dist.fractions) {
    double sum = 0.0;
    for (double vv : fr) {
      if (std::isfinite(vv) && vv > 0.0) sum += vv;
    }
    sumMax = std::max(sumMax, sum);
  }
  plot.setWorldLimitsY(0.0, std::max(1.0, sumMax));

  // the main window's colours: the PID map for the PID classes (by
  // code), the dBZ map for the dBZ histogram (at each bin's centre)
  const bool classes = dist.binCategories.size() == nBins && nBins > 0;
  const ColorMap *dbzMap =
    (dist.binWidth > 0.0) ? _dbzMap(dist.binUnits) : nullptr;
  auto binColor = [&](size_t ib) {
    if (classes) {
      return _categoryColor(dist.categoryKind, dist.binCategories[ib], ib);
    }
    if (dbzMap) {
      return _mapColor(*dbzMap,
                       atof(dist.binLabels[ib].c_str()) + dist.binWidth / 2.0);
    }
    if (dist.ordered) {
      return _rampColor(nBins > 1 ? (double) ib / (nBins - 1) : 0.5);
    }
    return _paletteColor(ib);
  };

  plot.drawAxisLeft(painter, "", true, true, true, true);

  painter.save();
  plot.setClippingOn(painter);
  painter.setRenderHint(QPainter::Antialiasing, false);
  std::vector<std::pair<double, double>> edges = _cellEdges(dist.times);
  for (size_t it = 0; it < dist.times.size(); it++) {
    int x0 = (int) lround(plot.getXPixel(edges[it].first));
    int x1 = (int) lround(plot.getXPixel(edges[it].second));
    // a pixel's gap between the columns, so each scan reads as one
    if (x1 - x0 > 4) {
      x1 -= 1;
    }
    double base = 0.0;
    for (size_t ib = 0; ib < nBins; ib++) {
      double vv = dist.fractions[it][ib];
      if (!std::isfinite(vv) || vv <= 0.0) {
        continue;
      }
      int y0 = (int) lround(plot.getYPixel(base + vv));
      int y1 = (int) lround(plot.getYPixel(base));
      if (y1 > y0) {
        painter.fillRect(QRect(x0, y0, std::max(1, x1 - x0), y1 - y0),
                         binColor(ib));
      }
      base += vv;
    }
  }
  painter.setRenderHint(QPainter::Antialiasing, true);
  plot.setClippingOff(painter);
  painter.restore();

  _drawFrame(painter, plot, lastPanel, false);

  // The legend in the margin: top bin first, as the columns stack;
  // only the bins with some volume in the history, so a column of
  // many classes lists those that occur.
  std::vector<bool> occurs(nBins, false);
  for (const auto &fr : dist.fractions) {
    for (size_t ib = 0; ib < nBins; ib++) {
      if (std::isfinite(fr[ib]) && fr[ib] > 0.001) {
        occurs[ib] = true;
      }
    }
  }
  std::vector<LegendItem> legend;
  for (size_t ii = nBins; ii > 0; ii--) {
    const size_t ib = ii - 1;
    if (!occurs[ib]) {
      continue;
    }
    std::string text = classes ?
      _categoryLabel(dist.categoryKind, dist.binCategories[ib]) :
      dist.binLabels[ib];
    if (dist.ordered) {
      text = (ib + 1 < nBins) ? text + " to " + dist.binLabels[ib + 1] :
        "> " + text;
      if (!dist.binUnits.empty()) {
        text += " " + dist.binUnits;
      }
    }
    legend.push_back({text, QPen(Qt::NoPen), binColor(ib)});
  }
  _drawLegend(painter, plot, legend, true);

  std::string label = dist.label;
  if (!dist.found) {
    label += " (not a 2-D property in the files)";
  } else {
    label += " - fraction of the volume";
    if (_history.nSimples() > 1) {
      label += " (complex)";
    }
  }
  _drawPanelLabel(painter, plot, label);
}

// A simple track keeps its colour across panels and redraws: chosen
// by its place among the track's simple tracks, which does not change
// while the track is selected (a partial track may gain or lose some).

QColor TitanHistCanvas::_simpleColor(int simpleNum) const
{
  std::vector<int> nums = _history.simpleNums();
  auto it = std::lower_bound(nums.begin(), nums.end(), simpleNum);
  return _paletteColor(it == nums.end() ? 0 : (size_t) (it - nums.begin()));
}

// The colour of a category: fixed for the PID classes and groups (as
// TitanDP's default pid_classes labels them), so a class looks the same
// in every panel and track: liquid in blues, ice in pale cyan and
// purple, mixed phase in yellows, graupel orange, hail red. Any other
// label takes a colour by its place in the table, from a palette of
// 20 that does not repeat for the PID table.
QColor TitanHistCanvas::_fixedCategoryColor(const std::string &label,
                                            size_t index)
{
  static const std::map<std::string, const char *> kFixed = {
    // PID classes
    { "cloud", "#9e9e9e" },
    { "drizzle", "#b3e5fc" },
    { "light_rain", "#4fc3f7" },
    { "moderate_rain", "#1e88e5" },
    { "heavy_rain", "#5c6bc0" },
    { "hail", "#e53935" },
    { "rain_hail_mixture", "#f06292" },
    { "graupel_small_hail", "#ff9800" },
    { "graupel_rain", "#ffd54f" },
    { "dry_snow", "#e0f7fa" },
    { "wet_snow", "#80deea" },
    { "ice_crystals", "#ce93d8" },
    { "irreg_ice_crystals", "#9575cd" },
    { "supercooled_drops", "#66bb6a" },
    // PID groups
    { "liquid", "#1e88e5" },
    { "ice", "#80deea" },
    { "mixed", "#ffd54f" },
    { "graupel", "#ff9800" },
  };
  auto it = kFixed.find(label);
  if (it != kFixed.end()) {
    return QColor(it->second);
  }
  static const char *colors[] = {
    "#4fc3f7", "#ffb74d", "#81c784", "#e57373", "#ba68c8",
    "#fff176", "#4db6ac", "#f06292", "#a1887f", "#9fa8da",
    "#aed581", "#ff8a65", "#90a4ae", "#ce93d8", "#80deea",
    "#ffd54f", "#bcaaa4", "#c5e1a5", "#ef9a9a", "#b39ddb"
  };
  return QColor(colors[index % (sizeof(colors) / sizeof(colors[0]))]);
}

// The colour of a category, as the main window draws it when
// titan_hist_pid_color_field gives the PID field's colour map: a PID
// class takes the map's colour at its code, a PID group the colour of
// a class representative of the group. Without the map, or for other
// categories, the fixed colours above.
QColor TitanHistCanvas::_categoryColor(TitanColumn::CategoryKind kind,
                                       const TitanColumn::Category &category,
                                       size_t index) const
{
  using Kind = TitanColumn::CategoryKind;
  if (_opts.pidColors) {
    if (kind == Kind::kPidClass) {
      return _mapColor(*_opts.pidColors, category.code);
    }
    if (kind == Kind::kPidGroup) {
      // NCAR PID codes: moderate_rain, ice_crystals, wet_snow,
      // graupel_small_hail, hail
      static const std::map<std::string, int> kRepresentative = {
        { "liquid", 4 }, { "ice", 12 }, { "mixed", 11 },
        { "graupel", 8 }, { "hail", 6 }
      };
      auto it = kRepresentative.find(category.label);
      if (it != kRepresentative.end()) {
        return _mapColor(*_opts.pidColors, it->second);
      }
    }
  }
  return _fixedCategoryColor(category.label, index);
}

// The legend label of a category: for a PID class, with the PID
// field's colour map, the map's label for its code (pid.colors:
// "gr/sm-hail" for graupel_small_hail), as the main window's colour
// scale shows it; else the label from the file's table.
std::string TitanHistCanvas::_categoryLabel(TitanColumn::CategoryKind kind,
                                            const TitanColumn::Category &category) const
{
  if (_opts.pidColors && kind == TitanColumn::CategoryKind::kPidClass) {
    for (const auto &entry : _opts.pidColors->getEntries()) {
      if (category.code >= entry.minVal && category.code < entry.maxVal) {
        if (!entry.label.empty()) {
          return entry.label;
        }
        break;
      }
    }
  }
  return category.label;
}

// Qualitative colours, light enough to show on black, cycled.
QColor TitanHistCanvas::_paletteColor(size_t index)
{
  static const char *colors[] = {
    "#4fc3f7", "#ffb74d", "#81c784", "#e57373", "#ba68c8",
    "#fff176", "#4db6ac", "#f06292", "#a1887f", "#9fa8da"
  };
  return QColor(colors[index % (sizeof(colors) / sizeof(colors[0]))]);
}

void TitanHistCanvas::mouseDoubleClickEvent(QMouseEvent *event)
{
  // in a panel's data area only; the time under the click, for the
  // time controller to pick the closest frame
  if (_history.empty() || _plots.empty()) {
    return;
  }
  const int index = panelAt(event->pos());
  if (index < 0) {
    return;
  }
  // the panel's pixel limits include its offset on the canvas
  const WorldPlot &plot = *_plots[index];
  const double xx = event->position().x();
  const double yy = event->position().y();
  const int x0 = std::min(plot.getXMinPixel(), plot.getXMaxPixel());
  const int x1 = std::max(plot.getXMinPixel(), plot.getXMaxPixel());
  const int y0 = std::min(plot.getYMinPixel(), plot.getYMaxPixel());
  const int y1 = std::max(plot.getYMinPixel(), plot.getYMaxPixel());
  if (xx < x0 || xx > x1 || yy < y0 || yy > y1) {
    return;
  }
  const double clicked = _t0 + plot.getXWorld(xx);
  emit timeSelected((time_t) llround(clicked));
}

void TitanHistCanvas::contextMenuEvent(QContextMenuEvent *event)
{
  emit panelMenuRequested(panelAt(event->pos()), event->globalPos());
}

/////////////////////////////////////////////////////////////
// TitanColumnChooser

TitanColumnChooser::TitanColumnChooser(const std::vector<Entry> &entries,
                                       const std::vector<std::string> &chosen,
                                       bool single, const QString &help,
                                       QWidget *parent) :
        QDialog(parent),
        _single(single)
{
  setWindowTitle("Panel properties");
  resize(460, 560);
  QVBoxLayout *layout = new QVBoxLayout(this);
  QLabel *helpLabel = new QLabel(help, this);
  helpLabel->setWordWrap(true);
  layout->addWidget(helpLabel);
  _filterEdit = new QLineEdit(this);
  _filterEdit->setPlaceholderText("Filter by name");
  _filterEdit->setClearButtonEnabled(true);
  layout->addWidget(_filterEdit);
  _list = new QListWidget(this);
  layout->addWidget(_list, 1);

  // Specs asked for but not offered (not in the files) are kept,
  // checked, at the end, so that choosing does not drop them unseen.
  std::vector<std::string> remaining = chosen;
  auto addItem = [&](const Entry &entry) {
    QListWidgetItem *item = new QListWidgetItem(entry.text, _list);
    item->setData(Qt::UserRole, QString::fromStdString(entry.spec));
    item->setToolTip(entry.tip);
    item->setFlags(item->flags() | Qt::ItemIsUserCheckable);
    auto it = std::find(remaining.begin(), remaining.end(), entry.spec);
    item->setCheckState(it != remaining.end() ? Qt::Checked : Qt::Unchecked);
    if (it != remaining.end()) {
      remaining.erase(it);
    }
  };
  for (const Entry &entry : entries) {
    addItem(entry);
  }
  for (const std::string &spec : remaining) {
    addItem({spec, QString::fromStdString(spec) + " (not in the files)", ""});
  }

  // one choice only: checking an item unchecks the others
  if (_single) {
    connect(_list, &QListWidget::itemChanged, this,
            [this](QListWidgetItem *changed) {
              if (changed->checkState() != Qt::Checked) {
                return;
              }
              QSignalBlocker block(_list);
              for (int ii = 0; ii < _list->count(); ii++) {
                if (_list->item(ii) != changed) {
                  _list->item(ii)->setCheckState(Qt::Unchecked);
                }
              }
            });
  }

  QDialogButtonBox *buttons =
    new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
  layout->addWidget(buttons);
  connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
  connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
  connect(_filterEdit, &QLineEdit::textChanged,
          this, &TitanColumnChooser::_applyFilter);
}

void TitanColumnChooser::_applyFilter(const QString &text)
{
  for (int ii = 0; ii < _list->count(); ii++) {
    QListWidgetItem *item = _list->item(ii);
    item->setHidden(!text.isEmpty() &&
                    !item->text().contains(text, Qt::CaseInsensitive));
  }
}

std::vector<std::string> TitanColumnChooser::chosen() const
{
  std::vector<std::string> specs;
  for (int ii = 0; ii < _list->count(); ii++) {
    QListWidgetItem *item = _list->item(ii);
    if (item->checkState() == Qt::Checked) {
      specs.push_back(item->data(Qt::UserRole).toString().toStdString());
    }
  }
  return specs;
}

/////////////////////////////////////////////////////////////
// TitanHistWindow

TitanHistWindow::TitanHistWindow(TitanManager *manager,
                                 const TitanHistOptions &opts,
                                 QWidget *parent) :
        QMainWindow(parent),
        _manager(manager),
        _opts(opts)
{
  setWindowTitle("Titan time history");
  _canvas = new TitanHistCanvas(this);
  setCentralWidget(_canvas);
  _statusLabel = new QLabel(this);
  statusBar()->addWidget(_statusLabel, 1);
  // the hint on the right, kept apart from the track status: a
  // status bar message would hide the label, or be drawn over it
  statusBar()->addPermanentWidget(
    new QLabel("Double click: go to the closest frame."
               "  Right click: panel options.", this));
  _createMenus();
  resize(_opts.width, _opts.height);

  connect(_canvas, &TitanHistCanvas::timeSelected,
          this, &TitanHistWindow::timeSelected);
  connect(_canvas, &TitanHistCanvas::panelMenuRequested,
          this, &TitanHistWindow::_showPanelMenu);
  connect(_manager, &TitanManager::dataChanged, this, &TitanHistWindow::_update);
  connect(_manager, &TitanManager::optionsChanged, this, &TitanHistWindow::_update);
  connect(_manager, &TitanManager::selectionChanged, this, &TitanHistWindow::_update);
  connect(_manager, &TitanManager::currentScanChanged, this, &TitanHistWindow::_update);

  _canvas->setOptions(_opts);
  _update();
}

void TitanHistWindow::keyPressEvent(QKeyEvent *event)
{
  emit keyPressed(event);
}

void TitanHistWindow::_createMenus()
{
  QMenu *fileMenu = menuBar()->addMenu("File");
  fileMenu->addAction("Save image...", this, &TitanHistWindow::_saveImage);
  fileMenu->addSeparator();
  fileMenu->addAction("Close", this, &QWidget::close);

  _panelsMenu = menuBar()->addMenu("Panels");
  connect(_panelsMenu, &QMenu::aboutToShow, this, &TitanHistWindow::_fillPanelsMenu);

  QMenu *viewMenu = menuBar()->addMenu("View");
  _forecastAct = viewMenu->addAction("Forecast");
  _forecastAct->setCheckable(true);
  _forecastAct->setChecked(_opts.forecast);
  connect(_forecastAct, &QAction::toggled, this, [this](bool on) {
    _opts.forecast = on;
    _optionsChanged();
  });
  _legendAct = viewMenu->addAction("Legend");
  _legendAct->setCheckable(true);
  _legendAct->setChecked(_opts.legend);
  connect(_legendAct, &QAction::toggled, this, [this](bool on) {
    _opts.legend = on;
    _optionsChanged();
  });
  // A track with more than one simple track (mergers and splits):
  // a trace per simple track, the family combined, or both, as two
  // toggles; at least one stays on (turning off the only one shown
  // turns the other on). A track of one simple track has one trace.
  viewMenu->addSeparator();
  _simplesAct = viewMenu->addAction("Simple tracks");
  _simplesAct->setCheckable(true);
  _simplesAct->setStatusTip("A trace per simple track, for a track with"
                            " mergers or splits");
  _familyAct = viewMenu->addAction("Complex combined");
  _familyAct->setCheckable(true);
  _familyAct->setStatusTip("The simple tracks combined, for a track with"
                           " mergers or splits");
  _setBranchActs();
  auto branchToggled = [this](QAction *act) {
    bool simples = _simplesAct->isChecked();
    bool family = _familyAct->isChecked();
    if (!simples && !family) {
      // the other comes on
      if (act == _simplesAct) {
        family = true;
      } else {
        simples = true;
      }
    }
    using Branches = TitanHistOptions::Branches;
    _opts.branches = (simples && family) ? Branches::kBoth :
      (simples ? Branches::kSimple : Branches::kTotal);
    _setBranchActs();
    _optionsChanged();
  };
  connect(_simplesAct, &QAction::toggled, this,
          [this, branchToggled](bool) { branchToggled(_simplesAct); });
  connect(_familyAct, &QAction::toggled, this,
          [this, branchToggled](bool) { branchToggled(_familyAct); });
}

// the branch toggles from the options, without signals

void TitanHistWindow::_setBranchActs()
{
  using Branches = TitanHistOptions::Branches;
  const QSignalBlocker blockSimples(_simplesAct);
  const QSignalBlocker blockFamily(_familyAct);
  _simplesAct->setChecked(_opts.branches != Branches::kTotal);
  _familyAct->setChecked(_opts.branches != Branches::kSimple);
}

// The columns a chooser offers, from the snapshot's catalog. Storm
// columns (time series, traces): every 1-D column, and every element
// of a 2-D one. Layer columns (time-height). Distributions: the dBZ
// histogram and the 2-D storm columns.

std::vector<TitanColumnChooser::Entry>
  TitanHistWindow::_entries(ChooserKind kind) const
{
  std::vector<TitanColumnChooser::Entry> entries;
  auto snap = _manager->snapshot();
  if (!snap) {
    return entries;
  }
  auto unitsOf = [](const TitanColumn &col) {
    return col.units.empty() ? QString() :
      QString(" (%1)").arg(QString::fromStdString(col.units));
  };
  if (kind == ChooserKind::kDistribution) {
    entries.push_back({TitanTrackHistory::kDbzHist,
                       "dbz_hist: reflectivity histogram",
                       "The fraction of the storm volume in each dBZ interval"
                       " (the hist table)"});
  }
  const std::vector<TitanColumn> &cols = (kind == ChooserKind::kLayer) ?
    snap->layerColumns() : snap->stormColumns();
  for (const TitanColumn &col : cols) {
    QString tip = QString::fromStdString(col.longName) + "\ncomplex: " +
      titanCombineLabel(titanCombineRule(col.name));
    if (kind == ChooserKind::kDistribution) {
      if (col.is2D() && col.source == TitanColumn::Source::kGpropsExt) {
        entries.push_back({col.name, QString::fromStdString(col.name) +
                           QString(" (%1 bins)").arg(col.width),
                           QString::fromStdString(col.longName)});
      }
      continue;
    }
    if (!col.is2D()) {
      entries.push_back({col.name, QString::fromStdString(col.name) +
                         unitsOf(col), tip});
      continue;
    }
    for (size_t kk = 0; kk < col.width; kk++) {
      std::string spec = col.name + "[" + std::to_string(kk) + "]";
      QString text = QString::fromStdString(spec);
      if (kk < col.labels.size() && !col.labels[kk].empty()) {
        text += " " + QString::fromStdString(col.labels[kk]);
      }
      entries.push_back({spec, text + unitsOf(col), tip});
    }
  }
  return entries;
}

// Choose columns of a kind; false if cancelled
bool TitanHistWindow::_choose(ChooserKind kind,
                              std::vector<std::string> &columns,
                              const QString &title)
{
  QString help;
  bool single = true;
  switch (kind) {
    case ChooserKind::kStorm:
      help = "Check the storm properties to plot (they share the panel's"
        " y axis).";
      single = false;
      break;
    case ChooserKind::kTraces:
      help = "Check the storm properties to draw as lines over the"
        " time-height: heights, such as top, base, ht_of_dbz_max,"
        " vol_centroid_z or dp_freezing_level_ht.";
      single = false;
      break;
    case ChooserKind::kLayer:
      help = "Choose the layer property to show against time and height.";
      break;
    case ChooserKind::kDistribution:
      help = "Choose the distribution: the dBZ histogram, or a 2-D storm"
        " property (classes or histogram bins).";
      break;
  }
  TitanColumnChooser chooser(_entries(kind == ChooserKind::kTraces ?
                                      ChooserKind::kStorm : kind),
                             columns, single, help, this);
  chooser.setWindowTitle(title);
  if (chooser.exec() != QDialog::Accepted) {
    return false;
  }
  columns = chooser.chosen();
  return true;
}

// the Panels menu, built each time it opens: add, then a submenu per
// panel with the same actions as its right-click menu

void TitanHistWindow::_fillPanelsMenu()
{
  _panelsMenu->clear();
  _fillAddMenu(_panelsMenu->addMenu("Add panel"));
  if (!_opts.panels.empty()) {
    _panelsMenu->addSeparator();
  }
  for (size_t ii = 0; ii < _opts.panels.size(); ii++) {
    _fillPanelMenu(_panelsMenu->addMenu(_panelTitle((int) ii)), (int) ii);
  }
}

QString TitanHistWindow::_panelTitle(int index) const
{
  const TitanHistOptions::Panel &panel = _opts.panels[index];
  const char *type = "time series";
  if (panel.type == TitanHistOptions::PanelType::kTimeHeight) {
    type = "time-height";
  } else if (panel.type == TitanHistOptions::PanelType::kDistribution) {
    type = "distribution";
  }
  return QString("%1: %2 (%3)").arg(index + 1)
    .arg(QString::fromStdString(TitanHistOptions::joinColumns(panel.columns)))
    .arg(type);
}

void TitanHistWindow::_fillAddMenu(QMenu *menu)
{
  using PanelType = TitanHistOptions::PanelType;
  menu->addAction("Time series...", this,
                  [this]() { _addPanel(PanelType::kTimeSeries); });
  menu->addAction("Time-height...", this,
                  [this]() { _addPanel(PanelType::kTimeHeight); });
  menu->addAction("Distribution...", this,
                  [this]() { _addPanel(PanelType::kDistribution); });
}

void TitanHistWindow::_fillPanelMenu(QMenu *menu, int index)
{
  using PanelType = TitanHistOptions::PanelType;
  const PanelType type = _opts.panels[index].type;
  menu->addAction(type == PanelType::kTimeSeries ? "Properties..." : "Property...",
                  this, [this, index]() { _choosePanelColumns(index); });
  if (type == PanelType::kTimeHeight) {
    menu->addAction("Traces...", this, [this, index]() {
      std::vector<std::string> traces = _opts.panels[index].traces;
      if (_choose(ChooserKind::kTraces, traces, "Time-height traces")) {
        _opts.panels[index].traces = traces;
        _optionsChanged();
      }
    });
  }
  if (type == PanelType::kTimeSeries) {
    QAction *logAct = menu->addAction("Log scale");
    logAct->setCheckable(true);
    logAct->setChecked(_opts.panels[index].logScale);
    connect(logAct, &QAction::toggled, this, [this, index](bool on) {
      _opts.panels[index].logScale = on;
      _optionsChanged();
    });
  }
  // no colour range for a time-height of category codes
  // nor for one coloured by the main window's dBZ map, which has its
  // own range
  bool categorical = false;
  if (type == PanelType::kTimeHeight && !_opts.panels[index].columns.empty()) {
    auto snap = _manager->snapshot();
    const TitanColumn *col =
      snap ? snap->layerColumn(_opts.panels[index].columns[0]) : nullptr;
    categorical = col && (col->isCategorical() ||
                          (_opts.dbzColors && col->units == "dBZ"));
  }
  if (type != PanelType::kDistribution && !categorical) {
    menu->addAction(type == PanelType::kTimeSeries ?
                    "Y range..." : "Colour scale range...",
                    this, [this, index]() { _setScaleRange(index); });
  }
  menu->addSeparator();
  QAction *upAct = menu->addAction("Move up", this, [this, index]() {
    std::swap(_opts.panels[index], _opts.panels[index - 1]);
    _optionsChanged();
  });
  upAct->setEnabled(index > 0);
  QAction *downAct = menu->addAction("Move down", this, [this, index]() {
    std::swap(_opts.panels[index], _opts.panels[index + 1]);
    _optionsChanged();
  });
  downAct->setEnabled(index + 1 < (int) _opts.panels.size());
  menu->addAction("Remove", this, [this, index]() {
    _opts.panels.erase(_opts.panels.begin() + index);
    _optionsChanged();
  });
}

void TitanHistWindow::_showPanelMenu(int index, const QPoint &globalPos)
{
  QMenu menu(this);
  if (index >= 0 && index < (int) _opts.panels.size()) {
    menu.addSection(_panelTitle(index));
    _fillPanelMenu(&menu, index);
    menu.addSeparator();
  }
  _fillAddMenu(menu.addMenu("Add panel"));
  menu.exec(globalPos);
}

void TitanHistWindow::_addPanel(TitanHistOptions::PanelType type)
{
  using PanelType = TitanHistOptions::PanelType;
  TitanHistOptions::Panel panel;
  panel.type = type;
  ChooserKind kind = ChooserKind::kStorm;
  if (type == PanelType::kTimeHeight) {
    kind = ChooserKind::kLayer;
    panel.traces = { "top", "base", "ht_of_dbz_max", "dp_freezing_level_ht" };
  } else if (type == PanelType::kDistribution) {
    kind = ChooserKind::kDistribution;
  }
  std::vector<std::string> columns;
  if (!_choose(kind, columns, "New panel") || columns.empty()) {
    return;
  }
  panel.columns = columns;
  _opts.panels.push_back(panel);
  _optionsChanged();
}

void TitanHistWindow::_choosePanelColumns(int index)
{
  using PanelType = TitanHistOptions::PanelType;
  const PanelType type = _opts.panels[index].type;
  ChooserKind kind = type == PanelType::kTimeHeight ? ChooserKind::kLayer :
    type == PanelType::kDistribution ? ChooserKind::kDistribution :
    ChooserKind::kStorm;
  std::vector<std::string> columns = _opts.panels[index].columns;
  if (!_choose(kind, columns, _panelTitle(index))) {
    return;
  }
  if (columns.empty()) {
    _opts.panels.erase(_opts.panels.begin() + index);
  } else {
    _opts.panels[index].columns = columns;
  }
  _optionsChanged();
}

// The y range of a time series, or the colour range of a time-height:
// "min, max", or empty for automatic.

void TitanHistWindow::_setScaleRange(int index)
{
  TitanHistOptions::Panel &panel = _opts.panels[index];
  QString current = panel.autoScale() ? QString() :
    QString("%1, %2").arg(panel.scaleMin).arg(panel.scaleMax);
  bool ok = false;
  QString text = QInputDialog::getText(
          this, _panelTitle(index),
          "Range as min, max (empty for automatic):", QLineEdit::Normal,
          current, &ok);
  if (!ok) {
    return;
  }
  QStringList parts = text.split(',', Qt::SkipEmptyParts);
  bool ok0 = false, ok1 = false;
  double vMin = parts.size() == 2 ? parts[0].trimmed().toDouble(&ok0) : 0.0;
  double vMax = parts.size() == 2 ? parts[1].trimmed().toDouble(&ok1) : 0.0;
  if (text.trimmed().isEmpty()) {
    panel.scaleMin = panel.scaleMax = 0.0;
  } else if (ok0 && ok1 && vMax > vMin) {
    panel.scaleMin = vMin;
    panel.scaleMax = vMax;
  } else {
    QMessageBox::warning(this, _panelTitle(index),
                         "Give the range as min, max, with max > min.");
    return;
  }
  _optionsChanged();
}

void TitanHistWindow::_optionsChanged()
{
  _canvas->setOptions(_opts);
}

// Rebuild the history from the manager's snapshot, selection and
// scan: cheap (a walk over the track's storms), so it is done on
// every change, including each scan of a movie.

void TitanHistWindow::_update()
{
  auto snap = _manager->snapshot();
  const TitanSelection &sel = _manager->selection();
  const TitanDisplayOptions &dopts = _manager->options();
  const int scan = _manager->currentScan();
  if (!snap || snap->empty() || !sel.valid) {
    _canvas->setHistory(snap, TitanTrackHistory(), "No track selected", 0);
    _statusLabel->setText(snap ? "No track selected" : "No TITAN data");
    return;
  }
  TitanSelectedTracks selected = _manager->selectedTracks();
  TitanTrackHistory history =
    TitanTrackHistory::build(*snap, selected, scan, dopts.nForecastSteps,
                             dopts.forecastIntervalSecs);
  const time_t currentTime =
    (scan >= 0 && scan < snap->nScans()) ? snap->scan(scan).time : 0;

  using TrackType = TitanDisplayOptions::TrackType;
  std::string title;
  switch (dopts.trackType) {
    case TrackType::kComplex:
      title = "Complex track " + std::to_string(sel.complexNum);
      break;
    case TrackType::kSimple:
      title = "Simple track " + std::to_string(sel.simpleNum) +
        " (complex " + std::to_string(sel.complexNum) + ")";
      break;
    case TrackType::kPartial:
      title = "Partial track of simple " + std::to_string(sel.simpleNum) +
        " (complex " + std::to_string(sel.complexNum) + ")";
      break;
  }
  if (history.empty()) {
    title += ": not at this scan";
    _canvas->setHistory(snap, history, title, currentTime);
    _statusLabel->setText(QString::fromStdString(title));
    return;
  }
  const int nScans = (int) history.scanTimes().size();
  std::vector<time_t> times = history.scanTimes();
  title += "   " + fmtTime(times.front(), "%Y-%m-%d %H:%M") + " to " +
    fmtTime(times.back(), "%H:%M") + " UTC";
  _canvas->setHistory(snap, history, title, currentTime);
  _statusLabel->setText(QString("%1 simple track(s), %2 scans")
                        .arg(history.nSimples()).arg(nScans));
}

void TitanHistWindow::_saveImage()
{
  QString path = QFileDialog::getSaveFileName(
          this, "Save time-history image", "titan_time_history.png",
          "Images (*.png *.jpg)");
  if (path.isEmpty()) {
    return;
  }
  if (!_canvas->image().save(path)) {
    QMessageBox::warning(this, "Save image",
                         QString("Could not write %1").arg(path));
  }
}
