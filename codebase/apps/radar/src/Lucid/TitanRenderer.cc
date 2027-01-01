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
// TitanRenderer.cc
//
// EOL, NCAR, Boulder CO
//
// Dec 2026
//
/////////////////////////////////////////////////////////////

#include "TitanRenderer.hh"
#include "TitanOptions.hh"
#include "TitanSelection.hh"
#include "TitanSnapshot.hh"
#include "WorldPlot.hh"

#include <algorithm>
#include <cmath>
#include <limits>
#include <map>
#include <vector>

#include <QImage>
#include <QPainter>
#include <QPainterPath>
#include <QLineF>
#include <QPolygonF>
#include <QVector>

#include <Mdv/MdvxProj.hh>
#include <titan/TitanDPToV5.hh>
#include <toolsa/DateTime.hh>

using std::vector;
using titan_dp::EntryRow;
using titan_dp::GpropsRow;
using Extent = TitanDisplayOptions::Extent;
using Shape = TitanDisplayOptions::Shape;

namespace {

constexpr int kEllipsePoints = 72;
constexpr double kArrowHeadAngleDeg = 15.0;
constexpr double kPickTolerancePx = 12.0;

// A storm drawn: its index in the day's Dataset and its track entry.
struct StormRef {
  int64_t stormIndex;
  const EntryRow *entry;
};

// What one drawing pass covers: the selected track's, or the others'.
struct Pass {
  vector<int> complexes;
  vector<StormRef> past, current, future;
  bool empty() const {
    return past.empty() && current.empty() && future.empty();
  }
};

/////////////////////////////////////////////////////////////
// The drawing of one layer. Holds the inputs and the projection of
// each scan's grid while the layer is drawn.

class LayerPainter {

public:

  LayerPainter(QPainter &painter, const WorldPlot &plot,
               const TitanSnapshot &snap, const TitanDisplayOptions &opts,
               const TitanSelectedTracks &sel, int scanIndex) :
          _painter(painter), _plot(plot), _snap(snap), _opts(opts),
          _sel(sel), _ref(snap.scan(scanIndex)),
          _day(*snap.days()[_ref.iday]),
          _annotCol(nullptr)
  {
    _displayLatLon =
      plot.getProjection().getProjType() == Mdvx::PROJ_LATLON;
    _lonRef = (plot.getXMinWorld() + plot.getXMaxWorld()) / 2.0;
    if (!_opts.annotation.empty() &&
        _opts.annotation != TitanDisplayOptions::kTrackNumbers &&
        _opts.annotation != TitanDisplayOptions::kSpeed) {
      _annotCol = snap.stormColumn(_opts.annotation);
    }
  }

  TitanRenderer::Result draw();
  int64_t pick(const QPointF &pixel);

private:

  QPainter &_painter;
  const WorldPlot &_plot;
  const TitanSnapshot &_snap;
  const TitanDisplayOptions &_opts;
  const TitanSelectedTracks &_sel;
  const TitanScanRef &_ref;
  const TitanDay &_day;
  const TitanColumn *_annotCol;
  bool _displayLatLon = false;
  double _lonRef = 0.0;
  std::map<int, MdvxProj> _projs;   // by scan index in the day

  const MdvxProj &_projFor(int iscan);
  QPointF _toPixel(int iscan, double x, double y);
  QPointF _centroidPixel(int64_t stormIndex);

  bool _forecastWanted(const EntryRow &entry) const;
  bool _isSelected(int64_t stormIndex) const;
  Shape _shapeFor(int iscan, double leadHr) const;
  QPolygonF _outline(int64_t stormIndex, Shape shape,
                     double cx, double cy, double scale);
  QPainterPath _runsPath(int64_t stormIndex, int iscan);
  QPainterPath _shapePath(int64_t stormIndex);
  void _drawShape(const StormRef &storm, double leadHr,
                  const QColor &color, int lineWidth);
  void _drawRuns(int64_t stormIndex, int iscan, const QPen &pen,
                 const QColor &fillColor);
  void _drawArrow(const QPointF &from, const QPointF &to,
                  const QColor &color, int lineWidth);
  void _drawTrackVectors(int complexNum, time_t tStart, time_t tEnd,
                         bool selectedPass, int lineWidth);
  void _drawForecastVectors(const StormRef &storm, int lineWidth);
  void _drawAnnotation(const Pass &pass);
  void _drawPass(const Pass &pass, int extraWidth, bool selectedPass,
                 time_t tStart, time_t tEnd);
  QString _annotationText(const StormRef &storm) const;
  void _drawOutlinedText(const QPointF &centre, const QString &text);

};

/////////////////////////////////////////////////////////////
// The storm grid's projection for a scan. The grid is normally the
// same for every scan of a day, but is stored per scan, so it is
// taken per scan.

const MdvxProj &LayerPainter::_projFor(int iscan)
{
  auto it = _projs.find(iscan);
  if (it != _projs.end()) {
    return it->second;
  }
  MdvxProj proj;
  proj.init(TitanDPToV5::convert(_day.ds.scan(iscan).grid));
  return _projs.emplace(iscan, proj).first->second;
}

// storm grid (x, y) -> pixel

QPointF LayerPainter::_toPixel(int iscan, double x, double y)
{
  double lat, lon;
  _projFor(iscan).xy2latlon(x, y, lat, lon);
  if (_displayLatLon) {
    lon = MdvxProj::conditionLon2Ref(lon, _lonRef);
  }
  double xx, yy;
  _plot.getProjection().latlon2xy(lat, lon, xx, yy);
  return _plot.getPixelPointF(xx, yy);
}

QPointF LayerPainter::_centroidPixel(int64_t stormIndex)
{
  const GpropsRow &gp = _day.ds.storm(stormIndex);
  return _toPixel(_day.ds.scanOfStorm(stormIndex),
                  gp.proj_area_centroid_x, gp.proj_area_centroid_y);
}

bool LayerPainter::_forecastWanted(const EntryRow &entry) const
{
  if (_opts.forecast == Extent::kAll) {
    return true;
  }
  return _opts.forecast == Extent::kLimited && entry.forecast_valid;
}

bool LayerPainter::_isSelected(int64_t stormIndex) const
{
  return _sel.contains(_ref.iday, _day.ts.entry(stormIndex));
}

// Runs are those of the storm as observed: a forecast, or a scan
// whose details were not read, is drawn as the polygon instead.

Shape LayerPainter::_shapeFor(int iscan, double leadHr) const
{
  if (_opts.shape == Shape::kRuns &&
      (leadHr > 0.0 || !_day.ds.hasDetails(iscan))) {
    return Shape::kPolygon;
  }
  return _opts.shape;
}

/////////////////////////////////////////////////////////////
// The ellipse or polygon of a storm, in pixels, centred on (cx, cy)
// in the storm grid and scaled by scale.

QPolygonF LayerPainter::_outline(int64_t stormIndex, Shape shape,
                                 double cx, double cy, double scale)
{
  const GpropsRow &gp = _day.ds.storm(stormIndex);
  const int iscan = _day.ds.scanOfStorm(stormIndex);
  QPolygonF poly;
  if (shape == Shape::kEllipse) {
    // orientation is of the major axis, degrees clockwise from
    // grid north; radii in grid units (km or deg)
    double theta = gp.proj_area_orientation * M_PI / 180.0;
    double ux = std::sin(theta), uy = std::cos(theta);
    double major = gp.proj_area_major_radius * scale;
    double minor = gp.proj_area_minor_radius * scale;
    for (int ii = 0; ii < kEllipsePoints; ii++) {
      double phi = 2.0 * M_PI * ii / kEllipsePoints;
      double aa = major * std::cos(phi);
      double bb = minor * std::sin(phi);
      poly << _toPixel(iscan, cx + aa * ux + bb * uy,
                       cy + aa * uy - bb * ux);
    }
  } else {
    // ray lengths in grid cells, from the centroid, at azimuths
    // from poly_start_az in steps of poly_delta_az
    const titan_dp::Grid &grid = _day.ds.scan(iscan).grid;
    const titan_dp::StormParams &sp = _day.ds.params();
    int nSides = std::min<int>(sp.n_poly_sides, titan_dp::kNPolySides);
    double az = sp.poly_start_az * M_PI / 180.0;
    double daz = sp.poly_delta_az * M_PI / 180.0;
    for (int ii = 0; ii < nSides; ii++, az += daz) {
      double rr = gp.proj_area_polygon[ii] * scale;
      poly << _toPixel(iscan, cx + rr * std::sin(az) * grid.dx,
                       cy + rr * std::cos(az) * grid.dy);
    }
  }
  return poly;
}

// the run rectangles of a storm's projected area, in pixels

QPainterPath LayerPainter::_runsPath(int64_t stormIndex, int iscan)
{
  const titan_dp::Grid &grid = _day.ds.scan(iscan).grid;
  // cell edges are half a cell out from the cell centres
  auto corner = [&](double ix, double iy) {
    return _toPixel(iscan, grid.minx + (ix - 0.5) * grid.dx,
                    grid.miny + (iy - 0.5) * grid.dy);
  };
  QPainterPath path;
  for (const titan_dp::RunRow &run : _day.ds.projRuns(stormIndex)) {
    double x0 = run.run_ix, x1 = run.run_ix + run.run_len;
    double y0 = run.run_iy, y1 = run.run_iy + 1;
    QPolygonF rect;
    rect << corner(x0, y0) << corner(x1, y0) << corner(x1, y1)
         << corner(x0, y1) << corner(x0, y0);
    path.addPolygon(rect);
  }
  return path;
}

// the area a current storm covers as drawn, for picking

QPainterPath LayerPainter::_shapePath(int64_t stormIndex)
{
  const GpropsRow &gp = _day.ds.storm(stormIndex);
  const int iscan = _day.ds.scanOfStorm(stormIndex);
  QPainterPath path;
  const Shape shape = _shapeFor(iscan, 0.0);
  switch (shape) {
    case Shape::kNode: {
      double rr = _opts.nodeIconSize / 2.0;
      path.addEllipse(_centroidPixel(stormIndex), rr, rr);
      break;
    }
    case Shape::kRuns:
      path = _runsPath(stormIndex, iscan);
      break;
    default:
      path.addPolygon(_outline(stormIndex, shape, gp.proj_area_centroid_x,
                               gp.proj_area_centroid_y, 1.0));
      path.closeSubpath();
      break;
  }
  return path;
}

/////////////////////////////////////////////////////////////
// The storm of the current scan at a pixel (TitanRenderer::pick).

int64_t LayerPainter::pick(const QPointF &pixel)
{
  const int iscan = _ref.iscan;
  const int nStorms = (int) _day.ds.storms(iscan).size();
  int64_t inside = -1, near = -1;
  double insideDist = std::numeric_limits<double>::max();
  double nearDist = kPickTolerancePx;
  for (int ii = 0; ii < nStorms; ii++) {
    const int64_t stormIndex = _day.ds.stormIndex(iscan, ii);
    if (!_day.ts.hasEntry(stormIndex)) {
      continue;
    }
    QPointF dd = _centroidPixel(stormIndex) - pixel;
    double dist = std::hypot(dd.x(), dd.y());
    if (_shapePath(stormIndex).contains(pixel)) {
      if (dist < insideDist) {
        inside = stormIndex;
        insideDist = dist;
      }
    } else if (dist <= nearDist) {
      near = stormIndex;
      nearDist = dist;
    }
  }
  return inside >= 0 ? inside : near;
}

/////////////////////////////////////////////////////////////
// Draw a storm's shape; at a forecast lead time (hours) > 0, moved by
// the smoothed centroid velocity and scaled by the square root of the
// forecast area ratio, as Rview. A limited forecast is not drawn once
// the forecast volume or area falls below 1 (km3, km2).

void LayerPainter::_drawShape(const StormRef &storm, double leadHr,
                              const QColor &color, int lineWidth)
{
  const GpropsRow &gp = _day.ds.storm(storm.stormIndex);
  const int iscan = _day.ds.scanOfStorm(storm.stormIndex);
  const titan_dp::FcastProps &rate = storm.entry->dval_dt;

  double cx = gp.proj_area_centroid_x;
  double cy = gp.proj_area_centroid_y;
  double scale = 1.0;
  if (leadHr > 0.0) {
    double volume = gp.volume + rate.volume * leadHr;
    double area = gp.proj_area + rate.proj_area * leadHr;
    if (_opts.forecast != Extent::kAll && (volume < 1.0 || area < 1.0)) {
      return;
    }
    if (area <= 0.0 || gp.proj_area <= 0.0) {
      return;
    }
    cx += rate.smoothed_proj_area_centroid_x * leadHr;
    cy += rate.smoothed_proj_area_centroid_y * leadHr;
    scale = std::sqrt(area / gp.proj_area);
  }

  QPen pen(color);
  pen.setWidth(lineWidth);
  _painter.setPen(pen);
  QColor fillColor(color);
  fillColor.setAlphaF(_opts.fillOpacity);
  _painter.setBrush(_opts.fill ? QBrush(fillColor) : Qt::NoBrush);

  const Shape shape = _shapeFor(iscan, leadHr);
  switch (shape) {
    case Shape::kNode: {
      double rr = _opts.nodeIconSize / 2.0;
      _painter.drawEllipse(_toPixel(iscan, cx, cy), rr, rr);
      break;
    }
    case Shape::kEllipse:
    case Shape::kPolygon:
      _painter.drawPolygon(_outline(storm.stormIndex, shape, cx, cy, scale));
      break;
    case Shape::kRuns:
      _drawRuns(storm.stormIndex, iscan, pen, fillColor);
      break;
  }
}

/////////////////////////////////////////////////////////////
// The runs of a storm's projected area: cells run_ix to
// run_ix + run_len - 1 of row run_iy. The outline is found in grid
// cells -- each cell side whose neighbour is not in the storm --
// since the runs touch, and their projected corners do not coincide
// exactly, so outlining each run, or joining them after projection,
// would not give a clean edge.

void LayerPainter::_drawRuns(int64_t stormIndex, int iscan, const QPen &pen,
                             const QColor &fillColor)
{
  auto runs = _day.ds.projRuns(stormIndex);
  if (runs.empty()) {
    return;
  }
  const titan_dp::Grid &grid = _day.ds.scan(iscan).grid;

  // the storm's cells, over the bounding box of its runs, with a
  // margin of one cell so every neighbour is inside
  int minIx = runs[0].run_ix, maxIx = minIx;
  int minIy = runs[0].run_iy, maxIy = minIy;
  for (const titan_dp::RunRow &run : runs) {
    minIx = std::min(minIx, run.run_ix);
    maxIx = std::max(maxIx, run.run_ix + run.run_len - 1);
    minIy = std::min(minIy, run.run_iy);
    maxIy = std::max(maxIy, run.run_iy);
  }
  const int nx = maxIx - minIx + 3;
  const int ny = maxIy - minIy + 3;
  vector<char> cells((size_t) nx * ny, 0);
  auto at = [&](int ix, int iy) -> char & {
    return cells[(size_t) (iy - minIy + 1) * nx + (ix - minIx + 1)];
  };
  for (const titan_dp::RunRow &run : runs) {
    for (int ix = run.run_ix; ix < run.run_ix + run.run_len; ix++) {
      at(ix, run.run_iy) = 1;
    }
  }

  // cell edges are half a cell out from the cell centres
  auto corner = [&](double ix, double iy) {
    return _toPixel(iscan, grid.minx + (ix - 0.5) * grid.dx,
                    grid.miny + (iy - 0.5) * grid.dy);
  };

  if (_opts.fill) {
    _painter.fillPath(_runsPath(stormIndex, iscan), fillColor);
  }

  QVector<QLineF> edges;
  for (int iy = minIy; iy <= maxIy; iy++) {
    for (int ix = minIx; ix <= maxIx; ix++) {
      if (!at(ix, iy)) {
        continue;
      }
      if (!at(ix - 1, iy)) {
        edges << QLineF(corner(ix, iy), corner(ix, iy + 1));
      }
      if (!at(ix + 1, iy)) {
        edges << QLineF(corner(ix + 1, iy), corner(ix + 1, iy + 1));
      }
      if (!at(ix, iy - 1)) {
        edges << QLineF(corner(ix, iy), corner(ix + 1, iy));
      }
      if (!at(ix, iy + 1)) {
        edges << QLineF(corner(ix, iy + 1), corner(ix + 1, iy + 1));
      }
    }
  }
  _painter.setPen(pen);
  _painter.drawLines(edges);
}

void LayerPainter::_drawArrow(const QPointF &from, const QPointF &to,
                              const QColor &color, int lineWidth)
{
  QPen pen(color);
  pen.setWidth(lineWidth);
  _painter.setPen(pen);
  _painter.drawLine(from, to);
  QPointF dd = to - from;
  double len = std::hypot(dd.x(), dd.y());
  if (len < 1.0) {
    return;
  }
  double angle = std::atan2(dd.y(), dd.x());
  double head = _opts.arrowHeadSize;
  double half = kArrowHeadAngleDeg * M_PI / 180.0;
  for (double side : { -half, half }) {
    QPointF back(to.x() - head * std::cos(angle + side),
                 to.y() - head * std::sin(angle + side));
    _painter.drawLine(to, back);
  }
}

/////////////////////////////////////////////////////////////
// Track vectors of a complex track over [tStart, tEnd]: between the
// successive storms of each simple track, and from the last storm of
// a simple track to the first of each child (splits and mergers).
// Past colour up to the current scan, future colour after it. A
// vector belongs to the selected pass if both its storms are selected.

void LayerPainter::_drawTrackVectors(int complexNum,
                                     time_t tStart, time_t tEnd,
                                     bool selectedPass, int lineWidth)
{
  const titan_dp::TrackSet &ts = _day.ts;
  const time_t tNow = _ref.time;
  auto inPass = [&](int64_t from, int64_t to) {
    return (_isSelected(from) && _isSelected(to)) == selectedPass;
  };
  for (int32_t simpleNum : ts.simplesForComplex(complexNum)) {
    auto storms = ts.stormsForSimple(simpleNum);
    if (storms.empty()) {
      continue;
    }
    for (size_t kk = 1; kk < storms.size(); kk++) {
      time_t tt = ts.entry(storms[kk]).time;
      time_t tPrev = ts.entry(storms[kk - 1]).time;
      if (tPrev < tStart || tt > tEnd || !inPass(storms[kk - 1], storms[kk])) {
        continue;
      }
      _drawArrow(_centroidPixel(storms[kk - 1]), _centroidPixel(storms[kk]),
                 tt <= tNow ? _opts.pastVectorColor : _opts.futureVectorColor,
                 lineWidth);
    }
    int64_t last = storms[storms.size() - 1];
    time_t tLast = ts.entry(last).time;
    if (tLast < tStart || tLast >= tEnd) {
      continue;
    }
    for (int32_t child : ts.childrenOf(simpleNum)) {
      auto childStorms = ts.stormsForSimple(child);
      if (childStorms.empty()) {
        continue;
      }
      time_t tChild = ts.entry(childStorms[0]).time;
      if (tChild > tEnd || !inPass(last, childStorms[0])) {
        continue;
      }
      _drawArrow(_centroidPixel(last), _centroidPixel(childStorms[0]),
                 tChild <= tNow ?
                 _opts.pastVectorColor : _opts.futureVectorColor,
                 lineWidth);
    }
  }
}

void LayerPainter::_drawForecastVectors(const StormRef &storm,
                                        int lineWidth)
{
  const GpropsRow &gp = _day.ds.storm(storm.stormIndex);
  const titan_dp::FcastProps &rate = storm.entry->dval_dt;
  const int iscan = _day.ds.scanOfStorm(storm.stormIndex);
  double dtHr = _opts.forecastIntervalSecs / 3600.0;
  QPointF prev = _toPixel(iscan, gp.proj_area_centroid_x,
                          gp.proj_area_centroid_y);
  for (int step = 1; step <= _opts.nForecastSteps; step++) {
    double lead = step * dtHr;
    if (_opts.forecast != Extent::kAll &&
        (gp.volume + rate.volume * lead < 1.0 ||
         gp.proj_area + rate.proj_area * lead < 1.0)) {
      return;
    }
    QPointF next =
      _toPixel(iscan,
               gp.proj_area_centroid_x + rate.smoothed_proj_area_centroid_x * lead,
               gp.proj_area_centroid_y + rate.smoothed_proj_area_centroid_y * lead);
    _drawArrow(prev, next, _opts.forecastColor, lineWidth);
    prev = next;
  }
}

// a value with the precision its size suggests

QString formatValue(double value)
{
  if (std::isnan(value)) {
    return QString();
  }
  double mag = std::fabs(value);
  if (value == std::floor(value) && mag < 1.0e6) {
    return QString::number(value, 'f', 0);
  }
  if (mag >= 100.0) {
    return QString::number(value, 'f', 0);
  }
  if (mag >= 1.0) {
    return QString::number(value, 'f', 1);
  }
  return QString::number(value, 'f', 2);
}

QString LayerPainter::_annotationText(const StormRef &storm) const
{
  const EntryRow &entry = *storm.entry;
  if (_opts.annotation == TitanDisplayOptions::kTrackNumbers) {
    if (entry.complex_track_num == entry.simple_track_num) {
      return QString::number(entry.complex_track_num);
    }
    return QString("%1/%2").arg(entry.complex_track_num)
      .arg(entry.simple_track_num);
  }
  if (_opts.annotation == TitanDisplayOptions::kSpeed) {
    // the storm speed TITAN derives from the smoothed centroid
    // velocity; '*' where the track is too short for a valid forecast
    if (entry.forecast_valid || _opts.forecast == Extent::kAll) {
      return QString::number(entry.dval_dt.smoothed_speed, 'f', 0);
    }
    return "*";
  }
  if (_annotCol == nullptr || _opts.annotationIndex >= _annotCol->width) {
    return QString();
  }
  return formatValue(_snap.value(*_annotCol, _ref.iday, storm.stormIndex,
                                 _opts.annotationIndex));
}

// text centred on a point, with a dark outline so it reads over any
// field

void LayerPainter::_drawOutlinedText(const QPointF &centre,
                                     const QString &text)
{
  QRectF box = _painter.fontMetrics().boundingRect(text);
  QPointF origin(centre.x() - box.width() / 2.0,
                 centre.y() + _painter.fontMetrics().ascent() / 2.0 - 1.0);
  QPainterPath path;
  path.addText(origin, _painter.font(), text);
  QPen outline(QColor(0, 0, 0, 200));
  outline.setWidthF(3.0);
  outline.setJoinStyle(Qt::RoundJoin);
  _painter.strokePath(path, outline);
  _painter.fillPath(path, _opts.annotationColor);
}

/////////////////////////////////////////////////////////////
// One pass: past and future shapes, forecasts (the furthest step
// first, so the nearer ones are on top), current shapes, vectors.
// Line widths are increased by extraWidth.

void LayerPainter::_drawPass(const Pass &pass, int extraWidth,
                             bool selectedPass, time_t tStart, time_t tEnd)
{
  const int lineWidth = _opts.lineWidth + extraWidth;
  for (const StormRef &storm : pass.past) {
    _drawShape(storm, 0.0, _opts.pastColor, lineWidth);
  }
  for (const StormRef &storm : pass.future) {
    _drawShape(storm, 0.0, _opts.futureColor, lineWidth);
  }

  if (_opts.forecast != Extent::kOff) {
    for (const StormRef &storm : pass.current) {
      if (!_forecastWanted(*storm.entry)) {
        continue;
      }
      for (int step = _opts.nForecastSteps; step >= 1; step--) {
        _drawShape(storm, step * _opts.forecastIntervalSecs / 3600.0,
                   _opts.forecastColor, lineWidth);
      }
    }
  }

  if (_opts.plotCurrent) {
    for (const StormRef &storm : pass.current) {
      _drawShape(storm, 0.0, _opts.currentColor,
                 _opts.currentLineWidth + extraWidth);
    }
  }

  _painter.setBrush(Qt::NoBrush);
  if (_opts.trackVectors && tStart < tEnd) {
    for (int complexNum : pass.complexes) {
      _drawTrackVectors(complexNum, tStart, tEnd, selectedPass, lineWidth);
    }
  }
  if (_opts.forecastVectors && _opts.forecast != Extent::kOff) {
    for (const StormRef &storm : pass.current) {
      if (_forecastWanted(*storm.entry)) {
        _drawForecastVectors(storm, lineWidth);
      }
    }
  }

}

// The annotation of a pass's current storms. Drawn apart from the
// pass, so that it is never dimmed: the text of the other tracks stays
// readable while a track is selected.

void LayerPainter::_drawAnnotation(const Pass &pass)
{
  if (_opts.annotation.empty()) {
    return;
  }
  QFont font(_painter.font());
  font.setPointSize(_opts.annotationFontSize);
  _painter.setFont(font);
  for (const StormRef &storm : pass.current) {
    QString text = _annotationText(storm);
    if (!text.isEmpty()) {
      _drawOutlinedText(_centroidPixel(storm.stormIndex), text);
    }
  }
}

/////////////////////////////////////////////////////////////
// The layer: every complex track alive at the current scan, with its
// storms over [tStart, tEnd] set by the past and future options.
// The storms are split between two passes: the selected track's,
// drawn last with wider lines; and the others, dimmed while a track
// is selected (their annotation is not), or left out if only the
// selected track is shown.

TitanRenderer::Result LayerPainter::draw()
{
  TitanRenderer::Result result;
  const titan_dp::TrackSet &ts = _day.ts;
  const time_t tNow = _ref.time;
  const int iscanNow = _ref.iscan;

  const time_t kEarliest = std::numeric_limits<time_t>::min();
  const time_t kLatest = std::numeric_limits<time_t>::max();
  time_t tStart = tNow, tEnd = tNow;
  if (_opts.past == Extent::kLimited) {
    tStart = tNow - _opts.pastPeriodSecs;
  } else if (_opts.past == Extent::kAll) {
    tStart = kEarliest;
  }
  if (_opts.future == Extent::kLimited) {
    tEnd = tNow + _opts.futurePeriodSecs;
  } else if (_opts.future == Extent::kAll) {
    tEnd = kLatest;
  }

  const bool selectedOnly =
    _opts.tracksShown == TitanDisplayOptions::TracksShown::kSelected;
  Pass others, selected;
  for (int32_t complexNum : ts.complexTrackNums()) {
    if (!ts.isComplex(complexNum)) {
      continue;
    }
    const titan_dp::ComplexTrackRow &ct = ts.complex(complexNum);
    if (ct.start_time > tNow || ct.end_time < tNow) {
      continue;
    }
    bool inOthers = false, inSelected = false;
    for (int32_t simpleNum : ts.simplesForComplex(complexNum)) {
      for (int64_t stormIndex : ts.stormsForSimple(simpleNum)) {
        const EntryRow &entry = ts.entry(stormIndex);
        if (entry.time < tStart || entry.time > tEnd) {
          continue;
        }
        const bool isSel = _sel.contains(_ref.iday, entry);
        if (!isSel && selectedOnly) {
          continue;
        }
        Pass &pass = isSel ? selected : others;
        (isSel ? inSelected : inOthers) = true;
        StormRef ref{stormIndex, &entry};
        int iscan = _day.ds.scanOfStorm(stormIndex);
        if (iscan == iscanNow) {
          pass.current.push_back(ref);
        } else if (iscan < iscanNow) {
          pass.past.push_back(ref);
        } else {
          pass.future.push_back(ref);
        }
      }
    }
    if (inOthers) {
      others.complexes.push_back(complexNum);
    }
    if (inSelected) {
      selected.complexes.push_back(complexNum);
    }
    if (inOthers || inSelected) {
      result.nTracks++;
    }
  }
  result.nCurrentStorms =
    (int) (others.current.size() + selected.current.size());

  if (!others.empty()) {
    _painter.setOpacity(_sel.active() ? _opts.unselectedOpacity : 1.0);
    _drawPass(others, 0, false, tStart, tEnd);
    _painter.setOpacity(1.0);
    _drawAnnotation(others);
  }
  if (!selected.empty()) {
    _drawPass(selected, _opts.selectedExtraWidth, true, tStart, tEnd);
    _drawAnnotation(selected);
  }

  return result;
}

} // namespace

TitanRenderer::Result TitanRenderer::render(QImage &image,
                                            const WorldPlot &plot,
                                            const TitanSnapshot &snapshot,
                                            const TitanDisplayOptions &options,
                                            const TitanSelectedTracks &selection,
                                            int scanIndex)
{
  image.fill(Qt::transparent);
  Result result;
  if (!options.show || snapshot.empty()) {
    return result;
  }

  QPainter painter(&image);
  painter.setRenderHint(QPainter::Antialiasing, true);
  painter.setRenderHint(QPainter::TextAntialiasing, true);
  const QRect plotRect(qMin(plot.getXMinPixel(), plot.getXMaxPixel()),
                       qMin(plot.getYMinPixel(), plot.getYMaxPixel()),
                       qAbs(plot.getXMaxPixel() - plot.getXMinPixel()) + 1,
                       qAbs(plot.getYMaxPixel() - plot.getYMinPixel()) + 1);
  painter.setClipRect(plotRect);

  if (scanIndex >= 0 && scanIndex < snapshot.nScans()) {
    painter.save();
    LayerPainter layer(painter, plot, snapshot, options, selection,
                       scanIndex);
    result = layer.draw();
    painter.restore();
  }

  // The scan shown, bottom left: it may differ from the frame time,
  // and with no scan for the frame the note says why nothing is drawn.
  QString label;
  if (scanIndex >= 0 && scanIndex < snapshot.nScans()) {
    label = QString("TITAN %1  %2 storms")
      .arg(QString::fromStdString(
               DateTime::strm(snapshot.scan(scanIndex).time)))
      .arg(result.nCurrentStorms);
    if (options.tracksShown ==
        TitanDisplayOptions::TracksShown::kSelected &&
        !selection.active()) {
      label += "  (no track selected)";
    }
  } else {
    label = "TITAN: no scan for this frame";
  }
  QFont font(painter.font());
  font.setPointSize(options.annotationFontSize);
  painter.setFont(font);
  painter.setPen(options.annotationColor);
  painter.drawText(plotRect.adjusted(6, 0, 0, -6),
                   Qt::AlignLeft | Qt::AlignBottom, label);

  return result;
}

TitanRenderer::Pick TitanRenderer::pick(const WorldPlot &plot,
                                        const TitanSnapshot &snapshot,
                                        const TitanDisplayOptions &options,
                                        int scanIndex,
                                        const QPointF &pixel)
{
  Pick result;
  if (scanIndex < 0 || scanIndex >= snapshot.nScans()) {
    return result;
  }
  // a throw-away painter: the geometry needs none, but LayerPainter
  // holds one
  QImage scratch(1, 1, QImage::Format_ARGB32_Premultiplied);
  QPainter painter(&scratch);
  TitanSelectedTracks noSelection;
  LayerPainter layer(painter, plot, snapshot, options, noSelection,
                     scanIndex);
  result.stormIndex = layer.pick(pixel);
  if (result.found()) {
    result.iday = snapshot.scan(scanIndex).iday;
  }
  return result;
}
