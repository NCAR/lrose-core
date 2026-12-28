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

#include <algorithm>
#include <cmath>
#include <limits>

#include <QActionGroup>
#include <QContextMenuEvent>
#include <QDialogButtonBox>
#include <QFileDialog>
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
    case TitanCombine::kSum: return "family total";
    case TitanCombine::kMax: return "family max";
    case TitanCombine::kMin: return "family min";
    default: return "family mean (vol-wtd)";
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
  const int avail = std::max((int) nPanels,
                             height() - kHeaderHeight - kTimeLabelsHeight);
  const int panelHeight = avail / (int) nPanels;
  for (size_t ii = 0; ii < nPanels; ii++) {
    WorldPlot &plot = *_plots[ii];
    const bool last = (ii == nPanels - 1);
    plot.setName("titan_hist_" + std::to_string(ii));
    plot.setPreserveAspectRatio(false);
    plot.setLeftMargin(kLeftMargin);
    plot.setRightMargin(kRightMargin);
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

// A panel: the traces of its columns. With one column, a trace per
// simple track in its own colour and the family in white; with
// several, a colour per column, the simple tracks thin and the family
// thick. Forecasts dashed, in the colour of their trace.

void TitanHistCanvas::_drawPanel(QPainter &painter, size_t index)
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
  struct LegendItem {
    std::string label;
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
  if (std::isfinite(vMin)) {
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
  plot.drawTimeAxisBottom(painter, _t0, lastPanel, true);
  painter.setPen(QColor(kAxisColor));
  painter.drawLine(QLineF(plot.getXMinPixel(), plot.getYMaxPixel(),
                          plot.getXMaxPixel(), plot.getYMaxPixel()));
  painter.drawLine(QLineF(plot.getXMaxPixel(), plot.getYMaxPixel(),
                          plot.getXMaxPixel(), plot.getYMinPixel()));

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
        label += std::string(" - family: ") + titanCombineLabel(ser.combine);
      }
    }
  }
  if (!oneColumn && !units.empty()) {
    label += "  [" + units + "]";
  }
  if (logScale) {
    label += "  (log scale)";
  }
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

  // the legend, top right inside the plot, over a dark box
  if (_opts.legend && !legend.empty()) {
    font.setBold(false);
    painter.setFont(font);
    QFontMetrics fm(font);
    const int sample = 18, gap = 4, lineHt = fm.height();
    int textWidth = 0;
    for (const auto &item : legend) {
      textWidth = std::max(textWidth, fm.horizontalAdvance(item.label.c_str()));
    }
    const int boxWidth = sample + 3 * gap + textWidth;
    const int boxHeight = (int) legend.size() * lineHt + 2 * gap;
    QRectF box(plot.getXMaxPixel() - boxWidth - 4, plot.getYMaxPixel() + 4,
               boxWidth, boxHeight);
    // left out if it would cover more than half the plot
    if (box.height() < 0.5 * (plot.getYMinPixel() - plot.getYMaxPixel())) {
      QColor fill(kBackground);
      fill.setAlpha(190);
      painter.fillRect(box, fill);
      for (size_t ii = 0; ii < legend.size(); ii++) {
        double yy = box.top() + gap + ii * lineHt + lineHt / 2.0;
        painter.setPen(legend[ii].pen);
        painter.drawLine(QLineF(box.left() + gap, yy,
                                box.left() + gap + sample, yy));
        painter.setPen(QColor(kTextColor));
        painter.drawText(QRectF(box.left() + 2 * gap + sample,
                                yy - lineHt / 2.0, textWidth + gap, lineHt),
                         Qt::AlignLeft | Qt::AlignVCenter,
                         legend[ii].label.c_str());
      }
    }
  }
  painter.restore();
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
  if (_history.empty() || _plots.empty()) {
    return;
  }
  const double clicked =
    _t0 + _plots.front()->getXWorld(event->position().x());
  std::vector<time_t> times = _history.scanTimes();
  time_t best = 0;
  double bestDiff = std::numeric_limits<double>::infinity();
  for (time_t tt : times) {
    double diff = fabs((double) tt - clicked);
    if (diff < bestDiff) {
      bestDiff = diff;
      best = tt;
    }
  }
  if (best != 0) {
    emit timeSelected(best);
  }
}

void TitanHistCanvas::contextMenuEvent(QContextMenuEvent *event)
{
  emit panelMenuRequested(panelAt(event->pos()), event->globalPos());
}

/////////////////////////////////////////////////////////////
// TitanColumnChooser

TitanColumnChooser::TitanColumnChooser(const TitanSnapshot *snap,
                                       const std::vector<std::string> &chosen,
                                       QWidget *parent) :
        QDialog(parent)
{
  setWindowTitle("Panel columns");
  resize(460, 560);
  QVBoxLayout *layout = new QVBoxLayout(this);
  QLabel *help = new QLabel("Check the columns to plot in this panel"
                            " (they share its y axis).", this);
  help->setWordWrap(true);
  layout->addWidget(help);
  _filterEdit = new QLineEdit(this);
  _filterEdit->setPlaceholderText("Filter by name");
  _filterEdit->setClearButtonEnabled(true);
  layout->addWidget(_filterEdit);
  _list = new QListWidget(this);
  layout->addWidget(_list, 1);

  // The storm columns of the files; a 2-D column gives one entry per
  // element. Specs asked for but not in the files are kept, checked,
  // at the end, so that choosing does not drop them unseen.
  std::vector<std::string> remaining = chosen;
  auto addItem = [&](const std::string &spec, const QString &text,
                     const QString &tip) {
    QListWidgetItem *item = new QListWidgetItem(text, _list);
    item->setData(Qt::UserRole, QString::fromStdString(spec));
    item->setToolTip(tip);
    item->setFlags(item->flags() | Qt::ItemIsUserCheckable);
    auto it = std::find(remaining.begin(), remaining.end(), spec);
    item->setCheckState(it != remaining.end() ? Qt::Checked : Qt::Unchecked);
    if (it != remaining.end()) {
      remaining.erase(it);
    }
  };
  if (snap != nullptr) {
    for (const TitanColumn &col : snap->stormColumns()) {
      QString tip = QString::fromStdString(col.longName) + "\nfamily: " +
        titanCombineLabel(titanCombineRule(col.name));
      QString units = col.units.empty() ? QString() :
        QString(" (%1)").arg(QString::fromStdString(col.units));
      if (!col.is2D()) {
        addItem(col.name, QString::fromStdString(col.name) + units, tip);
        continue;
      }
      for (size_t kk = 0; kk < col.width; kk++) {
        std::string spec = col.name + "[" + std::to_string(kk) + "]";
        QString text = QString::fromStdString(spec);
        if (kk < col.labels.size() && !col.labels[kk].empty()) {
          text += " " + QString::fromStdString(col.labels[kk]);
        }
        addItem(spec, text + units, tip);
      }
    }
  }
  for (const std::string &spec : remaining) {
    addItem(spec, QString::fromStdString(spec) + " (not in the files)", "");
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
  setWindowTitle("TITAN time history");
  _canvas = new TitanHistCanvas(this);
  setCentralWidget(_canvas);
  _statusLabel = new QLabel(this);
  statusBar()->addWidget(_statusLabel, 1);
  statusBar()->showMessage("Double click: show that scan."
                           "  Right click: panel options.", 0);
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
  QMenu *branchMenu = viewMenu->addMenu("Branches");
  QActionGroup *group = new QActionGroup(this);
  using Branches = TitanHistOptions::Branches;
  const std::pair<const char *, Branches> choices[] = {
    { "Simple tracks", Branches::kSimple },
    { "Family combined", Branches::kTotal },
    { "Both", Branches::kBoth } };
  for (const auto &choice : choices) {
    QAction *act = branchMenu->addAction(choice.first);
    act->setCheckable(true);
    act->setChecked(_opts.branches == choice.second);
    group->addAction(act);
    const Branches value = choice.second;
    connect(act, &QAction::triggered, this, [this, value]() {
      _opts.branches = value;
      _optionsChanged();
    });
    _branchActs.push_back(act);
  }
}

// the Panels menu, built each time it opens: add, then a submenu per
// panel with the same actions as its right-click menu

void TitanHistWindow::_fillPanelsMenu()
{
  _panelsMenu->clear();
  _panelsMenu->addAction("Add panel...", this, &TitanHistWindow::_addPanel);
  if (!_opts.panels.empty()) {
    _panelsMenu->addSeparator();
  }
  for (size_t ii = 0; ii < _opts.panels.size(); ii++) {
    QString title = QString("%1: %2").arg(ii + 1).arg(
            QString::fromStdString(
                    TitanHistOptions::joinColumns(_opts.panels[ii].columns)));
    _fillPanelMenu(_panelsMenu->addMenu(title), (int) ii);
  }
}

void TitanHistWindow::_fillPanelMenu(QMenu *menu, int index)
{
  menu->addAction("Columns...", this,
                  [this, index]() { _choosePanelColumns(index); });
  QAction *logAct = menu->addAction("Log scale");
  logAct->setCheckable(true);
  logAct->setChecked(_opts.panels[index].logScale);
  connect(logAct, &QAction::toggled, this, [this, index](bool on) {
    _opts.panels[index].logScale = on;
    _optionsChanged();
  });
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
    _fillPanelMenu(&menu, index);
    menu.addSeparator();
  }
  menu.addAction("Add panel...", this, &TitanHistWindow::_addPanel);
  menu.exec(globalPos);
}

void TitanHistWindow::_addPanel()
{
  auto snap = _manager->snapshot();
  TitanColumnChooser chooser(snap.get(), {}, this);
  chooser.setWindowTitle("New panel: columns");
  if (chooser.exec() != QDialog::Accepted || chooser.chosen().empty()) {
    return;
  }
  TitanHistOptions::Panel panel;
  panel.columns = chooser.chosen();
  _opts.panels.push_back(panel);
  _optionsChanged();
}

void TitanHistWindow::_choosePanelColumns(int index)
{
  auto snap = _manager->snapshot();
  TitanColumnChooser chooser(snap.get(), _opts.panels[index].columns, this);
  if (chooser.exec() != QDialog::Accepted) {
    return;
  }
  std::vector<std::string> columns = chooser.chosen();
  if (columns.empty()) {
    _opts.panels.erase(_opts.panels.begin() + index);
  } else {
    _opts.panels[index].columns = columns;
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
