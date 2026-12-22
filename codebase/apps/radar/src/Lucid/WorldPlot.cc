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
///////////////////////////////////////////////////////////////////////
//
// WorldPlot
//
// Class for transforming world coords into pixel space.
// Actual drawing is performed in pixel space
//
// Mike Dixon, EOL, NCAR, P.O.Box 3000, Boulder, CO, 80307-3000, USA
//
// March 2019
//
////////////////////////////////////////////////////////////////////////

#include <sstream>
#include <iostream>
#include <cstdio>
#include <cmath>
#include <algorithm>
#include <limits>
#include <QtCore/QLineF>
#include <QtGui/QPainterPath>

#include <rapmath/umath.h>
#include <toolsa/utim.h>
#include <toolsa/toolsa_macros.h>
#include <toolsa/sincos.h>
#include <toolsa/pjg_flat.h>
#include <Mdv/MdvxContour.hh>
#include <Mdv/MdvxField.hh>
#include <qtplot/ColorMap.hh>
#include "WorldPlot.hh"
#include "Product.hh"
#include "SymprodRenderContext.hh"
#include "WindGlyphRenderer.hh"

using namespace std;

////////////////////////////////////////
// default constructor

WorldPlot::WorldPlot() :
        _params(Params::Instance()),
        _gd(GlobalData::Instance())
{

  _name = "Unknown";
  
  _widthPixels = 1000;
  _heightPixels = 1000;

  _gridImage = nullptr;
  _mapsImage = nullptr;
  _ringsImage = nullptr;
  _productsImage = nullptr;
  _windsImage = nullptr;
  
  _xPixOffset = 0;
  _yPixOffset = 0;

  _preserveAspectRatio = true;

  _xMinWorld = 0;
  _xMaxWorld = 1;
  _yMinWorld = 0;
  _yMaxWorld = 1;
  _saveRequestedLimits();

  _plotWidth = 0;
  _plotHeight = 0;
  
  _leftMargin = 0;
  _rightMargin = 0;
  _topMargin = 0;
  _bottomMargin = 0;
  _titleTextMargin = 0;
  _axisTextMargin = 0;
  _legendTextMargin = 0;

  _colorScaleWidth = 0;
  
  _xAxisTickLen = 7;
  _xNTicksIdeal = 7;
  _xSpecifyTicks = false;
  _xTickMin = 0;
  _xTickDelta = 1;
  
  _yAxisTickLen = 7;
  _yNTicksIdeal = 7;
  _ySpecifyTicks = false;
  _yTickMin = 0;
  _yTickDelta = 1;

  _xAxisLabelsInside = true;
  _yAxisLabelsInside = true;

  _titleFontSize = 9;
  _axisLabelFontSize = 7;
  _tickValuesFontSize = 7;
  _legendFontSize = 7;

  _backgroundColor = "black";
  _titleColor = "white";
  _axisLineColor = "white";
  _axisTextColor = "white";
  _gridColor = "gray";

  _computeTransform();
  
  // precompute sin/cos values for range rings and az lines

  _azRingsSinVals.clear();
  _azRingsCosVals.clear();
  for (int iaz = 0; iaz <= 360; iaz++) {
    double sinVal, cosVal;
    ta_sincos(iaz * DEG_TO_RAD, &sinVal, &cosVal);
    _azRingsSinVals.push_back(sinVal);
    _azRingsCosVals.push_back(cosVal);
  }

  double az = 0;
  while (az < 360.0) {
    double sinVal, cosVal;
    ta_sincos(az * DEG_TO_RAD, &sinVal, &cosVal);
    _azLinesSinVals.push_back(sinVal);
    _azLinesCosVals.push_back(cosVal);
    az += _params.azimuth_lines_spacing_deg;
  }
    
}

////////////////////////////////////////
// destructor

WorldPlot::~WorldPlot()
{
  _freeImages();
}

////////////////////////////////////////
// copy constructor

WorldPlot::WorldPlot(const WorldPlot &rhs):
        _params(Params::Instance()),
        _gd(GlobalData::Instance())

{
  _copy(rhs);
}

/////////////////////////////
// Assignment
//

WorldPlot &WorldPlot::operator=(const WorldPlot &rhs)
  
{
  return _copy(rhs);
}

////////////////////////////////////////
// copy method

WorldPlot &WorldPlot::_copy(const WorldPlot &rhs)

{
    
  if (&rhs == this) {
    return *this;
  }

  // copy the meta data

  _name = rhs._name;
  
  _widthPixels = rhs._widthPixels;
  _heightPixels = rhs._heightPixels;
  
  _freeImages();
  
  _xPixOffset = rhs._xPixOffset;
  _yPixOffset = rhs._yPixOffset;

  _proj = rhs._proj;
  _preserveAspectRatio = rhs._preserveAspectRatio;
  
  _xMinWorld = rhs._xMinWorld;
  _xMaxWorld = rhs._xMaxWorld;
  _yMinWorld = rhs._yMinWorld;
  _yMaxWorld = rhs._yMaxWorld;
  _reqXMinWorld = rhs._reqXMinWorld;
  _reqXMaxWorld = rhs._reqXMaxWorld;
  _reqYMinWorld = rhs._reqYMinWorld;
  _reqYMaxWorld = rhs._reqYMaxWorld;
  
  _plotWidth = rhs._plotWidth;
  _plotHeight = rhs._plotHeight;

  _xMinPixel = rhs._xMinPixel;
  _xMaxPixel = rhs._xMaxPixel;
  _yMinPixel = rhs._yMinPixel;
  _yMaxPixel = rhs._yMaxPixel;

  _xPixelsPerWorld = rhs._xPixelsPerWorld;
  _yPixelsPerWorld = rhs._yPixelsPerWorld;
  _xPixelsPerKm = rhs._xPixelsPerKm;
  _yPixelsPerKm = rhs._yPixelsPerKm;
  
  _xMinWindow = rhs._xMinWindow;
  _xMaxWindow = rhs._xMaxWindow;
  _yMinWindow = rhs._yMinWindow;
  _yMaxWindow = rhs._yMaxWindow;

  _leftMargin = rhs._leftMargin;
  _rightMargin = rhs._rightMargin;
  _topMargin = rhs._topMargin;
  _bottomMargin = rhs._bottomMargin;
  _titleTextMargin = rhs._titleTextMargin;
  _axisTextMargin = rhs._axisTextMargin;
  _legendTextMargin = rhs._legendTextMargin;

  _colorScaleWidth = rhs._colorScaleWidth;
  
  _xAxisTickLen = rhs._xAxisTickLen;
  _xNTicksIdeal = rhs._xNTicksIdeal;
  _xSpecifyTicks = rhs._xSpecifyTicks;
  _xTickMin = rhs._xTickMin;
  _xTickDelta = rhs._xTickDelta;

  _yAxisTickLen = rhs._yAxisTickLen;
  _yNTicksIdeal = rhs._yNTicksIdeal;
  _ySpecifyTicks = rhs._ySpecifyTicks;
  _yTickMin = rhs._yTickMin;
  _yTickDelta = rhs._yTickDelta;

  _xAxisLabelsInside = rhs._xAxisLabelsInside;
  _yAxisLabelsInside = rhs._yAxisLabelsInside;

  _titleFontSize = rhs._titleFontSize;
  _axisLabelFontSize = rhs._axisLabelFontSize;
  _tickValuesFontSize = rhs._tickValuesFontSize;
  _legendFontSize = rhs._legendFontSize;

  _backgroundColor = rhs._backgroundColor;
  _titleColor = rhs._titleColor;
  _axisLineColor = rhs._axisLineColor;
  _axisTextColor = rhs._axisTextColor;
  _gridColor = rhs._gridColor;

  _topTicks = rhs._topTicks;
  _bottomTicks = rhs._bottomTicks;
  _leftTicks = rhs._leftTicks;
  _rightTicks = rhs._rightTicks;

  _azRingsSinVals = rhs._azRingsSinVals;
  _azRingsCosVals = rhs._azRingsCosVals;
  _azLinesSinVals = rhs._azLinesSinVals;
  _azLinesCosVals = rhs._azLinesCosVals;

  _computeTransform();

  return *this;

}

///////////////////////////////////////////////////////
// set size and location of plotting window
// within the main canvas
// side effect - recomputes transform

void WorldPlot::setWindowGeom(int width,
                              int height,
                              int xOffset,
                              int yOffset)
{

  _widthPixels = width;
  _heightPixels = height;
  _xPixOffset = xOffset;
  _yPixOffset = yOffset;

  updatePixelScales();

}

///////////////////////////////////////////////////////
// configure whether X and Y use a common scale

void WorldPlot::setPreserveAspectRatio(bool state)
{
  _preserveAspectRatio = state;
  updatePixelScales();
}

///////////////////////////////////////////////////////
// set world coord limits for window
// side effect - recomputes transform

void WorldPlot::setWorldLimits(double xMinWorld,
                               double yMinWorld,
                               double xMaxWorld,
                               double yMaxWorld)
  
{
  
  if (_xMinWorld < _xMaxWorld) {
    _xMinWorld = MIN(xMinWorld, xMaxWorld);
    _xMaxWorld = MAX(xMinWorld, xMaxWorld);
  } else {
    _xMinWorld = MAX(xMinWorld, xMaxWorld);
    _xMaxWorld = MIN(xMinWorld, xMaxWorld);
  }
    
  if (_yMinWorld < _yMaxWorld) {
    _yMinWorld = MIN(yMinWorld, yMaxWorld);
    _yMaxWorld = MAX(yMinWorld, yMaxWorld);
  } else {
    _yMinWorld = MAX(yMinWorld, yMaxWorld);
    _yMaxWorld = MIN(yMinWorld, yMaxWorld);
  }

  _saveRequestedLimits();
  updatePixelScales();

}

void WorldPlot::setWorldLimitsX(double xMinWorld,
                                double xMaxWorld)
  
{
  
  if (_xMinWorld < _xMaxWorld) {
    _xMinWorld = MIN(xMinWorld, xMaxWorld);
    _xMaxWorld = MAX(xMinWorld, xMaxWorld);
  } else {
    _xMinWorld = MAX(xMinWorld, xMaxWorld);
    _xMaxWorld = MIN(xMinWorld, xMaxWorld);
  }
    
  _saveRequestedLimits();
  updatePixelScales();

}

void WorldPlot::setWorldLimitsY(double yMinWorld,
                                double yMaxWorld)
  
{
  
  if (_yMinWorld < _yMaxWorld) {
    _yMinWorld = MIN(yMinWorld, yMaxWorld);
    _yMaxWorld = MAX(yMinWorld, yMaxWorld);
  } else {
    _yMinWorld = MAX(yMinWorld, yMaxWorld);
    _yMaxWorld = MIN(yMinWorld, yMaxWorld);
  }

  _saveRequestedLimits();
  updatePixelScales();

}

///////////////////////////////////////////////////////
// set zoom limits from pixel space

void WorldPlot::setPixelLimits(int xMin,
                               int yMin,
                               int xMax,
                               int yMax)
  
{
  setWorldLimits(getXWorld(xMin),
                 getYWorld(yMin),
                 getXWorld(xMax),
                 getYWorld(yMax));
}

void WorldPlot::setPixelLimitsX(int xMin,
                                int xMax)
  
{
  setWorldLimits(getXWorld(xMin),
                 _yMinWorld,
                 getXWorld(xMax),
                 _yMaxWorld);
}

void WorldPlot::setPixelLimitsY(int yMin,
                                int yMax)
  
{
  setWorldLimits(_xMinWorld,
                 getYWorld(yMin),
                 _xMaxWorld,
                 getYWorld(yMax));
}

////////////////////////////////////////
// resize the plot

void WorldPlot::resize(int width, 
                       int height)

{
  
  _widthPixels = width;
  _heightPixels = height;
  _xMinWorld = _reqXMinWorld;
  _xMaxWorld = _reqXMaxWorld;
  _yMinWorld = _reqYMinWorld;
  _yMaxWorld = _reqYMaxWorld;
  updatePixelScales();
  
}

void WorldPlot::_saveRequestedLimits()
{
  _reqXMinWorld = _xMinWorld;
  _reqXMaxWorld = _xMaxWorld;
  _reqYMinWorld = _yMinWorld;
  _reqYMaxWorld = _yMaxWorld;
}

////////////////////////////////////////
// set the offsets

void WorldPlot::setWindowOffsets(int xOffset,
                                 int yOffset)
{

  _xPixOffset = xOffset;
  _yPixOffset = yOffset;
  updatePixelScales();

}

//////////////////////////////////////////////////////////////////////////
// set the y scale from the x scale - for plotting with aspect ratio 1.0

void WorldPlot::setYscaleFromXscale() 

{
  
  if (_yPixelsPerWorld * _xPixelsPerWorld < 0) {
    _yPixelsPerWorld = _xPixelsPerWorld * -1.0;
  } else {
    _yPixelsPerWorld = _xPixelsPerWorld;
  }

  double yMean = (_yMaxWorld + _yMinWorld) / 2.0;
  double yHalf = ((_yMaxPixel - _yMinPixel) / 2.0) / _yPixelsPerWorld;
  _yMinWorld = yMean - yHalf; 
  _yMaxWorld = yMean + yHalf;

  // recompute transform
  
  _transform.reset();
  _transform.translate(_xMinPixel, _yMinPixel);
  _transform.scale(_xPixelsPerWorld, _yPixelsPerWorld);
  _transform.translate(-_xMinWorld, -_yMinWorld);
    
  _xMinWindow = getXWorld(_xPixOffset);
  _yMinWindow = getYWorld(_yPixOffset);
  _xMaxWindow = getXWorld(_xPixOffset + _widthPixels);
  _yMaxWindow = getYWorld(_yPixOffset + _heightPixels);

  _computePixPerKm();
  
}

//////////////////////////////////////////////////////////////////////////
// set the x scale from the y scale - for plotting with aspect ratio 1.0

void WorldPlot::setXscaleFromYscale() 

{
  
  if (_yPixelsPerWorld * _xPixelsPerWorld < 0) {
    _xPixelsPerWorld = _yPixelsPerWorld * -1.0;
  } else {
    _xPixelsPerWorld = _yPixelsPerWorld;
  }

  double xMean = (_xMaxWorld + _xMinWorld) / 2.0;
  double xHalf = ((_xMaxPixel - _xMinPixel) / 2.0) / _xPixelsPerWorld;
  _xMinWorld = xMean - xHalf; 
  _xMaxWorld = xMean + xHalf;

  // recompute transform
  
  _transform.reset();
  _transform.translate(_xMinPixel, _yMinPixel);
  _transform.scale(_xPixelsPerWorld, _yPixelsPerWorld);
  _transform.translate(-_xMinWorld, -_yMinWorld);
    
  _xMinWindow = getXWorld(_xPixOffset);
  _yMinWindow = getYWorld(_yPixOffset);
  _xMaxWindow = getXWorld(_xPixOffset + _widthPixels);
  _yMaxWindow = getYWorld(_yPixOffset + _heightPixels);

  _computePixPerKm();

}

/////////////////////////////////////////////////////////////////////
// get the rectangle that describes the full window in world coords

QRect WorldPlot::getWorldWindow() const

{

  QRect rect(floor(_xMinWindow * 10000.0 + 0.5),
             floor(_yMinWindow * 10000.0 + 0.5),
             floor((_xMaxWindow - _xMinWindow) * 10000.0 + 0.5),
             floor((_yMaxWindow - _yMinWindow) * 10000.0) + 0.5);

  return rect;

}
  
///////////////////////////////
// draw a point in pixel coords

void WorldPlot::drawPixelPoint(QPainter &painter,
                               double xx, double yy) 

{
	
  painter.save();
  QPointF qpt(xx, yy);
  painter.drawPoint(qpt);
  painter.restore();

}

///////////////////////////////
// draw a point in world coords

void WorldPlot::drawPoint(QPainter &painter,
                          double xx, double yy) 

{
	
  painter.save();
  painter.setClipRect(_xMinPixel, _yMaxPixel, _plotWidth,  _plotHeight);

  double xxx = getXPixel(xx);
  double yyy = getYPixel(yy);

  QPointF qpt(xxx, yyy);
  painter.drawPoint(qpt);

  painter.restore();

}

///////////////////////////////
// draw points in world coords

void WorldPlot::drawPoints(QPainter &painter,
                           const QVector<QPointF> &points) 

{
  
  painter.save();
  painter.setClipRect(_xMinPixel, _yMaxPixel, _plotWidth,  _plotHeight);

  QVector<QPointF> pts;
  for (int ii = 0; ii < points.size(); ii++) {
    double xxx = getXPixel(points[ii].x());
    double yyy = getYPixel(points[ii].y());
    QPointF pt(xxx, yyy);
    pts.push_back(pt);
  }

  painter.drawPoints(pts.data(), pts.size());

  painter.restore();

}

///////////////////////////////
// draw points in pixel coords

void WorldPlot::drawPixelPoints(QPainter &painter,
                                const QVector<QPointF> &points) 

{
  
  painter.save();
  painter.drawPoints(points.data(), points.size());
  painter.restore();

}

///////////////////////////////
// draw a line in pixel coords

void WorldPlot::drawPixelLine(QPainter &painter,
                              double xx1, double yy1,
                              double xx2, double yy2) 

{
    
  QLineF qline(xx1, yy1, xx2, yy2);
  painter.drawLine(qline);
    
}

///////////////////////////////
// draw a line in world coords

void WorldPlot::drawLine(QPainter &painter,
                         double x1, double y1,
                         double x2, double y2) 

{
	
  painter.save();
  painter.setClipRect(_xMinPixel, _yMaxPixel, _plotWidth,  _plotHeight);

  double xx1 = getXPixel(x1);
  double yy1 = getYPixel(y1);
  double xx2 = xx1 + (x2 - x1) * _xPixelsPerWorld;
  double yy2 = yy1 + (y2 - y1) * _yPixelsPerWorld;

  QLineF qline(xx1, yy1, xx2, yy2);
  painter.drawLine(qline);

  painter.restore();

}

////////////////////////////////////////////////////////////////////////
// draw lines between consecutive points, world coords

void WorldPlot::drawLines(QPainter &painter, const QVector<QPointF> &points) 

{

  painter.save();
  painter.setClipRect(_xMinPixel, _yMaxPixel, _plotWidth,  _plotHeight);

  QPainterPath path;

  double xx0 = getXPixel(points[0].x());
  double yy0 = getYPixel(points[0].y());

  path.moveTo(xx0, yy0);

  QVector<QLineF> lines;
    
  for (int ii = 1; ii < points.size(); ii++) {

    double xx = getXPixel(points[ii].x());
    double yy = getYPixel(points[ii].y());
      
    path.lineTo(xx, yy);

  }

  painter.drawPath(path);
  painter.restore();
}

/////////////////////////
// draw a rectangle
  
void WorldPlot::drawRectangle(QPainter &painter,
                              double x, double y,
                              double w, double h) 

{

  double xx = getXPixel(x);
  double yy = getYPixel(y);
  double width = w * _xPixelsPerWorld;
  double height = h * _yPixelsPerWorld * -1.0;
  yy -= height;

  QRectF rect(xx, yy, width, height);

  painter.drawRect(rect);

}

//////////////////////////////////////////////////
// fill a rectangle in world coords

void WorldPlot::fillRectangle(QPainter &painter,
                              const QBrush &brush,
                              double x, double y,
                              double w, double h) 

{
    
  double xx = getXPixel(x);
  double yy = getYPixel(y);
  double width = w * _xPixelsPerWorld;
  double height = h * _yPixelsPerWorld * -1.0;
  yy -= height;

  painter.fillRect(xx, yy, width, height, brush);

}

//////////////////////////////////////////////////
// fill a rectangle in pixel coords

void WorldPlot::fillRectanglePixelCoords(QPainter &painter,
                                         const QBrush &brush,
                                         double xx, double yy,
                                         double width, double height) 
  
{
    
  painter.fillRect(xx, yy, width, height, brush);

}

////////////////////////////////////////////////////////
// fill a polygon

void WorldPlot::fillPolygon(QPainter &painter,
                            const QBrush &brush,
                            const QVector<QPointF> &points)
  
{
  
  painter.save();
  painter.setClipRect(_xMinPixel, _yMaxPixel, _plotWidth,  _plotHeight);
  
  // create a vector of points
  
  QVector<QPointF> pixPts;
  for (int ii = 0; ii < (int) points.size(); ii++) {
    QPointF pt(getXPixel(points[ii].x()), getYPixel(points[ii].y()));
    pixPts.push_back(pt);
  }
  // close polygon
  pixPts.push_back(pixPts[0]);
  
  // create a polygon from the points
  QPolygonF poly(pixPts);

  // add the polygon to a painter path
  QPainterPath path;
  path.addPolygon(poly);

  // fill the path

  painter.fillPath(path, brush);
  // drawPath(painter, path);

  painter.restore();

}

////////////////////////////////////////////////////////
// fill a polygon in pixel coords

void WorldPlot::fillPolygonPixelCoords(QPainter &painter,
                                       const QBrush &brush,
                                       const QVector<QPointF> &points)
  
{
  
  painter.save();
  painter.setClipRect(_xMinPixel, _yMaxPixel, _plotWidth,  _plotHeight);
  
  // create a polygon from the points
  QPolygonF poly(points);

  // add the polygon to a painter path
  QPainterPath path;
  path.addPolygon(poly);
  
  // fill the path

  painter.fillPath(path, brush);
  // drawPath(painter, path);

  painter.restore();

}

///////////////////
// fill a trapezium

void WorldPlot::fillTrap(QPainter &painter,
                         const QBrush &brush,
                         double x0, double y0,
                         double x1, double y1,
                         double x2, double y2,
                         double x3, double y3)
  
{

  painter.save();
  painter.setClipRect(_xMinPixel, _yMaxPixel, _plotWidth,  _plotHeight);
  
  // create a vector of points

  QVector<QPointF> pts;
  QPointF pt0(getXPixel(x0), getYPixel(y0));
  pts.push_back(pt0);
  QPointF pt1(getXPixel(x1), getYPixel(y1));
  pts.push_back(pt1);
  QPointF pt2(getXPixel(x2), getYPixel(y2));
  pts.push_back(pt2);
  QPointF pt3(getXPixel(x3), getYPixel(y3));
  pts.push_back(pt3);
  pts.push_back(pt0); // close

  // create a polygon from the points
  QPolygonF poly(pts);

  // add the polygon to a painter path
  QPainterPath path;
  path.addPolygon(poly);

  // fill the path

  painter.fillPath(path, brush);
  // drawPath(painter, path);

  painter.restore();

}

//////////////////////////////////////
// fill the entire canvas with a color

void WorldPlot::fillCanvas(QPainter &painter,
                           const char *colorName) 
  
{
  
  double xx = _xPixOffset;
  double yy = _yPixOffset;
  double width = _widthPixels;
  double height = _heightPixels;

  QColor color(colorName);
  QBrush brush(color);
  
  painter.fillRect(xx, yy, width, height, brush);

}

void WorldPlot::fillCanvas(QPainter &painter,
                           const QBrush &brush) 

{
  
  double xx = _xPixOffset;
  double yy = _yPixOffset;
  double width = _widthPixels;
  double height = _heightPixels;
  
  painter.fillRect(xx, yy, width, height, brush);

}

///////////////////////////////////////////////////
// fill the margins with color

void WorldPlot::fillMargins(QPainter &painter,
                            const char *colorName) 
  
{

  QBrush brush(colorName);

  // left margin
  
  fillRectanglePixelCoords(painter, brush,
                           0, 0,
                           _leftMargin, _heightPixels);

  // right margin
  
  fillRectanglePixelCoords(painter, brush,
                           _xMaxPixel, 0,
                           _rightMargin + _colorScaleWidth + 1,
                           _heightPixels);
  
  // top margin
  
  fillRectanglePixelCoords(painter, brush,
                           0, 0,
                           _widthPixels, _topMargin);
  
  // bottom margin
  
  fillRectanglePixelCoords(painter, brush,
                           0, _yMinPixel,
                           _widthPixels, _bottomMargin + 1);

}

//////////////
// draw an arc

void WorldPlot::drawArc(QPainter &painter,
                        double x, double y,
                        double w, double h,
                        double startAngle, double arcAngle) 
{
	
  double xx = getXPixel(x);
  double yy = getYPixel(y);
  double ww = w * _xPixelsPerWorld;
  double hh = h * _yPixelsPerWorld * -1.0;

  painter.drawArc(xx, yy, ww, hh, startAngle, arcAngle);

}

//////////////////////
// draw a general path

void WorldPlot::drawPath(QPainter &painter, QPainterPath &path) 

{

  QPainterPath opath;
    
  for (int ii = 0; ii < path.length(); ii++) {

    const QPainterPath::Element &el = path.elementAt(ii);

    double xx = getXPixel(el.x);
    double yy = getYPixel(el.y);

    if (el.isLineTo()) {
      opath.lineTo(xx, yy);
    } else if (el.isMoveTo()) {
      opath.moveTo(xx, yy);
    }
      
  }

  painter.drawPath(path);

}

////////////////////////////////////////////////////
// draw a general path clipped to within the margins

void WorldPlot::drawPathClipped(QPainter &painter, QPainterPath &path)

{

  painter.setClipRect(_xMinPixel, _yMaxPixel, _plotWidth,  _plotHeight);
  drawPath(painter, path);
  painter.setClipping(false);

}

////////////////////////////////////////////////////
// draw a general path clipped to within the margins
// points in screen coords

void WorldPlot::drawPathClippedScreenCoords(QPainter &painter,
                                            QPainterPath &path)

{

  painter.setClipRect(_xMinPixel, _yMaxPixel, _plotWidth,  _plotHeight);
  painter.drawPath(path);
  painter.setClipping(false);

}

///////////////////////////////////////////////////////////////////////////
// Text
//
// Flags give the justification in Qt, and are or'd from the following:
//    Qt::AlignLeft aligns to the left border.
//    Qt::AlignRight aligns to the right border.
//    Qt::AlignJustify produces justified text.
//    Qt::AlignHCenter aligns horizontally centered.
//    Qt::AlignTop aligns to the top border.
//    Qt::AlignBottom aligns to the bottom border.
//    Qt::AlignVCenter aligns vertically centered
//    Qt::AlignCenter (== Qt::AlignHCenter | Qt::AlignVCenter)
//    Qt::TextSingleLine ignores newline characters in the text.
//    Qt::TextExpandTabs expands tabs (see below)
//    Qt::TextShowMnemonic interprets "&x" as x; i.e., underlined.
//    Qt::TextWordWrap breaks the text to fit the rectangle.

// draw text in world coords
    
void WorldPlot::drawText(QPainter &painter, const string &text,
                         double text_x, double text_y,
                         int flags)

{

  int ixx = getIxPixel(text_x);
  int iyy = getIyPixel(text_y);
	
  QRect tRect(painter.fontMetrics().tightBoundingRect(text.c_str()));
  QRect bRect(painter.fontMetrics().boundingRect(ixx, iyy,
                                                 tRect.width() + 2, tRect.height() + 2,
                                                 flags, text.c_str()));
    
  painter.drawText(bRect, flags, text.c_str());
    
}

/////////////////////////////////////
// draw rotated text in world coords
    
void WorldPlot::drawRotatedText(QPainter &painter, const string &text,
                                double text_x, double text_y,
                                int flags, double rotationDeg) 

{
  
  int ixx = getIxPixel(text_x);
  int iyy = getIyPixel(text_y);
  
  painter.save();
  painter.translate(ixx, iyy);
  painter.rotate(rotationDeg);

  QRect tRect(painter.fontMetrics().tightBoundingRect(text.c_str()));
  QRect bRect(painter.fontMetrics().boundingRect(0, 0,
                                                 tRect.width() + 2, tRect.height() + 2,
                                                 flags, text.c_str()));
    
  painter.drawText(bRect, flags, text.c_str());

  painter.restore();
    
}

//////////////////////////////////////
// draw centered text in world coords

void WorldPlot::drawTextCentered(QPainter &painter, const string &text,
                                 double text_x, double text_y) 

{

  drawText(painter, text, text_x, text_y, Qt::AlignCenter);

}

// draw text in screen coords
    
void WorldPlot::drawTextScreenCoords(QPainter &painter, const string &text,
                                     int text_ix, int text_iy,
                                     int flags)

{

  QRect tRect(painter.fontMetrics().tightBoundingRect(text.c_str()));
  QRect bRect(painter.fontMetrics().boundingRect(text_ix,
                                                 text_iy,
                                                 tRect.width() + 2,
                                                 tRect.height() + 2,
                                                 flags, text.c_str()));
  painter.drawText(bRect, flags, text.c_str());

}

/////////////////////////////////////
// draw rotated text in screen coords

void WorldPlot::drawRotatedTextScreenCoords(QPainter &painter, const string &text,
                                            int text_ix, int text_iy,
                                            int flags, double rotationDeg) 

{
  
  painter.save();
  painter.translate(text_ix, text_iy);
  painter.rotate(rotationDeg);
  
  QRect tRect(painter.fontMetrics().tightBoundingRect(text.c_str()));
  QRect bRect(painter.fontMetrics().boundingRect(0, 0,
                                                 tRect.width() + 2,
                                                 tRect.height() + 2,
                                                 flags, text.c_str()));
    
  painter.drawText(bRect, flags, text.c_str());
  
  painter.restore();
    
}

////////////////////////////////////////
// draw centered text in screen coords

void WorldPlot::drawTextCenteredScreenCoords(QPainter &painter, const string &text,
                                             int text_ix, int text_iy) 

{

  drawTextScreenCoords(painter, text, text_ix, text_iy, Qt::AlignCenter);

}

/////////////////////////////////////////////////////////////	
// Title
    
void WorldPlot::drawTitleTopCenter(QPainter &painter,
                                   const string &title) 

{

  painter.save();

  // set font
  
  QFont font(painter.font());
  font.setPointSizeF(_titleFontSize);
  font.setBold(true);
  painter.setFont(font);

  // get bounding rectangle
  
  QRect tRect(painter.fontMetrics().boundingRect(title.c_str()));

  // set location
  
  qreal xx = (qreal) ((_xMinPixel + _xMaxPixel - tRect.width()) / 2.0);
  qreal yy = (qreal) ((_topMargin - tRect.height()) / 4.0);
  QRectF bRect(xx, yy, tRect.width(), tRect.height());
    
  // draw the text
    
  painter.drawText(bRect, Qt::AlignTop, title.c_str());
  
  painter.restore();
  
}

///////////////////////	
// Titles top center
    
void WorldPlot::drawTitlesTopCenter(QPainter &painter,
                                    const vector<string> &titles) 
  
{
  
  painter.save();

  // compute line spacing
  
  QRect tRect0(painter.fontMetrics().tightBoundingRect("TITLE"));
  int startY = tRect0.height();
  int lineSpacing = (int) (tRect0.height() * 2);

  // set font
  
  QFont font(painter.font());
  font.setPointSizeF(_titleFontSize);
  font.setBold(true);
  painter.setFont(font);
  
  // draw sequential titles
  
  for (size_t ii = 0; ii < titles.size(); ii++) {
    string title(titles[ii]);
    QRect lRect(painter.fontMetrics().tightBoundingRect(title.c_str()));
    qreal xx = (qreal) ((_widthPixels - lRect.width()) / 2.0);
    qreal yy = startY + ii * lineSpacing;
    QRectF bRect(xx, yy, lRect.width() + 4, lRect.height() + 4);
    painter.drawText(bRect, Qt::AlignCenter, title.c_str());
  }
  
  painter.restore();

}

/////////////////////////////////////////////////////////	
// Y axis label
    
void WorldPlot::drawYAxisLabelLeft(QPainter &painter,
                                   const string &label) 

{

  // get bounding rectangle
  
  QRect tRect(painter.fontMetrics().tightBoundingRect(label.c_str()));
  
  // qreal xx = (qreal) (getXPixCanvas(tRect.height() / 2.0));
  qreal yy = (qreal) ((_yMinPixel + _yMaxPixel + tRect.width()) / 2.0);

  qreal xx =
    (qreal) (_xMinPixel - tRect.height() - _axisTextMargin);
  if (_yAxisLabelsInside) {
    xx = (qreal) (_xMinPixel + _axisTextMargin);
  }

  QRectF bRect(0, 0, tRect.width() + 4, tRect.height() + 4);
  
  painter.save();
  painter.translate(xx, yy);
  painter.rotate(-90);
  painter.drawText(bRect, Qt::AlignCenter, label.c_str());
  painter.restore();
	
}

///////////////////////	
// Legends at top left
    
void WorldPlot::drawLegendsTopLeft(QPainter &painter,
                                   const vector<string> &legends) 

{

  painter.save();

  qreal xx = (qreal) (_xMinPixel + _yAxisTickLen + _legendTextMargin);
  qreal yy = (qreal) (_yMaxPixel + _xAxisTickLen);

  QFont font(painter.font());
  font.setPointSizeF(_legendFontSize);
  font.setBold(true);
  painter.setFont(font);
  
  for (size_t i = 0; i < legends.size(); i++) {
    string legend(legends[i]);
    QRect lRect(painter.fontMetrics().tightBoundingRect(legend.c_str()));
    const qreal lineHeight = lRect.height() + 4;
    QRectF bRect(xx, yy, lRect.width() + 4, lineHeight);
    QColor background(_params.background_color);
    background.setAlpha(255);
    painter.fillRect(bRect, background);
    painter.drawText(bRect, Qt::AlignCenter, legend.c_str());
    yy += lineHeight;
  }
  
  painter.restore();

}

///////////////////////	
// Legends at top right
    
void WorldPlot::drawLegendsTopRight(QPainter &painter,
                                    const vector<string> &legends)

{

  painter.save();

  qreal yy = (qreal) (_yMaxPixel + _xAxisTickLen);
  
  QFont font(painter.font());
  font.setPointSizeF(_legendFontSize);
  font.setBold(true);
  painter.setFont(font);
  
  for (size_t i = 0; i < legends.size(); i++) {
    string legend(legends[i]);
    QRect lRect(painter.fontMetrics().tightBoundingRect(legend.c_str()));
    qreal xx = (qreal) (_xMaxPixel - _yAxisTickLen -
                        _legendTextMargin - lRect.width());
    const qreal lineHeight = lRect.height() + 4;
    QRectF bRect(xx, yy, lRect.width() + 4, lineHeight);
    QColor background(_params.background_color);
    background.setAlpha(255);
    painter.fillRect(bRect, background);
    painter.drawText(bRect, Qt::AlignCenter, legend.c_str());
    yy += lineHeight;
  }

  painter.restore();

}

//////////////////////////	
// Legends at bottom left
    
void WorldPlot::drawLegendsBottomLeft(QPainter &painter,
                                      const vector<string> &legends) 

{
	
  painter.save();
  
  qreal xx = (qreal) (_xMinPixel + _yAxisTickLen + _legendTextMargin);
  qreal yy = (qreal) (_yMinPixel - _xAxisTickLen - _legendTextMargin);

  QFont font(painter.font());
  font.setPointSizeF(_legendFontSize);
  font.setBold(true);
  painter.setFont(font);
  
  for (size_t i = 0; i < legends.size(); i++) {
    string legend(legends[i]);
    QRect lRect(painter.fontMetrics().tightBoundingRect(legend.c_str()));
    const qreal lineHeight = lRect.height() + 4;
    yy -= lineHeight;
    QRectF bRect(xx, yy, lRect.width() + 4, lineHeight);
    QColor background(_params.background_color);
    background.setAlpha(255);
    painter.fillRect(bRect, background);
    painter.drawText(bRect, Qt::AlignCenter, legend.c_str());
  }

  painter.restore();

}

///////////////////////////	
// Legends at bottom right
    
void WorldPlot::drawLegendsBottomRight(QPainter &painter,
                                       const vector<string> &legends) 

{
	
  painter.save();

  qreal yy = (qreal) (_yMinPixel - _xAxisTickLen - _legendTextMargin);

  QFont font(painter.font());
  font.setPointSizeF(_legendFontSize);
  font.setBold(true);
  painter.setFont(font);
  
  for (size_t i = 0; i < legends.size(); i++) {
    string legend(legends[i]);
    QRect lRect(painter.fontMetrics().tightBoundingRect(legend.c_str()));
    qreal xx = (qreal) (_xMaxPixel - _yAxisTickLen -
                        _legendTextMargin - lRect.width());
    const qreal lineHeight = lRect.height() + 4;
    yy -= lineHeight;
    QRectF bRect(xx, yy, lRect.width() + 4, lineHeight);
    QColor background(_params.background_color);
    background.setAlpha(255);
    painter.fillRect(bRect, background);
    painter.drawText(bRect, Qt::AlignCenter, legend.c_str());
  }

  painter.restore();

}

/////////////////	
// draw legends
    
void WorldPlot::drawLegends(QPainter &painter,
                            const vector<string> &legends,
                            Params::legend_pos_t pos)

{

  if (legends.size() < 1) {
    return;
  }
  
  painter.save();
  QPen pen;
  pen.setColor(_params.horiz_legend_color);
  painter.setPen(pen);
  
  switch (pos) {
    case Params::LEGEND_TOP_RIGHT:
      drawLegendsTopRight(painter, legends);
      break;
    case Params::LEGEND_BOTTOM_LEFT:
      drawLegendsBottomLeft(painter, legends);
      break;
    case Params::LEGEND_BOTTOM_RIGHT:
      drawLegendsBottomRight(painter, legends);
      break;
    case Params::LEGEND_TOP_LEFT:
    default:
      drawLegendsTopLeft(painter, legends);
      break;
  }

  painter.restore();

}

/////////////	
// left axis
    
void WorldPlot::drawAxisLeft(QPainter &painter,
                             const string &units,
                             bool doLine,
                             bool doTicks,
                             bool doLabels,
                             bool doGrid) 
  
{

  painter.save();
  
  QColor textColor(_axisTextColor.c_str());
  QBrush textBrush(textColor);
  QColor lineColor(_axisLineColor.c_str());
  
  // axis line
  
  if (doLine) {
    painter.setPen(lineColor);
    QLineF qlineGrid(_xMinPixel, _yMinPixel, _xMinPixel, _yMaxPixel);
    painter.drawLine(qlineGrid);
  }

  // font
  
  QFont font(painter.font());
  font.setPointSizeF(_axisLabelFontSize);
  font.setBold(true);
  painter.setFont(font);
 
  // axis units label

  QRect unitsRect(painter.fontMetrics().tightBoundingRect(units.c_str()));
  qreal unitsX =
    (qreal) (_xMinPixel - unitsRect.width() - _axisTextMargin);
  if (_yAxisLabelsInside) {
    unitsX = (qreal) (_xMinPixel + _axisTextMargin);
  }
  qreal unitsY = (qreal) (_yMaxPixel + (unitsRect.height() / 2));
  QRectF bRect(unitsX, unitsY, 
               unitsRect.width() + 2, unitsRect.height() + 5);
  if (doLabels) {
    painter.setPen(textColor);
    painter.drawText(bRect, Qt::AlignCenter, units.c_str());
  }

  // tick marks
  
  _leftTicks = linearTicks(_yMinWorld, _yMaxWorld,
                           _yNTicksIdeal, _ySpecifyTicks,
                           _yTickMin, _yTickDelta);

  if (_leftTicks.size() < 2) {
    return;
  }
	
  double delta = _leftTicks[1] - _leftTicks[0];
  for (size_t i = 0; i < _leftTicks.size(); i++) {
	    
    double val = _leftTicks[i];
    double ypix = getYPixel(val);
    if (doTicks) {
      QLineF qline(_xMinPixel, ypix,
                   _xMinPixel + _yAxisTickLen, ypix);
      painter.setPen(lineColor);
      painter.drawLine(qline);
    }
	    
    // grid
    
    if (doGrid) {
      if (ypix != _yMinPixel && ypix != _yMaxPixel) {
        painter.setPen(_gridColor.c_str());
        QLineF qlineGrid(_xMinPixel, ypix,
                         _xMaxPixel, ypix);
        painter.drawLine(qlineGrid);
      }
    }

    // labels

    font.setPointSizeF(_tickValuesFontSize);
    painter.setFont(font);

    string label(getAxisLabel(delta, val));
    QRect labelRect(painter.fontMetrics().tightBoundingRect(label.c_str()));
    qreal labelX = (qreal) (_xMinPixel - labelRect.width() - _axisTextMargin);
    if (_yAxisLabelsInside) {
      labelX = (qreal) (_xMinPixel + _axisTextMargin);
    }
    qreal labelY = (qreal) (ypix - (labelRect.height() / 2));
    QRectF bRect2(labelX, labelY,
                  labelRect.width() + 2, labelRect.height() + 2);
    if ((fabs(labelY - unitsY) > labelRect.height() + _axisTextMargin) &&
        (fabs(labelY - _yMinPixel) > labelRect.height() + _axisTextMargin)) {
      if (doLabels) {
        painter.setPen(textColor);
        painter.drawText(bRect2, Qt::AlignCenter, label.c_str());
      }
    }

  } // i
	
  painter.restore();

}

//////////////
// right axis
  
void WorldPlot::drawAxisRight(QPainter &painter,
                              const string &units,
                              bool doLine,
                              bool doTicks,
                              bool doLabels,
                              bool doGrid) 

{
	
  painter.save();
  
  QColor textColor(_axisTextColor.c_str());
  QBrush textBrush(textColor);
  QColor lineColor(_axisLineColor.c_str());
  
  // axis line

  if (doLine) {
    painter.setPen(lineColor);
    QLineF qlineGrid(_xMaxPixel, _yMinPixel, _xMaxPixel, _yMaxPixel);
    painter.drawLine(qlineGrid);
  }

  // font

  QFont font(painter.font());
  font.setPointSizeF(_axisLabelFontSize);
  font.setBold(true);
  painter.setFont(font);

  // axis units label
	
  QRect unitsRect(painter.fontMetrics().tightBoundingRect(units.c_str()));
  qreal unitsX = (qreal) (_xMaxPixel + _axisTextMargin);
  qreal unitsY = (qreal) (_yMaxPixel + (unitsRect.height() / 2));
  QRectF bRect(unitsX, unitsY,
               unitsRect.width() + 2, unitsRect.height() + 5);
  if (doLabels) {
    painter.setPen(textColor);
    painter.drawText(bRect, Qt::AlignCenter, units.c_str());
  }

  // tick marks

  _rightTicks = linearTicks(_yMinWorld, _yMaxWorld,
                            _yNTicksIdeal, _ySpecifyTicks,
                            _yTickMin, _yTickDelta);
  if (_rightTicks.size() < 2) {
    return;
  }
	
  double delta = _rightTicks[1] - _rightTicks[0];
  for (size_t i = 0; i < _rightTicks.size(); i++) {
	    
    double val = _rightTicks[i];
    double ypix = getYPixel(val);
    if (doTicks) {
      QLineF qline(_xMaxPixel, ypix,
                   _xMaxPixel - _yAxisTickLen, ypix);
      painter.setPen(lineColor);
      painter.drawLine(qline);
    }
	    
    // grid
    
    if (doGrid) {
      if (ypix != _yMinPixel && ypix != _yMaxPixel) {
        painter.setPen(_gridColor.c_str());
        QLineF qlineGrid(_xMinPixel, ypix,
                         _xMaxPixel, ypix);
        painter.drawLine(qlineGrid);
      }
    }

    // labels

    font.setPointSizeF(_tickValuesFontSize);
    painter.setFont(font);

    string label(getAxisLabel(delta, val));
    QRect labelRect(painter.fontMetrics().tightBoundingRect(label.c_str()));
    qreal labelX = (qreal) (_xMaxPixel +_axisTextMargin);
    qreal labelY = (qreal) (ypix - (labelRect.height() / 2));
    QRectF bRect2(labelX, labelY,
                  labelRect.width() + 2, labelRect.height() + 5);

    if ((fabs(labelY - unitsY) > labelRect.height() + _axisTextMargin) &&
        (fabs(labelY - _yMinPixel) > labelRect.height() + _axisTextMargin)) {
      if (doLabels) {
        painter.setPen(textColor);
        painter.drawText(bRect2, Qt::AlignCenter, label.c_str());
      }
    }
      
  }
	
  painter.restore();

} // drawAxisRight

///////////////  
// bottom axis
    
void WorldPlot::drawAxisBottom(QPainter &painter,
                               const string &units,
                               bool doLine,
                               bool doTicks,
                               bool doLabels,
                               bool doGrid) 

{

  painter.save();
  
  QColor textColor(_axisTextColor.c_str());
  QBrush textBrush(textColor);
  QColor lineColor(_axisLineColor.c_str());
  
  // axis line
  
  if (doLine) {
    painter.setPen(lineColor);
    QLineF qlineGrid(_xMinPixel, _yMinPixel, _xMaxPixel, _yMinPixel);
    painter.drawLine(qlineGrid);
  }
    
  // font

  QFont font(painter.font());
  font.setPointSizeF(_axisLabelFontSize);
  font.setBold(true);
  painter.setFont(font);

  // axis units label
	
  QRect htRect(painter.fontMetrics().tightBoundingRect("XXXyyygg"));
  QRect unitsRect(painter.fontMetrics().tightBoundingRect(units.c_str()));
  qreal unitsX = (qreal) (_xMaxPixel - unitsRect.width());
  qreal unitsY = (qreal) (_yMinPixel + htRect.height() - 2);
  if (_xAxisLabelsInside) {
    unitsY = (qreal) (_yMinPixel - htRect.height() - 2);
  }
  QRectF bRect(unitsX, unitsY,
               unitsRect.width() + 2, htRect.height() + 5);
  if (doLabels) {
    painter.setPen(textColor);
    painter.drawText(bRect, Qt::AlignCenter, units.c_str());
  }

  // tick marks

  _bottomTicks = linearTicks(_xMinWorld, _xMaxWorld,
                             _xNTicksIdeal, _xSpecifyTicks,
                             _xTickMin, _xTickDelta);
  if (_bottomTicks.size() < 2) {
    return;
  }
	
  double delta = _bottomTicks[1] - _bottomTicks[0];
  for (size_t i = 0; i < _bottomTicks.size(); i++) {

    // ticks

    double val = _bottomTicks[i];
    double xpix = getXPixel(val);
    if (doTicks) {
      QLineF qline(xpix, _yMinPixel,
                   xpix, _yMinPixel - _xAxisTickLen);
      painter.setPen(lineColor);
      painter.drawLine(qline);
    }
	    
    // grid
    
    if (doGrid) {
      if (xpix != _xMinPixel && xpix != _xMaxPixel) {
        painter.setPen(_gridColor.c_str());
        QLineF qlineGrid(xpix, _yMinPixel,
                         xpix, _yMaxPixel);
        painter.drawLine(qlineGrid);
      }
    }
    
    // labels

    font.setPointSizeF(_tickValuesFontSize);
    painter.setFont(font);

    string label(getAxisLabel(delta, val));
    QRect labelRect(painter.fontMetrics().tightBoundingRect(label.c_str()));
    if (((xpix + labelRect.width() / 2 + _axisTextMargin) < unitsX) &&
        ((xpix - labelRect.width() / 2 - _axisTextMargin) > _xMinPixel)) {
      qreal labelX = (qreal) (xpix - labelRect.width() / 2.0);
      qreal labelY = unitsY;
      QRectF bRect2(labelX, labelY,
                    labelRect.width() + 2, labelRect.height() + 5);
      if (doLabels) {
        painter.setPen(textColor);
        painter.drawText(bRect2, Qt::AlignCenter, label.c_str());
      }
    }
      
  }
	
  painter.restore();

} // drawAxisBottom

///////////  
// top axis

void WorldPlot::drawAxisTop(QPainter &painter,
                            const string &units,
                            bool doLine,
                            bool doTicks,
                            bool doLabels,
                            bool doGrid)
{
  drawAxisTop(painter, units, doLine, doTicks, doLabels, doGrid, true);
}

void WorldPlot::drawAxisTop(QPainter &painter,
                            const string &units,
                            bool doLine,
                            bool doTicks,
                            bool doLabels,
                            bool doGrid,
                            bool doTickLabels)

{
	
  painter.save();
  
  QColor textColor(_axisTextColor.c_str());
  QBrush textBrush(textColor);
  QColor lineColor(_axisLineColor.c_str());
  
  // axis line
	
  if (doLine) {
    painter.setPen(lineColor);
    QLineF qlineGrid(_xMinPixel, _yMaxPixel, _xMaxPixel, _yMaxPixel);
    painter.drawLine(qlineGrid);
  }
	
  // font

  QFont font(painter.font());
  font.setPointSizeF(_axisLabelFontSize);
  font.setBold(true);
  painter.setFont(font);

  // axis units label
	
  QRect unitsRect(painter.fontMetrics().tightBoundingRect(units.c_str()));
  qreal unitsX = (qreal) (_xMaxPixel - unitsRect.width() / 2);
  qreal unitsY = (qreal) (_yMaxPixel - (unitsRect.height() + _axisTextMargin) - 2);
  QRectF bRect(unitsX, unitsY,
               unitsRect.width() + 2, unitsRect.height() + 5);
  if (doLabels) {
    painter.setPen(textColor);
    painter.drawText(bRect, Qt::AlignCenter, units.c_str());
  }

  // tick marks

  _topTicks = linearTicks(_xMinWorld, _xMaxWorld,
                          _xNTicksIdeal, _xSpecifyTicks,
                          _xTickMin, _xTickDelta);
  if (_topTicks.size() < 2) {
    return;
  }
  
  double delta = _topTicks[1] - _topTicks[0];
  for (size_t i = 0; i < _topTicks.size(); i++) {
	    
    double val = _topTicks[i];
    double xpix = getXPixel(val);
    if (doTicks) {
      QLineF qline(xpix, _yMaxPixel,
                   xpix, _yMaxPixel + _xAxisTickLen);
      painter.setPen(lineColor);
      painter.drawLine(qline);
    }
    
    // grid
    
    if (doGrid) {
      if (xpix != _xMinPixel && xpix != _xMaxPixel) {
        painter.setPen(_gridColor.c_str());
        QLineF qlineGrid(xpix, _yMinPixel,
                         xpix, _yMaxPixel);
        painter.drawLine(qlineGrid);
      }
    }

    // labels

    font.setPointSizeF(_tickValuesFontSize);
    painter.setFont(font);

    string label(getAxisLabel(delta, val));
    QRect labelRect(painter.fontMetrics().boundingRect(label.c_str()));
    if (((xpix + labelRect.width() / 2 + _axisTextMargin) < unitsX) &&
        ((xpix - labelRect.width() / 2 - _axisTextMargin) > _xMinPixel)) {
      qreal labelX = (qreal) (xpix - labelRect.width() / 2.0);
      qreal labelY = unitsY - 2;
      QRectF bRect2(labelX, labelY,
                    labelRect.width() + 2, labelRect.height() + 5);
      if (doLabels && doTickLabels) {
        painter.setPen(textColor);
        painter.drawText(bRect2, Qt::AlignCenter, label.c_str());
      }
    }
      
  }
	
  painter.restore();

} // drawAxisTop

/////////////////////////
// draw axes bounding box
    
void WorldPlot::drawAxesBox(QPainter &painter)
  
{
  
  drawLine(painter, _xMinWorld, _yMinWorld, _xMinWorld, _yMaxWorld);
  drawLine(painter, _xMaxWorld, _yMinWorld, _xMaxWorld, _yMaxWorld);
  drawLine(painter, _xMinWorld, _yMinWorld, _xMaxWorld, _yMinWorld);
  drawLine(painter, _xMinWorld, _yMaxWorld, _xMaxWorld, _yMaxWorld);

}

//////////////////////////////////////////////////////  
// compute linear ticks for normal axis
  
vector<double> WorldPlot::linearTicks(double minVal,
                                      double maxVal,
                                      int nTicksIdeal,
                                      bool specifyTicks,
                                      double specifiedTickMin,
                                      double specifiedTickDelta) 
  
{

  // are ticks specified?

  if (specifyTicks) {
    vector<double> ticks;
    double tickVal = specifiedTickMin;
    while (tickVal <= maxVal) {
      if (tickVal >= minVal && tickVal <= maxVal) {
        ticks.push_back(tickVal);
      }
      tickVal += specifiedTickDelta;
    }
    return ticks;
  }

  bool reversed = false;
  if (minVal > maxVal) {
    reversed = true;
    double tmp = minVal;
    minVal = maxVal;
    maxVal = tmp;
  }

  double  approxInterval =
    (maxVal - minVal) / (double) (nTicksIdeal + 1);
  double logInterval = log10(fabs(approxInterval));
  double intPart;
  double fractPart = modf(logInterval, &intPart);

  if (fractPart < 0) {
    fractPart += 1.0;
    intPart -= 1.0;
  }
	
  double rem = pow(10.0, fractPart);
  double base;
  if (rem > 7.5) {
    base = 10.0;
  } else if (rem > 3.5) {
    base = 5.0;
  } else if (rem > 1.5) {
    base = 2.0;
  } else {
    base = 1.0;
  }
	
  double deltaTick = (base * pow (10.0, intPart));
  double tickMin = floor(minVal / deltaTick) * deltaTick;
  if (tickMin < minVal) {
    tickMin += deltaTick;
  }
  int nTicks = (int) ((maxVal - tickMin) / deltaTick) + 1;
  if (nTicks < 2) {
    nTicks = 2;
  }
	
  vector<double> ticks;
  if (reversed) {
    for (int i = 0; i < nTicks; i++) {
      ticks.push_back(tickMin + (nTicks - i - 1) * deltaTick);
    }
  } else {
    for (int i = 0; i < nTicks; i++) {
      ticks.push_back(tickMin + i * deltaTick);
    }
  }

  return ticks;
	
}

////////////////////////////////
// range axes

void WorldPlot::drawRangeAxes(QPainter &painter,
                              const string &units,
                              bool drawGrid,
                              const QColor &lineColor,
                              const QColor &gridColor,
                              const QColor &textColor,
                              const QFont &labelFont,
                              const QFont &valuesFont,
                              bool unitsInFeet)
                              
{

  double unitsMult = 1.0;
  if (unitsInFeet) {
    unitsMult = 1.0 / 0.3048;
  }

  // save the painter state

  painter.save();

  // axis lines

  painter.setPen(lineColor);
  drawLine(painter, _xMinWorld, _yMinWorld, _xMinWorld, _yMaxWorld);
  drawLine(painter, _xMaxWorld, _yMinWorld, _xMaxWorld, _yMaxWorld);

  // units label

  painter.setPen(textColor);
  painter.setFont(labelFont);
  QRect unitsRect(painter.fontMetrics().tightBoundingRect(units.c_str()));
  qreal unitsXLeft =
    (qreal) (_xMinPixel - unitsRect.width() - _axisTextMargin);
  qreal unitsY = (qreal) (_yMaxPixel + (unitsRect.height() / 2));
  QRectF bRectLeft(unitsXLeft, unitsY, 
                   unitsRect.width() + 2, unitsRect.height() + 5);
  painter.drawText(bRectLeft, Qt::AlignCenter, units.c_str());

  qreal unitsXRight = (qreal) (_xMaxPixel + _axisTextMargin);
  QRectF bRectRight(unitsXRight, unitsY,
                    unitsRect.width() + 2, unitsRect.height() + 5);
  painter.drawText(bRectRight, Qt::AlignCenter, units.c_str());

  // tick marks

  vector<double> ticks = linearTicks(_yMinWorld * unitsMult,
                                     _yMaxWorld * unitsMult,
                                     _yNTicksIdeal, _ySpecifyTicks,
                                     _yTickMin, _yTickDelta);
  if (ticks.size() < 1) {
    painter.restore();
    return;
  }

  double delta = ticks[0];
  if (ticks.size() > 1) {
    delta = ticks[1] - ticks[0];
  }

  for (size_t i = 0; i < ticks.size(); i++) {

    painter.setPen(lineColor);

    // ticks left

    double val = ticks[i];
    double pix = getYPixel(val / unitsMult);
    QLineF qlineLeft(_xMinPixel, pix,
                     _xMinPixel + _yAxisTickLen, pix);
    painter.drawLine(qlineLeft);
    
    // ticks right
    
    QLineF qlineRight(_xMaxPixel, pix,
                      _xMaxPixel - _yAxisTickLen, pix);
    painter.drawLine(qlineRight);

    // grid?
    
    if (drawGrid) {
      if (pix != _yMinPixel && pix != _yMaxPixel) {
        painter.setPen(gridColor);
        QLineF qlineGrid(_xMinPixel, pix,
                         _xMaxPixel, pix);
        painter.drawLine(qlineGrid);
      }
    }
    
    // value labels

    painter.setPen(textColor);
    painter.setFont(valuesFont);
    
    string label(getAxisLabel(delta, val));
    QRect labelRect(painter.fontMetrics().tightBoundingRect(label.c_str()));
    qreal labelXLeft = (qreal) (_xMinPixel - labelRect.width() - _axisTextMargin);
    qreal labelXRight = (qreal) (_xMaxPixel + _axisTextMargin);
    qreal labelY = (qreal) (pix - (labelRect.height() / 2));
    QRectF bRect2Left(labelXLeft, labelY,
                      labelRect.width() + 2, labelRect.height() + 5);
    QRectF bRect2Right(labelXRight, labelY,
                       labelRect.width() + 2, labelRect.height() + 5);
    if ((fabs(labelY - unitsY) > labelRect.height() + _axisTextMargin) &&
        (fabs(labelY - _yMinPixel) > labelRect.height() + _axisTextMargin)) {
      painter.drawText(bRect2Left, Qt::AlignCenter, label.c_str());
      painter.drawText(bRect2Right, Qt::AlignCenter, label.c_str());
    }

  }
	
  // restore the painter state

  painter.restore();

}

	
////////////////////////////////
// time axes
    
void WorldPlot::drawTimeAxes(QPainter &painter,
                             const DateTime &startTime,
                             const DateTime &endTime,
                             bool drawGrid,
                             const QColor &lineColor,
                             const QColor &gridColor,
                             const QColor &textColor,
                             const QFont &labelFont,
                             const QFont &valuesFont,
                             bool drawDistTicks)

{
	
  // save the painter state
  
  painter.save();
  
  // axis lines
  
  painter.setPen(lineColor);

  drawLine(painter, _xMinWorld, _yMinWorld, _xMaxWorld, _yMinWorld);
  drawLine(painter, _xMinWorld, _yMaxWorld, _xMaxWorld, _yMaxWorld);

  // get size of typical time string
  
  string templStr("00:00:00");
  QRect templRect(painter.fontMetrics().tightBoundingRect(templStr.c_str()));
  double minIntervalSecs = (templRect.width() / _xPixelsPerWorld) * 3.0;
  int intervalSecs = 86400;

  int canonicalSecs[] = { 1, 2, 3, 5, 10, 15, 20, 30,
    1 * 60, 2 * 60, 3 * 60, 5 * 60,
    10 * 60, 15 * 60, 20 * 60, 30 * 60,
    1 * 3600, 2 * 3600, 3 * 3600, 4 * 3600,
    6 * 3600, 8 * 3600, 12 * 3600, 24 * 3600 };

  int nCanonical = sizeof(canonicalSecs) / sizeof(int);

  for (int ii = nCanonical - 1; ii > 0; ii--) {
    if (minIntervalSecs >= canonicalSecs[ii - 1]) {
      intervalSecs = canonicalSecs[ii];
      break;
    }
  }

  time_t startUsecs =
    ((time_t) (startTime.utime() / intervalSecs) + 1) * intervalSecs;
  time_t endUsecs =
    ((time_t) (endTime.utime() / intervalSecs)) * intervalSecs;
  int nTicks = (endUsecs - startUsecs) / intervalSecs + 1;
  
  vector<DateTime> ticks;
  for (int ii = 0; ii < nTicks; ii++) {
    DateTime tickTime(startUsecs + ii * intervalSecs);
    ticks.push_back(tickTime);
  }

  // cmopute height of labels

  painter.setFont(valuesFont);
  QRect testRect(painter.fontMetrics().tightBoundingRect("test"));
  int labelHt = testRect.height();

  // axis units label
  
  painter.setPen(textColor);
  painter.setFont(labelFont);
  
  string units("UTC");
  QRect unitsRect(painter.fontMetrics().tightBoundingRect(units.c_str()));
  qreal unitsX = (qreal) (_xMaxPixel - unitsRect.width() / 2);
  qreal unitsY =
    (qreal) (_yMinPixel + (unitsRect.height() + _axisTextMargin));
  if (drawDistTicks) {
    unitsY += (int) (labelHt * 3.0 / 2.0 + 0.5);
  }
  QRectF bRect(unitsX, unitsY,
               unitsRect.width() + 2, unitsRect.height() + 5);
  painter.drawText(bRect, Qt::AlignCenter, units.c_str());

  // tick marks

  for (size_t i = 0; i < ticks.size(); i++) {
    
    painter.setPen(lineColor);

    const DateTime &tickTime = ticks[i];
    double val = tickTime - startTime;
    double pix = getXPixel(val);
    QLineF qlineBottom(pix, _yMinPixel, pix, _yMinPixel - _xAxisTickLen);
    painter.drawLine(qlineBottom);
    QLineF qlineTop(pix, _yMaxPixel, pix, _yMaxPixel + _xAxisTickLen);
    painter.drawLine(qlineTop);

    // time labels - bottom axis
    
    painter.setPen(textColor);
    painter.setFont(valuesFont);

    char timeLabel[1024];
    snprintf(timeLabel, 1024, "%.2d:%.2d:%.2d",
             tickTime.getHour(), tickTime.getMin(), tickTime.getSec());
    QRect labelRect(painter.fontMetrics().tightBoundingRect(timeLabel));
    if (((pix + labelRect.width() / 2 + _axisTextMargin) < unitsX) &&
        ((pix - labelRect.width() / 2 - _axisTextMargin) > _xMinPixel)) {
      qreal labelX = (qreal) (pix - labelRect.width() / 2.0);
      qreal labelY = unitsY;
      QRectF bRect2(labelX, labelY,
                    labelRect.width() + 2, labelRect.height() + 5);
      painter.drawText(bRect2, Qt::AlignCenter, timeLabel);
    }

    // draw a vertical line for day divider
    
    if (tickTime.getHour() == 0 && 
        tickTime.getMin() == 0 && 
        tickTime.getSec() == 0) {
      painter.setPen(lineColor);
      QLineF qlineDivider(pix, _yMinPixel, pix, _yMaxPixel);
      painter.drawLine(qlineDivider);
    }

    if (drawGrid) {
      if (pix != _xMinPixel && pix != _xMaxPixel) {
        painter.setPen(gridColor);
        QLineF qlineDivider(pix, _yMinPixel, pix, _yMaxPixel);
        painter.drawLine(qlineDivider);
      }
    }

  }
	
  // date labels - top axis

  painter.setPen(textColor);
  painter.setFont(valuesFont);

  string startTimeLabel = startTime.asString(3);
  string endTimeLabel = endTime.asString(3);
  
  QRect startRect
    (painter.fontMetrics().tightBoundingRect(startTimeLabel.c_str()));
  qreal startX = _xMinPixel;
  qreal startY = _yMaxPixel - startRect.height() * 2;
  QRectF startRect2(startX, startY, startRect.width() + 2, 
                    startRect.height() + 5);
  painter.drawText(startRect2, Qt::AlignCenter, startTimeLabel.c_str());
  
  QRect 
    endRect(painter.fontMetrics().tightBoundingRect(endTimeLabel.c_str()));
  qreal endX = _xMaxPixel - endRect.width();
  qreal endY = startY;
  QRectF endRect2(endX, endY, endRect.width() + 2, endRect.height() + 5);
  painter.drawText(endRect2, Qt::AlignCenter, endTimeLabel.c_str());

  // restore painter to original state

  painter.restore();
      
} // drawTimeAxes

////////////////////////////////
// distance ticks on time axis

void WorldPlot::drawDistanceTicks(QPainter &painter,
                                  const DateTime &startTime,
                                  const vector<double> &tickDists,
                                  const vector<DateTime> &tickTimes,
                                  const QColor &lineColor,
                                  const QColor &textColor,
                                  const QFont &valuesFont)
  
{
	
  // save the painter state
  
  painter.save();
  
  // loop through ticks, ignoring the first one

  double prevPix = -9999;

  for (size_t i = 0; i < tickDists.size(); i++) {
    
    const DateTime &tickTime = tickTimes[i];
    double distVal = tickDists[i];
    
    if (!std::isfinite(distVal)) {
      continue;
    }

    double timeVal = tickTime - startTime;
    double pix = getXPixel(timeVal);
    double deltaPix = pix - prevPix;
    prevPix = pix;

    // label

    painter.setPen(textColor);
    painter.setFont(valuesFont);
    
    char distLabel[1024];
    snprintf(distLabel, 1024, "%gkm", distVal);
    QRect labelRect(painter.fontMetrics().tightBoundingRect(distLabel));
    
    if (fabs(deltaPix) < labelRect.width() + 2) {
      continue;
    }

    // qreal maxX = (qreal) (_xMaxPixel - labelRect.width() / 2);

    // if (((pix + labelRect.width() / 2 + 2) < maxX) &&
    //     ((pix - labelRect.width() / 2 - 2) > _xMinPixel)) {

    qreal labelX = (qreal) (pix - labelRect.width() / 2.0);
    qreal labelY =
      (qreal) (_yMinPixel + labelRect.height());

    QRectF bRect2(labelX, labelY,
                  labelRect.width() + 2, labelRect.height() + 5);
    painter.drawText(bRect2, Qt::AlignCenter, distLabel);

    // ticks above bottom axis
      
    painter.setPen(lineColor);
      
    QLineF qline(pix, _yMinPixel, pix, _yMinPixel - _xAxisTickLen);
    painter.drawLine(qline);
      
    // }

  } //  i
	
  // restore painter to original state

  painter.restore();
      
} // drawTimeAxes

///////////////////////////////////////////////////////////////
// draw source image into graphics, scaling and translating to
// map the world coordinates
    
void WorldPlot::drawImage(QPainter &painter, QImage &image,
                          double xMinWorldImage, double xMaxWorldImage,
                          double yMinWorldImage, double yMaxWorldImage) 
{
	
  qreal xMinPixelDest = getXPixel(xMinWorldImage);
  qreal xMaxPixelDest = getXPixel(xMaxWorldImage);
    
  qreal yMinPixelDest = getYPixel(yMinWorldImage);
  qreal yMaxPixelDest = getYPixel(yMaxWorldImage);

  double destWidth = xMaxPixelDest - xMinPixelDest;
  double destHeight = yMinPixelDest - yMaxPixelDest;

  QRectF destRect(xMinPixelDest, yMaxPixelDest, destWidth, destHeight);

  setClippingOn(painter);
  painter.drawImage(destRect, image);
  setClippingOff(painter);

}

///////////////////////////////////////
// set clipping on to between margins

void WorldPlot::setClippingOn(QPainter &painter) {
  painter.setClipRect(_xMinPixel, _yMaxPixel, _plotWidth,  _plotHeight);
  painter.setClipping(true);
}

///////////////////  
// set clipping off

void WorldPlot::setClippingOff(QPainter &painter) {
  painter.setClipping(false);
}

///////////////////////
// represent as string
  
string WorldPlot::asString() {
    
  stringstream sstr;

  sstr << "_widthPixels: " << _widthPixels << "\n"
       << "_heightPixels: " << _heightPixels << "\n"
       << "_leftMargin: " << _leftMargin << "\n"
       << "_rightMargin: " << _rightMargin << "\n"
       << "_topMargin: " << _topMargin << "\n"
       << "_bottomMargin: " << _bottomMargin << "\n"
       << "_xMinWorld: " << _xMinWorld << "\n"
       << "_xMaxWorld: " << _xMaxWorld << "\n"
       << "_yMinWorld: " << _yMinWorld << "\n"
       << "_yMaxWorld: " << _yMaxWorld << "\n"
       << "_plotWidth: " << _plotWidth << "\n"
       << "_plotHeight: " << _plotHeight << "\n"
       << "_xMinPixel: " << _xMinPixel << "\n"
       << "_xMaxPixel: " << _xMaxPixel << "\n"
       << "_yMinPixel: " << _yMinPixel << "\n"
       << "_yMaxPixel: " << _yMaxPixel << "\n"
       << "_xPixelsPerWorld: " << _xPixelsPerWorld << "\n"
       << "_yPixelsPerWorld: " << _yPixelsPerWorld << "\n"
       << "_xMinWindow: " << _xMinWindow << "\n"
       << "_xMaxWindow: " << _xMaxWindow << "\n"
       << "_yMinWindow: " << _yMinWindow << "\n"
       << "_yMaxWindow: " << _yMaxWindow << "\n"
       << "";

  return sstr.str();
	
}

////////////////////////////////////////////////////
// get axis label given value and delta
    
string WorldPlot::getAxisLabel(double delta, double val)

{

  char text[1024];
  delta = fabs(delta);
  
  if (delta >= 1.0) {
    snprintf(text, 1024, "%.0f", val);
  } else if (delta >= 0.1) {
    snprintf(text, 1024, "%.1f", val);
  } else if (delta >= 0.01) {
    snprintf(text, 1024, "%.2f", val);
  } else if (delta >= 0.001) {
    snprintf(text, 1024, "%.3f", val);
  } else if (delta >= 0.0001) {
    snprintf(text, 1024, "%.4f", val);
  } else {
    snprintf(text, 1024, "%.5f", val);
  }

  return text;
    
}

//////////////////////////////////////////////////////////
// convert lat/lon to display coordinates

void WorldPlot::_latlon2display(double lat, double lon,
                                double &xx, double &yy,
                                double zz /* = -9999.0 */) const
{
  if (_proj.getProjType() == Mdvx::PROJ_LATLON) {
    lon = MdvxProj::conditionLon2Ref(lon, (_xMinWorld + _xMaxWorld) / 2.0);
  }
  _proj.latlon2xy(lat, lon, xx, yy, zz);
}

//////////////////////////////////////////////////////////
// update X and Y pixel scales to minimize distortion

void WorldPlot::_computePixPerKm()
{

  if (_proj.getProjType() == Mdvx::PROJ_LATLON) {
    double meanLat = (_yMaxWorld + _yMinWorld) / 2.0;
    double aspectCorr = cos(meanLat * DEG_TO_RAD);
    _xPixelsPerKm = (_xPixelsPerWorld / KM_PER_DEG_AT_EQ) / aspectCorr;
    _yPixelsPerKm = _yPixelsPerWorld / KM_PER_DEG_AT_EQ;
  } else {
    _xPixelsPerKm = _xPixelsPerWorld;
    _yPixelsPerKm = _yPixelsPerWorld;
  }

}

///////////////////////////////////////
// compute transform from basic values
                              
void WorldPlot::_computeTransform() 
{
    
  _plotWidth = _widthPixels - _leftMargin - _rightMargin - _colorScaleWidth;
  _plotHeight = _heightPixels - _topMargin - _bottomMargin;
    
  _xMinPixel = _leftMargin + _xPixOffset;
  _xMaxPixel = _xMinPixel + _plotWidth - 1;
  _yMaxPixel = _topMargin + _yPixOffset;
  _yMinPixel = _yMaxPixel + _plotHeight - 1;
    
  _xPixelsPerWorld =
    (_xMaxPixel - _xMinPixel) / (_xMaxWorld - _xMinWorld);
  _yPixelsPerWorld =
    (_yMaxPixel - _yMinPixel) / (_yMaxWorld - _yMinWorld);
  
  _transform.reset();
  _transform.translate(_xMinPixel, _yMinPixel);
  _transform.scale(_xPixelsPerWorld, _yPixelsPerWorld);
  _transform.translate(-_xMinWorld, -_yMinWorld);
    
  _xMinWindow = getXWorld(_xPixOffset);
  _yMinWindow = getYWorld(_yPixOffset);
  _xMaxWindow = getXWorld(_xPixOffset + _widthPixels);
  _yMaxWindow = getYWorld(_yPixOffset + _heightPixels);

  _computePixPerKm();

}

//////////////////////////////////////////////////////////
// update X and Y pixel scales to minimize distortion

void WorldPlot::updatePixelScales()
{

  // Map plots require a common X/Y scale to avoid distortion.  Axis-only
  // plots instead need their requested limits preserved exactly.

  if (!_preserveAspectRatio) {
    _computeTransform();
    return;
  }

  // compute pixel space transform

  _plotWidth = _widthPixels - _leftMargin - _rightMargin - _colorScaleWidth;
  _plotHeight = _heightPixels - _topMargin - _bottomMargin;
  
  _xMinPixel = _leftMargin + _xPixOffset;
  _xMaxPixel = _xMinPixel + _plotWidth - 1;
  _yMaxPixel = _topMargin + _yPixOffset;
  _yMinPixel = _yMaxPixel + _plotHeight - 1;

  // compute world coords per pixel in each dirn

  _xPixelsPerWorld =
    (_xMaxPixel - _xMinPixel) / (_xMaxWorld - _xMinWorld);
  _yPixelsPerWorld =
    (_yMaxPixel - _yMinPixel) / (_yMaxWorld - _yMinWorld);

  // correct y for aspect change in LATLON projection
  // to preserve the plotted aspect ratio
  
  double aspectCorr = 1.0;
  if (_proj.getProjType() == Mdvx::PROJ_LATLON) {
    double meanLat = (_yMaxWorld + _yMinWorld) / 2.0;
    aspectCorr = cos(meanLat * DEG_TO_RAD);
  }
  _yPixelsPerWorld /= aspectCorr;

  // adjust the world coords of the corners, based on the shape

  double plotAspect = fabs(_xPixelsPerWorld / _yPixelsPerWorld);

  if (plotAspect < aspectCorr) {
    // adjust y pixel scale
    _xPixelsPerWorld = (_yPixelsPerWorld * plotAspect) / aspectCorr;
    if (_yPixelsPerWorld > 0) {
      _yPixelsPerWorld = fabs(_xPixelsPerWorld);
    } else {
      _yPixelsPerWorld = fabs(_xPixelsPerWorld) * -1.0;
    }
    double yMean = (_yMaxWorld + _yMinWorld) / 2.0;
    double yHalf = ((_yMaxPixel - _yMinPixel) / 2.0) / _yPixelsPerWorld;
    _yMinWorld = yMean - yHalf; 
    _yMaxWorld = yMean + yHalf;
  } else {
    // adjust x pixel scale
    _yPixelsPerWorld = (_xPixelsPerWorld / plotAspect) * aspectCorr;
    if (_xPixelsPerWorld > 0) {
      _xPixelsPerWorld = fabs(_yPixelsPerWorld);
    } else {
      _xPixelsPerWorld = fabs(_yPixelsPerWorld) * -1.0;
    }
    double xMean = (_xMaxWorld + _xMinWorld) / 2.0;
    double xHalf = ((_xMaxPixel - _xMinPixel) / 2.0) / _xPixelsPerWorld;
    _xMinWorld = xMean - xHalf; 
    _xMaxWorld = xMean + xHalf;
  }

  // recompute
  
  _xPixelsPerWorld =
    (_xMaxPixel - _xMinPixel) / (_xMaxWorld - _xMinWorld);
  _yPixelsPerWorld =
    (_yMaxPixel - _yMinPixel) / (_yMaxWorld - _yMinWorld);
  
  _transform.reset();
  _transform.translate(_xMinPixel, _yMinPixel);
  _transform.scale(_xPixelsPerWorld, _yPixelsPerWorld);
  _transform.translate(-_xMinWorld, -_yMinWorld);
    
  _xMinWindow = getXWorld(_xPixOffset);
  _yMinWindow = getYWorld(_yPixOffset);
  _xMaxWindow = getXWorld(_xPixOffset + _widthPixels);
  _yMaxWindow = getYWorld(_yPixOffset + _heightPixels);

  _computePixPerKm();

}

/////////////////////////////////////////////////////////////////
// draw the color scale with caller-specific vertical placement

void WorldPlot::drawColorScale(const ColorMap &colorMap,
                               QPainter &painter,
                               int scaleFontSize,
                               int scaleYOffset)
  
{
  
  const std::vector<ColorMap::CmapEntry> &cmap = colorMap.getEntries();
  
  int pltHt = _heightPixels;

  // The right margin separates the plot axis from the independently reserved
  // color-scale strip.  Keep a small inset within that strip so swatches and
  // labels do not run into the edge of the drawing surface.

  const int scalePadding = 5;
  int width = std::max(1, _colorScaleWidth - 2 * scalePadding);
  int xStart = _xPixOffset + _widthPixels - _colorScaleWidth + scalePadding;

  // The scale is a live field annotation rather than part of the cached data
  // image. Clear its complete reserved strip on every draw so a changed map
  // cannot leave old swatches or differently sized labels behind.
  painter.fillRect(_xPixOffset + _widthPixels - _colorScaleWidth,
                   _yPixOffset, _colorScaleWidth, _heightPixels,
                   QColor(_params.background_color));

  // No scale for a field without a colour map, e.g. an image (RGBA)
  if (cmap.empty()) {
    return;
  }

  // Compute the patch heights for the color scale values
  
  size_t nBlocks = cmap.size() + 2; // leave space at top and bottom, and for units
  double patchHt = (double)(pltHt) / nBlocks;
  int iPatchHt = (int) patchHt;
  int yStart = iPatchHt * 2 + scaleYOffset;
  
  // compute y locations of the color patches
  
  vector<double> topY;
  for (size_t ii = 0; ii < cmap.size(); ii++) {
    double yy = pltHt - (int) ((ii + 1) * patchHt + (patchHt / 2));
    topY.push_back(yy);
  } // ii
  
  // fill the swatches with the color
  
  painter.save();
  painter.setPen(Qt::SolidLine);
  for (size_t ii = 0; ii < cmap.size(); ii++) {
    const ColorMap::CmapEntry &entry = cmap[ii];
    QColor color(entry.red, entry.green, entry.blue);
    painter.setBrush(color);
    QRectF r(xStart, topY[ii], width, patchHt+1);
    painter.fillRect(r, color);
  }
  const double scaleYBot = topY.front() + patchHt;
  const double scaleYTop = topY.back();
  painter.restore();
  
  // get precision based on data
  
  double minDelta = 1.0e99;
  for (size_t ii = 0; ii < cmap.size(); ii++) {
    const ColorMap::CmapEntry &entry = cmap[ii];
    double delta = fabs(entry.maxVal - entry.minVal);
    if (delta < minDelta) minDelta = delta;
  }
  int ndecimals = 0;
  char format = 'f';
  if (minDelta <= 0.025) {
    ndecimals = 3;
    format = 'g';
  } else if (minDelta <= 0.05) {
    ndecimals = 3;
  } else if (minDelta <= 0.25) {
    ndecimals = 2;
  } else if (minDelta <= 25) {
    ndecimals = 1;
  }

  // save painter state

  painter.save();

  // scale the font

  double fontSize = scaleFontSize;
  if (fontSize > patchHt / 3.0) {
    fontSize = patchHt / 3.0;
  }
  QFont defaultFont = painter.font();
  QFont scaledFont(defaultFont);
  scaledFont.setPointSizeF(fontSize);
  painter.setFont(scaledFont);
  
  // add labels
  
  painter.setPen(_params.foreground_color);
  painter.setBackground(QBrush(QColor(_params.background_color)));
  painter.setBackgroundMode(Qt::OpaqueMode);
  QRect tRect(painter.fontMetrics().tightBoundingRect("1.0"));
  int textHt = tRect.height();
  
  if (colorMap.labelsSetByValue()) {
  
    // label values specified in the color scale file
    
    const vector<ColorMap::CmapLabel> &labels = colorMap.getSpecifiedLabels();
    double scaleHeight = scaleYBot - scaleYTop;
    for (size_t ii = 0; ii < labels.size(); ii++) {
      const ColorMap::CmapLabel &label = labels[ii];
      // same frame as the swatches above, which ignore the plot margins
      double yy = scaleYBot - scaleHeight * label.position;
      painter.drawText(xStart, (int) yy - textHt / 2, 
                       width + 4, textHt + 4, 
                       Qt::AlignCenter | Qt::AlignHCenter, 
                       label.text.c_str());
    } // ii

  } else {

    // label the color transitions
    // we space the labels vertically by at least 2 * text height
    
    double yy = yStart + pltHt - (patchHt * 1.0);
    double prevIyy = -1;
    for (size_t ii = 0; ii < cmap.size(); ii++) {
      const ColorMap::CmapEntry &entry = cmap[ii];
      // The map range is authoritative at the endpoints. In particular, an
      // interactive range edit may update the valid limit independently of
      // the first or last interval retained from the source color scale.
      const double labelValue = (ii == 0) ? colorMap.rangeMin() :
        entry.minVal;
      QString label = QString("%1").arg(labelValue,0,format,ndecimals);
      int iyy = (int) (topY[ii] + patchHt * 0.5);
      bool doText = false;
      if (prevIyy < 0) {
        doText = true;
      } else if ((prevIyy - iyy) > textHt * 2) {
        doText = true;
      }
      doText = true;
      if (doText) {
        painter.drawText(xStart, iyy, width, iPatchHt, 
                         Qt::AlignCenter | Qt::AlignHCenter, 
                         label);
        prevIyy = iyy;
      }
      yy -= patchHt;
    }
    
    // last label at top
    
    QString label = QString("%1").arg(colorMap.rangeMax(),0,format,ndecimals);
    int iyy = (int) (topY[cmap.size()-1] - patchHt * 0.5);
    painter.drawText(xStart, iyy, width, iPatchHt, 
                     Qt::AlignVCenter | Qt::AlignHCenter, 
                     label);
  }

  // add Units label
  
  string units(colorMap.getUnits());
  if (units.size() > 0) {
    
    QFont ufont(painter.font());
    ufont.setPointSizeF(fontSize);
    painter.setFont(ufont);
    painter.setBackgroundMode(Qt::TransparentMode);
    
    QRect tRect(painter.fontMetrics().tightBoundingRect(units.c_str()));
    int iyy = (int) (topY[cmap.size()-1] - patchHt * 1.0);
    int ixx = xStart;
    QString qunits(units.c_str());
    painter.drawText(ixx, iyy, width, tRect.height() + 6, 
                     Qt::AlignTop | Qt::AlignHCenter, qunits);

  }

  // restore state

  painter.restore();

}

/////////////////////////////////////////////////////
// free the images

void WorldPlot::_freeImages()
{
  delete _gridImage;
  delete _mapsImage;
  delete _ringsImage;
  delete _productsImage;
  delete _windsImage;
  _gridImage = nullptr;
  _mapsImage = nullptr;
  _ringsImage = nullptr;
  _productsImage = nullptr;
  _windsImage = nullptr;
}

/////////////////////////////////////////////////////
// create images with size of the plot

void WorldPlot::_createImage(QImage* &image)
{
  if (image == nullptr) {
    image = new QImage(_widthPixels, _heightPixels, QImage::Format_ARGB32);
  } else {
    if (image->width() != _widthPixels ||
        image->height() != _heightPixels) {
      delete image;
      image = new QImage(_widthPixels, _heightPixels, QImage::Format_ARGB32);
    }
  }
}

/////////////////////////////////////////////////////////////
// clear the shared grid canvas before drawing the gridded layers

void WorldPlot::beginGridLayers()
{
  _createImage(_gridImage);
  _clearGridImage();
}

/////////////////////////////////////////////////////////////
// make sure the grid canvas exists at the current size, without
// erasing layers already drawn on it

void WorldPlot::_ensureGridImage()
{
  const bool usable = _gridImage != nullptr &&
    _gridImage->width() == _widthPixels &&
    _gridImage->height() == _heightPixels;
  if (!usable) {
    _createImage(_gridImage);
    _clearGridImage();
  }
}

/////////////////////////////////////////////////////////////
// fill the grid canvas with the missing-data and margin colours

void WorldPlot::_clearGridImage()
{
  QPainter painter(_gridImage);
  const char *missingColor =
    string(_params.missing_data_color) == "transparent" ?
      _params.background_color : _params.missing_data_color;
  fillCanvas(painter, missingColor);
  fillMargins(painter, _params.background_color);
}

////////////////////////////////////////////////////////
// get images after rendering
  
const QImage *WorldPlot::getGridImage()
{
  if (!_gridImage) {
    _createImage(_gridImage);
  }
  return _gridImage;
}

const QImage *WorldPlot::getMapsImage()
{
  if (!_mapsImage) {
    _createImage(_mapsImage);
  }
  return _mapsImage;
}

const QImage *WorldPlot::getRingsImage()
{
  if (!_ringsImage) {
    _createImage(_ringsImage);
  }
  return _ringsImage;
}

const QImage *WorldPlot::getProductsImage()
{
  if (!_productsImage) {
    _createImage(_productsImage);
    _productsImage->fill(Qt::transparent);
  }
  return _productsImage;
}

const QImage *WorldPlot::getWindsImage()
{
  if (!_windsImage) {
    _createImage(_windsImage);
    _windsImage->fill(Qt::transparent);
  }
  return _windsImage;
}

////////////////////////////////////////////////////////
// render model winds into their transparent layer

void WorldPlot::renderWinds(const vector<WindLayerDisplay> &layers)
{
  _createImage(_windsImage);
  _windsImage->fill(Qt::transparent);
  if (layers.empty()) {
    return;
  }

  QPainter painter(_windsImage);
  painter.setRenderHint(QPainter::Antialiasing, true);
  painter.setRenderHint(QPainter::TextAntialiasing, true);
  painter.setClipRect(QRect(qMin(_xMinPixel, _xMaxPixel),
                            qMin(_yMinPixel, _yMaxPixel),
                            qAbs(_xMaxPixel - _xMinPixel) + 1,
                            qAbs(_yMaxPixel - _yMinPixel) + 1));

  bool referenceDrawn = false;
  for (const WindLayerDisplay &wind : layers) {
    if (!wind.u || !wind.v) {
      continue;
    }
    const HorizPlane *uReader = wind.u.get();
    const HorizPlane *vReader = wind.v.get();
    const int nx = uReader->fhdr.nx;
    const int ny = uReader->fhdr.ny;
    GridIndexBounds bounds;
    if (!_computeVisibleGridBounds(*uReader, bounds)) {
      bounds = {0, nx - 1, 0, ny - 1};
    }
    if (bounds.maxX < bounds.minX || bounds.maxY < bounds.minY) {
      continue;
    }

    // Derive density from the visible subsection, rather than the downloaded
    // domain, so a large model grid remains responsive and visually stable
    // while the user zooms into a small area.
    const int visibleNx = bounds.maxX - bounds.minX + 1;
    const int visibleNy = bounds.maxY - bounds.minY + 1;
    const int xStride = max(1, static_cast<int>(floor(
      visibleNx / static_cast<double>(max(1, _params.wind_ideal_x_vectors)) +
      0.5)));
    const int yStride = max(1, static_cast<int>(floor(
      visibleNy / static_cast<double>(max(1, _params.wind_ideal_y_vectors)) +
      0.5)));
    const int firstX = ((bounds.minX + xStride - 1) / xStride) * xStride;
    const int firstY = ((bounds.minY + yStride - 1) / yStride) * yStride;

    QColor color(QString::fromStdString(wind.style.colorName));
    if (!color.isValid()) {
      color = Qt::white;
    }
    const double lineWidth = max(1, wind.style.lineWidth);
    const double scaleSeconds = _params.wind_scaler *
      _params.wind_time_scale_interval * 60.0;
    const fl32 uMissing = uReader->fhdr.missing_data_value;
    const fl32 uBad = uReader->fhdr.bad_data_value;
    const fl32 vMissing = vReader->fhdr.missing_data_value;
    const fl32 vBad = vReader->fhdr.bad_data_value;

    for (int iy = firstY; iy <= bounds.maxY; iy += yStride) {
      for (int ix = firstX; ix <= bounds.maxX; ix += xStride) {
        const size_t dataIndex = static_cast<size_t>(iy) * nx + ix;
        const fl32 rawU = uReader->fl32Data[dataIndex];
        const fl32 rawV = vReader->fl32Data[dataIndex];
        if (!isfinite(rawU) || !isfinite(rawV) || rawU == uMissing ||
            rawU == uBad || rawV == vMissing || rawV == vBad) {
          continue;
        }

        const double uMps = rawU * wind.style.dataUnitsScaleToMps;
        const double vMps = rawV * wind.style.dataUnitsScaleToMps;
        const double speedMps = hypot(uMps, vMps);
        if (!isfinite(speedMps)) {
          continue;
        }

        const double dataX = uReader->fhdr.grid_minx +
          ix * uReader->fhdr.grid_dx;
        const double dataY = uReader->fhdr.grid_miny +
          iy * uReader->fhdr.grid_dy;
        double lat = 0.0;
        double lon = 0.0;
        uReader->proj.xy2latlon(dataX, dataY, lat, lon);
        double displayX = 0.0;
        double displayY = 0.0;
        _latlon2display(lat, lon, displayX, displayY);
        const QPointF anchor = getPixelPointF(displayX, displayY);
        if (anchor.x() < qMin(_xMinPixel, _xMaxPixel) - 1 ||
            anchor.x() > qMax(_xMinPixel, _xMaxPixel) + 1 ||
            anchor.y() < qMin(_yMinPixel, _yMaxPixel) - 1 ||
            anchor.y() > qMax(_yMinPixel, _yMaxPixel) + 1) {
          continue;
        }

        // Project an earth-relative displacement through the display
        // projection. This keeps U eastward and V northward even on distorted
        // grids, instead of aligning symbols with the source-grid axes.
        double endLat = lat;
        double endLon = lon;
        PJGLatLonPlusDxDy(lat, lon,
                          uMps * scaleSeconds / 1000.0,
                          vMps * scaleSeconds / 1000.0,
                          &endLat, &endLon);
        double endX = 0.0;
        double endY = 0.0;
        _latlon2display(endLat, endLon, endX, endY);
        const QPointF vectorEnd = getPixelPointF(endX, endY);
        const QPointF screenVelocity = vectorEnd - anchor;

        if (wind.style.markerType == ARROWS || wind.style.markerType == VECTOR ||
            wind.style.markerType == TUFT || wind.style.markerType == TICKVECTOR) {
          if (speedMps < 0.1 ||
              fabs(screenVelocity.x()) >= _plotWidth / 4.0 ||
              fabs(screenVelocity.y()) >= _plotHeight / 4.0) {
            continue;
          }
          const QPointF tail = wind.style.markerType == ARROWS ?
            anchor - 0.5 * screenVelocity : anchor;
          const QPointF head = wind.style.markerType == ARROWS ?
            anchor + 0.5 * screenVelocity : vectorEnd;
          if (wind.style.markerType == TUFT) {
            painter.save();
            painter.setPen(QPen(color, lineWidth));
            painter.drawEllipse(anchor, 1.5, 1.5);
            painter.drawLine(anchor, vectorEnd);
            painter.restore();
          } else {
            WindGlyphRenderer::drawArrow(painter, tail, head, color,
                                         lineWidth,
                                         _params.wind_head_size +
                                           3.0 * (lineWidth - 1.0),
                                         _params.wind_head_angle);
            if (wind.style.markerType == TICKVECTOR) {
              const int tickCount = max(1, _params.wind_scaler - 1);
              const double length = hypot(screenVelocity.x(),
                                          screenVelocity.y());
              if (length > 0.5) {
                const QPointF unit = screenVelocity / length;
                const QPointF side(-unit.y(), unit.x());
                painter.save();
                painter.setPen(QPen(color, lineWidth));
                for (int itick = 1; itick <= tickCount; ++itick) {
                  const QPointF at = anchor + screenVelocity *
                    (itick / static_cast<double>(tickCount + 1));
                  painter.drawLine(at - 2.0 * side, at + 2.0 * side);
                }
                painter.restore();
              }
            }
          }
          continue;
        }

        // Barbs have a fixed pixel length. Use a short projected displacement
        // only to establish the local true-earth direction on the canvas.
        QPointF toward = screenVelocity;
        if (speedMps > 0.0) {
          double dirLat = lat;
          double dirLon = lon;
          PJGLatLonPlusDxDy(lat, lon, uMps / speedMps * 10.0,
                            vMps / speedMps * 10.0, &dirLat, &dirLon);
          double dirX = 0.0;
          double dirY = 0.0;
          _latlon2display(dirLat, dirLon, dirX, dirY);
          toward = getPixelPointF(dirX, dirY) - anchor;
        }
        if (hypot(toward.x(), toward.y()) < 1.0e-6) {
          toward = QPointF(0.0, -1.0);
        }
        const double directionDeg = fmod(
          atan2(-uMps, -vMps) * 180.0 / M_PI + 360.0, 360.0);
        bool southern = false;
        WindGlyphRenderer::LabelStyle labelStyle =
          WindGlyphRenderer::LabelStyle::None;
        if (wind.style.markerType == BARB_SH ||
            wind.style.markerType == LABELEDBARB_SH) {
          southern = true;
        } else if (wind.style.markerType == METBARB) {
          southern = lat < 0.0;
        }
        if (wind.style.markerType == LABELEDBARB ||
            wind.style.markerType == LABELEDBARB_SH) {
          labelStyle = WindGlyphRenderer::LabelStyle::DirectionAtOrigin;
        } else if (wind.style.markerType == METBARB) {
          labelStyle = WindGlyphRenderer::LabelStyle::DirectionTensAtTip;
        }
        WindGlyphRenderer::drawBarb(
          painter, anchor, -toward, speedMps * 1.9438444924406,
          _params.wind_barb_shaft_len, lineWidth, color, southern,
          labelStyle, directionDeg);
      }
    }

    if (!referenceDrawn && _params.display_ref_lines &&
        _params.wind_legends_on &&
        (wind.style.markerType == ARROWS || wind.style.markerType == VECTOR ||
         wind.style.markerType == TUFT || wind.style.markerType == TICKVECTOR)) {
      const double referenceKm = wind.style.referenceSpeed *
        wind.style.unitsScaleFactor * scaleSeconds / 1000.0;
      const double pixelsPerKm = fabs(_xPixelsPerKm);
      const double referencePixels = referenceKm * pixelsPerKm;
      if (referencePixels > 1.0 && referencePixels < _plotWidth / 2.0) {
        const QPointF tail((_xMinPixel + _xMaxPixel) / 2.0,
                           qMin(_yMinPixel, _yMaxPixel) + 12.0);
        const QPointF head = tail + QPointF(referencePixels, 0.0);
        WindGlyphRenderer::drawArrow(painter, tail, head, color, lineWidth,
                                     _params.wind_head_size,
                                     _params.wind_head_angle);
        painter.save();
        painter.setPen(color);
        painter.drawText(head + QPointF(5.0, 4.0),
                         QString("%1: %2 %3")
                           .arg(QString::fromStdString(wind.style.legendName))
                           .arg(wind.style.referenceSpeed)
                           .arg(QString::fromStdString(wind.style.unitsLabel)));
        painter.restore();
        referenceDrawn = true;
      }
    }
  }
}

////////////////////////////////////////////////////////
// render symbolic products into their transparent layer

void WorldPlot::renderSymprods(const vector<const Product *> &products,
                               time_t epochStart,
                               time_t epochEnd,
                               time_t frameStart,
                               time_t frameEnd,
                               time_t dataTime,
                               double kmAcrossScreen)
{
  _createImage(_productsImage);
  _productsImage->fill(Qt::transparent);

  if (products.empty() || kmAcrossScreen <= 0.0) {
    return;
  }

  double iconScale = 1.0;
  if (_params.scale_constant > 0.0) {
    iconScale = log10(_params.scale_constant / kmAcrossScreen) + 1.0;
    if (iconScale < 0.05) {
      iconScale = 0.0;
    }
  }

  QPainter painter(_productsImage);
  painter.setRenderHint(QPainter::Antialiasing, true);
  painter.setRenderHint(QPainter::TextAntialiasing, true);
  painter.setClipRect(QRect(qMin(_xMinPixel, _xMaxPixel),
                            qMin(_yMinPixel, _yMaxPixel),
                            qAbs(_xMaxPixel - _xMinPixel) + 1,
                            qAbs(_yMaxPixel - _yMinPixel) + 1));

  SymprodRenderContext context(*this, epochStart, epochEnd,
                               frameStart, frameEnd, dataTime,
                               kmAcrossScreen, iconScale);
  for (const Product *product : products) {
    product->drawQt(painter, context);
  }
}

/////////////////////////////////////////////////////
// render a data grid in Cartesian rectangular pixels
// used if there is no distortion

void WorldPlot::renderGridRect(int fieldNum,
                               const HorizGrid &grid,
                               time_t start_time,
                               time_t end_time)
  
{
  if (!grid.plane || !grid.style.colorMap) {
    return;
  }
  const HorizPlane &plane = *grid.plane;
  const FieldStyle &style = grid.style;

  // check that image canvas is the correct size
  
  _ensureGridImage();

  if (plane.isImage()) {
    _renderImageRect(plane);
    return;
  }

  QPainter painter(_gridImage);
   
  const int nx = plane.fhdr.nx;
  const int ny = plane.fhdr.ny;
  const size_t expectedDataSize = (size_t) nx * (size_t) ny;
  if (nx <= 0 || ny <= 0 || plane.fl32Data.size() < expectedDataSize) {
    return;
  }

  GridIndexBounds bounds;
  if (!_computeVisibleGridBounds(plane, bounds)) {
    bounds = {0, nx - 1, 0, ny - 1};
  }
  if (bounds.maxX < bounds.minX || bounds.maxY < bounds.minY) {
    return;
  }

  const double dx = plane.fhdr.grid_dx;
  const double dy = plane.fhdr.grid_dy;
  const double lowX = plane.fhdr.grid_minx - dx / 2.0;
  const double lowY = plane.fhdr.grid_miny - dy / 2.0;
  const fl32 miss = plane.fhdr.missing_data_value;
  const fl32 bad = plane.fhdr.bad_data_value;

  // Matching projections make each cell rectangular in display space.  Draw
  // only the conservative visible index window and install clipping once for
  // the complete operation rather than once per cell.
  painter.save();
  painter.setClipRect(_xMinPixel, _yMaxPixel, _plotWidth, _plotHeight);
  painter.setPen(Qt::NoPen);
  size_t cellsDrawn = 0;
  for (int iy = bounds.minY; iy <= bounds.maxY; ++iy) {
    const double y0 = getYPixel(lowY + iy * dy);
    const double y1 = getYPixel(lowY + (iy + 1) * dy);
    const double top = std::min(y0, y1);
    const double height = std::abs(y1 - y0) + 1.0;
    for (int ix = bounds.minX; ix <= bounds.maxX; ++ix) {
      const size_t dataIndex = (size_t) iy * (size_t) nx + (size_t) ix;
      const fl32 fval = plane.fl32Data[dataIndex];
      if (fval == miss || fval == bad || !std::isfinite(fval) ||
          !style.colorMap->withinValidRange(fval)) {
        continue;
      }
      const QBrush *brush = style.colorMap->dataBrush(fval);
      const double x0 = getXPixel(lowX + ix * dx);
      const double x1 = getXPixel(lowX + (ix + 1) * dx);
      const double left = std::min(x0, x1);
      const double width = std::abs(x1 - x0) + 1.0;
      painter.fillRect(QRectF(left, top, width, height), *brush);
      ++cellsDrawn;
    }
  }
  painter.restore();

  if (_gd.debug2) {
    const size_t candidateCells =
      (size_t) (bounds.maxX - bounds.minX + 1) *
      (size_t) (bounds.maxY - bounds.minY + 1);
    cerr << "renderGridRect visible candidates: " << candidateCells
         << " of " << expectedDataSize
         << ", drawn: " << cellsDrawn << endl;
  }

}

//////////////////////////////////////////////////////////
// colour for one image (RGBA32) cell
// Returns false for a transparent cell, which is not drawn.
//
// As CIDD: alpha 0 is transparent, and the RGB is scaled by
// image_intensity. By default any other alpha is drawn opaque; with
// image_alpha_blending the cell's alpha is kept, so Qt blends it with
// the layers beneath.

bool WorldPlot::_imageCellColor(ui32 rgba, QColor &color) const
{
  const int alpha = MdvGetA(rgba);
  if (alpha == 0) {
    return false;
  }
  const double intensity = std::clamp(_params.image_intensity, 0.0, 1.0);
  const int red = (int) (MdvGetR(rgba) * intensity + 0.5);
  const int green = (int) (MdvGetG(rgba) * intensity + 0.5);
  const int blue = (int) (MdvGetB(rgba) * intensity + 0.5);
  color.setRgb(red, green, blue,
               _params.image_alpha_blending ? alpha : 255);
  return true;
}

//////////////////////////////////////////////////////////
// render an image (RGBA32) field whose projection matches the display
//
// The visible cells are copied into one QImage, which is drawn scaled
// into the cells' pixel rectangle: far faster than a rectangle per cell
// for large images.

void WorldPlot::_renderImageRect(const HorizPlane &plane)
{
  const int nx = plane.fhdr.nx;
  const int ny = plane.fhdr.ny;
  const size_t expectedDataSize = (size_t) nx * (size_t) ny;
  if (nx <= 0 || ny <= 0 || plane.rgba32Data.size() < expectedDataSize) {
    return;
  }

  GridIndexBounds bounds;
  if (!_computeVisibleGridBounds(plane, bounds)) {
    bounds = {0, nx - 1, 0, ny - 1};
  }
  if (bounds.maxX < bounds.minX || bounds.maxY < bounds.minY) {
    return;
  }
  const int width = bounds.maxX - bounds.minX + 1;
  const int height = bounds.maxY - bounds.minY + 1;

  // pixel rectangle covered by the outer edges of the visible cells
  const double dx = plane.fhdr.grid_dx;
  const double dy = plane.fhdr.grid_dy;
  const double lowX = plane.fhdr.grid_minx - dx / 2.0;
  const double lowY = plane.fhdr.grid_miny - dy / 2.0;
  const double xLeft = getXPixel(lowX + bounds.minX * dx);
  const double xRight = getXPixel(lowX + (bounds.maxX + 1) * dx);
  const double yTop = getYPixel(lowY + (bounds.maxY + 1) * dy);
  const double yBottom = getYPixel(lowY + bounds.minY * dy);
  if (!std::isfinite(xLeft) || !std::isfinite(xRight) ||
      !std::isfinite(yTop) || !std::isfinite(yBottom)) {
    return;
  }

  // MDV rows normally run south to north and QImage rows top down;
  // negative grid spacing reverses the image in that direction.
  const bool flipX = xRight < xLeft;
  const bool flipY = yBottom < yTop;
  QImage image(width, height, QImage::Format_ARGB32);
  for (int row = 0; row < height; ++row) {
    const int iy = flipY ? bounds.minY + row : bounds.maxY - row;
    QRgb *line = (QRgb *) image.scanLine(row);
    const ui32 *cells =
      plane.rgba32Data.data() + (size_t) iy * (size_t) nx + bounds.minX;
    for (int col = 0; col < width; ++col) {
      QColor color;
      const int ix = flipX ? width - 1 - col : col;
      line[col] = _imageCellColor(cells[ix], color) ? color.rgba() : 0;
    }
  }
  const QRectF target(QPointF(std::min(xLeft, xRight),
                              std::min(yTop, yBottom)),
                      QPointF(std::max(xLeft, xRight),
                              std::max(yTop, yBottom)));

  QPainter painter(_gridImage);
  painter.save();
  painter.setClipRect(_xMinPixel, _yMaxPixel, _plotWidth, _plotHeight);
  // Smooth when the image is reduced (a detailed picture); keep sharp
  // cell edges when it is enlarged, as for data grids.
  painter.setRenderHint(QPainter::SmoothPixmapTransform,
                        target.width() < width || target.height() < height);
  painter.drawImage(target, image);
  painter.restore();

  if (_gd.debug2) {
    cerr << "renderImageRect visible cells: " << width << " x " << height
         << " of " << nx << " x " << ny << endl;
  }
}

//////////////////////////////////////////////////////////
// conservatively map the visible display into data-grid indices

bool WorldPlot::_computeVisibleGridBounds(const HorizPlane &reader,
                                          GridIndexBounds &bounds) const
{
  const int nx = reader.fhdr.nx;
  const int ny = reader.fhdr.ny;
  const double dx = reader.fhdr.grid_dx;
  const double dy = reader.fhdr.grid_dy;
  const double gridMinX = reader.fhdr.grid_minx;
  const double gridMinY = reader.fhdr.grid_miny;

  bounds = {0, nx - 1, 0, ny - 1};
  if (nx <= 0 || ny <= 0 || !std::isfinite(dx) || dx == 0.0 ||
      !std::isfinite(dy) || dy == 0.0) {
    return false;
  }

  // Projection boundaries can curve substantially, so sample across the
  // complete view instead of relying only on its corners.  The sample count
  // grows slowly with the canvas while remaining negligible beside a large
  // satellite grid transformation.
  const int nSamplesX = std::clamp(std::abs(_plotWidth) / 64 + 2, 9, 33);
  const int nSamplesY = std::clamp(std::abs(_plotHeight) / 64 + 2, 9, 33);
  const double displayMinX = std::min(_xMinWorld, _xMaxWorld);
  const double displayMaxX = std::max(_xMinWorld, _xMaxWorld);
  const double displayMinY = std::min(_yMinWorld, _yMaxWorld);
  const double displayMaxY = std::max(_yMinWorld, _yMaxWorld);

  double minGridX = std::numeric_limits<double>::infinity();
  double maxGridX = -std::numeric_limits<double>::infinity();
  double minGridY = std::numeric_limits<double>::infinity();
  double maxGridY = -std::numeric_limits<double>::infinity();
  if (reader.proj.getPjgMath() == _proj.getPjgMath()) {
    // Matching projections use identical world coordinates, so their bounds
    // can be computed exactly without sampling or projection transforms.
    const double gridX0 = (displayMinX - gridMinX) / dx;
    const double gridX1 = (displayMaxX - gridMinX) / dx;
    const double gridY0 = (displayMinY - gridMinY) / dy;
    const double gridY1 = (displayMaxY - gridMinY) / dy;
    minGridX = std::min(gridX0, gridX1);
    maxGridX = std::max(gridX0, gridX1);
    minGridY = std::min(gridY0, gridY1);
    maxGridY = std::max(gridY0, gridY1);
  } else {
    for (int iy = 0; iy < nSamplesY; ++iy) {
      const double yFraction = (double) iy / (double) (nSamplesY - 1);
      const double displayY = displayMinY +
        yFraction * (displayMaxY - displayMinY);
      for (int ix = 0; ix < nSamplesX; ++ix) {
        const double xFraction = (double) ix / (double) (nSamplesX - 1);
        const double displayX = displayMinX +
          xFraction * (displayMaxX - displayMinX);

        double lat, lon;
        _proj.xy2latlon(displayX, displayY, lat, lon);
        double dataX, dataY;
        reader.proj.latlon2xy(lat, lon, dataX, dataY);
        if (!std::isfinite(dataX) || !std::isfinite(dataY)) {
          return false;
        }

        const double gridX = (dataX - gridMinX) / dx;
        const double gridY = (dataY - gridMinY) / dy;
        minGridX = std::min(minGridX, gridX);
        maxGridX = std::max(maxGridX, gridX);
        minGridY = std::min(minGridY, gridY);
        maxGridY = std::max(maxGridY, gridY);
      }
    }
  }

  if (!std::isfinite(minGridX) || !std::isfinite(maxGridX) ||
      !std::isfinite(minGridY) || !std::isfinite(maxGridY)) {
    return false;
  }

  // Extra cells protect against curvature between samples and retain every
  // polygon which can straddle the edge of the visible plot.
  static const int indexPadding = 2;
  const double safeIntMin =
    (double) std::numeric_limits<int>::min() + indexPadding;
  const double safeIntMax =
    (double) std::numeric_limits<int>::max() - indexPadding;
  if (minGridX < safeIntMin || maxGridX > safeIntMax ||
      minGridY < safeIntMin || maxGridY > safeIntMax) {
    return false;
  }
  const int rawMinX = (int) std::floor(minGridX) - indexPadding;
  const int rawMaxX = (int) std::ceil(maxGridX) + indexPadding;
  const int rawMinY = (int) std::floor(minGridY) - indexPadding;
  const int rawMaxY = (int) std::ceil(maxGridY) + indexPadding;

  if (rawMaxX < 0 || rawMinX >= nx || rawMaxY < 0 || rawMinY >= ny) {
    bounds = {0, -1, 0, -1};
    return true;
  }

  bounds.minX = std::clamp(rawMinX, 0, nx - 1);
  bounds.maxX = std::clamp(rawMaxX, 0, nx - 1);
  bounds.minY = std::clamp(rawMinY, 0, ny - 1);
  bounds.maxY = std::clamp(rawMaxY, 0, ny - 1);
  return true;
}

//////////////////////////////////////////////////////////
// render a data grid which is distorted
// i.e. where the data and display projection do not match

void WorldPlot::renderGridDistorted(int fieldNum,
                                    const HorizGrid &grid,
                                    time_t start_time,
                                    time_t end_time)
  
{
  if (!grid.plane || !grid.style.colorMap) {
    return;
  }
  const HorizPlane &plane = *grid.plane;
  const FieldStyle &style = grid.style;

  // check that image canvas is the correct size
  
  _ensureGridImage();
  QPainter painter(_gridImage);
   
  const int nx = plane.fhdr.nx;
  const int ny = plane.fhdr.ny;
  const size_t expectedDataSize = (size_t) nx * (size_t) ny;
  const bool isImage = plane.isImage();
  const size_t dataSize = isImage ?
    plane.rgba32Data.size() : plane.fl32Data.size();
  if (nx <= 0 || ny <= 0 || dataSize < expectedDataSize) {
    return;
  }

  GridIndexBounds bounds;
  const bool boundsEstimated = _computeVisibleGridBounds(plane, bounds);
  if (!boundsEstimated) {
    bounds = {0, nx - 1, 0, ny - 1};
  }
  if (bounds.maxX < bounds.minX || bounds.maxY < bounds.minY) {
    return;
  }

  const double dx = plane.fhdr.grid_dx;
  const double dy = plane.fhdr.grid_dy;
  const double lowX = plane.fhdr.grid_minx - dx / 2.0;
  const double lowY = plane.fhdr.grid_miny - dy / 2.0;
  const int nVisibleVerticesX = bounds.maxX - bounds.minX + 2;

  // Retain only adjacent projected rows.  This bounds temporary memory by
  // visible width and transforms each candidate vertex exactly once.
  auto projectRow = [this, &plane, lowX, lowY, dx, dy,
                     &bounds, nVisibleVerticesX]
                    (int gridY, vector<QPointF> &row) {
    row.clear();
    row.reserve(nVisibleVerticesX);
    const double dataY = lowY + gridY * dy;
    for (int localX = 0; localX < nVisibleVerticesX; ++localX) {
      const int gridX = bounds.minX + localX;
      const double dataX = lowX + gridX * dx;
      double lat, lon;
      plane.proj.xy2latlon(dataX, dataY, lat, lon);
      double displayX, displayY;
      _latlon2display(lat, lon, displayX, displayY);
      row.push_back(getPixelPointF(displayX, displayY));
    }
  };

  vector<QPointF> lowerVertices;
  vector<QPointF> upperVertices;
  projectRow(bounds.minY, lowerVertices);

  QRectF visiblePixels(QPointF(std::min(_xMinPixel, _xMaxPixel),
                               std::min(_yMinPixel, _yMaxPixel)),
                       QPointF(std::max(_xMinPixel, _xMaxPixel),
                               std::max(_yMinPixel, _yMaxPixel)));
  visiblePixels.adjust(-1.0, -1.0, 1.0, 1.0);

  const fl32 miss = plane.fhdr.missing_data_value;
  const fl32 bad = plane.fhdr.bad_data_value;
  const double wrapLimitPixels =
    (_proj.getProjType() == Mdvx::PROJ_LATLON) ?
    180.0 * fabs(_xPixelsPerWorld) : 0.0;
  size_t cellsDrawn = 0;
  size_t cellsOutside = 0;

  // Install clipping once for the complete grid instead of rebuilding an
  // identical painter path and clip state for every visible cell.
  painter.save();
  painter.setClipRect(_xMinPixel, _yMaxPixel, _plotWidth, _plotHeight);
  painter.setPen(Qt::NoPen);
  for (int iy = bounds.minY; iy <= bounds.maxY; ++iy) {
    projectRow(iy + 1, upperVertices);
    for (int ix = bounds.minX; ix <= bounds.maxX; ++ix) {
      const size_t dataIndex = (size_t) iy * (size_t) nx + (size_t) ix;
      QColor imageColor;
      if (isImage) {
        if (!_imageCellColor(plane.rgba32Data[dataIndex], imageColor)) {
          continue;
        }
      } else {
        const fl32 fval = plane.fl32Data[dataIndex];
        if (fval == miss || fval == bad || !std::isfinite(fval) ||
            !style.colorMap->withinValidRange(fval)) {
          continue;
        }
      }

      const int localX = ix - bounds.minX;
      const QPointF &p0 = lowerVertices[localX];
      const QPointF &p1 = lowerVertices[localX + 1];
      const QPointF &p2 = upperVertices[localX + 1];
      const QPointF &p3 = upperVertices[localX];
      if (!std::isfinite(p0.x()) || !std::isfinite(p0.y()) ||
          !std::isfinite(p1.x()) || !std::isfinite(p1.y()) ||
          !std::isfinite(p2.x()) || !std::isfinite(p2.y()) ||
          !std::isfinite(p3.x()) || !std::isfinite(p3.y())) {
        continue;
      }

      const double cellMinX = std::min({p0.x(), p1.x(), p2.x(), p3.x()});
      const double cellMaxX = std::max({p0.x(), p1.x(), p2.x(), p3.x()});
      const double cellMinY = std::min({p0.y(), p1.y(), p2.y(), p3.y()});
      const double cellMaxY = std::max({p0.y(), p1.y(), p2.y(), p3.y()});
      const QRectF cellBounds(QPointF(cellMinX, cellMinY),
                              QPointF(cellMaxX, cellMaxY));
      if (!visiblePixels.intersects(cellBounds)) {
        ++cellsOutside;
        continue;
      }
      // On a lat/lon display a cell whose corners straddle the seam opposite
      // the display centre (for example near a pole) would be drawn as a
      // screen-wide sliver. Such a cell lies at the edge of the world, so
      // skip it.
      if (wrapLimitPixels > 0.0 && cellMaxX - cellMinX > wrapLimitPixels) {
        continue;
      }

      QPolygonF polygon;
      polygon << p0 << p1 << p2 << p3;
      if (isImage) {
        painter.setBrush(imageColor);
      } else {
        painter.setBrush(*style.colorMap->dataBrush(plane.fl32Data[dataIndex]));
      }
      painter.drawPolygon(polygon);
      ++cellsDrawn;
    }
    lowerVertices.swap(upperVertices);
  }
  painter.restore();

  if (_gd.debug2) {
    const size_t candidateCells =
      (size_t) (bounds.maxX - bounds.minX + 1) *
      (size_t) (bounds.maxY - bounds.minY + 1);
    cerr << "renderGridDistorted visible candidates: " << candidateCells
         << " of " << expectedDataSize
         << ", outside after projection: " << cellsOutside
         << ", drawn: " << cellsDrawn << endl;
  }
  
}

//////////////////////////////////////////////////////////
// mask horizontal data where terrain reaches the selected height

void WorldPlot::renderTerrainMask(const HorizPlanePtr &terrainPlane,
                                  double selectedHeight,
                                  double heightScaler,
                                  const char *coreColor)
{
  if (!terrainPlane ||
      !std::isfinite(selectedHeight) || !std::isfinite(heightScaler)) {
    return;
  }
  const HorizPlane *terrain = terrainPlane.get();

  const int nx = terrain->fhdr.nx;
  const int ny = terrain->fhdr.ny;
  const size_t expectedDataSize = static_cast<size_t>(nx) *
                                  static_cast<size_t>(ny);
  if (_gridImage == nullptr || nx <= 0 || ny <= 0 ||
      terrain->fl32Data.size() < expectedDataSize) {
    return;
  }

  GridIndexBounds bounds;
  if (!_computeVisibleGridBounds(*terrain, bounds)) {
    bounds = {0, nx - 1, 0, ny - 1};
  }
  if (bounds.maxX < bounds.minX || bounds.maxY < bounds.minY) {
    return;
  }

  QColor terrainColor(coreColor);
  if (!terrainColor.isValid()) {
    terrainColor = QColor(139, 0, 0); // X11 red4, the legacy default
  }

  QPainter painter(_gridImage);
  painter.save();
  painter.setClipRect(_xMinPixel, _yMaxPixel, _plotWidth, _plotHeight);
  painter.setPen(Qt::NoPen);
  painter.setBrush(terrainColor);

  const double dx = terrain->fhdr.grid_dx;
  const double dy = terrain->fhdr.grid_dy;
  const double lowX = terrain->fhdr.grid_minx - dx / 2.0;
  const double lowY = terrain->fhdr.grid_miny - dy / 2.0;
  const fl32 missing = terrain->fhdr.missing_data_value;
  const fl32 bad = terrain->fhdr.bad_data_value;
  const bool matchingProjection =
    terrain->proj.getPjgMath() == _proj.getPjgMath();

  if (matchingProjection) {
    for (int iy = bounds.minY; iy <= bounds.maxY; ++iy) {
      const double y0 = getYPixel(lowY + iy * dy);
      const double y1 = getYPixel(lowY + (iy + 1) * dy);
      const double top = std::min(y0, y1);
      const double height = std::abs(y1 - y0) + 1.0;
      for (int ix = bounds.minX; ix <= bounds.maxX; ++ix) {
        const size_t dataIndex = static_cast<size_t>(iy) * nx + ix;
        const fl32 rawHeight = terrain->fl32Data[dataIndex];
        if (!std::isfinite(rawHeight) || rawHeight == missing ||
            rawHeight == bad || rawHeight * heightScaler < selectedHeight) {
          continue;
        }
        const double x0 = getXPixel(lowX + ix * dx);
        const double x1 = getXPixel(lowX + (ix + 1) * dx);
        painter.fillRect(QRectF(std::min(x0, x1), top,
                                std::abs(x1 - x0) + 1.0, height),
                         terrainColor);
      }
    }
    painter.restore();
    return;
  }

  // Distorted terrain uses the same cell-corner projection as gridded data.
  // Keeping the mask in the terrain grid avoids interpolation across steep
  // topography while still supporting unlike Cartesian projections.
  const int nVerticesX = bounds.maxX - bounds.minX + 2;
  auto projectRow = [this, terrain, lowX, lowY, dx, dy,
                     &bounds, nVerticesX]
                    (int gridY, vector<QPointF> &row) {
    row.clear();
    row.reserve(nVerticesX);
    const double dataY = lowY + gridY * dy;
    for (int localX = 0; localX < nVerticesX; ++localX) {
      const int gridX = bounds.minX + localX;
      double lat = 0.0;
      double lon = 0.0;
      terrain->proj.xy2latlon(lowX + gridX * dx, dataY, lat, lon);
      double displayX = 0.0;
      double displayY = 0.0;
      _latlon2display(lat, lon, displayX, displayY);
      row.push_back(getPixelPointF(displayX, displayY));
    }
  };

  vector<QPointF> lowerVertices;
  vector<QPointF> upperVertices;
  projectRow(bounds.minY, lowerVertices);
  for (int iy = bounds.minY; iy <= bounds.maxY; ++iy) {
    projectRow(iy + 1, upperVertices);
    for (int ix = bounds.minX; ix <= bounds.maxX; ++ix) {
      const size_t dataIndex = static_cast<size_t>(iy) * nx + ix;
      const fl32 rawHeight = terrain->fl32Data[dataIndex];
      if (!std::isfinite(rawHeight) || rawHeight == missing ||
          rawHeight == bad || rawHeight * heightScaler < selectedHeight) {
        continue;
      }

      const int localX = ix - bounds.minX;
      const QPointF &p0 = lowerVertices[localX];
      const QPointF &p1 = lowerVertices[localX + 1];
      const QPointF &p2 = upperVertices[localX + 1];
      const QPointF &p3 = upperVertices[localX];
      if (!std::isfinite(p0.x()) || !std::isfinite(p0.y()) ||
          !std::isfinite(p1.x()) || !std::isfinite(p1.y()) ||
          !std::isfinite(p2.x()) || !std::isfinite(p2.y()) ||
          !std::isfinite(p3.x()) || !std::isfinite(p3.y())) {
        continue;
      }
      QPolygonF polygon;
      polygon << p0 << p1 << p2 << p3;
      painter.drawPolygon(polygon);
    }
    lowerVertices.swap(upperVertices);
  }
  painter.restore();
}

//////////////////////////////////////////////////////////
// render filled contours
// handles both matching and differing data/display projections

void WorldPlot::renderFilledContours(int fieldNum,
                                     const HorizGrid &grid,
                                     time_t start_time,
                                     time_t end_time)

{
  if (!grid.plane || !grid.style.colorMap) {
    return;
  }
  const HorizPlane &plane = *grid.plane;
  const FieldStyle &style = grid.style;
  const PjgMath &dataMath = plane.proj.getPjgMath();
  const PjgMath &displayMath = _proj.getPjgMath();
  const bool distorted = (dataMath != displayMath);

  const int nx = plane.fhdr.nx;
  const int ny = plane.fhdr.ny;
  const vector<ColorMap::CmapEntry> &entries = style.colorMap->getEntries();

  // ColorMap's lookup table starts at the first entry minimum and changes
  // color at each entry maximum.  getTransitions() is only populated while
  // interpolating incomplete XML maps, so derive the persistent boundaries
  // from the entries themselves to keep contours consistent with dataBrush().

  vector<double> contourValues;
  if (!entries.empty()) {
    contourValues.push_back(entries[0].minVal);
    for (size_t ii = 0; ii < entries.size(); ii++) {
      contourValues.push_back(entries[ii].maxVal);
    }
  }

  // Filled contours need at least one grid cell and a strictly increasing
  // boundary for every color interval.  Fall back to cell rendering if a
  // color map cannot provide that topology rather than leaving a blank plot.

  const size_t expectedDataSize = (size_t) nx * (size_t) ny;
  bool contourGeometryValid = (nx >= 2 && ny >= 2 &&
                               plane.fl32Data.size() == expectedDataSize &&
                               contourValues.size() == entries.size() + 1);
  for (size_t ii = 1; ii < contourValues.size(); ii++) {
    if (!std::isfinite(contourValues[ii - 1]) ||
        !std::isfinite(contourValues[ii]) ||
        contourValues[ii] <= contourValues[ii - 1]) {
      contourGeometryValid = false;
      break;
    }
  }
  if (!contourGeometryValid) {
    if (distorted) {
      renderGridDistorted(fieldNum, grid, start_time, end_time);
    } else {
      renderGridRect(fieldNum, grid, start_time, end_time);
    }
    return;
  }

  GridIndexBounds bounds;
  if (!_computeVisibleGridBounds(plane, bounds)) {
    bounds = {0, nx - 1, 0, ny - 1};
  }

  const int croppedNx = bounds.maxX - bounds.minX + 1;
  const int croppedNy = bounds.maxY - bounds.minY + 1;
  if (croppedNx < 2 || croppedNy < 2) {
    _ensureGridImage();
    return;
  }

  const fl32 missing = plane.fhdr.missing_data_value;
  const fl32 bad = plane.fhdr.bad_data_value;

  vector<fl32> contourData;
  contourData.reserve((size_t) croppedNx * (size_t) croppedNy);

  // Keep horizontal and vertical rendering consistent: missing, bad,
  // non-finite, and out-of-scale values all remain unpainted. The configured
  // missing color beneath the contours will therefore show through.  Copy
  // only the visible window plus its bounds-helper halo so contour topology
  // remains complete at the clipping boundary without processing the full
  // downloaded domain.

  for (int iy = bounds.minY; iy <= bounds.maxY; ++iy) {
    for (int ix = bounds.minX; ix <= bounds.maxX; ++ix) {
      fl32 value = plane.fl32Data[(size_t) iy * (size_t) nx + (size_t) ix];
      if (!std::isfinite(value) || value == missing || value == bad) {
        contourData.push_back(missing);
        continue;
      }
      if (!style.colorMap->withinValidRange(value)) {
        value = missing;
      }
      contourData.push_back(value);
    }
  }

  // The reader releases its DsMdvx volume after preserving this plane.  Give
  // the contour library an owned, uncompressed FLOAT32 field so its internal
  // plane copy and any MDV transform remain independent of later requests.

  Mdvx::field_header_t contourHeader = plane.fhdr;
  contourHeader.nx = croppedNx;
  contourHeader.ny = croppedNy;
  contourHeader.nz = 1;
  contourHeader.grid_minx += bounds.minX * contourHeader.grid_dx;
  contourHeader.grid_miny += bounds.minY * contourHeader.grid_dy;
  contourHeader.encoding_type = Mdvx::ENCODING_FLOAT32;
  contourHeader.compression_type = Mdvx::COMPRESSION_NONE;
  contourHeader.data_element_nbytes = sizeof(fl32);
  contourHeader.volume_size = croppedNx * croppedNy * sizeof(fl32);
  MdvxField contourField(contourHeader, plane.vhdr, contourData.data());

  MdvxContour contours;
  for (size_t ii = 0; ii < contourValues.size(); ii++) {
    contours.addVal(contourValues[ii]);
  }
  if (contours.computeTriangles(contourField)) {
    cerr << "ERROR - WorldPlot::renderFilledContours" << endl;
    cerr << "  Cannot compute filled contour triangles" << endl;
    if (distorted) {
      renderGridDistorted(fieldNum, grid, start_time, end_time);
    } else {
      renderGridRect(fieldNum, grid, start_time, end_time);
    }
    return;
  }

  _ensureGridImage();

  // Filled-contour levels are cumulative. Render them into a separate
  // transparent image, so the synthetic missing/out-of-range levels can
  // clear earlier contour colours without clearing the layers already
  // drawn beneath (land use, other fields), then draw it over the grid.
  QImage layerImage(_widthPixels, _heightPixels, QImage::Format_ARGB32);
  layerImage.fill(Qt::transparent);
  QPainter painter(&layerImage);

  // Contour vertices are expressed in the data projection.  Transform only
  // at this final drawing boundary so the same contour topology serves both
  // rectangular grids and grids distorted by the display projection.

  const vector<MdvxContourLevel> &levels = contours.getLevels();
  const QBrush transparentBrush{QColor(Qt::transparent)};
  QRectF visiblePixels(QPointF(std::min(_xMinPixel, _xMaxPixel),
                               std::min(_yMinPixel, _yMaxPixel)),
                       QPointF(std::max(_xMinPixel, _xMaxPixel),
                               std::max(_yMinPixel, _yMaxPixel)));
  visiblePixels.adjust(-1.0, -1.0, 1.0, 1.0);
  size_t trianglesDrawn = 0;
  size_t trianglesOutside = 0;
  painter.save();
  painter.setClipRect(_xMinPixel, _yMaxPixel, _plotWidth, _plotHeight);
  for (size_t ilevel = 0; ilevel < levels.size(); ilevel++) {
    const MdvxContourLevel &level = levels[ilevel];
    if (level.index < 0) {
      continue;
    }

    // Levels are cumulative and are painted from low to high. The synthetic
    // level above the scale must remove colors inherited from lower levels,
    // by clearing them in the layer image.

    const QBrush *levelBrush = nullptr;
    const bool clearsPriorLevels =
      level.extra || level.index >= (int) entries.size();
    if (!clearsPriorLevels) {
      levelBrush = entries[level.index].brush;
    } else {
      levelBrush = &transparentBrush;
    }
    if (levelBrush == nullptr) {
      continue;
    }

    QPainterPath levelPath;
    for (size_t itri = 0; itri < level.triangles.size(); itri++) {
      const MdvxContourTriangle &triangle = level.triangles[itri];
      QPointF points[3];
      bool geometryValid = true;
      double triangleMinX = std::numeric_limits<double>::infinity();
      double triangleMaxX = -std::numeric_limits<double>::infinity();
      double triangleMinY = std::numeric_limits<double>::infinity();
      double triangleMaxY = -std::numeric_limits<double>::infinity();
      QPolygonF polygon;
      for (int ivert = 0; ivert < 3; ivert++) {
        double xx = triangle.vertex[ivert].x;
        double yy = triangle.vertex[ivert].y;
        if (distorted) {
          double lat, lon;
          plane.proj.xy2latlon(xx, yy, lat, lon);
          _latlon2display(lat, lon, xx, yy);
        }
        points[ivert] = getPixelPointF(xx, yy);
        if (!std::isfinite(points[ivert].x()) ||
            !std::isfinite(points[ivert].y())) {
          geometryValid = false;
          break;
        }
        triangleMinX = std::min(triangleMinX, points[ivert].x());
        triangleMaxX = std::max(triangleMaxX, points[ivert].x());
        triangleMinY = std::min(triangleMinY, points[ivert].y());
        triangleMaxY = std::max(triangleMaxY, points[ivert].y());
      }
      if (!geometryValid) {
        continue;
      }
      const QRectF triangleBounds(QPointF(triangleMinX, triangleMinY),
                                  QPointF(triangleMaxX, triangleMaxY));
      if (!visiblePixels.intersects(triangleBounds)) {
        ++trianglesOutside;
        continue;
      }
      polygon << points[0] << points[1] << points[2];
      levelPath.addPolygon(polygon);
      ++trianglesDrawn;
    }
    painter.setCompositionMode(
      clearsPriorLevels ?
        QPainter::CompositionMode_Source :
        QPainter::CompositionMode_SourceOver);
    painter.fillPath(levelPath, *levelBrush);
  }
  painter.restore();
  painter.end();

  QPainter basePainter(_gridImage);
  basePainter.setCompositionMode(QPainter::CompositionMode_SourceOver);
  basePainter.drawImage(0, 0, layerImage);

  if (_gd.debug2) {
    cerr << "renderFilledContours cropped grid: "
         << croppedNx << " x " << croppedNy
         << " from " << nx << " x " << ny
         << ", triangles outside after projection: " << trianglesOutside
         << ", drawn: " << trianglesDrawn << endl;
  }

}

//////////////////////////////////////////////////////////
// render line contours over the existing filled field

void WorldPlot::renderLineContours(const HorizGrid &grid)

{
  if (!grid.plane) {
    return;
  }
  const HorizPlane &plane = *grid.plane;
  const FieldStyle &style = grid.style;
  if (_gridImage == nullptr ||
      plane.fhdr.nx < 2 || plane.fhdr.ny < 2 ||
      plane.fl32Data.size() !=
        (size_t) plane.fhdr.nx * (size_t) plane.fhdr.ny ||
      !std::isfinite(style.contLow) || !std::isfinite(style.contHigh) ||
      !std::isfinite(style.contInterv) || style.contInterv <= 0.0 ||
      style.contHigh < style.contLow) {
    return;
  }

  MdvxContour contours;
  const int maxContourLevels = 10000;
  int nlevels = 0;
  for (double value = style.contLow;
       value <= style.contHigh + style.contInterv * 1.0e-6 &&
         nlevels < maxContourLevels;
       value = style.contLow + (++nlevels) * style.contInterv) {
    contours.addVal(value);
  }
  if (nlevels == 0 || nlevels >= maxContourLevels) {
    return;
  }

  // The reader retains only the selected FLOAT32 plane after releasing the
  // source volume. Give MdvxContour a self-contained field whose lifetime
  // covers the complete line construction operation.
  Mdvx::field_header_t contourHeader = plane.fhdr;
  contourHeader.nz = 1;
  contourHeader.encoding_type = Mdvx::ENCODING_FLOAT32;
  contourHeader.compression_type = Mdvx::COMPRESSION_NONE;
  contourHeader.data_element_nbytes = sizeof(fl32);
  contourHeader.volume_size = contourHeader.nx * contourHeader.ny * sizeof(fl32);
  MdvxField contourField(contourHeader, plane.vhdr,
                         plane.fl32Data.data());
  if (contours.computeLines(contourField)) {
    cerr << "ERROR - WorldPlot::renderLineContours" << endl;
    cerr << "  Cannot compute contour lines" << endl;
    return;
  }

  const bool distorted = plane.proj.getPjgMath() != _proj.getPjgMath();
  QPainter painter(_gridImage);
  painter.save();
  painter.setClipRect(_xMinPixel, _yMaxPixel, _plotWidth, _plotHeight);
  QPen pen(QColor(_params.foreground_color));
  pen.setWidth(std::max(1, _params.contour_line_width));
  pen.setCapStyle(Qt::RoundCap);
  pen.setJoinStyle(Qt::RoundJoin);
  painter.setPen(pen);
  painter.setBrush(Qt::NoBrush);

  for (const MdvxContourLevel &level : contours.getLevels()) {
    for (const MdvxContourLine &line : level.lines) {
      if (line.pts.size() < 2) {
        continue;
      }
      QPainterPath path;
      for (size_t ipt = 0; ipt < line.pts.size(); ++ipt) {
        double xx = line.pts[ipt].x;
        double yy = line.pts[ipt].y;
        if (distorted) {
          double lat, lon;
          plane.proj.xy2latlon(xx, yy, lat, lon);
          _latlon2display(lat, lon, xx, yy);
        }
        const QPointF point = getPixelPointF(xx, yy);
        if (ipt == 0) {
          path.moveTo(point);
        } else {
          path.lineTo(point);
        }
      }
      painter.drawPath(path);
    }
  }
  painter.restore();
}

//////////////////////////////////////////////////////////
// prepare the grid image when no filled field is rendered

/////////////////////////////////////////////////////
// render polar radar grid

void WorldPlot::renderGridRadarPolar(int fieldNum,
                                     const HorizGrid &grid,
                                     time_t start_time,
                                     time_t end_time)
  
{
  if (!grid.plane || !grid.style.colorMap) {
    return;
  }
  const HorizPlane &plane = *grid.plane;
  const FieldStyle &style = grid.style;

  // check that image canvas is the correct size
  
  _ensureGridImage();
  QPainter painter(_gridImage);
   
  // the data projection type and plot projection type are not the same
  // so we need to compute the lat/lon of each corner of the grid cells

  // compute the location of the vertices
  // these are the cell limits in (x, y)
  
  vector< vector<QPointF> > vertices;
  
  // Draw nothing unless the float data covers the whole grid: the
  // header can disagree with the data, and RGBA fields have no float
  // data at all.

  const int nx = plane.fhdr.nx;
  const int ny = plane.fhdr.ny;
  const size_t expectedDataSize = (size_t) nx * (size_t) ny;
  const bool isImage = plane.isImage();
  const size_t dataSize = isImage ?
    plane.rgba32Data.size() : plane.fl32Data.size();
  if (nx <= 0 || ny <= 0 || dataSize < expectedDataSize) {
    return;
  }

  double dy = plane.fhdr.grid_dy;
  double lowy = plane.fhdr.grid_miny - dy / 2.0;
  double dx = plane.fhdr.grid_dx;
  double lowx = plane.fhdr.grid_minx - dx / 2.0;
  double elevDeg = plane.fhdr.grid_minz;
  if (!_params.use_cosine_correction) {
    // set elevation angle to 0 so cosine correction is not applied
    elevDeg = 0.0;
  }

  // compute the vertices

  double yy = lowy;
  for(int iy = 0; iy <= ny; iy++, yy += dy) {
    vector<QPointF> row;
    double xx = lowx;
    for(int ix = 0; ix <= nx; ix++, xx += dx) {
      // compute lat/lon from data projection
      double lat, lon;
      plane.proj.xy2latlon(xx, yy, lat, lon, elevDeg);
      // compute x(x,y) in display projection
      double xx1, yy1;
      _latlon2display(lat, lon, xx1, yy1, elevDeg);
      // set pixel space point
      QPointF pt = getPixelPointF(xx1, yy1);
      row.push_back(pt);
    } // ix
    vertices.push_back(row);
  } // iy
  
  // plot the polygons for each grid cell

  fl32 miss = plane.fhdr.missing_data_value;
  fl32 bad = plane.fhdr.bad_data_value;
  
  // Radar gates can extend beyond the plot rectangle after projection. Keep
  // an overlay from altering the axes and legends retained with its base.
  painter.save();
  painter.setClipRect(_xMinPixel, _yMaxPixel, _plotWidth, _plotHeight);
  for(int iy = 0; iy < ny; iy++) {
    for(int ix = 0; ix < nx; ix++) {
      const size_t dataIndex = (size_t) iy * (size_t) nx + (size_t) ix;
      QBrush imageBrush;
      const QBrush *brush = nullptr;
      if (isImage) {
        QColor imageColor;
        if (!_imageCellColor(plane.rgba32Data[dataIndex], imageColor)) {
          continue;
        }
        imageBrush = QBrush(imageColor);
        brush = &imageBrush;
      } else {
        fl32 fval = plane.fl32Data[dataIndex];
        if (fval == miss || fval == bad || !std::isfinite(fval) ||
            !style.colorMap->withinValidRange(fval)) {
          continue;
        }
        brush = style.colorMap->dataBrush(fval);
      }
      QVector<QPointF> points;
      points.push_back(vertices[iy][ix]);
      points.push_back(vertices[iy][ix+1]);
      points.push_back(vertices[iy+1][ix+1]);
      points.push_back(vertices[iy+1][ix]);
      fillPolygonPixelCoords(painter, *brush, points);
    } // ix
  } // iy
  painter.restore();

}

/*************************************************************************
 * draw map overlays
 */

void WorldPlot::drawMaps(const vector<const MapOverlay_t *> &overlays,
                         double kmAcrossScreen)

{

  // check that overlay canvas is the correct size
  
  _createImage(_mapsImage);
  
  // make transparent
  
  _mapsImage->fill(Qt::transparent);
  
  // get painter
  
  QPainter painter(_mapsImage);

  // Loop throughs maps
  
  for(int ii = (int) overlays.size() - 1; ii >= 0; ii--) {
    
    const MapOverlay_t *ov = overlays[ii];
    if(!ov->active ||
       (ov->detail_thresh_min > kmAcrossScreen) ||
       (ov->detail_thresh_max < kmAcrossScreen))  {
      continue;
    }

    // create the pen for this map
    
    QPen pen;
    pen.setStyle(Qt::SolidLine);
    pen.setWidth(ov->line_width);
    pen.setColor(ov->color_name.c_str());
    pen.setCapStyle(Qt::RoundCap);
    pen.setJoinStyle(Qt::RoundJoin);
    painter.setPen(pen);
    
    QFont mfont(painter.font());
    mfont.setPointSizeF(_params.maps_font_size);
    painter.setFont(mfont);
    
    // Draw labels
    
    for(int jj = 0; jj < ov->num_labels; jj++) {
      if(ov->geo_label[jj]->proj_x <= -32768.0) {
        continue;
      }
      drawText(painter,
               ov->geo_label[jj]->display_string,
               ov->geo_label[jj]->proj_x,
               ov->geo_label[jj]->proj_y,
               Qt::AlignCenter);
    } // jj
    
    // draw icons
    
    for(int jj = 0; jj < ov->num_icons; jj++) {
      
      Geo_feat_icon_t *ic = ov->geo_icon[jj];
      if(ic->proj_x <= -32768.0) {
        continue;
      }
      
      int ixx = getIxPixel(ic->proj_x);
      int iyy = getIyPixel(ic->proj_y);

      // draw the icon

      int minIy = 1.0e6;
      int maxIy = -1.0e6;
      for(int kk = 0; kk < ic->icon->num_points - 1; kk++) {
        if ((ic->icon->x[kk] == 32767) ||
            (ic->icon->x[kk+1] == 32767)) {
          continue;
        }
        double iconScale = 1.0;
        int ix1 = ixx + (int) (ic->icon->x[kk] * iconScale + 0.5);
        int ix2 = ixx + (int) (ic->icon->x[kk+1] * iconScale + 0.5);
        int iy1 = iyy + (int) (ic->icon->y[kk] * iconScale + 0.5);
        int iy2 = iyy + (int) (ic->icon->y[kk+1] * iconScale + 0.5);
        minIy = std::min(minIy, iy1);
        minIy = std::min(minIy, iy2);
        maxIy = std::max(maxIy, iy1);
        maxIy = std::max(maxIy, iy2);
        drawPixelLine(painter, ix1, iy1, ix2, iy2);
      } // kk
      
      // add icon label
      
      painter.save();
      if(_params.map_font_background ==
         Params::MAP_FONT_BACKGROUND_TRANSPARENT) {
        painter.setBackgroundMode(Qt::TransparentMode);
      } else {
        painter.setBackgroundMode(Qt::OpaqueMode);
      }
      // int alignment = Qt::AlignHCenter | Qt::AlignBottom;
      // if (ic->text_y < 0) {
      //   alignment = Qt::AlignHCenter | Qt::AlignTop;
      // }
      // alignment = Qt::AlignCenter;
      if (ic->text_y < 0) {
        drawTextScreenCoords(painter, ic->label,
                             ixx + ic->text_x,
                             maxIy - ic->text_y,
                             Qt::AlignCenter);
      } else {
        drawTextScreenCoords(painter, ic->label,
                             ixx + ic->text_x,
                             minIy - ic->text_y,
                             Qt::AlignCenter);
      }
      // cerr << "IIIIIIII text_x, text_y, label: "
      //      << ic->text_x << ", " << ic->text_y
      //      << ", " << ic->label << endl;
      painter.restore();
      
    } // jj

    // draw polylines
    
    for(int jj = 0; jj < ov->num_polylines; jj++) {
      
      Geo_feat_polyline_t *poly = ov->geo_polyline[jj];
      QPainterPath polyPath;
      bool doMove = true;
      
      for(int ll = 0; ll < poly->num_points; ll++) {
        
        double proj_x = poly->proj_x[ll];
        double proj_y = poly->proj_y[ll];

        bool validPoint = true;
        if (fabs(proj_x) > 32767 || fabs(proj_y) > 32767) {
          validPoint = false;
        }

        if (!validPoint || (ll == 0)) {
          doMove = true;
        }

        if (validPoint) {
          QPointF point = getPixelPointF(proj_x, proj_y);
          if (doMove) {
            polyPath.moveTo(point);
            doMove = false;
          } else {
            polyPath.lineTo(point);
          }
        }

      } // ll

      drawPathClippedScreenCoords(painter, polyPath);
      // drawPath(painter, polyPath);

    } // jj
      
  } // ii
  
}

/////////////////////////////////////////////////////
// draw the overlays - maps, range rings etc.

void WorldPlot::drawRangeRingsHoriz(int fieldNum,
                                    const HorizPlane *plane)
  
{
  
  // check that overlay canvas is the correct size
  
  _createImage(_ringsImage);
  
  // make transparent
  
  _ringsImage->fill(Qt::transparent);

  // check if rings are too small at this zoom
  // if so do not render
  
  double nPixPerRing = _xPixelsPerKm * _params.range_ring_spacing_km;
  if (nPixPerRing< _params.min_pixels_per_range_ring) {
    return;
  }
  
  
  // get painter
  
  QPainter painter(_ringsImage);
  
  // render range rings and az line
  
  if (_params.plot_range_rings_fixed) {
    if (_params.plot_fixed_rings_at_origin) {
      _drawRangeRingsHoriz(painter,
                           _params.proj_origin_lat,
                           _params.proj_origin_lon,
                           _params.max_ring_range_km);
    }
    if (_params.plot_fixed_rings_at_added_locations) {
      for (int ii = 0; ii < _params.fixed_ring_locations_n; ii++) {
        _drawRangeRingsHoriz(painter,
                             _params._fixed_ring_locations[ii].latitude_deg,
                             _params._fixed_ring_locations[ii].longitude_deg,
                             _params.max_ring_range_km);
      }
    }
  }
  
  if (_params.plot_range_rings_from_data && plane != nullptr) {
    if (_params.range_rings_for_radar_only) {
      if (plane->isRadar) {
        const DsRadarParams &rparams = plane->radarParams;
        double maxRange = rparams.startRange + rparams.numGates * rparams.gateSpacing;
        if (maxRange < 0) {
          maxRange = _params.max_ring_range_km;
        }
        _drawRangeRingsHoriz(painter,
                             rparams.latitude,
                             rparams.longitude,
                             maxRange);
      }
    } else {
      _drawRangeRingsHoriz(painter,
                           plane->fhdr.proj_origin_lat,
                           plane->fhdr.proj_origin_lon,
                           _params.max_ring_range_km);
    }
  }
  
}

/*************************************************************************
 * _drawRangeRings()
 *
 * draw rings for polar type data fields
 */

void WorldPlot::_drawRangeRingsHoriz(QPainter &painter,
                                     double originLat,
                                     double originLon,
                                     double maxRangeKm)
{

  painter.save();

  // get origin (x, y) from (lat, lon)
  
  double originX, originY;
  _latlon2display(originLat, originLon, originX, originY);
  
  // Set the ring color

  QPen pen = painter.pen();
  pen.setWidth(0);
  pen.setColor(_params.range_rings_color);
  painter.setPen(_params.range_rings_color);

  QPainterPath path;

  // Draw rings

  double ringSpacing = _params.range_ring_spacing_km;
  int numRings = (int) (maxRangeKm / ringSpacing + 0.9);
  
  vector<double> labelX, labelY;
  for (int iring = 0; iring < numRings; iring++) {
    double ringRange = ringSpacing * (iring + 1);
    for (size_t iaz = 0; iaz < _azRingsSinVals.size(); iaz++) {
      double dx = ringRange * _azRingsSinVals[iaz];
      double dy = ringRange * _azRingsCosVals[iaz];
      double lat2, lon2;
      PJGLatLonPlusDxDy(originLat, originLon, dx, dy, &lat2, &lon2);
      double xx2, yy2;
      _latlon2display(lat2, lon2, xx2, yy2);
      QPointF point = getPixelPointF(xx2, yy2);
      if (iaz == 0) {
        path.moveTo(point);
      } else {
        path.lineTo(point);
      }
      if (iaz == 45 ||iaz == 135 || iaz == 225 || iaz == 315) {
        labelX.push_back(xx2);
        labelY.push_back(yy2);
      }
    } // iaz
  } // iring

  // Draw azimuth lines

  for (size_t iaz = 0; iaz < _azLinesSinVals.size(); iaz++) {
    QPointF origin = getPixelPointF(originX, originY);
    path.moveTo(origin);
    for (int iring = 0; iring < numRings; iring++) {
      double ringRange = ringSpacing * (iring + 1);
      double dx = ringRange * _azLinesSinVals[iaz];
      double dy = ringRange * _azLinesCosVals[iaz];
      double lat2, lon2;
      PJGLatLonPlusDxDy(originLat, originLon, dx, dy, &lat2, &lon2);
      double xx2, yy2;
      _latlon2display(lat2, lon2, xx2, yy2);
      QPointF point = getPixelPointF(xx2, yy2);
      path.lineTo(point);
    } // iring
  } // iaz

  painter.save();
  painter.drawPath(path);
  painter.restore();

  // Draw the labels
  
  QFont font = painter.font();
  font.setPointSizeF(_params.range_ring_label_font_size);
  painter.setFont(font);
  
  for (size_t ilabel = 0; ilabel < labelX.size(); ilabel++) {
    int ringNum = ilabel / 4;
    double range = (ringNum + 1) * ringSpacing;
    const string &labelStr = _scaledLabel.scale(range);
    drawTextCentered(painter, labelStr, labelX[ilabel], labelY[ilabel]);
  }

  // Draw the north-south and east-west lines through this ring centre,
  // out to its outer range, located like the rings themselves so they
  // stay centred in any display projection.

  painter.setPen(_params.range_rings_color);
  QPointF ends[4];
  const double dxs[4] = {0.0, 0.0, maxRangeKm, -maxRangeKm};
  const double dys[4] = {maxRangeKm, -maxRangeKm, 0.0, 0.0};
  for (int ii = 0; ii < 4; ii++) {
    double lat2, lon2, xx2, yy2;
    PJGLatLonPlusDxDy(originLat, originLon, dxs[ii], dys[ii], &lat2, &lon2);
    _latlon2display(lat2, lon2, xx2, yy2);
    ends[ii] = getPixelPointF(xx2, yy2);
  }
  painter.drawLine(ends[0], ends[1]);
  painter.drawLine(ends[2], ends[3]);

  painter.restore();
  
}

/////////////////////////////////////////////////////
// print

void WorldPlot::print(ostream &out)
  
{

  out << "================= WorldPlot properties ===================" << endl;

  out << "  _widthPixels        : " << _widthPixels << endl;
  out << "  _heightPixels       : " << _heightPixels << endl;
  out << "  _xPixOffset         : " << _xPixOffset << endl;
  out << "  _yPixOffset         : " << _yPixOffset << endl;
  out << "  _xMinWorld          : " << _xMinWorld << endl;
  out << "  _xMaxWorld          : " << _xMaxWorld << endl;
  out << "  _yMinWorld          : " << _yMinWorld << endl;
  out << "  _yMaxWorld          : " << _yMaxWorld << endl;
  out << "  _plotWidth          : " << _plotWidth << endl;
  out << "  _plotHeight         : " << _plotHeight << endl;
  out << "  _xMinPixel          : " << _xMinPixel << endl;
  out << "  _yMinPixel          : " << _yMinPixel << endl;
  out << "  _xMaxPixel          : " << _xMaxPixel << endl;
  out << "  _yMaxPixel          : " << _yMaxPixel << endl;
  out << "  _xPixelsPerWorld    : " << _xPixelsPerWorld << endl;
  out << "  _yPixelsPerWorld    : " << _yPixelsPerWorld << endl;
  out << "  _xMinWindow         : " << _xMinWindow << endl;
  out << "  _xMaxWindow         : " << _xMaxWindow << endl;
  out << "  _yMinWindow         : " << _yMinWindow << endl;
  out << "  _yMaxWindow         : " << _yMaxWindow << endl;

  out << "  _leftMargin         : " << _leftMargin << endl;
  out << "  _rightMargin        : " << _rightMargin << endl;
  out << "  _topMargin          : " << _topMargin << endl;
  out << "  _bottomMargin       : " << _bottomMargin << endl;
  out << "  _titleTextMargin    : " << _titleTextMargin << endl;
  out << "  _axisTextMargin     : " << _axisTextMargin << endl;
  out << "  _legendTextMargin   : " << _legendTextMargin << endl;
  out << "  _colorScaleWidth    : " << _colorScaleWidth << endl;
  out << "  _xAxisTickLen       : " << _xAxisTickLen << endl;
  out << "  _xNTicksIdeal       : " << _xNTicksIdeal << endl;
  out << "  _xSpecifyTicks      : " << _xSpecifyTicks << endl;
  out << "  _xTickMin           : " << _xTickMin << endl;
  out << "  _xTickDelta         : " << _xTickDelta << endl;
  out << "  _yAxisTickLen       : " << _yAxisTickLen << endl;
  out << "  _yNTicksIdeal       : " << _yNTicksIdeal << endl;
  out << "  _ySpecifyTicks      : " << _ySpecifyTicks << endl;
  out << "  _yTickMin           : " << _yTickMin << endl;
  out << "  _yTickDelta         : " << _yTickDelta << endl;
  out << "  _xAxisLabelsInside  : " << _xAxisLabelsInside << endl;
  out << "  _yAxisLabelsInside  : " << _yAxisLabelsInside << endl;
  out << "  _titleFontSize      : " << _titleFontSize << endl;
  out << "  _axisLabelFontSize  : " << _axisLabelFontSize << endl;
  out << "  _tickValuesFontSize : " << _tickValuesFontSize << endl;
  out << "  _legendFontSize     : " << _legendFontSize << endl;
  out << "  _titleColor         : " << _titleColor << endl;
  out << "  _axisLineColor      : " << _axisLineColor << endl;
  out << "  _axisTextColor      : " << _axisTextColor << endl;
  out << "  _gridColor          : " << _gridColor << endl;
  
  
  out << "==========================================================" << endl;

}
  
