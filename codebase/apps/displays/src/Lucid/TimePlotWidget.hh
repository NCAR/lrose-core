// *=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*
// ** Copyright UCAR (c) 1990 - 2016
// ** BSD licence applies - see the source distribution for details.
// *=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*
////////////////////////////////////////////////////////////////
// TimePlotWidget.hh
//
// Compact movie-time axis owned by the time controller dialog.
////////////////////////////////////////////////////////////////

#ifndef TimePlotWidget_HH
#define TimePlotWidget_HH

#include <ctime>
#include <string>
#include <vector>

#include <QPoint>
#include <QRectF>
#include <QWidget>

#include "Params.hh"

class QMouseEvent;
class QPaintEvent;

struct TimePlotSeries
{
  std::string label;
  std::vector<time_t> times;
};

class TimePlotWidget : public QWidget
{
  Q_OBJECT

public:
  explicit TimePlotWidget(QWidget *parent, const Params &params);

  void setMovieState(time_t startTime, int nFrames,
                     double frameIntervalSecs, int selectedFrame);
  // Irregular frames (scan frames): the frame edges, one more than the
  // frames, used for drawing the frames and for selecting one by
  // clicking; empty for the regular frames of the movie definition,
  // which range gestures always use. Set before setMovieState().
  void setFrameEdges(const std::vector<time_t> &edges);
  void setGridSeries(const TimePlotSeries &series, time_t selectedTime);
  void setProductSeries(const std::vector<TimePlotSeries> &series);
  void setRenderedFrames(const std::vector<bool> &renderedFrames,
                         int buildingFrame);
  void fitMovie();

  QSize sizeHint() const override;

signals:

  // a frame-aligned movie range edited on the canvas (pending until Accept)
  void rangeEdited(time_t startTime, int nFrames);
  // a single click selected this frame
  void frameSelected(int frameIndex);

protected:
  void paintEvent(QPaintEvent *event) override;
  void mousePressEvent(QMouseEvent *event) override;
  void mouseMoveEvent(QMouseEvent *event) override;
  void mouseReleaseEvent(QMouseEvent *event) override;

private:
  enum class DragMode { None, Zoom, Pan, Expand };

  const Params &_params;
  double _movieStart;
  double _movieEnd;
  double _viewStart;
  double _viewEnd;
  double _pressViewStart;
  double _pressViewEnd;
  double _frameIntervalSecs;
  int _nFrames;
  std::vector<time_t> _frameEdges;
  int _selectedFrame;
  TimePlotSeries _gridSeries;
  time_t _selectedGridTime;
  std::vector<TimePlotSeries> _productSeries;
  std::vector<bool> _renderedFrames;
  int _buildingFrame;
  DragMode _dragMode;
  QPoint _dragStart;
  QPoint _dragCurrent;

  QRectF _plotRect() const;
  double _pixelForTime(double time) const;
  double _timeForPixel(double x, double start, double end) const;
  int _frameCount() const;
  double _frameLeft(int frame) const;
  double _frameRight(int frame) const;
  int _frameAt(double time) const;
  double _floorToFrame(double time) const;
  double _ceilToFrame(double time) const;
  void _updateMinimumHeight();
  void _finishZoom();
  void _finishPan();
  void _finishExpand();
};

#endif
