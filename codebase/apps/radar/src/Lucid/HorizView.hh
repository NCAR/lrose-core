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
#ifndef HorizView_HH
#define HorizView_HH

#ifndef DLL_EXPORT
#ifdef WIN32
#ifdef QT_PLUGIN
#define DLL_EXPORT __declspec(dllexport)
#else
#define DLL_EXPORT __declspec(dllimport)
#endif
#else
#define DLL_EXPORT
#endif
#endif

#include <string>
#include <vector>
#include <deque>

#include <QDialog>
#include <QWidget>
#include <QResizeEvent>
#include <QImage>
#include <QTimer>
#include <QRubberBand>
#include <QPoint>
#include <QTransform>
#include <QPixmap>

#include <Radx/RadxPlatform.hh>
#include <Radx/RadxVol.hh>

#include <Mdv/MdvxProj.hh>

#include "GlobalData.hh"
#include "Params.hh"
#include "ClickReport.hh"

#include "ScaledLabel.hh"
#include "TimeControl.hh" // TimelineFrame
#include "WorldPlot.hh"
#include "XyBox.hh"
#include "VsectionRoute.hh"
#include "TitanOptions.hh"
#include "TitanSelection.hh"

#include <memory>

class TitanSnapshot;

class VertView;
class QLabel;

// Widget representing a horizontal view

class DLL_EXPORT HorizView : public QWidget
{
  // must include this if you use Qt signals/slots
  Q_OBJECT

 public:

  ////////////////////
  // Public methods //
  ////////////////////

  /**
   * @brief Constructor.
   *
   * @param[in] parent   Parent widget.
   *
   * The view holds no reference to GuiManager: the owner pushes display
   * state in (selected field, maps, movie state, render frame), and the
   * view reports user actions through signals.
   */

  explicit HorizView(QWidget* parent);

  // Destructor.

  virtual ~HorizView();

		      
  // zooms
  
  const WorldPlot *getZoomWorld() const { return _zoom; }
  const vector<WorldPlot> &getCustomZooms() const { return _customZooms; }
  int getZoomIndex() const { return _zoomLevel; }
  void clearCustomZooms() { _customZooms.clear(); }
  void setZoomIndex(int zoomIndex);
  bool checkForZoomChange();
  
  // show values

  void setShowValue(bool state);

  // Retain recent fields only while they describe the same requested data
  // plane. Presentation changes do not alter this context.

  void setFieldDataContext(time_t requestedTime, double requestedLevel);

  // Replace the displayed section path with the geometry accepted or
  // adjusted by the MDV server. The user's request is retained by GuiManager.

  void setVsectionRoute(const VsectionRoute &route);
  void setVsectionRouteVisible(bool visible);
  
  // The method that is called when a repaint event is triggered.

  void paintEvent(QPaintEvent *event);
  
  // render new data for this field and timeline frame

  void triggerGridRendering(int fieldNum, int frameIndex,
                            const TimelineFrame &frame);
  void setRenderFrame(int frameIndex, const TimelineFrame &frame);

  // display state pushed by the owner

  void setSelectedField(int fieldNum) { _selectedField = fieldNum; }
  void setMapsEnabled(bool enabled) { _mapsEnabled = enabled; }

  // Rerender retained data after a display-only field setting changes.

  void rerenderGrid();

  void rerenderMaps();
  void rerenderProducts();

  // Draw only products whose snapshot answers the current request (for an
  // automatic image), or all installed products (the default, so the
  // display keeps a product while its next request is in flight).
  void setCurrentProductsOnly(bool currentOnly);
  void rerenderWinds();

  // The TITAN storms and tracks to draw, how, and the selected track
  // (pushed by the owner when TitanManager's data, options or
  // selection change). A null snapshot draws nothing. The layer is
  // drawn for the rendered frame.
  void setTitanLayer(std::shared_ptr<const TitanSnapshot> snapshot,
                     const TitanDisplayOptions &options,
                     const TitanSelection &selection);

  void clearMovieFrames(int frameCount);
  bool hasMovieFrame(int frameIndex) const;
  QImage movieFrameImage(int frameIndex) const;
  bool captureMovieFrame(int frameIndex);
  QImage captureImageWithoutInteractions();
  bool showMovieFrame(int frameIndex);
  void stopMoviePlayback();
  void setMovieInteractionActive(bool active);
  
  void setFont();

  // clear the field data queue
  
  void clearFieldDataQueue();

  ////////////////
  // Qt signals //
  ////////////////

 signals:
 
  void clickReportAvailable(const ClickReport &report);
  void verticalRouteCompleted(const VsectionRoute &route);

  // The TITAN layer was drawn for this scan of the snapshot (-1:
  // none), each time it is drawn.
  void titanScanRendered(int scanIndex);

  // A click picked this TITAN storm (day index in the snapshot, storm
  // index in the day), with click selection on.
  void titanStormPicked(int iday, qint64 stormIndex);

  // The zoom or display transform changed: new data are needed. The
  // change is also recorded for checkForZoomChange().
  void zoomChanged();

  // Grid or range-ring display settings changed: new data are needed.
  void overlaysChanged();

  // The view zoomed in: the unzoom actions can be enabled.
  void unzoomAvailable(bool available);

  // An interaction was refused because a movie is active.
  void movieInteractionBlocked();

  //////////////
  // Qt slots //
  //////////////

 public slots:

  // Select whether a right-button drag completes the vertical section.

  void setSingleSegmentVsection(bool enabled);
   
  // go back to prev zoom

  void zoomBackView();

  // unzoom all the way

  void zoomOutView();

  // Resize the window.

  void resize(const int width, const int height);

  // Set grids visibility.

  void setGrids(const bool enabled);

  // Set fixed ring visibility.

  void setRingsFixed(const bool enabled);

  // Set data-driven ring visibility.
  
  void setRingsDataDriven(const bool enabled);
  
  // Clear the data in the view.

  void clear();

 protected:

  ///////////////////////
  // Protected members //
  ///////////////////////

  QWidget *_parent;

  Params &_params;
  GlobalData &_gd;

  // color scale

  int _colorScaleWidth;
  
  // flags for controlling rendering

  int _renderFrameIndex;
  int _renderFramePage;
  
  bool _zoomChanged;
  bool _zoomRequestPending;
  bool _sizeChanged;
  bool _gridsReady;
  bool _mapsReady;
  // Movie frames are complete widget composites owned by this view. Keeping
  // playback independent of live WorldPlot layers prevents later retrievals
  // from mutating frames that have already been built.
  vector<QImage> _movieFrames;
  int _playbackFrameIndex;
  
  // Display state pushed by the owner: the field selected for display,
  // whether maps are shown, and whether a movie is active (canvas
  // interaction blocked).

  int _selectedField;
  bool _mapsEnabled;
  bool _movieActive;
  bool _currentProductsOnly;

  // The timeline frame of the rendered data, valid after setRenderFrame().

  bool _renderFrameValid;
  TimelineFrame _renderFrame;

  // The TITAN layer: its inputs, as pushed by setTitanLayer(), and its
  // image, drawn by _renderTitan() for the rendered frame. The
  // snapshot is shared, read only, with TitanManager.

  std::shared_ptr<const TitanSnapshot> _titanSnapshot;
  TitanDisplayOptions _titanOptions;
  TitanSelection _titanSelection;
  int _titanScan = -1;   // the scan the layer was last drawn for
  QImage _titanImage;

  // Class to create labels wiith nicely scaled values and approriate units.
  
  ScaledLabel _scaledLabel;

  // show values

  bool _showValue;
  bool _mouseValueVisible;
  int _mouseValueX, _mouseValueY;
  string _mouseValueText;
  
  // show click point
  // Last X,Y location of the mouse during mouse move events; used for
  // panning.

  bool _pointClicked;
  bool _haveClickLocation;
  int _mousePressX, _mousePressY;
  int _mouseReleaseX, _mouseReleaseY;
  int _zoomCornerX, _zoomCornerY;

  // Preserve the normalized button for the lifetime of a gesture so changing
  // modifiers during a drag cannot change the selected interaction.

  Qt::MouseButton _activeMouseButton;
  bool _panPreviewActive;
  int _panPreviewX, _panPreviewY;

  // Synchronous image capture retains configured overlays while omitting
  // momentary mouse gestures and reports from the published output.
  bool _suppressInteractionGraphics;

  // Route coordinates remain in display-world and geographic space so the
  // selected section continues to line up after a zoom, pan or resize.

  VsectionRoute _vsectionRoute;
  bool _vsectionRouteEditing;
  bool _vsectionRouteVisible;
  int _vsectionPreviewX, _vsectionPreviewY;
  
  // Location world of the latest click point.
  
  double _worldPressX, _worldPressY;
  double _worldReleaseX, _worldReleaseY;
  double _worldClickX, _worldClickY;
  double _worldClickLat, _worldClickLon;
  
  // Rubber band for zooming.

  QRubberBand *_rubberBand;
  
  // zooms

  WorldPlot *_zoom;
  vector<WorldPlot> _definedZooms;
  vector<WorldPlot> _customZooms;
  int _zoomLevel;
  
  // projection

  MdvxProj _proj;

  // Each entry is an immutable rendering-time snapshot. Configured field
  // identity, rather than the MDV field name, distinguishes sources which
  // expose identically named fields.

  struct HorizFieldSnapshot {
    int fieldIndex = -1;
    string fieldName;
    Mdvx::master_header_t mhdr;
    Mdvx::field_header_t fhdr;
    Mdvx::vlevel_header_t vhdr;
    MdvxProj proj;
    // shared data, not a copy: plane->fl32Data, or plane->rgba32Data for
    // image (RGBA32) fields
    HorizPlanePtr plane;
  };

  deque<HorizFieldSnapshot> _fieldDataQueue;
  bool _fieldDataContextValid;
  time_t _fieldDataTime;
  double _fieldDataLevel;

  ///////////////////////
  // Protected methods //
  ///////////////////////

  // Capture mouse move event for panning/zooming.

  virtual void mouseMoveEvent(QMouseEvent* event) override;

  // Remove the transient value overlay when the cursor leaves the canvas.

  virtual void leaveEvent(QEvent* event) override;

  // Capture mouse press event which signals the start of
  // panning/zooming.

  virtual void mousePressEvent(QMouseEvent* event) override;

  // Capture mouse release event which signals the start of
  // panning/zooming.

  virtual void mouseReleaseEvent(QMouseEvent* event) override;

  // In multi-segment mode, a double right-click completes the current route.

  virtual void mouseDoubleClickEvent(QMouseEvent* event) override;

  // Escape cancels route construction; Backspace removes its last point.

  virtual void keyPressEvent(QKeyEvent* event) override;

  // Handle a resize event. A timer is used to prevent refreshes until
  // the resize is finished.

  virtual void resizeEvent(QResizeEvent * event) override;

  // render the grid data

  void _renderGrids();

  void _renderProducts();
  void _renderTitan();
  void _renderWinds();
  
  // render the maps
  
  void _renderMaps();
  
  // initialize horiz projection

  void _initProjection();

  // initialize zooms

  void _initZooms();
  void _updateGlobalCurrentZoom();
  
  // init world plot
  
  void _initWorld(WorldPlot &world, const string &name);

  // grid rendering
  
  int _controlRenderGrid(int page);
  
  int _renderFieldGrid(MdvReader *mr);

  // save field data to queue

  void _saveFieldDataToQueue(int fieldNum);

  // update the transient data-value overlay for a cursor position

  void _updateMouseValue(int mouseX, int mouseY);

  // sample all cached fields at a geographic location

  vector<ClickReportField> _getFieldValues(double lat, double lon) const;

  // refresh the report for the latest click from the current field queue

  void _updateClickReport(bool fromClick = false);

  // draw the transient data-value overlay

  void _drawMouseValue(QPainter &painter);
  void _drawNoDataMessage(QPainter &painter, const string &label);

  void _drawPickedProduct(QPainter &painter);
  void _updateProductPick(int mouseX, int mouseY);
  void _updateMouseTracking();

  // edit and draw the vertical-section route

  bool _appendVsectionRoutePoint(int mouseX, int mouseY);
  void _cancelVsectionRoute();
  void _completeVsectionRoute();
  void _drawVsectionRoute(QPainter &painter);

  // pan the current view by a completed middle-button drag

  void _panView(int mouseReleaseX, int mouseReleaseY);
  void _markZoomChanged();

  // debug prints
  
  void _printNow(int ndecimals, ostream &out);

};


#endif
