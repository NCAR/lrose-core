// *=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*
// ** Copyright UCAR (c) 1990 - 2016
// ** BSD licence applies - see the source distribution for details.
// *=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*
////////////////////////////////////////////////////////////////
// TimePlotWidget.cc
////////////////////////////////////////////////////////////////

#include "TimePlotWidget.hh"

#include <algorithm>
#include <cmath>

#include <QDateTime>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPainter>
#include <QTimeZone>
#include <QToolTip>

#include "Constants.hh"

namespace {

QColor colorOr(const char *name, const QColor &fallback)
{
  const QColor color(name);
  return color.isValid() ? color : fallback;
}

}

TimePlotWidget::TimePlotWidget(QWidget *parent, const Params &params) :
        QWidget(parent),
        _params(params),
        _movieStart(0.0),
        _movieEnd(0.0),
        _viewStart(0.0),
        _viewEnd(0.0),
        _pressViewStart(0.0),
        _pressViewEnd(0.0),
        _frameIntervalSecs(1.0),
        _nFrames(0),
        _selectedFrame(0),
        _selectedGridTime(0),
        _buildingFrame(-1),
        _dragMode(DragMode::None)
{
  _updateMinimumHeight();
  setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Minimum);
  setMouseTracking(true);
  setToolTip("Left click: select frame; left drag: zoom time; "
             "middle drag: pan time; "
             "right drag: expand movie; drag changes require Accept; "
             "Shift+right-click: help");
}

QSize TimePlotWidget::sizeHint() const
{
  return QSize(800, minimumHeight());
}

void TimePlotWidget::setMovieState(time_t startTime, int nFrames,
                                   double frameIntervalSecs,
                                   int selectedFrame)
{
  const double newStart = static_cast<double>(startTime);
  const double newInterval = std::max(1.0, frameIntervalSecs);
  const int newNFrames = std::max(1, nFrames);
  const double newEnd = newStart + newNFrames * newInterval;
  const bool rangeChanged = fabs(newStart - _movieStart) > 0.01 ||
                            fabs(newEnd - _movieEnd) > 0.01;

  _movieStart = newStart;
  _movieEnd = newEnd;
  _frameIntervalSecs = newInterval;
  _nFrames = newNFrames;
  _selectedFrame = std::clamp(selectedFrame, 0, _frameCount() - 1);
  if (rangeChanged || _viewEnd <= _viewStart) {
    fitMovie();
  } else {
    update();
  }
}

void TimePlotWidget::setFrameEdges(const std::vector<time_t> &edges)
{
  _frameEdges = edges.size() >= 2 ? edges : std::vector<time_t>();
}

int TimePlotWidget::_frameCount() const
{
  return _frameEdges.empty() ? _nFrames : (int) _frameEdges.size() - 1;
}

double TimePlotWidget::_frameLeft(int frame) const
{
  return _frameEdges.empty() ? _movieStart + frame * _frameIntervalSecs :
    (double) _frameEdges[frame];
}

double TimePlotWidget::_frameRight(int frame) const
{
  return _frameEdges.empty() ? _movieStart + (frame + 1) * _frameIntervalSecs :
    (double) _frameEdges[frame + 1];
}

int TimePlotWidget::_frameAt(double time) const
{
  const int count = _frameCount();
  if (_frameEdges.empty()) {
    return std::clamp(static_cast<int>(floor((time - _movieStart) /
                                             _frameIntervalSecs)),
                      0, count - 1);
  }
  int frame = 0;
  for (int ii = 0; ii < count; ii++) {
    if (_frameEdges[ii] <= time) {
      frame = ii;
    }
  }
  return frame;
}

void TimePlotWidget::setGridSeries(const TimePlotSeries &series,
                                   time_t selectedTime)
{
  _gridSeries = series;
  _selectedGridTime = selectedTime;
  update();
}

void TimePlotWidget::setProductSeries(
  const std::vector<TimePlotSeries> &series)
{
  _productSeries = series;
  _updateMinimumHeight();
  updateGeometry();
  update();
}

void TimePlotWidget::setRenderedFrames(
  const std::vector<bool> &renderedFrames, int buildingFrame)
{
  _renderedFrames = renderedFrames;
  _buildingFrame = buildingFrame;
  update();
}

void TimePlotWidget::fitMovie()
{
  _viewStart = _movieStart;
  _viewEnd = _movieEnd;
  update();
}

QRectF TimePlotWidget::_plotRect() const
{
  return QRectF(10.0, 4.0, std::max(1, width() - 20),
                std::max(1, height() - 26));
}

double TimePlotWidget::_pixelForTime(double time) const
{
  const QRectF plot = _plotRect();
  if (_viewEnd <= _viewStart) {
    return plot.left();
  }
  return plot.left() + (time - _viewStart) * plot.width() /
                       (_viewEnd - _viewStart);
}

double TimePlotWidget::_timeForPixel(double x, double start, double end) const
{
  const QRectF plot = _plotRect();
  const double fraction = (x - plot.left()) / plot.width();
  return start + fraction * (end - start);
}

double TimePlotWidget::_floorToFrame(double time) const
{
  const double frame = floor((time - _movieStart) / _frameIntervalSecs);
  return _movieStart + frame * _frameIntervalSecs;
}

double TimePlotWidget::_ceilToFrame(double time) const
{
  const double frame = ceil((time - _movieStart) / _frameIntervalSecs);
  return _movieStart + frame * _frameIntervalSecs;
}

void TimePlotWidget::_updateMinimumHeight()
{
  // Product rows are allowed to grow the dialog beyond the configured
  // nominal height so labels and ticks never silently overlap the time axis.
  const int contentHeight = 67 +
    static_cast<int>(_productSeries.size()) * 12;
  setMinimumHeight(std::max(70, std::max(
    _params.time_plot_bar_height_pixels, contentHeight)));
}

void TimePlotWidget::paintEvent(QPaintEvent *event)
{
  Q_UNUSED(event);
  QPainter painter(this);
  painter.setRenderHint(QPainter::Antialiasing, false);
  painter.fillRect(rect(), colorOr(_params.margin_color, Qt::black));
  if (_movieEnd <= _movieStart || _viewEnd <= _viewStart) {
    return;
  }

  const QRectF plot = _plotRect();
  const double bandTop = plot.top() + 2.0;
  const double bandBottom = bandTop + 17.0;
  const double axisY = plot.bottom();
  const QColor axisColor = colorOr(_params.time_axis_color, Qt::white);
  const QColor epochColor = colorOr(_params.epoch_indicator_color,
                                    QColor("orange"));
  const QColor frameColor = colorOr(_params.time_frame_color,
                                    QColor("gray"));

  painter.save();
  // Clip horizontally to the time viewport but retain the lower label margin.
  // The earlier plot-only clip hid otherwise correctly positioned labels.
  painter.setClipRect(QRectF(plot.left(), plot.top(), plot.width(),
                             height() - plot.top()));

  // Build progress is encoded directly in the movie band so it stays aligned
  // with the frames even while data retrieval changes the selected time.
  const QColor renderedColor(46, 139, 87);
  const QColor buildingColor(218, 165, 32);
  const int nFrames = _frameCount();
  for (int ii = 0; ii < nFrames; ++ii) {
    QColor statusColor;
    if (ii == _buildingFrame) {
      statusColor = buildingColor;
    } else if (ii < static_cast<int>(_renderedFrames.size()) &&
               _renderedFrames[ii]) {
      statusColor = renderedColor;
    } else {
      continue;
    }
    const double frameLeft = _pixelForTime(_frameLeft(ii));
    const double frameRight = _pixelForTime(_frameRight(ii));
    painter.fillRect(QRectF(frameLeft, bandTop, frameRight - frameLeft,
                            bandBottom - bandTop), statusColor);
  }

  // During construction, retain the build color beneath the selected-frame
  // marker. Once construction is complete, the opaque marker identifies the
  // frame currently displayed during playback instead of leaving it green.
  const double selectedStart = _frameLeft(_selectedFrame);
  const double selectedEnd = _frameRight(_selectedFrame);
  QColor selectedColor = frameColor;
  if (_buildingFrame >= 0) {
    selectedColor.setAlpha(120);
  }
  painter.fillRect(QRectF(_pixelForTime(selectedStart), bandTop,
                          _pixelForTime(selectedEnd) -
                            _pixelForTime(selectedStart),
                          bandBottom - bandTop), selectedColor);

  const double movieLeft = _pixelForTime(_movieStart);
  const double movieRight = _pixelForTime(_movieEnd);
  painter.setPen(QPen(epochColor, 2));
  painter.drawRect(QRectF(movieLeft, bandTop,
                          movieRight - movieLeft, bandBottom - bandTop));

  // dividers thinned where frames are narrower than 4 pixels on
  // average
  const double framePixels =
    fabs(movieRight - movieLeft) / std::max(1, nFrames);
  int dividerStep = 1;
  if (framePixels > 0.0 && framePixels < 4.0) {
    dividerStep = std::max(1, static_cast<int>(ceil(4.0 / framePixels)));
  }
  painter.setPen(QPen(epochColor, 1));
  for (int ii = dividerStep; ii < nFrames; ii += dividerStep) {
    const double x = _pixelForTime(_frameLeft(ii));
    painter.drawLine(QPointF(x, bandTop), QPointF(x, bandBottom));
  }

  QFont seriesFont = font();
  seriesFont.setPixelSize(10);
  painter.setFont(seriesFont);
  const int productRowHeight = 12;
  QColor labelBackground = colorOr(_params.margin_color, Qt::black);
  labelBackground.setAlpha(255);
  double productY = bandBottom + 8.0;
  for (size_t ii = 0; ii < _productSeries.size(); ++ii) {
    const int colorIndex = _params.time_tick_colors_n > 0 ?
      static_cast<int>(ii % _params.time_tick_colors_n) : -1;
    const QColor color = colorIndex >= 0 ?
      colorOr(_params._time_tick_colors[colorIndex], Qt::cyan) : Qt::cyan;
    painter.setPen(QPen(color, 1));
    for (time_t time : _productSeries[ii].times) {
      if (time >= _viewStart && time <= _viewEnd) {
        const double x = _pixelForTime(static_cast<double>(time));
        painter.drawLine(QPointF(x, productY - 4.0),
                         QPointF(x, productY + 4.0));
      }
    }
    const QString label = QString::fromStdString(_productSeries[ii].label);
    const QFontMetrics metrics = painter.fontMetrics();
    const int labelWidth = metrics.horizontalAdvance(label);
    const double labelRight = plot.right() - 2.0;
    const double baseline = productY + 4.0;
    const QRectF labelRect(labelRight - labelWidth - 2.0,
                           baseline - metrics.ascent() - 1.0,
                           labelWidth + 4.0,
                           metrics.height() + 2.0);
    // Paint labels after their row's ticks, with an opaque backing so dense
    // availability data cannot obscure the product identity.
    painter.fillRect(labelRect, labelBackground);
    painter.drawText(QPointF(labelRight - labelWidth, baseline), label);
    productY += productRowHeight;
  }

  const double gridY = axisY - 9.0;
  const QColor gridColor = colorOr(_params.time_tick_color, Qt::yellow);
  painter.setPen(QPen(gridColor, 1));
  painter.setBrush(gridColor);
  for (time_t time : _gridSeries.times) {
    if (time >= _viewStart && time <= _viewEnd) {
      const double x = _pixelForTime(static_cast<double>(time));
      const double radius = time == _selectedGridTime ? 3.0 : 2.0;
      painter.drawEllipse(QPointF(x, gridY), radius, radius);
    }
  }
  const QString gridLabel = QString::fromStdString(_gridSeries.label);
  const QFontMetrics gridMetrics = painter.fontMetrics();
  const int gridLabelWidth = gridMetrics.horizontalAdvance(gridLabel);
  const double gridLabelLeft = plot.left() + 2.0;
  const double gridBaseline = gridY + 4.0;
  const QRectF gridLabelRect(gridLabelLeft - 2.0,
                             gridBaseline - gridMetrics.ascent() - 1.0,
                             gridLabelWidth + 4.0,
                             gridMetrics.height() + 2.0);
  painter.fillRect(gridLabelRect, labelBackground);
  painter.drawText(QPointF(gridLabelLeft, gridBaseline), gridLabel);

  painter.setPen(QPen(axisColor, 1));
  painter.drawLine(QPointF(plot.left(), axisY),
                   QPointF(plot.right(), axisY));

  QFont axisFont = font();
  axisFont.setPixelSize(10);
  painter.setFont(axisFont);
  const int labelWidth = painter.fontMetrics().horizontalAdvance("00:00:00");
  const double minTickSecs = (_viewEnd - _viewStart) *
                             (labelWidth + 12.0) / plot.width();
  const int canonical[] = {
    1, 2, 5, 10, 15, 30, 60, 120, 300, 600, 900, 1800,
    3600, 7200, 10800, 21600, 43200, 86400, 172800, 604800
  };
  int tickSecs = canonical[sizeof(canonical) / sizeof(canonical[0]) - 1];
  for (int candidate : canonical) {
    if (candidate >= minTickSecs) {
      tickSecs = candidate;
      break;
    }
  }
  const qint64 firstTick =
    static_cast<qint64>(ceil(_viewStart / tickSecs)) * tickSecs;
  double previousLabelRight = plot.left() - 1.0;
  for (qint64 tick = firstTick; tick <= _viewEnd; tick += tickSecs) {
    const double x = _pixelForTime(static_cast<double>(tick));
    painter.drawLine(QPointF(x, axisY), QPointF(x, axisY - 4.0));
    const QDateTime dateTime = QDateTime::fromSecsSinceEpoch(
      tick, QTimeZone("UTC"));
    QString label = dateTime.toString("HH:mm:ss");
    if (tickSecs >= 86400 || dateTime.time() == QTime(0, 0)) {
      label = dateTime.toString("MM/dd HH:mm");
    }
    const int textWidth = painter.fontMetrics().horizontalAdvance(label);
    const double textLeft = x - textWidth / 2.0;
    if (textLeft > previousLabelRight + 4.0 &&
        textLeft + textWidth <= plot.right()) {
      painter.drawText(QPointF(textLeft, height() - 4.0), label);
      previousLabelRight = textLeft + textWidth;
    }
  }

  const double now = static_cast<double>(time(nullptr));
  if (now >= _viewStart && now <= _viewEnd) {
    painter.setPen(QPen(colorOr(_params.now_time_color, Qt::red), 1));
    const double x = _pixelForTime(now);
    painter.drawLine(QPointF(x, plot.top()), QPointF(x, axisY));
  }
  painter.restore();

  if (_dragMode == DragMode::Zoom || _dragMode == DragMode::Expand) {
    const double left = std::min(_dragStart.x(), _dragCurrent.x());
    const double right = std::max(_dragStart.x(), _dragCurrent.x());
    QColor dragColor = _dragMode == DragMode::Zoom ? QColor("cyan") :
                                                    epochColor;
    dragColor.setAlpha(70);
    painter.fillRect(QRectF(left, plot.top(), right - left, plot.height()),
                     dragColor);
    painter.setPen(QPen(dragColor.lighter(180), 1, Qt::DashLine));
    painter.drawRect(QRectF(left, plot.top(), right - left, plot.height()));
  }
}

// Event position in widget coordinates. QMouseEvent::position() is
// Qt 6 only; localPos() is the Qt 5 equivalent (both QPointF), so
// Lucid still builds against Qt 5.

static QPointF _eventPos(const QMouseEvent *event)
{
#if QT_VERSION >= 0x060000
  return event->position();
#else
  return event->localPos();
#endif
}

void TimePlotWidget::mousePressEvent(QMouseEvent *event)
{
  if (!_plotRect().contains(_eventPos(event))) {
    return;
  }
  if (event->button() == Qt::RightButton &&
      event->modifiers().testFlag(Qt::ShiftModifier)) {
    QMessageBox::information(
      this, "Time canvas help",
      "Single left click\n"
      "Selects the movie frame containing the clicked time.\n\n"
      "Left drag — time zoom\n"
      "Sets a smaller, frame-aligned movie range from the dragged interval. "
      "Use Accept to apply it.\n\n"
      "Middle drag — time pan\n"
      "Shifts the movie range by an integral number of frames without "
      "changing its duration. Use Accept to apply it.\n\n"
      "Right drag — time expand\n"
      "Maps the current movie start and end to the left and right edges of "
      "the dragged rectangle. This computes a larger, frame-aligned movie "
      "range; use Accept to apply it.\n\n"
      "Range shift buttons\n"
      "<< and >> shift by one complete movie duration; <<< and >>> shift "
      "by three. These changes are pending until Accept.\n\n"
      "Reset button\n"
      "Restores the movie definition that was active before the edit.\n\n"
      "Shift+right-click opens this help.");
    event->accept();
    return;
  }
  if (event->button() == Qt::LeftButton) {
    _dragMode = DragMode::Zoom;
  } else if (event->button() == Qt::MiddleButton) {
    _dragMode = DragMode::Pan;
    setCursor(Qt::ClosedHandCursor);
  } else if (event->button() == Qt::RightButton) {
    _dragMode = DragMode::Expand;
  } else {
    return;
  }
  _dragStart = _eventPos(event).toPoint();
  _dragCurrent = _dragStart;
  _pressViewStart = _viewStart;
  _pressViewEnd = _viewEnd;
  event->accept();
}

void TimePlotWidget::mouseMoveEvent(QMouseEvent *event)
{
  if (_dragMode == DragMode::None) {
    return;
  }
  _dragCurrent = _eventPos(event).toPoint();
  if (_dragMode == DragMode::Pan) {
    const QRectF plot = _plotRect();
    const double delta = -(_dragCurrent.x() - _dragStart.x()) *
                         (_pressViewEnd - _pressViewStart) / plot.width();
    const double frameDelta = round(delta / _frameIntervalSecs);
    _viewStart = _pressViewStart + frameDelta * _frameIntervalSecs;
    _viewEnd = _pressViewEnd + frameDelta * _frameIntervalSecs;
  }
  update();
  event->accept();
}

void TimePlotWidget::mouseReleaseEvent(QMouseEvent *event)
{
  if (_dragMode == DragMode::None) {
    return;
  }
  _dragCurrent = _eventPos(event).toPoint();
  const DragMode completedMode = _dragMode;
  _dragMode = DragMode::None;
  unsetCursor();
  if (completedMode == DragMode::Zoom) {
    _finishZoom();
  } else if (completedMode == DragMode::Pan) {
    _finishPan();
  } else if (completedMode == DragMode::Expand) {
    _finishExpand();
  }
  update();
  event->accept();
}

void TimePlotWidget::_finishZoom()
{
  const QRectF plot = _plotRect();
  const double left = std::clamp(
    static_cast<double>(std::min(_dragStart.x(), _dragCurrent.x())),
    plot.left(), plot.right());
  const double right = std::clamp(
    static_cast<double>(std::max(_dragStart.x(), _dragCurrent.x())),
    plot.left(), plot.right());
  if (right - left < 4.0) {
    const double clickTime = _timeForPixel(
      std::clamp(static_cast<double>(_dragCurrent.x()),
                 plot.left(), plot.right()),
      _pressViewStart, _pressViewEnd);
    emit frameSelected(_frameAt(clickTime));
    return;
  }
  const double start = _floorToFrame(
    _timeForPixel(left, _pressViewStart, _pressViewEnd));
  const double end = _ceilToFrame(
    _timeForPixel(right, _pressViewStart, _pressViewEnd));
  if (end - start >= _frameIntervalSecs) {
    const int nFrames = static_cast<int>(
      llround((end - start) / _frameIntervalSecs));
    if (nFrames <= Constants::MAX_FRAMES) {
      emit rangeEdited(static_cast<time_t>(llround(start)), nFrames);
    }
  }
}

void TimePlotWidget::_finishPan()
{
  const QRectF plot = _plotRect();
  const double delta = -(_dragCurrent.x() - _dragStart.x()) *
                       (_pressViewEnd - _pressViewStart) / plot.width();
  const double frameDelta = round(delta / _frameIntervalSecs);
  _viewStart = _pressViewStart + frameDelta * _frameIntervalSecs;
  _viewEnd = _pressViewEnd + frameDelta * _frameIntervalSecs;
  if (frameDelta != 0.0) {
    emit rangeEdited(static_cast<time_t>(llround(_viewStart)), _nFrames);
  }
}

void TimePlotWidget::_finishExpand()
{
  const QRectF plot = _plotRect();
  const double left = std::clamp(
    static_cast<double>(std::min(_dragStart.x(), _dragCurrent.x())),
    plot.left(), plot.right());
  const double right = std::clamp(
    static_cast<double>(std::max(_dragStart.x(), _dragCurrent.x())),
    plot.left(), plot.right());
  if (right - left < 4.0) {
    return;
  }

  const double leftFraction = (left - plot.left()) / plot.width();
  const double rightFraction = (right - plot.left()) / plot.width();
  const double fractionSpan = rightFraction - leftFraction;
  if (fractionSpan <= 0.0) {
    return;
  }

  const double oldDuration = _movieEnd - _movieStart;
  const double rawDuration = oldDuration / fractionSpan;
  const double rawStart = _movieStart - leftFraction * rawDuration;
  const double rawEnd = rawStart + rawDuration;
  const double newStart = _floorToFrame(rawStart);
  const double newEnd = _ceilToFrame(rawEnd);
  const int newNFrames = static_cast<int>(
    llround((newEnd - newStart) / _frameIntervalSecs));
  if (newNFrames < _nFrames || newNFrames > Constants::MAX_FRAMES) {
    if (newNFrames > Constants::MAX_FRAMES) {
      QToolTip::showText(mapToGlobal(_dragCurrent),
                         "Expanded movie would exceed the frame limit", this);
    }
    return;
  }
  emit rangeEdited(static_cast<time_t>(llround(newStart)), newNFrames);
}
