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
#ifndef VertView_HH
#define VertView_HH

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
#include <QPixmap>
#include <QTimer>
#include <QRubberBand>
#include <QPoint>
#include <QPointF>
#include <QTransform>

#include <Radx/RadxPlatform.hh>
#include <Radx/RadxVol.hh>
#include <radar/BeamHeight.hh>
#include <toolsa/DateTime.hh>

#include "GlobalData.hh"
#include "Params.hh"

#include "ClickReport.hh"
#include "ScaledLabel.hh"
#include "VsectionRoute.hh"
#include "WorldPlot.hh"
#include "MdvReader.hh" // VertSectionPtr, FieldStyle

// What VertView draws: a field's vertical section and the settings to
// draw it with, copied from the reader when the section is installed.

struct VertSectionDisplay {
  int fieldIndex = -1;
  // the reader's latest section (null before the first), and whether it
  // is the field's current data (false after a failed read)
  VertSectionPtr section;
  bool valid = false;
  FieldStyle style;
  string title; // the field's vertical-section label
  // The horizontal headers: the radar location when the section lacks
  // one, and whether the field is polar radar data.
  Mdvx::master_header_t hMhdr{};
  Mdvx::field_header_t hFhdr{};
};

// Widget for vertical display.

class DLL_EXPORT VertView : public QWidget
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
   * @param[in] params   TDRP parameters.
   */

  explicit VertView(QWidget* parent);

  /**
   * @brief Destructor.
   */

  virtual ~VertView();

  /**
   * @brief Configure the CartWidget for world coords
   */
  
  virtual void configureWorldCoords(int zoomLevel = 0);

  // set the route length
  
  void setRouteLengthKm(double val) { _routeLengthKm = val; }
  
  // Establish the requested time and route shared by recent field snapshots.
  // Field changes preserve this context; time and route changes replace it.

  void setFieldDataContext(time_t requestedTime,
                           const VsectionRoute &route);
  void clearFieldDataQueue();

  // Install a vertical section to draw. The view keeps the snapshot it is
  // given, not the reader, so a later request cannot change what is drawn
  // until the next setSection().

  void setSection(const VertSectionDisplay &display);

  // Immutable widget composites keep vertical playback synchronized with the
  // horizontal loop without retaining mutable MDV buffers for every frame.
  void clearMovieFrames(int frameCount);
  bool hasMovieFrame(int frameIndex) const;
  QImage movieFrameImage(int frameIndex) const;
  bool captureMovieFrame(int frameIndex);
  QImage captureImageWithoutInteractions();
  bool showMovieFrame(int frameIndex);
  void stopMoviePlayback();
  void setMovieInteractionActive(bool active);

  // render frame based on movie index
  
  /**
   * @brief Specify the background color.
   *
   * @param[in] color     The background color.
   *
   * @notes This method is not currently called anywhere.
   */

  void backgroundColor(const QColor &color);

  /**
   * @brief Capture an image of the display.
   *
   * @return Returns the image. The caller must delete it when finished
   *         with it.
   *
   * @notes This method is not currently called anywhere.
   */

  QImage *getImage();

  /**
   * @brief Capture a pixmap of the display.
   *
   * @return Returns the pixmap. The caller must delete it when finished
   *         with it.
   *
   * @notes This method is not currently called anywhere.
   */

  QPixmap *getPixmap();
		      
  /**
   * @brief Get the aspect ratio of the display.
   *
   * @return Returns the aspect ratio of the display.
   */

  // get zooms
  
  const WorldPlot getZoomWorld() const { return _zoomWorld; }
  const vector<WorldPlot> getSavedZooms() const { return _savedZooms; }

 signals:

  ////////////////
  // Qt signals //
  ////////////////

  void clickReportAvailable(const ClickReport &report);

  // The view was zoomed in: the window can enable its unzoom action.
  void unzoomAvailable(bool available);
  
  //////////////
  // Qt slots //
  //////////////

 public slots:

  /**
   * @brief Reset the view to unzoomed.
   */

  void unzoomView();

  /**
   * @brief Clear the data in the view.
   */

  void clear();

  /*************************************************************************
   * refresh()
   */
  
  void refresh();

  // Set the wind layers (ready ones only) and the terrain section (null:
  // none) drawn over the section. With redraw, only that overlay is
  // rebuilt: the gridded section cache, which may hold filled contours,
  // stays valid. Without, the new state is drawn at the next redraw.
  void setWinds(const vector<VertWindLayerDisplay> &layers,
                bool redraw = true);
  void setTerrain(const VertSectionPtr &terrain, bool redraw = true);

  // paint event

  void paintEvent(QPaintEvent *event);

  // Replace the presentation settings (colour map, render method,
  // contours) of the field shown, after an edit; other fields are ignored.

  void setSectionStyle(int fieldIndex, const FieldStyle &style);

  /**
   * @brief go back to prev zoom
   */

  void zoomBackView();

  /**
   * @brief Set height and distance grid visibility independently.
   *
   * @param[in] enabled   True to show them, false otherwise.
   */

  void setHeightGrid(const bool enabled);
  void setDistanceGrid(const bool enabled);

  // Replace the unzoomed vertical range and discard zooms based on the old
  // range. These values apply to height-coordinate sections; other native
  // vertical coordinates continue to use the limits returned with the data.

  void setHeightRange(double minHeightKm, double maxHeightKm);

  // Control the horizontal reference line for the level selected in the
  // main plan view. The initial implementation treats the value as km.

  void setSelectedHorizHeight(double heightKm);
  void setPlotSelectedHorizHeight(bool enabled);

  // Enable or disable the transient value displayed at the cursor.

  void setShowValue(bool enabled);

 protected:

  ///////////////////////
  // Protected members //
  ///////////////////////

  /**
   * @brief Parent widget.
   */

  QWidget *_parent;

  Params &_params;

  // Movie build or playback is active: canvas interaction is blocked.
  // Set by the owner through setMovieInteractionActive().

  bool _movieActive;

  // route length
  
  double _routeLengthKm;

  // Unzoomed height limits for sections using height as their vertical
  // coordinate. They are initialized from TDRP and may be changed at runtime.

  double _minHeightKm;
  double _maxHeightKm;
  double _xGridSpacing;
  double _yGridSpacing;

  /**
   * @brief Pointers to all of the active beams are saved here.
   */

  BeamHeight _beamHt;

  /**
   * @brief The brush for the background.
   */

  QBrush _backgroundBrush;

  /**
   * @brief Independent visibility for horizontal height and vertical distance lines.
   */
  
  bool _heightGridEnabled;
  bool _distanceGridEnabled;

  /**
   * @brief This will create labels wiith nicely scaled values and
   *        approriate units.
   */

  ScaledLabel _scaledLabel;

  /**
   * @brief Rubber band for zooming.
   */

  QRubberBand *_rubberBand;

  /**
   * @brief The rubber band origin.
   */

  QPoint _rubberBandOrigin;

  /**
   * @brief Last X,Y location of the mouse during mouse move events; used for
   *        panning.
   */

  bool _pointClicked;
  bool _haveClickLocation;
  bool _leftDragActive;
  int _mousePressX, _mousePressY;
  int _mouseReleaseX, _mouseReleaseY;
  int _zoomCornerX, _zoomCornerY;
  
  /**
   * @brief Location world of the latest click point.
   */
  
  double _worldPressX, _worldPressY;
  double _worldReleaseX, _worldReleaseY;
  double _clickDistanceKm, _clickVerticalCoord;

  /**
   * @brief The width of the color scale
   */

  int _colorScaleWidth;
  
  /**
   * @brief The full window rendering dimensions.  These are different for
   *        PPI windows and RHI windows.
   */

  QTransform _fullTransform;
  WorldPlot _fullWorld;
  
  /**
   * @brief The window to use for rendering.  This is where the zoom is
   *        implemented.
   */

  bool _isZoomed;
  QTransform _zoomTransform;
  WorldPlot _zoomWorld;
  vector<WorldPlot> _savedZooms;

  // Current gridded MDV vertical section (see VertSectionDisplay).
  // _section may be kept from before a failed read; _sectionValid says
  // whether it is the field's current data.

  int _sectionFieldIndex;
  VertSectionPtr _section;
  bool _sectionValid;
  FieldStyle _sectionStyle;
  string _sectionTitle;
  Mdvx::master_header_t _sectionHMhdr{};
  Mdvx::field_header_t _sectionHFhdr{};

  // Wind and terrain overlays, pushed by the owner (setWinds, setTerrain).
  vector<VertWindLayerDisplay> _winds;
  VertSectionPtr _terrain;
  string _verticalUnits;

  // Value reporting owns immutable copies because an MdvReader may publish a
  // later request while the field remains in the recent-field list.

  struct VertFieldSnapshot {
    int fieldIndex = -1;
    string fieldName;
    string units;
    string verticalUnits;
    Mdvx::master_header_t mhdr;
    Mdvx::field_header_t fhdr;
    Mdvx::vlevel_header_t vhdr;
    VertSectionPtr section; // shared data, not a copy
    vector<QPointF> route;
    double totalLengthKm = 0.0;
    bool polarRhi = false;
    bool radarAltitudeValid = false;
    double radarAltitudeKm = 0.0;
  };

  deque<VertFieldSnapshot> _fieldDataQueue;
  bool _fieldDataContextValid;
  time_t _fieldDataTime;
  vector<QPointF> _fieldDataRoute;

  // Contour construction is substantially more expensive than the axes and
  // interactive overlays. Cache the data layer until its data or transform
  // changes so mouse tracking does not regenerate contour geometry.

  QPixmap _sectionPixmap;
  bool _sectionPixmapDirty;
  QPixmap _windsPixmap;
  bool _windsPixmapDirty;
  QPixmap _terrainPixmap;
  bool _terrainPixmapDirty;
  vector<QImage> _movieFrames;
  int _playbackFrameIndex;
  bool _suppressInteractionGraphics;

  bool _showValue;
  bool _mouseValueVisible;
  int _mouseValueX, _mouseValueY;
  string _mouseValueText;

  bool _plotSelectedHorizHeight;
  double _selectedHorizHeightKm;
  vector<QPointF> _selectedHorizHeightCurve;

  struct SectionSample {
    double distanceKm = 0.0;
    double verticalCoord = 0.0;
    double latitude = 0.0;
    double longitude = 0.0;
    double value = 0.0;
  };
  
  ///////////////////////
  // Protected methods //
  ///////////////////////

  /**
   * @brief Render the rings and grid. The current value of _ringsGridColor
   *        will be used for the color.
   *
   * @param[in] painter    Painter to use for rendering.
   */

  void _drawSection(QPainter &painter);
  void _drawSectionCells(QPainter &painter);
  void _drawPolarRhiCells(QPainter &painter);
  bool _drawSectionContours(QPainter &painter);
  void _drawSectionContourLines(QPainter &painter);
  void _drawWinds(QPainter &painter);
  void _drawTerrain(QPainter &painter);
  vector<double> _computeVerticalEdges() const;
  bool _isPolarRhi() const;
  bool _buildPolarRhiCorners(vector<QPointF> &corners) const;
  void _saveFieldDataToQueue(int fieldIndex, const VertSectionPtr &section);
  bool _getSectionCoordinates(int mouseX, int mouseY,
                              SectionSample &sample) const;
  bool _sampleFieldValue(const VertFieldSnapshot &field,
                         SectionSample &sample) const;
  bool _samplePolarRhiValue(const VertFieldSnapshot &field,
                            SectionSample &sample) const;
  bool _fieldCoordinatesCompatible(const VertFieldSnapshot &field) const;
  bool _fieldRouteCompatible(const VertFieldSnapshot &field) const;
  vector<ClickReportField> _getFieldValues(double distanceKm,
                                            double verticalCoord) const;
  bool _sampleSection(int mouseX, int mouseY,
                      SectionSample &sample) const;
  bool _routeLocation(double distanceKm, double &latitude,
                      double &longitude) const;
  void _updateMouseValue(int mouseX, int mouseY);
  void _updateClickReport();
  void _drawMouseValue(QPainter &painter);
  ClickReport _createClickReport(const SectionSample &sample) const;

  // Build polar-radar beam heights in section-world coordinates only when
  // the section or selected elevation changes. Repaints then only transform
  // and draw the cached curve.

  void _rebuildSelectedHorizHeightCurve();
  void _drawSelectedHorizHeight(QPainter &painter);
  bool _getRadarLocation(double &latitude, double &longitude,
                         double &altitudeKm) const;

  void _drawOverlays(QPainter &painter);
  void _drawLegends(QPainter &painter);
  // Image (RGBA) fields have no vertical section; say so in the plot.
  void _drawImageMessage(QPainter &painter);

  /**
   * @brief Initialize the full window transform to use for the widget.
   *
   * @param[in] window    The full window to use for the widget.
   */

  void _setTransform(const QTransform &transform);

  /**
   * @brief Determine a ring spacing which will give even distances, and
   *        fit a reasonable number of rings in the display.
   *
   * @return Returns the ring spacing in kilometers.
   */

  virtual void _setGridSpacing();
  double _getSpacing(double range, int pixelExtent);

  // overide refresh images

  virtual void _refreshImages();

  /////////////////////////////////
  // Overridden QtWidget methods //
  /////////////////////////////////

  /**
   * @brief Capture mouse move event for panning/zooming.
   *
   * @param[in] event   The mouse event.
   */

  virtual void mouseMoveEvent(QMouseEvent* event);

  /**
   * @brief Capture mouse press event which signals the start of
   *        panning/zooming.
   *
   * @param[in] event    The mouse press event.
   */

  virtual void mousePressEvent(QMouseEvent* event);

  /**
   * @brief Capture mouse release event which signals the start of
   * panning/zooming.
   *
   * @param[in] event    The mouse event.
   */

  virtual void mouseReleaseEvent(QMouseEvent* event);

  // Remove the transient value overlay when the cursor leaves the canvas.

  void leaveEvent(QEvent *event) override;

  /**
   * @brief Handle a resize event. A timer is used to prevent refreshes until
   *        the resize is finished.
   *
   * @brief event   The resize event.
   */

  virtual void resizeEvent(QResizeEvent * event);

  // reset the world coords

  void _resetWorld(int width, int height);

};

#endif
