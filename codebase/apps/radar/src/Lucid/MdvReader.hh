/* *=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=* */
/* ** Copyright UCAR (c) 1990 - 2016                                         */
/* ** University Corporation for Atmospheric Research (UCAR)                 */
/* ** National Center for Atmospheric Research (NCAR)                        */
/* ** Boulder, Colorado, USA                                                 */
/* ** BSD licence applies - redistribution and use in source and binary      */
/* ** forms, with or without modification, are permitted provided that       */
/* ** the following conditions are met:                                      */
/* ** 1) If the software is modified to produce derivative works,            */
/* ** such modified software should be clearly marked, so as not             */
/* ** to confuse it with the version available from UCAR.                    */
/* ** 2) Redistributions of source code must retain the above copyright      */
/* ** notice, this list of conditions and the following disclaimer.          */
/* ** 3) Redistributions in binary form must reproduce the above copyright   */
/* ** notice, this list of conditions and the following disclaimer in the    */
/* ** documentation and/or other materials provided with the distribution.   */
/* ** 4) Neither the name of UCAR nor the names of its contributors,         */
/* ** if any, may be used to endorse or promote products derived from        */
/* ** this software without specific prior written permission.               */
/* ** DISCLAIMER: THIS SOFTWARE IS PROVIDED "AS IS" AND WITHOUT ANY EXPRESS  */
/* ** OR IMPLIED WARRANTIES, INCLUDING, WITHOUT LIMITATION, THE IMPLIED      */
/* ** WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE.    */
/* *=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=* */
///////////////////////////////////////////////////////////////
// MdvReader.hh
//
// Field data object
//
// Mike Dixon, EOL, NCAR, P.O.Box 3000, Boulder, CO, 80307-3000, USA
//
// Dec 2024
//
///////////////////////////////////////////////////////////////
// METEROLOGICAL DATA record info - for each data field
///////////////////////////////////////////////////////////////

#ifndef MDV_READER_HH
#define MDV_READER_HH

#include <QObject>
#include <QMutex>
#include <QSet>
#include <QMetaType>

#include <memory>

#include <toolsa/DateTime.hh>
#include <toolsa/mem.h>
#include <Mdv/DsMdvx.hh>
#include <Mdv/MdvxField.hh>
#include <Mdv/MdvxRadar.hh>
#include <qtplot/ColorMap.hh>

#include "GlobalData.hh"
#include "Params.hh"

#include "LatLonBox.hh"
#include "WayPts.hh"
#include "FieldData.hh"

class MdvReader;
class ReadVolH;
class ReadVolV;
class QThread;

// Horizontal workers read one immutable request. MdvReader retains at most one
// newer pending request, replacing it as the display changes, so completion of
// a blocking MDV call always advances to the latest requested state.
//
// The request carries every input the worker needs, captured on the GUI
// thread when the request is made: the worker reads nothing from the
// MdvReader or GlobalData, which the GUI may change while it runs.

struct HorizReadRequest {
  DateTime midTime;
  DateTime requestTime;
  LatLonBox zoomBox;
  double vLevel = 0.0;
  double compositeMinHt = 0.0;
  double compositeMaxHt = 0.0;
  int page = 0;
  int generation = -1;
  int decimateResolution = 0;
  bool compositeMode = false;
  bool primaryDisplayField = false;
  bool requestTimeList = false;
  // read inputs
  string url;
  string fieldName;
  int gatherMode = 0;
  int searchMarginSecs = 0;
  time_t modelRunTime = 0;
  bool isForecast = false;
  bool clipToZoom = false;
  bool requestCompressedData = false;
  bool requestGzipCompression = false;
  bool debug = false;
  // time list inputs: the movie's time span, and the time-list serial
  // the list belongs to (see MdvReader::invalidateTimeList)
  time_t listStartTime = 0;
  time_t listEndTime = 0;
  time_t maxListSpanSecs = 0;
  int timeListSerial = 0;
};

// The worker's result: it owns the DsMdvx it read into, and is installed
// on the GUI thread by MdvReader::readDoneH.

struct HorizReadResult {
  int status = -1;
  int generation = -1;
  std::shared_ptr<DsMdvx> mdvx;
  bool timeListValid = false;
  vector<time_t> timeList;
};

using HorizReadResultPtr = std::shared_ptr<HorizReadResult>;
Q_DECLARE_METATYPE(HorizReadResultPtr)

// Vertical workers own both their request and result. Horizontal and vertical
// reads can therefore overlap without sharing their transient MDV state.

struct VertReadRequest {
  DateTime requestTime;
  string url;
  string fieldName;
  WayPts wayPts;
  int page;
  int generation;
  int gatherMode;
  int searchMarginSecs;
  time_t modelRunTime;
  bool isForecast;
  bool requestCompressedData;
  bool requestGzipCompression;
};

struct VertReadResult {
  int status;
  int page;
  int generation;
  string error;
  Mdvx::master_header_t mhdr;
  Mdvx::field_header_t fhdr;
  Mdvx::vlevel_header_t vhdr;
  vector<fl32> data;
  WayPts returnedWayPts;
  vector<Mdvx::vsect_segment_t> segments;
  double sampleSpacingKm;
  double totalLengthKm;
};

using VertReadResultPtr = std::shared_ptr<VertReadResult>;
Q_DECLARE_METATYPE(VertReadResultPtr)

class MdvReader : public QObject {

  Q_OBJECT

public:

  // constructor
  
  MdvReader(QObject* parent);

  // destructor

  ~MdvReader() override;

  // is the data valid?
  
  bool isValidH() const;
  bool isValidV() const;

  // The latest installed horizontal plane, kept after a failed or newer
  // request (check isValidH()); null before the first. Its data are
  // horizData() (gridded fields) or horizRgba() (images).

  HorizPlanePtr getHorizPlane() const { return _horizPlane; }
  const vector<fl32> &horizData() const;
  const vector<ui32> &horizRgba() const;

  // Is the installed horizontal plane an image (RGBA32 field)?

  bool isImage() const {
    return h_fhdr.encoding_type == Mdvx::ENCODING_RGBA32;
  }

  // Is the installed vertical section from an image field? Vertical
  // sections are not drawn for images, so their data are left empty.

  bool isImageV() const {
    return v_fhdr.encoding_type == Mdvx::ENCODING_RGBA32;
  }

  // Completion is reported by the horizontalReadComplete and
  // verticalReadComplete signals.

  // is the previous read busy

  bool getReadBusyH() { return _readBusyH; }

  // did the latest completed horizontal read fail?
  //
  // Set when a read fails, and cleared only when one succeeds (or is
  // served from the installed data), so it stays set while the next read
  // is in flight. The installed plane may then be from an older request,
  // so views draw nothing for the field rather than show stale data;
  // with no failure, the previous plane stays drawn until new data come.

  bool horizReadFailed() const { return _horizReadFailed; }

  // time list

  // A list being read when this is called belongs to the old time span:
  // the serial makes its result be discarded.
  void invalidateTimeList() {
    _timeListValid = false;
    ++_timeListSerial;
  }
  bool getTimeListValid() const { return _timeListValid; }
  const vector<time_t> &getTimeList() const { return _timeList; }
  
  // Get data for a horiz plane
  // This is implemented in a thread.
  // On error, isValidH is set to false.
  //
  // Returns the request's generation. Completion is always reported by
  // horizontalReadComplete, queued, even when the request is served from
  // the data already installed: the caller records the generation before
  // the signal can arrive.

  int requestHorizPlane(const DateTime &midTime,
                        double vLevel,
                        int page,
                        bool primaryDisplayField = false);

  int getHorizGeneration() const { return _horizGeneration; }
  int getHorizCompletedGeneration() const {
    return _horizCompletedGeneration;
  }
  void cancelHorizRequest(int generation);
  
  // Get data for a vert section

  int requestVertSection(const DateTime &midTime,
                         int page,
                         const WayPts &wayPts);

  // The latest installed section, kept after a failed or newer request
  // (check isValidV()); null before the first. Its data are vertData().

  VertSectionPtr getVertSection() const { return _vertSection; }
  const vector<fl32> &vertData() const;
  const WayPts &getVertWayPts() const;
  const vector<Mdvx::vsect_segment_t> &getVertSegments() const;
  double getVertSampleSpacingKm() const {
    return _vertSection ? _vertSection->sampleSpacingKm : 0.0;
  }
  double getVertTotalLengthKm() const {
    return _vertSection ? _vertSection->totalLengthKm : 0.0;
  }

  // the field's presentation settings, with a copy of its colour map

  FieldStyle fieldStyle() const;
  int getVertGeneration() const { return _vertGeneration; }
  int getVertCompletedGeneration() const {
    return _vertCompletedGeneration;
  }
  void cancelVertRequest(int generation);
  
  // get labels for legends
  
  string vlevelLabel() const;
  string fieldLabelHoriz() const;
  string fieldLabelVert() const;
  
  // public data members
  
  int plane; /* plane of data rendered in horiz visible area */
  int currently_displayed; /* flag indicating if field in field list */
  int auto_render; /* flag indicating html/ automatic rendering */
  // Keep the base fill independent from its optional line overlay so either
  // polygon or filled-contour rendering can carry the same contour lines.
  int render_method;
  bool overlay_line_contours;
  int composite_mode; /* Set to 1 to request a composite of this data field */
  int auto_scale; /* Set to 1 to map the data's dynamic range into the color scale */
  int num_display_pts; /* approx. number of data points to render */
  time_t last_collected; /* Unix time that data was loaded */
 
  int h_data_valid; /* 1 = Valid data pointer, 0 = invalid */
  int v_data_valid; /* 1 = Valid data pointer, 0 = invalid */

  int vert_type; /* TYPE of vertical grid - See Mdv/Mdvx_enums.hh */

  // double alt_offset; /* In native units - km/deg/sigma/pressure/etc */

  double detail_thresh_min; /* Grids are visible when distance (km) across */
  double detail_thresh_max; /* across the screen is between min and max */
  
  vector<vert_spacing_t> vert; // Holds min,cent and max for each plane.
  
  double ht_pixel; // Slope of function between elevation height and screen Y
  double y_intercept; // Intercept of function between elevation and screen Y
  
  /* Dynamic Values */
  double h_last_scale; /* Horizontal scale factor & bias to restore original value */
  double h_last_bias;
  // Store bad, missing and transform to determine whether to recompute the
  // horizontal color lookup.
  double h_last_missing;
  double h_last_bad;
  int h_last_transform;
  
  double v_last_scale; /* Vertical scale factor & bias to restore original value */
  double v_last_bias;
  // Store bad, missing and transform to determine whether to recompute the
  // vertical color lookup.
  double v_last_missing;
  double v_last_bad;
  int v_last_transform;
  
  double cscale_min; /* Range of data to display within chosen colorscale */
  double cscale_delta; 
  
  double overlay_min; /* Range of data to display as an overlaid field */
  double overlay_max; 
  
  double cont_low; /* contour lower limit */
  double cont_high; /* contour upper limit */
  double cont_interv; /* contour interval */
  
  double time_allowance; /* Valid while less than this number of minutes out of date */

  // A static layer (terrain, basemap) does not change with time: once
  // read, a request at another time reuses the installed data, and only
  // a change to the requested grid (level, zoom clipping, decimation)
  // reads again. Without this, every time step and movie frame re-read
  // the whole layer.
  bool staticLayer = false;
  // double time_offset; /* Offsets data requests by this amount - minutes*/
  
  string units_label_cols; /* units of columns- "km", etc */
  string units_label_rows; /* units of rows- "km", etc */
  string units_label_sects;/* units of sections- "mbar", etc */
  string vunits_label_cols;/* units of vert columns- "km", etc */
  string vunits_label_rows;/* units of vert rows- "km", etc */
  string vunits_label_sects;/* units of vert sections- "mbar", etc */

  string field_units; /* Units label of the data */
  string button_name; /* Field name for buttons, label, - "dbZ" etc - From Config file */
  string legend_name; /* name for legends , - "MHR" etc - From Config file */
  string field_label; /* field name, label, - "dbZ" etc - As reported by Data source */
  string url; /* server URL- mdvp:://host:port:dir */
  string color_file; /* color scale file name */
  
  // char field_units[LABEL_LENGTH]; /* Units label of the data */
  // char button_name[NAME_LENGTH];
  // Field name for buttons, label, - "dbZ" etc - From Config file.
  // char legend_name[NAME_LENGTH]; /* name for legends , - "MHR" etc - From Config file */
  // char field_label[NAME_LENGTH];
  // Field name, label, - "dbZ" etc - As reported by Data source.
  // char url[URL_LENGTH]; /* server URL- mdvp:://host:port:dir */
  // char color_file[NAME_LENGTH]; /* color scale file name */
  
  // vector<unsigned short> h_data; /* pointer to Horizontal int8 data */
  // vector<unsigned short> v_data; /* pointer to Vertical d int8 data */ 
  
  
  // time_list_t time_list; // A list of data times
  
  /* Dynamic - Depends on scale & bias factors */
  
  DateTime h_date; /* date and time stamp of latest data - Horiz */
  DateTime v_date; /* date and time stamp of latest data - Vert */
  
  MdvxProj proj; /* Pointer to projection class */
  
  // Headers of the installed horizontal plane, and of the vertical section

  Mdvx::master_header_t h_mhdr;
  Mdvx::field_header_t h_fhdr;
  Mdvx::vlevel_header_t h_vhdr;
  
  Mdvx::field_header_t ds_fhdr; // Data Set's Field header
  Mdvx::vlevel_header_t ds_vhdr; // Vertical height headers
  
  Mdvx::master_header_t v_mhdr;
  Mdvx::field_header_t v_fhdr;
  Mdvx::vlevel_header_t v_vhdr;

  // radar info if applicable

  MdvxRadar mdvxRadar;
  DsRadarParams radarParams;
  bool isRadar;

  // color scale
  
  LucidColorMap colorMap;

signals:
  void horizontalReadComplete(MdvReader *reader, int generation,
                              bool success);
  void verticalReadComplete(MdvReader *reader);

public slots:
  void readDoneH(HorizReadResultPtr result);
  void readDoneV(VertReadResultPtr result);

private:

  Params &_params;
  GlobalData &_gd;
  QObject &_lucid;
  
  mutable QMutex _statusMutex;

  bool _validH, _validV;

  // data read and returned

  // The worker returns a time list with its result; a successful
  // completion installs it with the grid, if the list was not invalidated
  // (its serial still current) while the read ran.
  bool _timeListValid;
  int _timeListSerial;
  vector<time_t> _timeList;
  bool _readBusyH;
  bool _horizReadFailed = false;
  int _horizGeneration;
  int _horizCompletedGeneration;

  HorizReadRequest _activeHRequest;
  bool _activeHRequestValid;
  HorizReadRequest _pendingHRequest;
  bool _pendingHRequestValid;
  HorizReadRequest _installedHRequest;
  bool _installedHRequestValid;

  // Horizontal MDV reads are performed by short-lived worker threads, each
  // owning its request and result. Keep track of every thread so
  // destruction can wait for them: their completion signals target this
  // object. A failed read is reported, not retried.

  QSet<QThread *> _readThreadsH;
  QSet<QThread *> _readThreadsV;
  bool _shuttingDown;

  VertSectionPtr _vertSection;
  HorizPlanePtr _horizPlane;
  int _vertGeneration;

  // One vertical read in flight per reader; a request made meanwhile waits
  // as the single pending one (a newer request replaces it). Reads share
  // one library lock, so starting each at once only queued threads behind
  // reads whose results would be discarded.
  bool _readBusyV = false;
  bool _pendingVRequestValid = false;
  VertReadRequest _pendingVRequest;
  int _vertCompletedGeneration;

  // private methods

  int _handleHorizReadDone(const HorizReadRequest &request,
                           const HorizReadResult &result);

  void _startReadVolH();
  void _startPendingHorizRequest();
  void _publishCachedHorizRequest(const HorizReadRequest &request);
  HorizReadRequest _createHorizReadRequest(const DateTime &midTime,
                                           double vLevel,
                                           int page,
                                           bool primaryDisplayField,
                                           int generation);
  bool _sameHorizDataRequest(const HorizReadRequest &lhs,
                             const HorizReadRequest &rhs) const;

  void _startReadVolV(const VertReadRequest &request);
  
  void _computeReqTime(const DateTime &midTime,
                       DateTime &reqTime);

  string _getFullUrl();
  
  string _getFieldName();

  void _setValidH(bool state);
  void _setValidV(bool state);

  void _getBoundingBox(double &min_lat, double &max_lat,
                       double &min_lon, double &max_lon);
  
  void _adjustBoundingBox(double lat, double lon,
                          double &minLat, double &maxLat,
                          double &minLon, double &maxLon);

  
};

// Worker for a horizontal-plane read. Like ReadVolV, it owns the complete
// request and emits an owned result, so it never touches the MdvReader.

class ReadVolH : public QObject {

  Q_OBJECT

public:

  explicit ReadVolH(const HorizReadRequest &request,
                    QObject *parent = nullptr);

public slots:
  void doRead();

signals:
  void readDone(HorizReadResultPtr result);

private:
  HorizReadRequest _request;

  void _setReadTimes(DsMdvx &mdvx) const;
  void _readTimeList(DsMdvx &mdvx, HorizReadResult &result) const;

};

// Worker for a vertical-section read.  It owns the complete request and emits
// an owned result; its lifetime is therefore independent of MdvReader.

class ReadVolV : public QObject {

  Q_OBJECT

public:

  explicit ReadVolV(const VertReadRequest &request,
                    QObject *parent = nullptr);

public slots:
  void doRead();

signals:
  void readDone(VertReadResultPtr result);

private:
  VertReadRequest _request;

};

#endif
