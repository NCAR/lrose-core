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

#include "HorizView.hh"
#include "VertView.hh"
#include "TimeControl.hh"
#include "ProductMgr.hh"
#include "TitanRenderer.hh"
#include "TitanSnapshot.hh"
#include "SymprodRenderContext.hh"
#include "WindManager.hh"

#include <toolsa/toolsa_macros.h>
#include <toolsa/pmu.h>
#include <QKeyEvent>
#include <QRect>
#include <QPainterPath>
#include <QScopedValueRollback>
#include <algorithm>
#include <cmath>

#include <iostream>
#include <iomanip>
#include <chrono>
#include <ctime>
#include <utility>

using namespace std;

namespace {

////////////////////////////////////////////////////////
// normalize physical buttons and single-button alternatives

Qt::MouseButton effectiveButton(const QMouseEvent *event)
{
  const Qt::MouseButton button = event->button();
  const Qt::KeyboardModifiers modifiers = event->modifiers();

  if (button == Qt::LeftButton) {
    if (modifiers & Qt::AltModifier) {
      return Qt::MiddleButton;
    }
#ifdef Q_OS_MACOS
    // Qt normally translates a macOS Control-click to a right-click.  The
    // MetaModifier check covers platforms/input devices which leave it as a
    // modified left-click (Qt maps the Mac Control key to MetaModifier).
    if (modifiers & Qt::MetaModifier) {
      return Qt::RightButton;
    }
#endif
  }

  return button;
}

} // namespace

HorizView::HorizView(QWidget* parent) :
        QWidget(parent),
        _parent(parent),
        _params(Params::Instance()),
        _gd(GlobalData::Instance()),
        _selectedField(0),
        _mapsEnabled(_params.maps_enabled_at_startup),
        _movieActive(false),
        _currentProductsOnly(false),
        _renderFrameValid(false),
        _rubberBand(nullptr)
        
{

  // initialize

  setAttribute(Qt::WA_TranslucentBackground);
  setAutoFillBackground(false);
  
  // Allow the widget to get focus
  
  setFocusPolicy(Qt::StrongFocus);

  // Allow the size_t type to be passed to slots

  qRegisterMetaType<size_t>("size_t");
  qRegisterMetaType<VsectionRoute>("VsectionRoute");

  // init other values

  _worldPressX = 0.0;
  _worldPressY = 0.0;
  _worldReleaseX = 0.0;
  _worldReleaseY = 0.0;

  _mousePressX = 0;
  _mousePressY = 0;
  _mouseReleaseX = 0;
  _mouseReleaseY = 0;
  _activeMouseButton = Qt::NoButton;
  _panPreviewActive = false;
  _panPreviewX = 0;
  _panPreviewY = 0;
  _suppressInteractionGraphics = false;
  _vsectionRouteEditing = false;
  _vsectionRouteVisible = true;
  _vsectionPreviewX = 0;
  _vsectionPreviewY = 0;

  _zoomCornerX = 0;
  _zoomCornerY = 0;

  _pointClicked = false;
  _haveClickLocation = false;
  _worldClickX = 0.0;
  _worldClickY = 0.0;
  _worldClickLat = 0.0;
  _worldClickLon = 0.0;
  
  _colorScaleWidth = _params.horiz_color_scale_width;

  setGrids(_params.horiz_grids_on_at_startup);
  setRingsFixed(_params.plot_range_rings_fixed);
  setRingsDataDriven(_params.plot_range_rings_from_data);

  _renderFrameIndex = 0;
  _playbackFrameIndex = -1;
  _renderFramePage = 0;

  _gridsReady = false;
  _mapsReady = false;
  _zoomChanged = true;
  _zoomRequestPending = true;
  _sizeChanged = true;

  _showValue = false;
  _mouseValueVisible = false;
  _mouseValueX = 0;
  _mouseValueY = 0;
  _fieldDataContextValid = false;
  _fieldDataTime = 0;
  _fieldDataLevel = 0.0;
  _updateMouseTracking();

  // initialize the horiz projection
  
  _initProjection();
  
  // initialize zooms

  _initZooms();


}

/*************************************************************************
 * Destructor
 */

// Child widgets, including the rubber band, are released by QObject parent
// ownership when the view is destroyed.

HorizView::~HorizView() = default;

/*************************************************************************
 * clear()
 */

void HorizView::clear()
{
  _renderMaps();
}

////////////////////////////////////////////////////////////////////////
// save field data to queue

void HorizView::_saveFieldDataToQueue(int fieldNum)
{
  if (fieldNum < 0 || fieldNum >= _gd.num_datafields ||
      _gd.mread[fieldNum] == nullptr ||
      !_gd.mread[fieldNum]->getHorizPlane() ||
      _gd.mread[fieldNum]->horizReadFailed()) {
    return; // no reader, nothing installed yet, or the latest read failed
  }

  MdvReader *mr = _gd.mread[fieldNum];

  // Move a reselected configured field to the front. Field names alone are
  // not unique because separate sources can expose the same MDV field name.
  for (auto ii = _fieldDataQueue.begin(); ii != _fieldDataQueue.end(); ii++) {
    if (ii->fieldIndex == fieldNum) {
      _fieldDataQueue.erase(ii);
      break;
    }
  } // ii

  // Always retain the current field even if a malformed parameter requests a
  // non-positive cache size; Show values cannot operate without that entry.
  const size_t capacity = static_cast<size_t>(
    std::max(1, _params.field_data_queue_max_size));
  while (_fieldDataQueue.size() >= capacity) {
    _fieldDataQueue.pop_back();
  }

  HorizFieldSnapshot snapshot;
  snapshot.fieldIndex = fieldNum;
  // Report rows use the menu label: separate sources can share an MDV
  // field name, such as DBZ from a Cartesian and a polar source.
  snapshot.fieldName = _params._fields[fieldNum].button_label;
  snapshot.mhdr = mr->h_mhdr;
  snapshot.fhdr = mr->h_fhdr;
  snapshot.vhdr = mr->h_vhdr;
  snapshot.proj = mr->proj;
  snapshot.plane = mr->getHorizPlane();
  _fieldDataQueue.push_front(std::move(snapshot));

  // A field selection replaces or augments the queue used by the click
  // dialog.  Refresh the existing report in place at the last click location.
  _updateClickReport();

  // Refresh an existing hover report when a newly displayed field replaces
  // or augments the saved data beneath a stationary cursor.
  if (_showValue && _mouseValueVisible) {
    _updateMouseValue(_mouseValueX, _mouseValueY);
  }

}

/////////////////////////////////////////////////////////////
// say that the selected field has no data for the time shown
//
// Drawn on the widget, not into the cached grid image, so it goes as
// soon as a read succeeds. Details of the failure are in the log.

void HorizView::_drawNoDataMessage(QPainter &painter, const string &label)
{
  const QRect plot(_zoom->getXMinPixel(), _zoom->getYMaxPixel(),
                   _zoom->getPlotWidth(), _zoom->getPlotHeight());
  const QString message =
    QString("No data for %1").arg(QString::fromStdString(label));
  const int padding = 6;
  QRect box = painter.fontMetrics().boundingRect
    (plot, Qt::AlignCenter | Qt::TextWordWrap, message);
  box.adjust(-padding, -padding, padding, padding);
  painter.save();
  painter.fillRect(box, QColor(_params.background_color));
  painter.setPen(QColor(_params.foreground_color));
  painter.drawRect(box);
  painter.drawText(plot, Qt::AlignCenter | Qt::TextWordWrap, message);
  painter.restore();
}

////////////////////////////////////////////////////////
// establish the data plane shared by retained field snapshots

void HorizView::setFieldDataContext(time_t requestedTime,
                                    double requestedLevel)
{
  if (_fieldDataContextValid && _fieldDataTime == requestedTime &&
      _fieldDataLevel == requestedLevel) {
    return;
  }

  // A field switch preserves this pair, whereas time and level changes do
  // not. Clear before the replacement read completes so cursor values can
  // never report a snapshot from the previous plane.
  _fieldDataContextValid = true;
  _fieldDataTime = requestedTime;
  _fieldDataLevel = requestedLevel;
  clearFieldDataQueue();
}

void HorizView::clearFieldDataQueue()
{
  _fieldDataQueue.clear();
  _mouseValueVisible = false;
  _mouseValueText.clear();
  update();
}

/*************************************************************************
 * print current time - for debugging
 */

void HorizView::_printNow(int ndecimals,
                          ostream &out)
{

  // Get current system time
  auto now = std::chrono::system_clock::now();
  
  // Convert to time_t for calendar time (date + hour:min:sec)
  auto now_time_t = std::chrono::system_clock::to_time_t(now);
  
  // Extract fractional seconds (microseconds)
  auto now_us = std::chrono::time_point_cast<std::chrono::microseconds>(now);
  auto fraction = now_us.time_since_epoch().count() % 1000000; // microseconds part
  
  // Format and print time
  out << std::put_time(std::gmtime(&now_time_t), "%H:%M:%S");
  out << "." << std::setw(ndecimals) << std::setfill('0') << fraction << std::endl;
  
}

/*************************************************************************
 * paintEvent()
 */

void HorizView::paintEvent(QPaintEvent *event)
{

  if (_playbackFrameIndex >= 0 &&
      _playbackFrameIndex < static_cast<int>(_movieFrames.size()) &&
      !_movieFrames[_playbackFrameIndex].isNull()) {
    QPainter painter(this);
    painter.drawImage(0, 0, _movieFrames[_playbackFrameIndex]);
    return;
  }

  const int fieldNum = _selectedField;

  // render data grids to grid image in WorldPlot

  if (_sizeChanged || _zoomChanged) {
    _renderGrids();
    _renderMaps();
  }
  
  // render invalid images
  
  // if (_renderInvalidImages) {
  //   _doRenderInvalidImages(_invalidImagesFrameIndex, _vert);
  //   _renderInvalidImages = false;
  // }
  
  // Copy the cached data layers into the widget.  During a pan gesture these
  // images are translated only for visual feedback; world limits and data
  // requests remain unchanged until the button is released.
  
  QPainter painter(this);
  painter.setCompositionMode(QPainter::CompositionMode_SourceOver);

  painter.save();
  if (_panPreviewActive && !_suppressInteractionGraphics) {
    const QRect plotRect(_zoom->getXMinPixel(), _zoom->getYMaxPixel(),
                         _zoom->getPlotWidth(), _zoom->getPlotHeight());
    painter.setClipRect(plotRect);
    painter.fillRect(plotRect,
                     QColor(string(_params.missing_data_color) == "transparent" ?
                            _params.background_color : _params.missing_data_color));
    painter.translate(_panPreviewX - _mousePressX,
                      _panPreviewY - _mousePressY);
  }

  if (_gridsReady && _mapsReady) {
    painter.drawImage(0, 0, *_zoom->getGridImage());
    if (_mapsEnabled) {
      painter.drawImage(0, 0, *_zoom->getMapsImage());
    }
    painter.drawImage(0, 0, *_zoom->getWindsImage());
  }

  // render the range rings
  
  if (_params.plot_range_rings_fixed || _params.plot_range_rings_from_data) {
    MdvReader *mr = _gd.mread[fieldNum];
    _zoom->drawRangeRingsHoriz(mr ? mr->getHorizPlane().get() : nullptr);
    painter.drawImage(0, 0, *_zoom->getRingsImage());
  }

  if (_gd.prod_mgr && _gd.prod.products_on) {
    painter.drawImage(0, 0, *_zoom->getProductsImage());
    if (!_suppressInteractionGraphics) {
      _drawPickedProduct(painter);
    }
  }
  if (_titanSnapshot && !_titanImage.isNull()) {
    painter.drawImage(0, 0, _titanImage);
  }
  painter.restore();
  
  // set axis areas to background color
  
  _zoom->fillMargins(painter, _params.background_color);
  
  // draw axes
  
  painter.setCompositionMode(QPainter::CompositionMode_SourceOver);
  string projUnits("km");
  if (_proj.getProjType() == Mdvx::PROJ_LATLON) {
    projUnits = "deg";
  }
  _zoom->setYAxisLabelsInside(_params.horiz_tick_values_inside);
  _zoom->setXAxisLabelsInside(_params.horiz_tick_values_inside);
  _zoom->setAxisLineColor(_params.horiz_axes_color);
  _zoom->setAxisTextColor(_params.horiz_axes_color);
  _zoom->setGridColor(_params.horiz_grid_color);
  _zoom->drawAxisLeft(painter, projUnits, true, true, true,
                      _params.horiz_grids_on_at_startup);
  _zoom->drawAxisTop(painter, projUnits, true, true, false, false);
  _zoom->drawAxisRight(painter, projUnits, true, true, false, false);
  _zoom->drawAxisBottom(painter, projUnits, true, true, true,
                        _params.horiz_grids_on_at_startup);
  
  // draw the color scale; an image (RGBA) field carries its own colours

  if (!_gd.mread[fieldNum]->isImage()) {
    const ColorMap &colorMap(_gd.mread[fieldNum]->colorMap);
    _zoom->drawColorScale(colorMap, painter,
                          _params.horiz_axis_label_font_size);
  }

  // title
  
  painter.setPen(_params.foreground_color);
  _zoom->drawTitleTopCenter(painter, _params.horiz_frame_label);

  // the selected field's latest read failed: say so over the plot

  if (_gd.mread[fieldNum]->horizReadFailed()) {
    _drawNoDataMessage(painter, _gd.mread[fieldNum]->button_name);
  }

  // Keep the selected route as a widget overlay rather than baking it into a
  // cached data layer.  It therefore remains visible while fields rerender and
  // can be transformed again whenever the view changes.

  if (!_suppressInteractionGraphics || !_vsectionRouteEditing) {
    _drawVsectionRoute(painter);
  }

  // Draw cursor values directly on the widget so they remain transient rather
  // than becoming part of the cached data or map images.

  if (!_suppressInteractionGraphics && _showValue && _mouseValueVisible) {
    _drawMouseValue(painter);
  }
  
  // click point cross hairs
  
  if (!_suppressInteractionGraphics && _pointClicked) {

    painter.save();

    // The click is retained in world coordinates so its marker follows the
    // same location when a resize or view transform changes pixel geometry.
    const int clickX = _zoom->getIxPixel(_worldClickX);
    const int clickY = _zoom->getIyPixel(_worldClickY);
    int startX = clickX - _params.click_cross_size / 2;
    int endX = clickX + _params.click_cross_size / 2;
    int startY = clickY - _params.click_cross_size / 2;
    int endY = clickY + _params.click_cross_size / 2;

    QPen pen(painter.pen());
    pen.setColor(_params.click_cross_color);
    pen.setStyle(Qt::SolidLine);
    pen.setWidth(_params.click_cross_line_width);
    painter.setPen(pen);

    painter.drawLine(startX, clickY, endX, clickY);
    painter.drawLine(clickX, startY, clickX, endY);
    
    painter.restore();
  }

  // The main legend is a final display annotation, not part of the cached
  // grid. Drawing it after maps, Products, and interaction overlays prevents
  // independently rendered layers from covering its text.
  if (fieldNum >= 0 && fieldNum < _gd.num_datafields &&
      _gd.mread[fieldNum] != nullptr) {
    vector<string> legendText;
    legendText.push_back(_gd.mread[fieldNum]->fieldLabelHoriz());
    _zoom->drawLegends(painter, legendText,
                       _params.horiz_main_legend_pos, _params.horiz_legend_color);
  }

  _sizeChanged = false;
  _zoomChanged = false;

}

////////////////////////
// set show value flag

void HorizView::setShowValue(bool state)

{
  _showValue = state;
  _updateMouseTracking();

  // Disabling the feature must also erase the last transient report.
  if (!_showValue) {
    _mouseValueVisible = false;
    _mouseValueText.clear();
  }
  update();
}

////////////////////////////////////////////////////////
// install the route actually returned with the vertical section

void HorizView::setVsectionRoute(const VsectionRoute &route)
{
  // Do not let completion of an earlier request erase a new route which the
  // user is still drawing. Once that route is submitted, its own response
  // will install the corresponding server geometry.
  if (_vsectionRouteEditing || route.size() < 2) {
    return;
  }
  _vsectionRoute = route;
  update();
}

////////////////////////////////////////////////////////
// control route presentation without discarding returned server geometry

void HorizView::setVsectionRouteVisible(bool visible)
{
  _vsectionRouteVisible = visible;
  update();
}

////////////////////////////////////////////////////////
// set vertical-section route selection mode

void HorizView::setSingleSegmentVsection(bool enabled)
{
  _params.single_segment_vsection = enabled ? pTRUE : pFALSE;

  // A partial route was created under the previous interaction contract.
  // Discard it rather than interpreting its existing points in the new mode.
  if (_vsectionRouteEditing) {
    _cancelVsectionRoute();
  }
}

////////////////////////////////////////////////////////
// update the value report at the current cursor position

void HorizView::_updateMouseValue(int mouseX, int mouseY)
{
  _mouseValueVisible = false;
  _mouseValueText.clear();

  if (!_showValue || _fieldDataQueue.empty()) {
    return;
  }

  const int plotLeft = std::min(_zoom->getXMinPixel(),
                                _zoom->getXMaxPixel());
  const int plotRight = std::max(_zoom->getXMinPixel(),
                                 _zoom->getXMaxPixel());
  const int plotTop = std::min(_zoom->getYMinPixel(),
                               _zoom->getYMaxPixel());
  const int plotBottom = std::max(_zoom->getYMinPixel(),
                                  _zoom->getYMaxPixel());
  if (mouseX < plotLeft || mouseX > plotRight ||
      mouseY < plotTop || mouseY > plotBottom) {
    return;
  }

  const double worldX = _zoom->getXWorld(mouseX);
  const double worldY = _zoom->getYWorld(mouseY);
  double lat, lon;
  _proj.xy2latlon(worldX, worldY, lat, lon);

  // Show the list only where at least one field has data, so the label
  // does not follow the cursor across the map outside every grid.
  const vector<ClickReportField> fields = _getFieldValues(lat, lon);
  if (std::none_of(fields.begin(), fields.end(),
                   [](const ClickReportField &field) {
                     return field.hasValue || field.text == "missing";
                   })) {
    return;
  }
  for (const ClickReportField &field : fields) {
    char line[1024];
    if (!field.hasValue) {
      snprintf(line, sizeof(line), "%s: %s",
               field.name.c_str(), field.text.c_str());
    } else if (field.text.empty()) {
      snprintf(line, sizeof(line), "%s: %g",
               field.name.c_str(), field.value);
    } else {
      snprintf(line, sizeof(line), "%s: %s %s", field.name.c_str(),
               field.units.c_str(), field.text.c_str());
    }
    if (!_mouseValueText.empty()) {
      _mouseValueText += "\n";
    }
    _mouseValueText += line;
  }

  if (!_mouseValueText.empty()) {
    _mouseValueX = mouseX;
    _mouseValueY = mouseY;
    _mouseValueVisible = true;
  }
}

////////////////////////////////////////////////////////
// sample the saved fields at a geographic location

vector<ClickReportField> HorizView::_getFieldValues(double lat,
                                                    double lon) const
{
  vector<ClickReportField> values;

  // The queue retains recently displayed fields, potentially with different
  // projections.  Locate the cursor independently in each saved grid.
  for (const HorizFieldSnapshot &field : _fieldDataQueue) {
    const Mdvx::field_header_t &fhdr = field.fhdr;
    // Locate the gate as renderGridRadarPolar draws it: polar ranges are
    // slant ranges, projected to the ground at the elevation angle.
    double elevDeg = -9999.0;
    if (field.proj.getProjType() == Mdvx::PROJ_POLAR_RADAR &&
        _params.use_cosine_correction) {
      elevDeg = fhdr.grid_minz;
    }
    const bool isImage = fhdr.encoding_type == Mdvx::ENCODING_RGBA32;
    if (isImage && !_params.image_report_rgba_values) {
      continue;
    }

    // Every other field gets a row, so the list does not change as the
    // cursor moves; a field with no value here says why.
    ClickReportField reportField;
    reportField.name = field.fieldName;
    reportField.units = isImage ? "RGBA" : fhdr.units;
    reportField.hasValue = false;
    reportField.text = "no data";

    int gridX, gridY;
    field.proj.latlon2xyIndex(lat, lon, gridX, gridY, false, elevDeg);
    const int64_t dataIndex = (int64_t) gridY * fhdr.nx + gridX;
    const int64_t dataSize = isImage ?
      (int64_t) field.plane->rgba32Data.size() :
      (int64_t) field.plane->fl32Data.size();
    if (gridX < 0 || gridX >= fhdr.nx ||
        gridY < 0 || gridY >= fhdr.ny ||
        dataIndex < 0 || dataIndex >= dataSize) {
      values.push_back(reportField);
      continue;
    }

    // An image cell reports its colour; a transparent cell has no data.
    if (isImage) {
      const ui32 cell = field.plane->rgba32Data[dataIndex];
      if (MdvGetA(cell) == 0) {
        reportField.text = "missing";
      } else {
        char text[64];
        snprintf(text, sizeof(text), "%d, %d, %d, %d",
                 (int) MdvGetR(cell), (int) MdvGetG(cell),
                 (int) MdvGetB(cell), (int) MdvGetA(cell));
        reportField.hasValue = true;
        reportField.text = text;
      }
      values.push_back(reportField);
      continue;
    }

    double value = field.plane->fl32Data[dataIndex];
    if (!std::isfinite(value) ||
        value == fhdr.missing_data_value ||
        value == fhdr.bad_data_value) {
      reportField.text = "missing";
      values.push_back(reportField);
      continue;
    }
    if (fabs(value) < 0.0001) {
      value = 0.0;
    }
    reportField.hasValue = true;
    reportField.text.clear();
    reportField.value = value;
    values.push_back(reportField);
  }

  return values;
}

////////////////////////////////////////////////////////
// refresh the report at the latest click location

void HorizView::_updateClickReport(bool fromClick /* = false */)
{
  if (!_haveClickLocation || _fieldDataQueue.empty()) {
    return;
  }

  const HorizFieldSnapshot &primaryField = _fieldDataQueue.front();
  ClickReport report;
  report.source = ClickReport::Source::Horizontal;
  report.fromClick = fromClick;
  report.dataTime = primaryField.mhdr.time_centroid;
  report.latitude = _worldClickLat;
  report.longitude = _worldClickLon;
  report.x = _worldClickX;
  report.y = _worldClickY;
  report.xUnits =
    (_proj.getProjType() == Mdvx::PROJ_LATLON) ? "deg" : "km";
  report.yUnits = report.xUnits;
  if (primaryField.fhdr.nz > 0) {
    report.height = primaryField.vhdr.level[0];
    report.heightUnits =
      Mdvx::vertTypeZUnits(primaryField.fhdr.vlevel_type);
  }
  report.fields = _getFieldValues(_worldClickLat, _worldClickLon);
  emit clickReportAvailable(report);
}

////////////////////////////////////////////////////////
// draw the value report beside the cursor

void HorizView::_drawMouseValue(QPainter &painter)
{
  const int padding = 3;
  const int cursorOffset = 8;
  const int plotLeft = std::min(_zoom->getXMinPixel(),
                                _zoom->getXMaxPixel());
  const int plotRight = std::max(_zoom->getXMinPixel(),
                                 _zoom->getXMaxPixel());
  const int plotTop = std::min(_zoom->getYMinPixel(),
                               _zoom->getYMaxPixel());
  const int plotBottom = std::max(_zoom->getYMinPixel(),
                                  _zoom->getYMaxPixel());

  const QString label = QString::fromStdString(_mouseValueText);
  const int textFlags = Qt::AlignLeft | Qt::AlignVCenter | Qt::TextDontClip;
  QRect textBounds = painter.fontMetrics().boundingRect
    (QRect(0, 0, plotRight - plotLeft + 1, plotBottom - plotTop + 1),
     textFlags, label);
  const int boxWidth = textBounds.width() + 2 * padding;
  const int boxHeight = textBounds.height() + 2 * padding;

  int boxX = _mouseValueX + cursorOffset;
  if (boxX + boxWidth > plotRight) {
    boxX = _mouseValueX - cursorOffset - boxWidth;
  }
  int boxY = _mouseValueY - cursorOffset - boxHeight;
  if (boxY < plotTop) {
    boxY = _mouseValueY + cursorOffset;
  }
  boxX = std::max(plotLeft,
                  std::min(boxX, std::max(plotLeft,
                                          plotRight - boxWidth + 1)));
  boxY = std::max(plotTop,
                  std::min(boxY, std::max(plotTop,
                                          plotBottom - boxHeight + 1)));

  QRect box(boxX, boxY, boxWidth, boxHeight);
  QColor background(_params.background_color);
  background.setAlpha(210);
  painter.fillRect(box, background);
  painter.setPen(_params.foreground_color);
  painter.drawText(box.adjusted(padding, padding, -padding, -padding),
                   textFlags, label);
}

////////////////////////////////////////////////////////
// keep mouse tracking enabled for every live cursor interaction

void HorizView::_updateMouseTracking()
{
  setMouseTracking(_showValue || _vsectionRouteEditing ||
                   !_params.disable_pick_mode);
}

////////////////////////////////////////////////////////
// select the displayed symbolic product nearest the cursor

void HorizView::_updateProductPick(int mouseX, int mouseY)
{
  if (_params.disable_pick_mode || !_gd.prod_mgr ||
      !_gd.prod.products_on || !_renderFrameValid) {
    if (_gd.prod_mgr) {
      _gd.prod_mgr->clearPickedObject();
    }
    return;
  }

  const int left = std::min(_zoom->getXMinPixel(), _zoom->getXMaxPixel());
  const int right = std::max(_zoom->getXMinPixel(), _zoom->getXMaxPixel());
  const int top = std::min(_zoom->getYMinPixel(), _zoom->getYMaxPixel());
  const int bottom = std::max(_zoom->getYMinPixel(), _zoom->getYMaxPixel());
  if (mouseX < left || mouseX > right || mouseY < top || mouseY > bottom) {
    _gd.prod_mgr->clearPickedObject();
    return;
  }

  const double worldX = _zoom->getXWorld(mouseX);
  const double worldY = _zoom->getYWorld(mouseY);
  double lat = 0.0;
  double lon = 0.0;
  _proj.xy2latlon(worldX, worldY, lat, lon);

  time_t dataTime = 0;
  const int fieldNum = _selectedField;
  if (fieldNum >= 0 && fieldNum < _gd.num_datafields &&
      _gd.mread[fieldNum]) {
    dataTime = _gd.mread[fieldNum]->h_date.utime();
  }
  if (!_renderFrameValid) {
    _gd.prod_mgr->clearPickedObject();
    return;
  }
  const TimelineFrame *frame = &_renderFrame;
  double iconScale = 1.0;
  if (_params.scale_constant > 0.0) {
    iconScale = log10(_params.scale_constant /
                      _gd.h_win.km_across_screen) + 1.0;
    if (iconScale < 0.05) {
      iconScale = 0.0;
    }
  }
  SymprodRenderContext context(*_zoom, _gd.epoch_start, _gd.epoch_end,
                               frame->start, frame->end, dataTime,
                               _gd.h_win.km_across_screen, iconScale);
  _gd.prod_mgr->pickClosestObject(lat, lon, context,
                                  _gd.h_win.km_across_screen / 20.0);
}

////////////////////////////////////////////////////////
// draw hidden details for the product selected by cursor picking

void HorizView::_drawPickedProduct(QPainter &painter)
{
  if (_params.disable_pick_mode || !_gd.prod_mgr ||
      !_renderFrameValid) {
    return;
  }

  time_t dataTime = 0;
  const int fieldNum = _selectedField;
  if (fieldNum >= 0 && fieldNum < _gd.num_datafields &&
      _gd.mread[fieldNum]) {
    dataTime = _gd.mread[fieldNum]->h_date.utime();
  }
  if (!_renderFrameValid) {
    return;
  }
  const TimelineFrame *frame = &_renderFrame;
  double iconScale = 1.0;
  if (_params.scale_constant > 0.0) {
    iconScale = log10(_params.scale_constant /
                      _gd.h_win.km_across_screen) + 1.0;
    if (iconScale < 0.05) {
      iconScale = 0.0;
    }
  }
  SymprodRenderContext context(*_zoom, _gd.epoch_start, _gd.epoch_end,
                               frame->start, frame->end, dataTime,
                               _gd.h_win.km_across_screen, iconScale);
  painter.save();
  painter.setClipRect(QRect(std::min(_zoom->getXMinPixel(),
                                     _zoom->getXMaxPixel()),
                            std::min(_zoom->getYMinPixel(),
                                     _zoom->getYMaxPixel()),
                            abs(_zoom->getXMaxPixel() -
                                _zoom->getXMinPixel()) + 1,
                            abs(_zoom->getYMaxPixel() -
                                _zoom->getYMinPixel()) + 1));
  _gd.prod_mgr->drawPickedQt(painter, context);
  painter.restore();
}

/*************************************************************************
 * initialize the geographic projection
 */

void HorizView::_initProjection()
{

  if (_params.proj_type == Params::PROJ_LATLON) {
    _proj.initLatlon(_params.proj_origin_lon);
  } else if (_params.proj_type == Params::PROJ_FLAT) {
    _proj.initFlat(_params.proj_origin_lat,
                   _params.proj_origin_lon,
                   _params.proj_rotation);
  } else if (_params.proj_type == Params::PROJ_LAMBERT_CONF) {
    _proj.initLambertConf(_params.proj_origin_lat,
                          _params.proj_origin_lon,
                          _params.proj_lat1,
                          _params.proj_lat2);
  } else if (_params.proj_type == Params::PROJ_POLAR_STEREO) {
    Mdvx::pole_type_t poleType = Mdvx::POLE_NORTH;
    if (!_params.proj_pole_is_north) {
      poleType = Mdvx::POLE_SOUTH;
    }
    _proj.initPolarStereo(_params.proj_tangent_lon,
                          poleType,
                          _params.proj_central_scale);
  } else if (_params.proj_type == Params::PROJ_OBLIQUE_STEREO) {
    _proj.initObliqueStereo(_params.proj_origin_lat,
                            _params.proj_origin_lon,
                            _params.proj_tangent_lat,
                            _params.proj_tangent_lon,
                            _params.proj_central_scale);
  } else if (_params.proj_type == Params::PROJ_MERCATOR) {
    _proj.initMercator(_params.proj_origin_lat,
                       _params.proj_origin_lon);
  } else if (_params.proj_type == Params::PROJ_TRANS_MERCATOR) {
    _proj.initTransMercator(_params.proj_origin_lat,
                            _params.proj_origin_lon,
                            _params.proj_central_scale);
  } else if (_params.proj_type == Params::PROJ_ALBERS) {
    _proj.initAlbers(_params.proj_origin_lat,
                     _params.proj_origin_lon,
                     _params.proj_lat1,
                     _params.proj_lat2);
  } else if (_params.proj_type == Params::PROJ_LAMBERT_AZIM) {
    _proj.initLambertAzim(_params.proj_origin_lat,
                          _params.proj_origin_lon);
  }

}

/*************************************************************************
 * initialize zooms
 */

void HorizView::_initZooms()
{

  _zoomLevel = 0;
  _markZoomChanged();
  
  // create defined zooms
  
  for(int izoom = 0; izoom < _params.zoom_levels_n; izoom++) {

    const Params::zoom_level_t &zoomLevel = _params._zoom_levels[izoom];
    
    double minx = zoomLevel.min_x;
    double miny = zoomLevel.min_y;
    double maxx = zoomLevel.max_x;
    double maxy = zoomLevel.max_y;
    
    Params::zoom_units_t units = zoomLevel.units;
    
    if (_proj.getProjType() == Mdvx::PROJ_LATLON &&
        units == Params::ZOOM_LIMITS_IN_KM) {
      
      // convert km limits to lat/lon: km are relative to the display
      // origin, and the lat/lon display projection itself is in degrees,
      // so convert with a flat projection at that origin
      
      double minKmX = minx;
      double maxKmX = maxx;
      double minKmY = miny;
      double maxKmY = maxy;

      MdvxProj flat;
      flat.initFlat(_params.proj_origin_lat, _params.proj_origin_lon, 0.0);
      flat.xy2latlon(minKmX, minKmY, miny, minx);
      flat.xy2latlon(maxKmX, maxKmY, maxy, maxx);
      
    } else if (_proj.getProjType() != Mdvx::PROJ_LATLON &&
               units == Params::ZOOM_LIMITS_IN_DEG) {
      
      // convert lat/lon limits to km
      
      double minLon = minx;
      double maxLon = maxx;
      double minLat = miny;
      double maxLat = maxy;
      
      _proj.latlon2xy(minLat, minLon, minx, miny);
      _proj.latlon2xy(maxLat, maxLon, maxx, maxy);

    }
    
    WorldPlot world;
    _initWorld(world, zoomLevel.label);
    world.setWorldLimits(minx, miny, maxx, maxy);
    _definedZooms.push_back(world);
    
    if (strcmp(zoomLevel.label, _params.start_zoom_label) == 0) {
      _zoomLevel = izoom;
    }
    
  } // izoom
  
  _zoom = &_definedZooms[_zoomLevel];
  _updateGlobalCurrentZoom();
  
}

////////////////////////////////////////////
// copy current zoom limits to globals

void HorizView::_updateGlobalCurrentZoom()
{
  _gd.h_win.cmin_y = _zoom->getYMinWorld();
  _gd.h_win.cmax_y = _zoom->getYMaxWorld();
  _gd.h_win.cmin_x = _zoom->getXMinWorld();
  _gd.h_win.cmax_x = _zoom->getXMaxWorld();
}

/*************************************************************************
 * initialize WorldPlot()
 */

void HorizView::_initWorld(WorldPlot &world,
                           const string &name)

{

  world.setName(name);
  world.setWindowGeom(width(), height(), 0, 0);
  
  world.setLeftMargin(_params.horiz_left_margin);
  world.setRightMargin(_params.horiz_right_margin);
  world.setTopMargin(_params.horiz_top_margin);
  world.setBottomMargin(_params.horiz_bottom_margin);
  world.setTitleTextMargin(_params.horiz_title_text_margin);
  world.setLegendTextMargin(_params.horiz_legend_text_margin);
  world.setAxisTextMargin(_params.horiz_axis_text_margin);
  world.setColorScaleWidth(_params.horiz_color_scale_width);

  world.setXAxisTickLen(_params.horiz_axis_tick_len);
  world.setXNTicksIdeal(_params.horiz_n_ticks_ideal);
  world.setYAxisTickLen(_params.horiz_axis_tick_len);
  world.setYNTicksIdeal(_params.horiz_n_ticks_ideal);

  world.setTitleFontSize(_params.horiz_title_font_size);
  world.setAxisLabelFontSize(_params.horiz_axis_label_font_size);
  world.setTickValuesFontSize(_params.horiz_tick_values_font_size);
  world.setLegendFontSize(_params.horiz_legend_font_size);

  world.setTitleColor(_params.horiz_title_color);
  world.setAxisLineColor(_params.horiz_axes_color);
  world.setAxisTextColor(_params.horiz_axes_color);
  world.setGridColor(_params.horiz_grid_color);

  world.setProjection(_proj);
  
}

//////////////////////////////////////////////
// set the timeline frame used for rendering
//
// A copy: the frame stays that of the rendered data until the next render,
// so retained data are redrawn, and products and picks matched, against
// the frame they were requested for.

void HorizView::setRenderFrame(int frameIndex, const TimelineFrame &frame)
{
  _renderFrameIndex = frameIndex;
  _renderFrame = frame;
  _renderFrameValid = true;
}

//////////////////////////////////////////////
// set flags to control frame rendering

void HorizView::triggerGridRendering(int fieldNum, int frameIndex,
                                     const TimelineFrame &frame)

{

  _renderFramePage = fieldNum;
  setRenderFrame(frameIndex, frame);

  // save field data to queue

  _saveFieldDataToQueue(fieldNum);

  // render data grids to grid image in WorldPlot
  
  _renderGrids();
  
  // A rendered field and its live color scale form one visual update. Force a
  // complete paint now so the inexpensive scale redraw cannot lag the cached
  // grid image.
  repaint();
  
}

/////////////////////////////////////////////////////////////
// rerender retained data without changing its request state

void HorizView::rerenderGrid()
{
  const int fieldNum = _selectedField;
  if (_renderFrameValid &&
      fieldNum >= 0 && fieldNum < _gd.num_datafields &&
      _gd.mread[fieldNum] != nullptr &&
      _gd.mread[fieldNum]->isValidH()) {
    _renderGrids();
  }

  // A horizontal read temporarily invalidates the reader while its buffers
  // are replaced. Avoid regenerating the cached grid in that interval, but
  // still repaint live annotations such as an interactively edited color bar.
  repaint();
}

/////////////////////////////////////////////////////////////
// rebuild map overlays after their menu state changes

void HorizView::rerenderMaps()
{
  // Maps are cached independently from the gridded data. Rebuild only that
  // image so a display-only menu change neither waits for nor requests MDV.
  _renderMaps();
  repaint();
}

/////////////////////////////////////////////////////////////
// rerender symbolic products from the retained SPDB data

void HorizView::rerenderProducts()
{
  _renderProducts();
  repaint();
}

/////////////////////////////////////////////////////////////
// redraw the product layer with only current products, or all again

void HorizView::setCurrentProductsOnly(bool currentOnly)
{
  _currentProductsOnly = currentOnly;
  _renderProducts();
}

/////////////////////////////////////////////////////////////
// rerender model winds from retained paired U/V data

void HorizView::rerenderWinds()
{
  _renderWinds();
  repaint();
}

void HorizView::_renderWinds()
{
  if (!_zoom || !_gd.wind_mgr) {
    return;
  }

  // WorldPlot draws from plain inputs: the ready layers' planes and
  // settings.
  _zoom->renderWinds(_gd.wind_mgr->horizontalLayers());
}

/////////////////////////////////////////////////////////////
// manage immutable composites used by movie playback

void HorizView::clearMovieFrames(int frameCount)
{
  _playbackFrameIndex = -1;
  _movieFrames.assign(std::max(0, frameCount), QImage());
  update();
}

bool HorizView::hasMovieFrame(int frameIndex) const
{
  return frameIndex >= 0 &&
    frameIndex < static_cast<int>(_movieFrames.size()) &&
    !_movieFrames[frameIndex].isNull();
}

QImage HorizView::movieFrameImage(int frameIndex) const
{
  if (!hasMovieFrame(frameIndex)) {
    return QImage();
  }
  // QImage copies are implicitly shared, so the exporter gets stable
  // value semantics without duplicating the complete movie in memory.
  return _movieFrames[frameIndex];
}

bool HorizView::captureMovieFrame(int frameIndex)
{
  if (frameIndex < 0 || frameIndex >= static_cast<int>(_movieFrames.size()) ||
      width() <= 0 || height() <= 0) {
    if (_params.debug) {
      cerr << "Movie capture: invalid horizontal target frame="
           << frameIndex + 1 << " cacheSize=" << _movieFrames.size()
           << " widgetSize=" << width() << "x" << height() << endl;
    }
    return false;
  }
  _playbackFrameIndex = -1;
  if (_params.debug) {
    cerr << "Movie capture: rendering horizontal frame " << frameIndex + 1
         << " size=" << width() << "x" << height() << endl;
  }
  _movieFrames[frameIndex] = captureImageWithoutInteractions();
  if (_params.debug) {
    cerr << "Movie capture: horizontal frame " << frameIndex + 1
         << (_movieFrames[frameIndex].isNull() ? " failed" : " complete")
         << endl;
  }
  return !_movieFrames[frameIndex].isNull();
}

/////////////////////////////////////////////////////////////
// capture configured display layers without live interaction graphics

QImage HorizView::captureImageWithoutInteractions()
{
  if (width() <= 0 || height() <= 0) {
    return QImage();
  }

  const bool restoreRubberBand = _rubberBand && _rubberBand->isVisible();
  if (restoreRubberBand) {
    _rubberBand->hide();
  }

  QImage image(size(), QImage::Format_ARGB32_Premultiplied);
  image.fill(QColor(QString::fromStdString(_params.background_color)));
  {
    // Render directly into an image instead of using QWidget::grab(). The
    // latter enters the window-system capture path, where a scheduled
    // horizontal request can issue another data/render cycle while a movie
    // frame is being captured. Direct rendering remains synchronous and uses the already
    // settled layer caches for this frame.
    QScopedValueRollback<bool> suppress(
      _suppressInteractionGraphics, true);
    render(&image);
  }

  if (restoreRubberBand) {
    _rubberBand->show();
  }
  return image;
}

bool HorizView::showMovieFrame(int frameIndex)
{
  if (!hasMovieFrame(frameIndex)) {
    return false;
  }
  _playbackFrameIndex = frameIndex;
  repaint();
  return true;
}

void HorizView::stopMoviePlayback()
{
  _playbackFrameIndex = -1;
  repaint();
}

void HorizView::setMovieInteractionActive(bool active)
{
  _movieActive = active;
  if (!active) {
    return;
  }

  // Cached playback cannot provide frame-specific data for transient canvas
  // tools. Clear any gesture or sample inherited from live mode so it cannot
  // reappear with stale coordinates when playback stops.
  _activeMouseButton = Qt::NoButton;
  _panPreviewActive = false;
  _mouseValueVisible = false;
  _mouseValueText.clear();
  unsetCursor();
  if (_rubberBand) {
    _rubberBand->hide();
  }
  if (_vsectionRouteEditing) {
    _cancelVsectionRoute();
  }
  if (_gd.prod_mgr) {
    _gd.prod_mgr->clearPickedObject();
  }
  update();
}
  
/*************************************************************************
 * _renderGrids()
 */

void HorizView::_renderGrids()
{
  
  if(_gd.debug2) {
    fprintf(stderr,
            "Rendering Horizontal movie_frame %d - field: %d\n",
            _renderFrameIndex, _renderFramePage);
  }

  if (!_renderFrameValid) {
    return;
  }
  const TimelineFrame *frame = &_renderFrame;
  _controlRenderGrid(_renderFramePage);
  

  _gridsReady = true;

  _renderWinds();

  _renderProducts();

  _renderTitan();
  
}

/////////////////////////////////////////////////////////////
// render symbolic products into their independent overlay

void HorizView::_renderProducts()
{
  if (!_zoom || !_gd.prod_mgr || !_renderFrameValid) {
    return;
  }

  time_t dataTime = 0;
  const int fieldNum = _selectedField;
  if (fieldNum >= 0 && fieldNum < _gd.num_datafields &&
      _gd.mread[fieldNum] != nullptr) {
    dataTime = _gd.mread[fieldNum]->h_date.utime();
  }
  if (!_renderFrameValid) {
    return;
  }
  const TimelineFrame *frame = &_renderFrame;
  _zoom->renderSymprods(_gd.prod_mgr->displayProducts(_currentProductsOnly),
                        _gd.epoch_start, _gd.epoch_end,
                        frame->start, frame->end,
                        dataTime, _gd.h_win.km_across_screen);
}

/////////////////////////////////////////////////////////////
// TITAN storms and tracks

void HorizView::setTitanLayer(std::shared_ptr<const TitanSnapshot> snapshot,
                              const TitanDisplayOptions &options,
                              const TitanSelection &selection)
{
  _titanSnapshot = std::move(snapshot);
  _titanOptions = options;
  _titanSelection = selection;
  _renderTitan();
  update();
}

// Draw the TITAN layer for the scan matched to the rendered frame
// (TitanSnapshot::scanForFrame), into an image the size of the
// canvas, like the products layer.

void HorizView::_renderTitan()
{
  if (!_titanSnapshot) {
    _titanImage = QImage();
    _titanScan = -1;
    return;
  }
  if (!_zoom || !_renderFrameValid) {
    return;
  }
  const int width = _zoom->getWidthPixels();
  const int height = _zoom->getHeightPixels();
  if (width <= 0 || height <= 0) {
    return;
  }
  if (_titanImage.width() != width || _titanImage.height() != height) {
    _titanImage = QImage(width, height, QImage::Format_ARGB32_Premultiplied);
  }
  int scanIndex = _titanSnapshot->scanForFrame(
          _renderFrame.start, _renderFrame.mid, _renderFrame.end,
          _titanOptions.scanSearchSecs);
  // a partial track depends on the scan, so the selection is resolved
  // for each frame drawn
  TitanSelectedTracks selected =
    TitanSelectedTracks::resolve(*_titanSnapshot, _titanSelection,
                                 _titanOptions, scanIndex);
  TitanRenderer::render(_titanImage, *_zoom, *_titanSnapshot,
                        _titanOptions, selected, scanIndex);
  _titanScan = scanIndex;
  emit titanScanRendered(scanIndex);
}

/**********************************************************************
 * RENDER_HORIZ_DISPLAY: Render a complete horizontal plane of data a
 *        and its associated overlays and labels  labels. 
 */

int HorizView::_controlRenderGrid(int page)
{

  if(_params.images_creation_mode != Params::CREATE_IMAGES_THEN_EXIT) {
    PMU_auto_register("Rendering (OK)");
  }

  if(_gd.debug2) fprintf(stderr,"Rendering Plan View Image, page :%d\n",page);

  // compute distance across the image for setting font sizes, etc.
  switch(_gd.display_projection) {
    default:
    case Mdvx::PROJ_FLAT :
    case Mdvx::PROJ_LAMBERT_CONF :
      /* compute km across the image */
      _gd.h_win.km_across_screen = (_gd.h_win.cmax_x - _gd.h_win.cmin_x);
      break;

    case Mdvx::PROJ_LATLON :
      _gd.h_win.km_across_screen = (_gd.h_win.cmax_x - _gd.h_win.cmin_x) * KM_PER_DEG_AT_EQ;
      break;
  }

  MdvReader *mr = _gd.mread[page];

  const auto renderTerrainMask = [this, mr]() {
    MdvReader *terrain = _gd.layers.earth.terr;
    if (!_gd.layers.earth.terrain_active || terrain == nullptr ||
        !terrain->isValidH() || mr == nullptr || !mr->isValidH() ||
        mr->composite_mode != FALSE || mr->ds_fhdr.nz <= 1 ||
        mr->ds_fhdr.vlevel_type != Mdvx::VERT_TYPE_Z ||
        mr->proj.getProjType() == Mdvx::PROJ_POLAR_RADAR ||
        mr->h_fhdr.nz <= 0) {
      return;
    }

    // Use the actual level returned by MDV rather than the requested value;
    // a closest-plane request may legitimately select a neighboring level.
    _zoom->renderTerrainMask(terrain->getHorizPlane(), mr->h_vhdr.level[0],
                             _params.terrain_height_scaler,
                             _params.terrain_fill_color);
  };
 
  // Clear the grid canvas once, then draw each layer over it, bottom up,
  // as CIDD did: the basemap (CIDD's land use), then the main field
  // and the gridded overlays in the configured order. A layer with no
  // data draws nothing, so the layers beneath it stay visible.

  _zoom->beginGridLayers();

  if (_gd.layers.earth.basemap != nullptr && _gd.layers.earth.basemap_active) {
    _renderFieldGrid(_gd.layers.earth.basemap);
  }

  if(!_params.draw_main_on_top) {
    _renderFieldGrid(mr);
    renderTerrainMask();
  }
     
  /* Render each of the gridded_overlay fields */
  for(int i=0; i < Constants::NUM_GRID_LAYERS; i++) {
    MdvReader *overlay = _gd.mread[_gd.layers.overlay_field[i]];
    if(_gd.layers.overlay_field_on[i] && overlay != NULL && overlay != mr) {
      _renderFieldGrid(overlay);
    }
  }
  
  if(_params.draw_main_on_top) {
    _renderFieldGrid(mr);
    renderTerrainMask();
  }

  return Constants::CIDD_SUCCESS;    /* avaliable data has been rendered */
}

/**********************************************************************
 * RENDER_GRID: Render a horizontal plane of  gridded data 
 *    Returns 1 on success, 0 on failure
 */

int HorizView::_renderFieldGrid(MdvReader *mr)
  
{
  
  if (mr == NULL) {
    return Constants::CIDD_SUCCESS;
  }

  // Render with appropriate rendering routine.
  // Images (RGBA fields) are always drawn cell by cell, never contoured,
  // whatever the field's render method.
  
  Mdvx::projection_type_t projType = mr->proj.getProjType();
  const PjgMath &dataMath = mr->proj.getPjgMath();
  const PjgMath &displayMath = _proj.getPjgMath();
  const bool isImage = mr->isImage();
  
  // WorldPlot draws from a snapshot: the installed plane, shared, and a
  // copy of the field's settings.
  // Nothing installed yet, or the latest read failed: the installed
  // plane, if any, belongs to an older request, so draw nothing.
  const HorizGrid grid{mr->getHorizPlane(), mr->fieldStyle()};
  if (!grid.plane || mr->horizReadFailed()) {
    return Constants::CIDD_SUCCESS;
  }

  if (mr->render_method == NONE && !isImage) {
    // line contours only, below
  } else if (projType == Mdvx::PROJ_POLAR_RADAR) {
    _zoom->renderGridRadarPolar(grid);
  } else if (mr->render_method == FILLED_CONTOURS && !isImage) {
    // Polar data retains its gate polygons, while Cartesian grids share one
    // contour path which handles any projection distortion internally.
    _zoom->renderFilledContours(grid);
  } else if (dataMath == displayMath) {
    _zoom->renderGridRect(grid);
  } else {
    _zoom->renderGridDistorted(grid);
  }

  // Line contours are an overlay choice independent of how the underlying
  // colors were filled. Polar radar gates retain their native geometry and do
  // not currently have a Cartesian contour topology suitable for this path.
  if (mr->overlay_line_contours && !isImage &&
      projType != Mdvx::PROJ_POLAR_RADAR) {
    _zoom->renderLineContours(grid);
  }

  return Constants::CIDD_SUCCESS;
}

/*************************************************************************
 * zoomBack the view
 */

void HorizView::zoomBackView()
{
  if (_movieActive) {
    emit movieInteractionBlocked();
    return;
  }
  if (_customZooms.size() <= 1) {
    // go back to defined zooms
    _customZooms.clear();
    _zoom = &_definedZooms[_zoomLevel];
  } else {
    // go back to previous custom zoom
    _customZooms.pop_back();
    _zoom = &_customZooms[_customZooms.size()-1];
  }
  _updateGlobalCurrentZoom();
  _markZoomChanged();
  update();
}

/*************************************************************************
 * zoom all the way out
 */

void HorizView::zoomOutView()
{
  if (_movieActive) {
    emit movieInteractionBlocked();
    return;
  }
  _customZooms.clear();
  _zoom = &_definedZooms[_zoomLevel];
  _updateGlobalCurrentZoom();
  _markZoomChanged();
  update();
}

//////////////////////////////////////////////////
// set zoom index in _definedZooms
// called from GuiManager in response to zoom menu selection

void HorizView::setZoomIndex(int zoomIndex)
{
  if (_movieActive) {
    emit movieInteractionBlocked();
    return;
  }
  if (zoomIndex > (int) _definedZooms.size() - 1) {
    zoomIndex = (int) _definedZooms.size() - 1;
  }
  _zoomLevel = zoomIndex;
  _zoom = &_definedZooms[_zoomLevel];
  _updateGlobalCurrentZoom();
  _markZoomChanged();
  update();
}

/////////////////////////////////////////////////////////
// check for zoom change

bool HorizView::checkForZoomChange()
{
  if (_zoomRequestPending) {
    _zoomRequestPending = false;
    return true;
  } else {
    return false;
  }
}

/////////////////////////////////////////////////////////
// invalidate live layers after the display transform changes

void HorizView::_markZoomChanged()
{
  // Request and paint state are intentionally separate. The request may be
  // consumed before Qt delivers a paint event; retaining the paint
  // flag prevents a newly copied WorldPlot from exposing empty image buffers.
  _zoomRequestPending = true;
  _zoomChanged = true;
  _gridsReady = false;
  _mapsReady = false;
  emit zoomChanged();
}

/*************************************************************************
 * setRings()
 */

void HorizView::setRingsFixed(const bool enabled)
{
  _params.plot_range_rings_fixed = (enabled?pTRUE:pFALSE);
  emit overlaysChanged();
}

void HorizView::setRingsDataDriven(const bool enabled)
{
  _params.plot_range_rings_from_data = (enabled?pTRUE:pFALSE);
  emit overlaysChanged();
}


/*************************************************************************
 * setGrids()
 */

void HorizView::setGrids(const bool enabled)
{
  _params.horiz_grids_on_at_startup = (enabled?pTRUE:pFALSE);
  emit overlaysChanged();
}


/*************************************************************************
 * Slots
 *************************************************************************/

/*************************************************************************
 * mousePressEvent()
 */

void HorizView::mousePressEvent(QMouseEvent *e)
{

  if (_movieActive) {
    _activeMouseButton = Qt::NoButton;
    emit movieInteractionBlocked();
    e->accept();
    return;
  }

#if QT_VERSION >= 0x060000
  QPointF pos(e->position());
#else
  QPointF pos(e->pos());
#endif

  _activeMouseButton = effectiveButton(e);

  _mousePressX = pos.x();
  _mousePressY = pos.y();
  _worldPressX = _zoom->getXWorld(_mousePressX);
  _worldPressY = _zoom->getYWorld(_mousePressY);

  if (_activeMouseButton == Qt::RightButton) {
    if (e->modifiers() & Qt::ShiftModifier) {
      // Ordinary right-button gestures belong to vertical-section selection.
      // Use an explicit modifier for interaction help so the two gestures
      // cannot become ambiguous.
      _activeMouseButton = Qt::NoButton;
      emit customContextMenuRequested(pos.toPoint());
      return;
    }

    setFocus(Qt::MouseFocusReason);
    _vsectionRouteVisible = true;
    if (!_vsectionRouteEditing) {
      _vsectionRoute.clear();
      _vsectionRouteEditing =
        _appendVsectionRoutePoint(pos.x(), pos.y());
      _updateMouseTracking();
    }
    _vsectionPreviewX = pos.x();
    _vsectionPreviewY = pos.y();
    update();
  } else if (_activeMouseButton == Qt::LeftButton) {
    if (!_rubberBand) {
      _rubberBand = new QRubberBand(QRubberBand::Rectangle, this);
    }
    _rubberBand->setGeometry(pos.x(), pos.y(), 0, 0);
    _rubberBand->show();
  } else if (_activeMouseButton == Qt::MiddleButton) {
    _panPreviewActive = true;
    _panPreviewX = _mousePressX;
    _panPreviewY = _mousePressY;
    _mouseValueVisible = false;
    setCursor(Qt::ClosedHandCursor);
  }
}


/*************************************************************************
 * mouseMoveEvent(), mouse button is down and mouse is moving
 */

void HorizView::mouseMoveEvent(QMouseEvent * e)
{

  if (_movieActive) {
    return;
  }

  // Zooming with the mouse

#if QT_VERSION >= 0x060000
  QPointF pos(e->position());
#else
  QPointF pos(e->pos());
#endif

  int xx = pos.x();
  int yy = pos.y();
  int deltaX = xx - _mousePressX;
  int deltaY = yy - _mousePressY;

  if (_vsectionRouteEditing) {
    _vsectionPreviewX = xx;
    _vsectionPreviewY = yy;
    update();
  }

  if (_showValue && _activeMouseButton != Qt::MiddleButton) {
    _updateMouseValue(xx, yy);
    update();
  }

  if (_activeMouseButton == Qt::NoButton && !_params.disable_pick_mode) {
    _updateProductPick(xx, yy);
    update();
  }

  // Mouse tracking also delivers moves with no gesture in progress.  Right
  // gestures edit the section route and must not create a zoom band.

  if (_activeMouseButton == Qt::NoButton ||
      _activeMouseButton == Qt::RightButton) {
    return;
  }

  if (_activeMouseButton == Qt::MiddleButton) {
    _panPreviewX = xx;
    _panPreviewY = yy;
    update();
    return;
  }

  // Make the rubberband aspect ratio match that
  // of the window

  double aspectRatio =
    (double) _zoom->getPlotHeight() / (double) _zoom->getPlotWidth();
  
  double dx = std::max(fabs((double)deltaX),
                       fabs((double)deltaY) / aspectRatio);
  double dy = dx * aspectRatio;
  
  // double dx = fabs(deltaY / aspectRatio);
  // double dy = fabs(dx * aspectRatio);
  
  // Preserve the signs

  if (deltaX < 0) dx = -dx;
  if (deltaY < 0) dy = -dy;

  int moveX = (int) floor(dx + 0.5);
  int moveY = (int) floor(dy + 0.5);

  QRect newRect = QRect(_mousePressX, _mousePressY, moveX, moveY);

  _zoomCornerX = _mousePressX + moveX;
  _zoomCornerY = _mousePressY + moveY;

  newRect = newRect.normalized();

  if (_rubberBand) {
    _rubberBand->setGeometry(newRect);
  }

}

////////////////////////////////////////////////////////
// clear the cursor value when leaving the canvas

void HorizView::leaveEvent(QEvent *event)
{
  _mouseValueVisible = false;
  _mouseValueText.clear();
  if (_gd.prod_mgr) {
    _gd.prod_mgr->clearPickedObject();
  }
  update();
  QWidget::leaveEvent(event);
}

/*************************************************************************
 * mouseReleaseEvent()
 */
void HorizView::mouseReleaseEvent(QMouseEvent *e)
{

  if (_movieActive) {
    _activeMouseButton = Qt::NoButton;
    _panPreviewActive = false;
    unsetCursor();
    if (_rubberBand) {
      _rubberBand->hide();
    }
    e->accept();
    return;
  }

  _pointClicked = false;

  // If the mouse hasn't moved much, assume we are clicking rather than
  // zooming

#if QT_VERSION >= 0x060000
  QPointF pos(e->position());
#else
  QPointF pos(e->pos());
#endif

  // Use the button normalized at press time.  In particular, an Option-drag
  // remains a middle-button gesture even if Option is released first.

  const Qt::MouseButton gestureButton = _activeMouseButton;
  _activeMouseButton = Qt::NoButton;

  if (gestureButton == Qt::MiddleButton) {
    _panPreviewActive = false;
    unsetCursor();
    _panView(pos.x(), pos.y());
    if (_showValue) {
      _updateMouseValue(pos.x(), pos.y());
    }
    update();
    return;
  }
  if (gestureButton == Qt::RightButton) {
    if (_vsectionRouteEditing) {
      _vsectionPreviewX = pos.x();
      _vsectionPreviewY = pos.y();
      const bool endpointAdded =
        _appendVsectionRoutePoint(pos.x(), pos.y());

      // Single-segment mode treats one drag as the complete interaction. If
      // the endpoint is invalid, discard the starting point so a later drag
      // cannot unintentionally continue it as a multi-segment route.

      if (_params.single_segment_vsection) {
        if (endpointAdded) {
          _completeVsectionRoute();
        } else {
          _cancelVsectionRoute();
        }
      } else {
        update();
      }
    }
    return;
  }
  if (gestureButton == Qt::NoButton) {
    if (_rubberBand) {
      _rubberBand->hide();
    }
    return;
  }

  _mouseReleaseX = pos.x();
  _mouseReleaseY = pos.y();

  double distX = _mouseReleaseX - _mousePressX;
  double distY = _mouseReleaseY - _mousePressY;
  double distMoved = sqrt(distX * distX + distY * distY);
  
  if (distMoved <= 20) {
    
    // mouse moved less than 20 pixels, so we interpret that as a click
    // get click location in world coords
    
    _worldReleaseX = _zoom->getXWorld(_mouseReleaseX);
    _worldReleaseY = _zoom->getYWorld(_mouseReleaseY);

    _pointClicked = true;
    _worldClickX = _worldReleaseX;
    _worldClickY = _worldReleaseY;
    _proj.xy2latlon(_worldClickX, _worldClickY, _worldClickLat, _worldClickLon);
    _haveClickLocation = true;

    // HorizView owns coordinate conversion and grid sampling; GuiManager
    // receives a view-independent report and owns its presentation.
    _updateClickReport(true);

    // TITAN track selection: a storm of the scan shown, at the click
    // (in the canvas pixels the layer is drawn in); a click away from
    // the storms leaves the selection as it is
    if (_titanSnapshot && _titanOptions.show &&
        _titanOptions.clickToSelect && _titanScan >= 0 &&
        _titanScan < _titanSnapshot->nScans()) {
      TitanRenderer::Pick picked =
        TitanRenderer::pick(*_zoom, *_titanSnapshot, _titanOptions,
                            _titanScan,
                            QPointF(_mouseReleaseX, _mouseReleaseY));
      if (picked.found()) {
        emit titanStormPicked(picked.iday, picked.stormIndex);
      }
    }
    update();

  } else {

    // mouse moved more than 20 pixels, so a zoom occurred
    // save current zoom
    
    char zoomName[1024];
    snprintf(zoomName, 1024, "saved-zoom-%d", (int) _customZooms.size());
    _customZooms.push_back(*_zoom);
    _customZooms[_customZooms.size()-1].setName(zoomName);
    _zoom = &_customZooms[_customZooms.size()-1];
    _updateGlobalCurrentZoom();
    _markZoomChanged();
    
    // handle the zoom action
    
    _worldPressX = _zoom->getXWorld(_mousePressX);
    _worldPressY = _zoom->getYWorld(_mousePressY);
    _worldReleaseX = _zoom->getXWorld(_zoomCornerX);
    _worldReleaseY = _zoom->getYWorld(_zoomCornerY);
    
    // update world coords transform
    
    _zoom->setWorldLimits(_worldPressX, _worldPressY,
                          _worldReleaseX, _worldReleaseY);
    
    _zoom->updatePixelScales();
    
    // enable unzooms
    
    emit unzoomAvailable(true);
    
    // render
    
    update();
  
  }
    
  // hide the rubber band

  if (_rubberBand) {
    _rubberBand->hide();
  }
  
}

/*
 * mouseDoubleClickEvent()
 */

void HorizView::mouseDoubleClickEvent(QMouseEvent *e)
{
  if (_movieActive) {
    emit movieInteractionBlocked();
    e->accept();
    return;
  }
  if (effectiveButton(e) != Qt::RightButton ||
      (e->modifiers() & Qt::ShiftModifier)) {
    QWidget::mouseDoubleClickEvent(e);
    return;
  }

#if QT_VERSION >= 0x060000
  const QPointF pos(e->position());
#else
  const QPointF pos(e->pos());
#endif

  if (!_params.single_segment_vsection && _vsectionRouteEditing) {
    _appendVsectionRoutePoint(pos.x(), pos.y());
    _completeVsectionRoute();
  }
  _activeMouseButton = Qt::NoButton;
  e->accept();
}

/*
 * keyPressEvent()
 */

void HorizView::keyPressEvent(QKeyEvent *e)
{
  if (_vsectionRouteEditing && e->key() == Qt::Key_Escape) {
    _cancelVsectionRoute();
    e->accept();
    return;
  }

  if (_vsectionRouteEditing && e->key() == Qt::Key_Backspace) {
    _vsectionRoute.removeLast();
    if (_vsectionRoute.empty()) {
      _cancelVsectionRoute();
    } else {
      _vsectionPreviewX = _zoom->getIxPixel(_vsectionRoute.back().x);
      _vsectionPreviewY = _zoom->getIyPixel(_vsectionRoute.back().y);
      update();
    }
    e->accept();
    return;
  }

  QWidget::keyPressEvent(e);
}

////////////////////////////////////////////////////////
// append a route point if it is inside the plot and distinct

bool HorizView::_appendVsectionRoutePoint(int mouseX, int mouseY)
{
  const int plotLeft = std::min(_zoom->getXMinPixel(),
                                _zoom->getXMaxPixel());
  const int plotRight = std::max(_zoom->getXMinPixel(),
                                 _zoom->getXMaxPixel());
  const int plotTop = std::min(_zoom->getYMinPixel(),
                               _zoom->getYMaxPixel());
  const int plotBottom = std::max(_zoom->getYMinPixel(),
                                  _zoom->getYMaxPixel());
  if (mouseX < plotLeft || mouseX > plotRight ||
      mouseY < plotTop || mouseY > plotBottom) {
    return false;
  }

  // A double-click and a stationary press/release can deliver the same point
  // more than once.  Apply the tolerance in screen space so it has consistent
  // interaction behavior at every zoom level.

  if (!_vsectionRoute.empty()) {
    const int lastX = _zoom->getIxPixel(_vsectionRoute.back().x);
    const int lastY = _zoom->getIyPixel(_vsectionRoute.back().y);
    if (std::hypot(mouseX - lastX, mouseY - lastY) <= 5.0) {
      return false;
    }
  }

  const double x = _zoom->getXWorld(mouseX);
  const double y = _zoom->getYWorld(mouseY);
  double lat = 0.0;
  double lon = 0.0;
  _proj.xy2latlon(x, y, lat, lon);
  _vsectionRoute.append(x, y, lat, lon);
  return true;
}

////////////////////////////////////////////////////////
// cancel the route currently being constructed

void HorizView::_cancelVsectionRoute()
{
  _vsectionRoute.clear();
  _vsectionRouteEditing = false;
  _activeMouseButton = Qt::NoButton;
  _updateMouseTracking();
  update();
}

////////////////////////////////////////////////////////
// publish a completed route

void HorizView::_completeVsectionRoute()
{
  if (_vsectionRoute.size() < 2) {
    return;
  }

  _vsectionRouteEditing = false;
  _updateMouseTracking();
  emit verticalRouteCompleted(_vsectionRoute);
  update();
}

////////////////////////////////////////////////////////
// draw the committed route and its live extension

void HorizView::_drawVsectionRoute(QPainter &painter)
{
  if (!_vsectionRouteVisible || _vsectionRoute.empty()) {
    return;
  }

  painter.save();
  const QRect plotRect(std::min(_zoom->getXMinPixel(), _zoom->getXMaxPixel()),
                       std::min(_zoom->getYMinPixel(), _zoom->getYMaxPixel()),
                       std::abs(_zoom->getPlotWidth()),
                       std::abs(_zoom->getPlotHeight()));
  painter.setClipRect(plotRect);
  if (_panPreviewActive && !_suppressInteractionGraphics) {
    painter.translate(_panPreviewX - _mousePressX,
                      _panPreviewY - _mousePressY);
  }

  QPen routePen(QColor(_params.route_path_color));
  routePen.setWidth(2);
  routePen.setCapStyle(Qt::RoundCap);
  routePen.setJoinStyle(Qt::RoundJoin);
  painter.setPen(routePen);

  QPainterPath path;
  const std::vector<VsectionRoute::Point> &points = _vsectionRoute.points();
  path.moveTo(_zoom->getPixelPointF(points[0].x, points[0].y));
  for (size_t ii = 1; ii < points.size(); ++ii) {
    path.lineTo(_zoom->getPixelPointF(points[ii].x, points[ii].y));
  }
  painter.drawPath(path);

  painter.setBrush(QColor(_params.route_path_color));
  for (const VsectionRoute::Point &point : points) {
    const QPointF pixel = _zoom->getPixelPointF(point.x, point.y);
    painter.drawEllipse(pixel, 3.0, 3.0);
  }

  if (_vsectionRouteEditing) {
    routePen.setStyle(Qt::DashLine);
    painter.setPen(routePen);
    const QPointF last = _zoom->getPixelPointF(points.back().x,
                                                points.back().y);
    painter.drawLine(last, QPointF(_vsectionPreviewX, _vsectionPreviewY));
  }

  painter.restore();
}

////////////////////////////////////////////////////////
// pan the current view using a middle-button drag

void HorizView::_panView(int mouseReleaseX, int mouseReleaseY)
{
  if (_movieActive) {
    emit movieInteractionBlocked();
    return;
  }
  const int deltaPixelsX = mouseReleaseX - _mousePressX;
  const int deltaPixelsY = mouseReleaseY - _mousePressY;
  if (abs(deltaPixelsX) <= 5 && abs(deltaPixelsY) <= 5) {
    return;
  }

  const double worldReleaseX = _zoom->getXWorld(mouseReleaseX);
  const double worldReleaseY = _zoom->getYWorld(mouseReleaseY);
  const double shiftX = _worldPressX - worldReleaseX;
  const double shiftY = _worldPressY - worldReleaseY;

  double minX = _zoom->getXMinWorld() + shiftX;
  double maxX = _zoom->getXMaxWorld() + shiftX;
  double minY = _zoom->getYMinWorld() + shiftY;
  double maxY = _zoom->getYMaxWorld() + shiftY;

  // Preserve the current span at domain edges, matching CIDD's pan behavior.
  // A view as large as the permitted domain cannot be panned on that axis.

  auto constrainToDomain = [](double domainMin, double domainMax,
                              double &viewMin, double &viewMax) {
    const double viewSpan = viewMax - viewMin;
    const double domainSpan = domainMax - domainMin;
    if (viewSpan >= domainSpan) {
      viewMin = domainMin;
      viewMax = domainMax;
    } else if (viewMax > domainMax) {
      viewMin -= viewMax - domainMax;
      viewMax = domainMax;
    } else if (viewMin < domainMin) {
      viewMax += domainMin - viewMin;
      viewMin = domainMin;
    }
  };

  constrainToDomain(_gd.h_win.min_x, _gd.h_win.max_x, minX, maxX);
  constrainToDomain(_gd.h_win.min_y, _gd.h_win.max_y, minY, maxY);

  if (minX == _zoom->getXMinWorld() && maxX == _zoom->getXMaxWorld() &&
      minY == _zoom->getYMinWorld() && maxY == _zoom->getYMaxWorld()) {
    return;
  }

  // Store pans in the custom-view history so Zoom Back reverses them in the
  // same predictable sequence as rubber-band zooms.

  char panName[1024];
  snprintf(panName, 1024, "saved-pan-%d", (int) _customZooms.size());
  WorldPlot pannedView(*_zoom);
  pannedView.setName(panName);
  pannedView.setWorldLimits(minX, minY, maxX, maxY);
  _customZooms.push_back(pannedView);
  _zoom = &_customZooms.back();

  _updateGlobalCurrentZoom();
  _markZoomChanged();
  emit unzoomAvailable(true);
  update();
}

/*************************************************************************
 * resizeEvent()
 */

void HorizView::resizeEvent(QResizeEvent * e)
{

  // Each zoom refits its own requested limits to the new shape.
  for (size_t ii = 0; ii < _definedZooms.size(); ii++) {
    _definedZooms[ii].resize(width(), height());
  }
  for (size_t ii = 0; ii < _customZooms.size(); ii++) {
    _customZooms[ii].resize(width(), height());
  }
  _sizeChanged = true;
  
}


/*************************************************************************
 * resize()
 */

void HorizView::resize(const int width, const int height)
{

  setGeometry(0, 0, width, height);
  _sizeChanged = true;
  
}

/*************************************************************************
 * Protected methods
 *************************************************************************/

/*************************************************************************
 * render the maps
 */

void HorizView::_renderMaps()
{

  vector<const MapOverlay_t *> overlays;
  for (int ii = 0; ii < _gd.num_map_overlays; ii++) {
    overlays.push_back(_gd.overlays[ii]);
  }
  _zoom->drawMaps(overlays, _gd.h_win.km_across_screen);
  _mapsReady = true;
  
}

