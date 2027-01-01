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
// TitanHistWindow.hh
//
// The TITAN time-history window (docs/titan/TitanDP_plan.md §4.7): the
// selected track over its life, as a vertical stack of panels sharing
// the time axis, with a full-height line at the current scan. Panels
// are time series of storm columns, time-heights of layer columns,
// or stacked distributions of 2-D columns.
//
// TitanHistCanvas draws every panel on one widget: each panel has its
// own WorldPlot, given its area of the canvas by setWindowGeom()'s
// offsets (as SpriteWidget lays out its plots), so the panels line up
// in time by construction, and an image grabbed from the canvas holds
// them all.
//
// TitanHistWindow is the QMainWindow around it, with the menus: File
// (save image), Panels (add a time series, time-height or
// distribution; per panel: columns, traces, log scale, range, move,
// remove; also on a right click in the panel) and View (forecast,
// legend, and the Simple tracks and Family combined toggles). It
// follows TitanManager: a new snapshot, a new selection, new options
// or a new scan rebuild the history. Key
// presses are passed on, so the arrow keys still step time; a double
// click in a panel's data area asks for the time clicked
// (timeSelected), and the time controller selects the closest frame.
//
// EOL, NCAR, Boulder CO
//
// Dec 2026
//
/////////////////////////////////////////////////////////////

#ifndef TitanHistWindow_HH
#define TitanHistWindow_HH

#include <ctime>
#include <memory>
#include <string>
#include <vector>

#include <QDialog>
#include <QMainWindow>
#include <QPen>
#include <QWidget>

#include "TitanHistory.hh"
#include "TitanOptions.hh"
#include "WorldPlot.hh"

class QLabel;
class QLineEdit;
class QListWidget;
class QMenu;
class TitanManager;
class TitanSnapshot;

/////////////////////////////////////////////////////////////
// The canvas

class TitanHistCanvas : public QWidget {

  Q_OBJECT

public:

  explicit TitanHistCanvas(QWidget *parent);

  // The track to show, and the options. The canvas keeps the snapshot
  // alive while its history points into it.
  void setHistory(std::shared_ptr<const TitanSnapshot> snap,
                  const TitanTrackHistory &history,
                  const std::string &title, time_t currentTime);
  void setOptions(const TitanHistOptions &opts);

  // the panel under a canvas position; -1 for none
  int panelAt(const QPoint &pos) const;

  // the canvas as an image, every panel included
  QImage image();

  QSize sizeHint() const override { return QSize(700, 800); }

signals:

  // double click in a panel's data area: the time clicked
  void timeSelected(time_t clickedTime);

  // right click in panel index (or -1 outside the panels)
  void panelMenuRequested(int index, const QPoint &globalPos);

protected:

  void paintEvent(QPaintEvent *event) override;
  void resizeEvent(QResizeEvent *event) override;
  void mouseDoubleClickEvent(QMouseEvent *event) override;
  void contextMenuEvent(QContextMenuEvent *event) override;

private:

  std::shared_ptr<const TitanSnapshot> _snap;
  TitanTrackHistory _history;
  std::string _title;
  time_t _currentTime = 0;
  TitanHistOptions _opts;

  // one plot per panel, laid out on the canvas by _layout()
  std::vector<std::unique_ptr<WorldPlot>> _plots;
  // x world coordinate: seconds since _t0
  time_t _t0 = 0;
  // the right margin is wide: room for colour scales and legends
  bool _wideMargin = false;

  struct LegendItem {
    std::string label;
    QPen pen;        // a line sample
    QColor fill;     // or, if valid, a filled swatch
  };

  void _layout();
  void _drawPanel(QPainter &painter, size_t index);
  void _drawTimeSeries(QPainter &painter, size_t index);
  void _drawTimeHeight(QPainter &painter, size_t index);
  void _drawDistribution(QPainter &painter, size_t index);
  void _drawFrame(QPainter &painter, WorldPlot &plot, bool lastPanel,
                  bool grid);
  void _drawPanelLabel(QPainter &painter, const WorldPlot &plot,
                       const std::string &label);
  void _drawLegend(QPainter &painter, const WorldPlot &plot,
                   std::vector<LegendItem> items, bool inMargin);
  void _drawColorScale(QPainter &painter, const WorldPlot &plot,
                       double minVal, double maxVal,
                       const std::string &units);
  void _drawMapScale(QPainter &painter, const WorldPlot &plot,
                     const ColorMap &cmap, const std::string &units);
  const ColorMap *_dbzMap(const std::string &units) const;
  std::vector<std::pair<double, double>>
    _cellEdges(const std::vector<time_t> &times) const;
  static QColor _rampColor(double frac);
  void _drawTrace(QPainter &painter, const WorldPlot &plot,
                  const std::vector<time_t> &times,
                  const std::vector<double> &values,
                  bool logScale, const QPen &pen) const;
  QColor _simpleColor(int simpleNum) const;
  QColor _categoryColor(TitanColumn::CategoryKind kind,
                        const TitanColumn::Category &category,
                        size_t index) const;
  std::string _categoryLabel(TitanColumn::CategoryKind kind,
                             const TitanColumn::Category &category) const;
  static QColor _fixedCategoryColor(const std::string &label, size_t index);
  static QColor _mapColor(const ColorMap &cmap, double val);
  static QColor _paletteColor(size_t index);

};

/////////////////////////////////////////////////////////////
// Choosing a panel's columns from those the window offers for its
// type (storm columns, layer columns or distributions), filtered by
// name; one or several

class TitanColumnChooser : public QDialog {

  Q_OBJECT

public:

  // a column offered: its spec, the text shown, a tool tip
  struct Entry {
    std::string spec;
    QString text;
    QString tip;
  };

  // single: one choice only (checking one unchecks the others)
  TitanColumnChooser(const std::vector<Entry> &entries,
                     const std::vector<std::string> &chosen,
                     bool single, const QString &help, QWidget *parent);

  // the specs checked, in the order offered
  std::vector<std::string> chosen() const;

private:

  bool _single = false;
  QLineEdit *_filterEdit = nullptr;
  QListWidget *_list = nullptr;

  void _applyFilter(const QString &text);

};

/////////////////////////////////////////////////////////////
// The window

class TitanHistWindow : public QMainWindow {

  Q_OBJECT

public:

  TitanHistWindow(TitanManager *manager, const TitanHistOptions &opts,
                  QWidget *parent);

  TitanHistCanvas *canvas() { return _canvas; }
  const TitanHistOptions &options() const { return _opts; }

signals:

  void keyPressed(QKeyEvent *event);

  // a double click in a panel's data area: the time clicked
  void timeSelected(time_t clickedTime);

protected:

  void keyPressEvent(QKeyEvent *event) override;

private:

  TitanManager *_manager;
  TitanHistOptions _opts;
  TitanHistCanvas *_canvas = nullptr;
  QLabel *_statusLabel = nullptr;
  QMenu *_panelsMenu = nullptr;
  QAction *_forecastAct = nullptr;
  QAction *_legendAct = nullptr;
  QAction *_simplesAct = nullptr;
  QAction *_familyAct = nullptr;
  void _setBranchActs();

  // what a column chooser offers
  enum class ChooserKind { kStorm, kTraces, kLayer, kDistribution };

  void _createMenus();
  void _fillPanelsMenu();
  void _fillAddMenu(QMenu *menu);
  void _fillPanelMenu(QMenu *menu, int index);
  QString _panelTitle(int index) const;
  void _showPanelMenu(int index, const QPoint &globalPos);
  void _addPanel(TitanHistOptions::PanelType type);
  void _choosePanelColumns(int index);
  void _setScaleRange(int index);
  std::vector<TitanColumnChooser::Entry> _entries(ChooserKind kind) const;
  bool _choose(ChooserKind kind, std::vector<std::string> &columns,
               const QString &title);
  void _optionsChanged();
  void _update();
  void _saveImage();

};

#endif
