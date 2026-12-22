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
// MdvReader.cc
//
// Field data object
//
// Mike Dixon, EOL, NCAR, P.O.Box 3000, Boulder, CO, 80307-3000, USA
//
// Dec 2024
//
///////////////////////////////////////////////////////////////

#include "MdvReader.hh"
#include "TimeControl.hh"

#include <algorithm>
#include <cmath>
#include <QCoreApplication>
#include <QThread>
#include <QObject>
#include <QDebug>
#include <QMutexLocker>
#include <QTimer>

#include <toolsa/str.h>
#include <toolsa/pjg.h>

namespace {

// The NetCDF/HDF5 libraries used by Radx on this platform are not built for
// concurrent access.  All MdvReader instances share this lock so horizontal
// and vertical workers cannot enter those libraries at the same time.

QMutex mdvLibraryReadMutex;

// Colour scales, contours and cursor values are all in linear units, as in
// CIDD, whose colour lookup applied exp() to LOG-stored values. Convert a
// LOG field once, here, so no consumer has to remember the transform.
// transform2Linear() skips only the missing value, so bad values become
// missing first; Lucid draws and reports the two alike.

int toLinear(MdvxField &field)
{
  const Mdvx::field_header_t &fhdr = field.getFieldHeader();
  if (fhdr.transform_type != Mdvx::DATA_TRANSFORM_LOG ||
      fhdr.encoding_type != Mdvx::ENCODING_FLOAT32) {
    return 0;
  }
  const fl32 missing = fhdr.missing_data_value;
  const fl32 bad = fhdr.bad_data_value;
  fl32 *vals = (fl32 *) field.getVol();
  const size_t nn = field.getVolLen() / sizeof(fl32);
  for (size_t ii = 0; ii < nn; ii++) {
    if (vals[ii] == bad || !std::isfinite(vals[ii])) {
      vals[ii] = missing;
    }
  }
  return field.transform2Linear();
}

}

///////////////////////////////////////////////////////////////
// retain the loaded range for later interactive reset

bool LucidColorMap::saveOriginalRange()
{
  _originalRangeSet = false;
  if (_entries.empty()) {
    return false;
  }

  const double rangeMin = _entries.front().minVal;
  const double rangeMax = _entries.back().maxVal;
  if (!std::isfinite(rangeMin) || !std::isfinite(rangeMax) ||
      rangeMax <= rangeMin) {
    return false;
  }

  _originalRangeMin = rangeMin;
  _originalRangeMax = rangeMax;
  _originalRangeSet = true;
  return true;
}

///////////////////////////////////////////////////////////////
// rescale color boundaries without imposing equal intervals

bool LucidColorMap::rescaleRange(double rangeMin, double rangeMax)
{
  if (_entries.empty() || !std::isfinite(rangeMin) ||
      !std::isfinite(rangeMax) || rangeMax <= rangeMin) {
    return false;
  }

  const double oldMin = _entries.front().minVal;
  const double oldMax = _entries.back().maxVal;
  const double oldRange = oldMax - oldMin;
  if (!std::isfinite(oldMin) || !std::isfinite(oldMax) || oldRange <= 0.0) {
    return false;
  }

  // Normally captured immediately after the map is loaded, this fallback
  // also preserves reset behavior if another initialization path is added.
  if (!_originalRangeSet) {
    _originalRangeMin = oldMin;
    _originalRangeMax = oldMax;
    _originalRangeSet = true;
  }

  const double newRange = rangeMax - rangeMin;
  const auto rescaleValue = [oldMin, oldRange, rangeMin, newRange]
                            (double value) {
    return rangeMin + ((value - oldMin) / oldRange) * newRange;
  };

  // Apply one affine transform to every boundary.  This preserves unequal
  // color widths, gaps, and overlaps as fractions of the complete scale.
  for (CmapEntry &entry : _entries) {
    entry.minVal = rescaleValue(entry.minVal);
    entry.maxVal = rescaleValue(entry.maxVal);
  }
  for (CmapLabel &label : _specifiedLabels) {
    label.value = rescaleValue(label.value);
  }

  _rangeMin = rangeMin;
  _rangeMax = rangeMax;
  _range = newRange;
  _useLog10ForLut = false;
  _loadTransitions();
  _computeLut();
  return true;
}

///////////////////////////////////////////////////////////////
// restore the endpoints captured when the map was loaded

bool LucidColorMap::resetRange()
{
  if (!_originalRangeSet) {
    return false;
  }
  return rescaleRange(_originalRangeMin, _originalRangeMax);
}

///////////////////////////////////////////////
// constructor

MdvReader::MdvReader(QObject* parent) :
        QObject(parent),
        _params(Params::Instance()),
        _gd(GlobalData::Instance()),
        _lucid(*parent)
{
  
  // initialize
  
  plane = 0;
  currently_displayed = 0;
  auto_render = 0;
  render_method = 0;
  overlay_line_contours = false;
  composite_mode = 0;
  auto_scale = 0;
  use_landuse = 0;
  num_display_pts = 0;
  last_collected = 0;
  h_data_valid = 0;
  v_data_valid = 0;
  vert_type = 0;
  detail_thresh_min = 0.0;
  detail_thresh_max = 0.0;
  
  ht_pixel = 0.0;
  y_intercept = 0.0;
  
  h_last_scale = 0.0;
  h_last_bias = 0.0;
  h_last_missing = 0.0;
  h_last_bad = 0.0;
  h_last_transform = 0;
  v_last_scale = 0.0;
  v_last_bias = 0.0;
  v_last_missing = 0.0;
  v_last_bad = 0.0;
  v_last_transform = 0;
  
  cscale_min = 0.0;
  cscale_delta = 0.0;
  overlay_min = 0.0;
  overlay_max = 0.0;
  cont_low = 0.0;
  cont_high = 0.0;
  cont_interv = 0.0;
  
  time_allowance = 0.0;
  
  h_date.setToNever();
  v_date.setToNever();
  
  MEM_zero(h_mhdr);
  MEM_zero(h_fhdr);
  MEM_zero(h_vhdr); 
  
  MEM_zero(ds_fhdr);
  MEM_zero(ds_vhdr);
  
  MEM_zero(v_mhdr);
  MEM_zero(v_fhdr);
  MEM_zero(v_vhdr);

  isRadar = false;
  
  _validH = false;
  _validV = false;

  _timeListValid = false;
  _timeListSerial = 0;
  _readBusyH = false;
  _horizGeneration = 0;
  _horizCompletedGeneration = -1;
  _activeHRequestValid = false;
  _pendingHRequestValid = false;
  _installedHRequestValid = false;
  _vertGeneration = 0;
  _vertCompletedGeneration = -1;

  qRegisterMetaType<HorizReadResultPtr>("HorizReadResultPtr");
  qRegisterMetaType<VertReadResultPtr>("VertReadResultPtr");

  // Use a Qt timer for retries so the MdvReader remains responsive between
  // attempts. The active request remains immutable across retries; any newer
  // display request replaces the single pending slot and cancels this timer.

  _retryCountH = 0;
  _shuttingDown = false;
  _retryTimerH = new QTimer(this);
  _retryTimerH->setSingleShot(true);
  connect(_retryTimerH, &QTimer::timeout, this, [this]() {
    if (!_shuttingDown && !_readBusyH) {
      _startReadVolH();
    }
  });

}

////////////////////////////////////////////////
// destructor

MdvReader::~MdvReader()
{
  _shuttingDown = true;
  _retryTimerH->stop();

  // Each worker owns its request and result, but its completion signal
  // targets this reader. Wait for every blocking call to return before the
  // reader goes; the configured MDV timeout bounds this shutdown wait.

  const QSet<QThread *> threads = _readThreadsH;
  for (QThread *thread : threads) {
    disconnect(thread, nullptr, this, nullptr);
    thread->requestInterruption();
    thread->quit();
  }
  for (QThread *thread : threads) {
    thread->wait();
    delete thread;
  }
  _readThreadsH.clear();

  // Vertical workers own their request and result, but their completion
  // signals still target this object.  Wait for them so shutdown cannot leave
  // a live thread behind after Qt has torn down the receiver.

  const QSet<QThread *> vertThreads = _readThreadsV;
  for (QThread *thread : vertThreads) {
    disconnect(thread, nullptr, this, nullptr);
    thread->requestInterruption();
    thread->quit();
  }
  for (QThread *thread : vertThreads) {
    thread->wait();
    delete thread;
  }
  _readThreadsV.clear();
}

/**********************************************************************
 * REQUEST_HORIZ_DATA_PLANE: Get data for a plane
 * This is implemented in a thread.
 * On error, isValidH is set to false.
 */

int MdvReader::requestHorizPlane(const DateTime &midTime,
                                 double vLevel,
                                 int page,
                                 bool primaryDisplayField)
{
  const int generation = ++_horizGeneration;
  const HorizReadRequest request = _createHorizReadRequest(
    midTime, vLevel, page, primaryDisplayField, generation);

  // A new display request supersedes retry policy for the previous state.
  // Installed data remains intact, but is not advertised as current until the
  // new request either reuses that exact cache key or installs a fresh result.
  _retryTimerH->stop();
  _retryCountH = 0;
  _setValidH(false);
  h_data_valid = 0;
  
  if(_gd.debug1) {
    cerr << "=====>>> MdvReader::requestHorizPlane()" << endl;
    cerr << "   midTime: " << midTime.asString(0) << endl;
    cerr << "   vLevel: " << vLevel << endl;
    cerr << "   page: " << page << endl;
  }
  
  if (!_readBusyH && _installedHRequestValid && _timeListValid &&
      _sameHorizDataRequest(request, _installedHRequest)) {
    if (_gd.debug1) {
      cerr << "MdvReader: reusing cached horizontal data"
           << " generation=" << generation
           << " requestTime=" << request.requestTime.asString(0) << endl;
    }
    _pendingHRequestValid = false;
    _publishCachedHorizRequest(request);
    return generation;
  }

  if (_readBusyH) {
    // Only the latest requested display state matters. Replacing this slot
    // bounds the queue while the blocking MDV call completes.
    _pendingHRequest = request;
    _pendingHRequestValid = true;
    return generation;
  }

  _pendingHRequestValid = false;
  _activeHRequest = request;
  _activeHRequestValid = true;
  _startReadVolH();
  return generation;
}

////////////////////////////////////////////////////////
// construct the complete identity and worker state for one horizontal read

HorizReadRequest MdvReader::_createHorizReadRequest(
        const DateTime &midTime,
        double vLevel,
        int page,
        bool primaryDisplayField,
        int generation)
{
  HorizReadRequest request;
  request.midTime = midTime;
  _computeReqTime(midTime, request.requestTime);
  request.vLevel = vLevel;
  request.page = page;
  request.generation = generation;
  request.compositeMode = (composite_mode != FALSE);
  request.primaryDisplayField = primaryDisplayField;
  // As in CIDD, column max covers the configured vertical domain; the
  // vertical window's own height range does not change it.
  request.compositeMinHt = _params.vsection_min_ht_km;
  request.compositeMaxHt = _params.vsection_max_ht_km;
  request.requestTimeList = !_timeListValid;
  request.url = _getFullUrl();
  request.fieldName = _getFieldName();
  request.gatherMode = _params.gather_data_mode;
  request.searchMarginSecs = (int) (60 * time_allowance);
  request.modelRunTime = _gd.model_run_time;
  request.isForecast =
    (_gd.model_run_time != 0 &&
     h_mhdr.data_collection_type == Mdvx::DATA_FORECAST);
  request.clipToZoom = _params.clip_to_current_zoom_on_mdv_request;
  request.requestCompressedData = _params.request_compressed_data;
  request.requestGzipCompression = _params.request_gzip_vol_compression;
  request.debug = (_gd.debug1 != 0);
  request.listStartTime = _gd.epoch_start;
  request.listEndTime = _gd.epoch_end;
  request.maxListSpanSecs =
    (time_t) _params.climo_max_time_span_days * 1440 * 60;
  request.timeListSerial = _timeListSerial;
  if (_params.decimate_resolution_on_mdv_request) {
    request.decimateResolution =
      _gd.h_win.img_dim.width * _gd.h_win.img_dim.width;
  }

  if (_params.clip_to_current_zoom_on_mdv_request) {
    double minLat, maxLat, minLon, maxLon;
    _getBoundingBox(minLat, maxLat, minLon, maxLon);
    request.zoomBox.setLimits(minLat, maxLat, minLon, maxLon);
  } else {
    request.zoomBox.clearLimits();
  }
  return request;
}

////////////////////////////////////////////////////////
// compare every option which changes the returned horizontal grid

bool MdvReader::_sameHorizDataRequest(const HorizReadRequest &lhs,
                                      const HorizReadRequest &rhs)
{
  const auto close = [](double aa, double bb) {
    return fabs(aa - bb) <= 1.0e-5;
  };
  const bool sameZoom =
    close(lhs.zoomBox.getMinLat(), rhs.zoomBox.getMinLat()) &&
    close(lhs.zoomBox.getMaxLat(), rhs.zoomBox.getMaxLat()) &&
    close(lhs.zoomBox.getMinLon(), rhs.zoomBox.getMinLon()) &&
    close(lhs.zoomBox.getMaxLon(), rhs.zoomBox.getMaxLon());
  const bool sameVerticalRequest = lhs.compositeMode ?
    close(lhs.compositeMinHt, rhs.compositeMinHt) &&
      close(lhs.compositeMaxHt, rhs.compositeMaxHt) :
    close(lhs.vLevel, rhs.vLevel);

  return lhs.requestTime == rhs.requestTime && sameZoom &&
    lhs.compositeMode == rhs.compositeMode && sameVerticalRequest &&
    lhs.primaryDisplayField == rhs.primaryDisplayField &&
    lhs.decimateResolution == rhs.decimateResolution;
}

////////////////////////////////////////////////////////
// publish retained data as the completion of a new equivalent generation
//
// The state is updated now, but the signal is queued: requestHorizPlane
// has not yet returned the generation to its caller, who must record it
// before the completion can be matched.

void MdvReader::_publishCachedHorizRequest(const HorizReadRequest &request)
{
  _horizCompletedGeneration = request.generation;
  h_data_valid = 1;
  _setValidH(true);
  const int generation = request.generation;
  QMetaObject::invokeMethod(this, [this, generation]() {
    emit horizontalReadComplete(this, generation, true);
  }, Qt::QueuedConnection);
}

////////////////////////////////////////////////////////
// prevent a timed-out request from continuing its retry policy

void MdvReader::cancelHorizRequest(int generation)
{
  if (generation != _horizGeneration) {
    return;
  }
  _retryTimerH->stop();
  ++_horizGeneration;
  _pendingHRequestValid = false;
}

////////////////////////////////////////////////////////////////////
// HANDLE READ WHEN IT IS DONE
// This copies data from the worker's result into the reader object.
// This is run in the main thread.
/////////////////////////////////////////////////////////////////////

int MdvReader::_handleHorizReadDone(const HorizReadRequest &request,
                                    const HorizReadResult &result)
{

  // save time

  last_collected = time(0);

  if (!result.mdvx) {
    return -1;
  }
  DsMdvx &mdvx = *result.mdvx;

  if (result.status ||
      mdvx.getNFields() < 1 ||
      mdvx.getFieldByNum(0) == nullptr)  {

    // ERROR
    // Save the master header for the file, even if we couldn't
    // get data for this field.  This is needed in case we are
    // dealing with forecast data

    h_mhdr = mdvx.getMasterHeader();

    return -1;

  }

  // Check the returned field before changing any state, so a bad one
  // leaves the previous installation whole: it needs a grid, at least one
  // vertical level (in the returned and the file headers), and as much
  // data as its header describes.

  {
    const MdvxField *field = mdvx.getFieldByNum(0);
    const Mdvx::field_header_t &rhdr = field->getFieldHeader();
    const Mdvx::field_header_t *fileHdr = field->getFieldHeaderFile();
    const int fileNz = fileHdr ? fileHdr->nz : rhdr.nz;
    const size_t elemSize =
      rhdr.encoding_type == Mdvx::ENCODING_RGBA32 ? sizeof(ui32) : sizeof(fl32);
    if (rhdr.nx <= 0 || rhdr.ny <= 0 || rhdr.nz <= 0 || fileNz <= 0 ||
        (size_t) field->getVolLen() <
          (size_t) rhdr.nx * (size_t) rhdr.ny * elemSize) {
      cerr << "ERROR - MdvReader::_handleHorizReadDone" << endl;
      cerr << "  MDV field has an empty grid, no vertical levels, or too"
           << " little data: " << rhdr.field_name << endl;
      return -1;
    }
  }

  ////////////////////////
  // success - data is in

  h_data_valid = 1;
  if (request.requestTimeList && result.timeListValid &&
      request.timeListSerial == _timeListSerial) {
    _timeList = result.timeList;
    _timeListValid = true;
  }

  // copy the requested field

  MdvxField *hfld = mdvx.getFieldByNum(0);
  Mdvx::field_header_t fhdr = hfld->getFieldHeader();
  int nptsPlane = fhdr.ny * fhdr.nx;

  // The plane is built complete, then replaces the previous one, which a
  // rendering may still share.

  auto horizPlane = std::make_shared<HorizPlane>();
  if(fhdr.encoding_type == Mdvx::ENCODING_RGBA32) {
    horizPlane->rgba32Data.resize(nptsPlane);
    memcpy(horizPlane->rgba32Data.data(), hfld->getVol(),
           nptsPlane * sizeof(ui32));
  } else {
    horizPlane->fl32Data.resize(nptsPlane);
    memcpy(horizPlane->fl32Data.data(), hfld->getVol(),
           nptsPlane * sizeof(fl32));
  }
  
  // save headers for use later
  
  h_mhdr = mdvx.getMasterHeader();
  h_fhdr = hfld->getFieldHeader();
  h_vhdr = hfld->getVlevelHeader();

  // Radar metadata belongs to the same installed generation as the grid. Do
  // not expose worker-owned transient state before this result is accepted.
  if (mdvxRadar.loadFromMdvx(mdvx) == 0) {
    isRadar = true;
    radarParams = mdvxRadar.getRadarParams();
  } else {
    isRadar = false;
  }
    
  // Init projection

  proj.init(h_fhdr);
    
  // condition longitudes to be in same hemisphere
  // as origin
  proj.setConditionLon2Origin(true);

  horizPlane->fhdr = h_fhdr;
  horizPlane->vhdr = h_vhdr;
  horizPlane->proj = proj;
  horizPlane->isRadar = isRadar;
  if (isRadar) {
    horizPlane->radarParams = radarParams;
  }
  _horizPlane = std::move(horizPlane);
    
  // Implemented for MOBILE RADARS - 

  if (_params.zoom_domain_follows_data &&
      request.primaryDisplayField) {

    double dx,locx;
    double dy,locy;
    // int index = _gd.h_win.zoom_level;
      
    if(h_fhdr.proj_origin_lat != _gd.h_win.origin_lat ||
       h_fhdr.proj_origin_lon != _gd.h_win.origin_lon) {

      dx = _gd.h_win.cmax_x - _gd.h_win.cmin_x;
      dy = _gd.h_win.cmax_y - _gd.h_win.cmin_y;

      switch(_gd.display_projection) {
        case Mdvx::PROJ_LATLON:
          _gd.h_win.origin_lat = h_fhdr.proj_origin_lat;
          _gd.h_win.origin_lon = h_fhdr.proj_origin_lon;
          _gd.h_win.cmin_x = h_fhdr.proj_origin_lon - (dx / 2.0);
          _gd.h_win.cmax_x = h_fhdr.proj_origin_lon + (dx / 2.0);
          _gd.h_win.cmin_y = h_fhdr.proj_origin_lat - (dy / 2.0);
          _gd.h_win.cmax_y = h_fhdr.proj_origin_lat + (dy / 2.0);
          break;
        default:
          _gd.proj.latlon2xy(h_fhdr.proj_origin_lat,h_fhdr.proj_origin_lon,locx,locy);
          _gd.h_win.cmin_x = locx - (dx / 2.0);
          _gd.h_win.cmax_x = locx + (dx / 2.0);
          _gd.h_win.cmin_y = locy - (dy / 2.0);
          _gd.h_win.cmax_y = locy + (dy / 2.0);
          break;
      }
      
      /* Set current area to our indicated zoom area */
      // _gd.h_win.cmin_x = _gd.h_win.zmin_x;
      // _gd.h_win.cmax_x = _gd.h_win.zmax_x;
      // _gd.h_win.cmin_y = _gd.h_win.zmin_y;
      // _gd.h_win.cmax_y = _gd.h_win.zmax_y;
      
    }

  } // if (_params.zoom_domain_follows_data
  
  if (_gd.debug1) {
    cerr << "nx, ny: "
         << h_fhdr.nx << ", "
         << h_fhdr.ny << endl;
    cerr << "dx, dy: "
         << h_fhdr.grid_dx << ", "
         << h_fhdr.grid_dy << endl;
    cerr << "minx, miny: "
         << h_fhdr.grid_minx << ", "
         << h_fhdr.grid_miny << endl;
    cerr << "maxx, maxy: "
         << h_fhdr.grid_minx + (h_fhdr.nx - 1) * h_fhdr.grid_dx << ", "
         << h_fhdr.grid_miny + (h_fhdr.ny - 1) * h_fhdr.grid_dy << endl;
  }
  
  // Punt and use the field headers if the file headers are not avail
  if(hfld->getFieldHeaderFile() == nullptr) {
    ds_fhdr = (hfld->getFieldHeader());
  } else {
    ds_fhdr = *(hfld->getFieldHeaderFile());
  }
    
  if(hfld->getVlevelHeaderFile() == nullptr) {
    ds_vhdr = (hfld->getVlevelHeader());
  } else {
    ds_vhdr = *(hfld->getVlevelHeaderFile());
  }
    
  // Compute the vertical extent represented by each level.  Neighboring
  // levels define the bounds for a multi-level field, but a single-level field
  // has no neighbor from which to infer its thickness.  In that case use a
  // valid grid spacing if one was supplied; otherwise retain a zero-thickness
  // interval at the level center rather than inventing an extent.

  plane = 0;
  vert.resize(ds_fhdr.nz);

  if (ds_fhdr.nz == 1) {
    const double center = ds_vhdr.level[0];
    double halfWidth = 0.0;
    if (std::isfinite(ds_fhdr.grid_dz) && ds_fhdr.grid_dz > 0.0) {
      halfWidth = ds_fhdr.grid_dz / 2.0;
    }
    vert[0].min = center - halfWidth;
    vert[0].cent = center;
    vert[0].max = center + halfWidth;
  } else {
    for (int ii = 0; ii < ds_fhdr.nz; ii++) {
      if (ii == 0) { // Lowest plane
        double delta = (ds_vhdr.level[ii+1] - ds_vhdr.level[ii]) / 2.0;
        vert[ii].min = ds_vhdr.level[0] - delta;
        vert[ii].cent = ds_vhdr.level[0];
        vert[ii].max = ds_vhdr.level[0] + delta;

      } else if (ii == ds_fhdr.nz -1) { // highest plane
        double delta = (ds_vhdr.level[ii] - ds_vhdr.level[ii-1]) / 2.0;
        vert[ii].min = ds_vhdr.level[ii] - delta;
        vert[ii].cent = ds_vhdr.level[ii];
        vert[ii].max = ds_vhdr.level[ii] + delta;

      } else { // Middle planes
        double delta = (ds_vhdr.level[ii] - ds_vhdr.level[ii-1]) / 2.0;
        vert[ii].min = ds_vhdr.level[ii] - delta;
        vert[ii].cent = ds_vhdr.level[ii];

        delta = (ds_vhdr.level[ii+1] - ds_vhdr.level[ii]) / 2.0;
        vert[ii].max = ds_vhdr.level[ii] + delta;
      }
    } // ii
  }

  // Select the returned plane by proximity.  MDV level values may have passed
  // through different floating-point representations, so exact equality can
  // incorrectly leave the selection at plane zero.

  const double returnedLevel = h_vhdr.level[0];
  double minLevelDifference = fabs(ds_vhdr.level[0] - returnedLevel);
  for (int ii = 1; ii < ds_fhdr.nz; ii++) {
    const double levelDifference = fabs(ds_vhdr.level[ii] - returnedLevel);
    if (levelDifference < minLevelDifference) {
      minLevelDifference = levelDifference;
      plane = ii;
    }
  }
    
  // Record the dimensional Units of the volume
  
  units_label_cols = Mdvx::projType2XUnits(h_fhdr.proj_type);
  units_label_rows = Mdvx::projType2YUnits(h_fhdr.proj_type);
  units_label_sects = Mdvx::vertTypeZUnits(h_vhdr.type[0]);

  // Record the time

  h_date.set(h_mhdr.time_centroid);

  return 0;
  
}

/**********************************************************************
 * Request data for a vertical section
 */

int MdvReader::requestVertSection(const DateTime &midTime,
                                  int page,
                                  const WayPts &wayPts)
{
  if (wayPts.getNPoints() < 2) {
    cerr << "ERROR - MdvReader::requestVertSection" << endl;
    cerr << "  At least two waypoints are required" << endl;
    return -1;
  }

  DateTime reqTime;
  _computeReqTime(midTime, reqTime);

  VertReadRequest request;
  request.requestTime = reqTime;
  request.url = _getFullUrl();
  request.fieldName = _getFieldName();
  request.wayPts = wayPts;
  request.page = page;
  request.generation = ++_vertGeneration;
  request.gatherMode = _params.gather_data_mode;
  request.searchMarginSecs = (int) (60 * time_allowance);
  request.modelRunTime = _gd.model_run_time;
  request.isForecast =
    (_gd.model_run_time != 0 &&
     h_mhdr.data_collection_type == Mdvx::DATA_FORECAST);
  request.requestCompressedData = _params.request_compressed_data;
  request.requestGzipCompression = _params.request_gzip_vol_compression;

  _setValidV(false);
  v_data_valid = 0;

  if (_gd.debug1) {
    cerr << "Get MDVX vertical section" << endl;
    cerr << "  page: " << page << endl;
    cerr << "  URL: " << request.url << endl;
    cerr << "  field: " << request.fieldName << endl;
    cerr << "  waypoints: " << wayPts.getNPoints() << endl;
  }

  _startReadVolV(request);
  // The caller can associate an asynchronous completion with the display
  // frame which initiated it. Stale generations are still rejected here
  // before verticalReadComplete is emitted.
  return request.generation;
}

////////////////////////////////////////////////////////
// prevent an abandoned vertical read from publishing its eventual result

void MdvReader::cancelVertRequest(int generation)
{
  if (generation == _vertGeneration) {
    ++_vertGeneration;
    _pendingVRequestValid = false;
  }
}

////////////////////////////////////////////////////////////
// compute request time from mid time

void MdvReader::_computeReqTime(const DateTime &midTime,
                                DateTime &reqTime)
{

  TimeControl *tc = TimeControl::getInstance();
  double frameIntervalSecs = _params.frame_interval_secs;
  if (tc != nullptr) {
    frameIntervalSecs = TimeControl::getInstance()->getFrameIntervalSecs();
  }
  
  // compute requested time
  
  switch(_params.gather_data_mode) {
    case Params::FIRST_BEFORE_END_OF_FRAME: {
      reqTime = midTime + frameIntervalSecs / 2.0;
      break;
    }
    case Params::FIRST_AFTER_START_OF_FRAME: {
      reqTime = midTime - frameIntervalSecs / 2.0;
      break;
    }
    case Params::CLOSEST_TO_FRAME_CENTER:
    default: {
      reqTime = midTime;
      break;
    }
  } // gather_data_mode

}

/**********************************************************************
 * get a fully-qualified URL
 *
 */

string MdvReader::_getFullUrl()
{
  
  // url from met record
  
  string fullUrl(url);

  // check for tunnel
  
  if(strlen(_params.http_tunnel_url) < Constants::URL_MIN_SIZE) {
    return fullUrl;
  }

  // Using a tunnel - add the tunnel_url to the Url as a name=value pair.
  // If using the a proxy - Add the a proxy_url to the Url as a name=value pair
  
  char tmp_str[1024];
  MEM_zero(tmp_str);
  if((strlen(_params.http_proxy_url)) > Constants::URL_MIN_SIZE) {
    snprintf(tmp_str, 1024,
             "?tunnel_url=%s&proxy_url=%s",
             _params.http_tunnel_url,
             _params.http_proxy_url);
  } else {
    snprintf(tmp_str, 1024,
             "?tunnel_url=%s",
             _params.http_tunnel_url);
  }

  fullUrl += tmp_str;

  return fullUrl;

}
  
/**********************************************************************
 * get field name, replacing ^ with spaces
 *
 */

string MdvReader::_getFieldName()
{
  string tmpName(field_label);
  while (true) {
    size_t pos = tmpName.find('^');
    if (pos == string::npos) {
      return tmpName;
    }
    tmpName.replace(pos, 1, '_', 1);
  }
  return tmpName;
}

//////////////////////////////////////////////////////
// is the data valid?

bool MdvReader::isValidH() const {
  QMutexLocker locker(&_statusMutex);
  return _validH;
}

bool MdvReader::isValidV() const {
  QMutexLocker locker(&_statusMutex);
  return _validV;
}

void MdvReader::_setValidH(bool state) {
  QMutexLocker locker(&_statusMutex);
  _validH = state;
}

void MdvReader::_setValidV(bool state) {
  QMutexLocker locker(&_statusMutex);
  _validV = state;
}

/**************************************************************************
 * GET BOUNDING BOX
 * Compute the current lat,lon bounding box of data on the display
 */

void MdvReader::_getBoundingBox(double &min_lat, double &max_lat,
                                double &min_lon, double &max_lon)
{

  // Work on a copy of the display projection: the conditioning below is
  // for this computation only, and must not change the projection the
  // display and route conversions use.

  MdvxProj proj(_gd.proj);

  // init

  max_lon = -360.0;
  min_lon = 360.0;
  max_lat = -180.0;
  min_lat = 180.0;
    
  // condition the longitudes for this zoom
  
  double meanx = (_gd.h_win.cmin_x + _gd.h_win.cmax_x) / 2.0;
  double meany = (_gd.h_win.cmin_y + _gd.h_win.cmax_y) / 2.0;
  
  // Make sure meanLon makes sense
  
  double meanLat, meanLon;
  proj.xy2latlon(meanx, meany, meanLat, meanLon);
  if (meanLon > _gd.h_win.max_x) {
    meanLon -= 360.0;
  } else if (meanLon < _gd.h_win.min_x) {
    meanLon += 360.0;
  }
  proj.setConditionLon2Ref(true, meanLon);

  // set box limits
  
  if(!_params.clip_to_current_zoom_on_mdv_request) {

    // use win limits
    
    proj.xy2latlon(_gd.h_win.min_x, _gd.h_win.min_y, min_lat, min_lon);
    proj.xy2latlon(_gd.h_win.max_x, _gd.h_win.max_y, max_lat, max_lon);
    
  } else if (_gd.display_projection == Mdvx::PROJ_LATLON) {
    
    // latlon projection
    
    double lon1 = _gd.h_win.cmin_x;
    double lon2 = _gd.h_win.cmax_x;
    
    if((lon2 - lon1) > 360.0) {
      lon1 = _gd.h_win.min_x;
      lon2 = _gd.h_win.max_x; 
    }
    
    double lat1 = _gd.h_win.cmin_y;
    double lat2 = _gd.h_win.cmax_y;
    if((lat2 - lat1) > 360.0) {
      lat1 = _gd.h_win.min_y;
      lat2 = _gd.h_win.max_y; 
    }
    
    proj.xy2latlon(lon1, lat1, min_lat, min_lon);
    proj.xy2latlon(lon2, lat2, max_lat, max_lon);

  } else {

    // all other projections

    // Compute the bounding box
    // Check each corner of the projection + 4 mid points, top, bottom
    // Left and right 
    
    // Lower left
    double lat,lon;
    proj.xy2latlon(_gd.h_win.cmin_x , _gd.h_win.cmin_y, lat, lon);
    _adjustBoundingBox(lat, lon, min_lat, max_lat, min_lon, max_lon);
    
    // Lower midpoint
    proj.xy2latlon((_gd.h_win.cmin_x + _gd.h_win.cmax_x)/2, _gd.h_win.cmin_y, lat, lon);
    _adjustBoundingBox(lat, lon, min_lat, max_lat, min_lon, max_lon);
    
    // Lower right
    proj.xy2latlon(_gd.h_win.cmax_x,_gd.h_win.cmin_y, lat, lon);
    _adjustBoundingBox(lat, lon, min_lat, max_lat, min_lon, max_lon);
    
    // Right midpoint
    proj.xy2latlon(_gd.h_win.cmax_x, (_gd.h_win.cmin_y + _gd.h_win.cmax_y)/2, lat, lon);
    _adjustBoundingBox(lat, lon, min_lat, max_lat, min_lon, max_lon);
    
    // Upper right
    proj.xy2latlon(_gd.h_win.cmax_x, _gd.h_win.cmax_y, lat, lon);
    _adjustBoundingBox(lat, lon, min_lat, max_lat, min_lon, max_lon);
    
    // Upper midpoint
    proj.xy2latlon((_gd.h_win.cmin_x + _gd.h_win.cmax_x)/2, _gd.h_win.cmax_y, lat, lon);
    _adjustBoundingBox(lat, lon, min_lat, max_lat, min_lon, max_lon);
    
    // Upper left
    proj.xy2latlon(_gd.h_win.cmin_x, _gd.h_win.cmax_y, lat, lon);
    _adjustBoundingBox(lat, lon, min_lat, max_lat, min_lon, max_lon);
    
    // Left midpoint
    proj.xy2latlon(_gd.h_win.cmin_x, (_gd.h_win.cmin_y + _gd.h_win.cmax_y)/2, lat, lon);
    _adjustBoundingBox(lat, lon, min_lat, max_lat, min_lon, max_lon);
    
  } // if(_params.always_get_full_domain)
  
  if(_gd.display_projection == Mdvx::PROJ_LATLON ) {
    double originLon = (min_lon + max_lon) / 2.0;
    proj.initLatlon(originLon);
  }
  
}

///////////////////////////////////////////////////////////////////
// adjust bounding box lat lon limits

void MdvReader::_adjustBoundingBox(double lat, double lon,
                                   double &minLat, double &maxLat,
                                   double &minLon, double &maxLon)
{
  if(lon > maxLon) {
    maxLon = lon;
  }
  if(lon < minLon) {
    minLon = lon;
  }
  if(lat > maxLat) {
    maxLat = lat;
  }
  if(lat < minLat) {
    minLat = lat;
  }
}

///////////////////////////////////////////////
// Worker for a horizontal-plane read
//
// Runs in its own thread, on the request alone: the MdvReader and
// GlobalData are not touched, so the GUI can change them meanwhile. The
// result, including the DsMdvx read into, is handed back by readDone.

ReadVolH::ReadVolH(const HorizReadRequest &request, QObject *parent) :
        QObject(parent),
        _request(request)
{
}

void ReadVolH::doRead()
{
  HorizReadResultPtr result = std::make_shared<HorizReadResult>();
  result->generation = _request.generation;
  result->mdvx = std::make_shared<DsMdvx>();
  DsMdvx &mdvx = *result->mdvx;

  if (_request.debug) {
    cerr << "ReadVolH thread started, generation: "
         << _request.generation << endl;
  }

  QMutexLocker libraryReadLock(&mdvLibraryReadMutex);

  DsURL URL(_request.url);
  if (!URL.isValid()) {
    cerr << "ERROR - ReadVolH::doRead, field: " << _request.fieldName << endl;
    cerr << "  Bad URL: " << _request.url << endl;
    emit readDone(result);
    return;
  }

  // get time list

  if (_request.requestTimeList) {
    _readTimeList(mdvx, *result);
  }

  // add field to request

  mdvx.addReadField(_request.fieldName);

  // read times

  _setReadTimes(mdvx);

  // vlevel

  if (_request.compositeMode) {
    // A composite must include the configured vertical domain.  Restricting
    // this request to the selected plan-view level leaves MDV no column over
    // which to compute the maximum.
    mdvx.setReadVlevelLimits(_request.compositeMinHt,
                             _request.compositeMaxHt);
    mdvx.setReadComposite();
  } else {
    mdvx.setReadVlevelLimits(_request.vLevel, _request.vLevel);
  }

  // clip to zoom limits

  if (_request.clipToZoom) {

    double dlat = _request.zoomBox.getMaxLat() -
      _request.zoomBox.getMinLat();
    double dlon = _request.zoomBox.getMaxLon() -
      _request.zoomBox.getMinLon();
    double dlatExtra = fabs(dlat) / 4.0;
    double dlonExtra = fabs(dlon) / 4.0;

    mdvx.setReadHorizLimits(_request.zoomBox.getMinLat() - dlatExtra,
                            _request.zoomBox.getMinLon() - dlonExtra,
                            _request.zoomBox.getMaxLat() + dlatExtra,
                            _request.zoomBox.getMaxLon() + dlonExtra);

  }

  // Mdvx Decimation is based on the sqrt of the value. - Choose the longer edge

  if (_request.decimateResolution > 0) {
    mdvx.setReadDecimate(_request.decimateResolution);
  }

  mdvx.setReadEncodingType(Mdvx::ENCODING_ASIS);
  mdvx.setReadCompressionType(Mdvx::COMPRESSION_ASIS);
  if (_request.requestCompressedData) {
    if (_request.requestGzipCompression) {
      mdvx.setReadCompressionType(Mdvx::COMPRESSION_GZIP_VOL);
    } else {
      mdvx.setReadCompressionType(Mdvx::COMPRESSION_ZLIB);
    }
  }

  // request full field header for vert info

  mdvx.setReadFieldFileHeaders();

  if (_request.debug) {
    fprintf(stderr, "Get MDVX Horiz Plane - page : %d  -  %s\n",
            _request.page, _request.url.c_str());
  }

  //////////////////////////////////////////
  // read the volume

  int iret = mdvx.readVolume();
  if (iret) {
    cerr << "ERROR - MdvReader::getHorizPlane, iret: " << ", " << iret << endl;
    cerr << mdvx.getErrStr() << endl;
  }
  result->status = iret;

  // uncompress return field

  if (iret == 0) {
    MdvxField *hfld = mdvx.getFieldByNum(0);
    if (hfld) {
      Mdvx::field_header_t fhdr = hfld->getFieldHeader();
      if(fhdr.encoding_type == Mdvx::ENCODING_RGBA32) {
        // Image data, uncompress
        hfld->convertType(Mdvx::ENCODING_ASIS, Mdvx::COMPRESSION_NONE);
      } else {
        // field data, convert to fl32 if needed and uncompress
        hfld->convertType(Mdvx::ENCODING_FLOAT32, Mdvx::COMPRESSION_NONE);
        if (toLinear(*hfld)) {
          cerr << "WARNING - MdvReader: cannot convert LOG field to linear"
               << endl << hfld->getErrStr() << endl;
        }
      }
    } // if (hfld)
  } // if (iret == 0)

  if (_request.debug) {
    cerr << "ReadVolH returned, iret: " << iret << endl;
  }
  emit readDone(result);
}

////////////////////////////////////////////////////////////
// set read times for the horizontal read

void ReadVolH::_setReadTimes(DsMdvx &mdvx) const
{

  const string &url = _request.url;
  const time_t reqTime = _request.requestTime.utime();
  const int margin = _request.searchMarginSecs;

  switch(_request.gatherMode) {

    case Params::FIRST_BEFORE_END_OF_FRAME:
      if (_request.isForecast) {
        mdvx.setReadTime(Mdvx::READ_SPECIFIED_FORECAST, url, margin,
                         _request.modelRunTime,
                         reqTime - _request.modelRunTime);
      } else {
        mdvx.setReadTime(Mdvx::READ_FIRST_BEFORE, url, margin,
                         reqTime + 1, 0);
      }
      if (_request.debug) {
        fprintf(stderr,
                "{ READ_VOLUME FIRST_BEFORE_END, \"%s\", \"%s\", %d, %ld },\n",
                url.c_str(), _request.fieldName.c_str(), margin,
                (long) reqTime + 1);
      }
      return;

    case Params::FIRST_AFTER_START_OF_FRAME:
      if (_request.isForecast) {
        mdvx.setReadTime(Mdvx::READ_SPECIFIED_FORECAST, url, margin,
                         _request.modelRunTime,
                         reqTime - _request.modelRunTime);
      } else {
        mdvx.setReadTime(Mdvx::READ_FIRST_AFTER, url, margin,
                         reqTime - 1, 0);
      }
      if (_request.debug) {
        fprintf(stderr,
                "{ READ_VOLUME FIRST_AFTER_START, \"%s\", \"%s\", %d, %ld },\n",
                url.c_str(), _request.fieldName.c_str(), margin,
                (long) reqTime - 1);
      }
      return;

    case Params::CLOSEST_TO_FRAME_CENTER:
    default:
      if (_request.isForecast) {
        mdvx.setReadTime(Mdvx::READ_SPECIFIED_FORECAST, url, margin,
                         _request.modelRunTime,
                         reqTime - _request.modelRunTime);
      } else {
        mdvx.setReadTime(Mdvx::READ_CLOSEST, url, margin, reqTime);
      }
      if (_request.debug) {
        fprintf(stderr,
                "{ READ_VOLUME CLOSEST_TIME, \"%s\", \"%s\", %d, %ld },\n",
                url.c_str(), _request.fieldName.c_str(), margin,
                (long) reqTime);
      }
      return;

  } // gather_data_mode

}

/**********************************************************************
 * Read the data set's time list over the movie's time span.
 *
 * The list is supplementary display information: if the query fails, the
 * result carries no list (the reader keeps its previous one) and the grid
 * read continues.
 */

void ReadVolH::_readTimeList(DsMdvx &mdvx, HorizReadResult &result) const
{

  if (_request.listEndTime <= _request.listStartTime) {
    return;
  }

  if (_request.debug) {
    cerr << "Get MDVX Time List, page: " << _request.page
         << ", url: " << _request.url << endl;
    cerr << "  List start time: "
         << DateTime::strm(_request.listStartTime) << endl;
    cerr << "  List end time: "
         << DateTime::strm(_request.listEndTime) << endl;
  }

  mdvx.clearTimeListMode();
  if (_request.isForecast) {
    mdvx.setTimeListModeLead(_request.url, _request.modelRunTime);
  } else {
    mdvx.setTimeListModeValid(_request.url,
                              _request.listStartTime,
                              _request.listEndTime);
  }

  if (_request.clipToZoom) {
    mdvx.setReadHorizLimits(_request.zoomBox.getMinLat(),
                            _request.zoomBox.getMinLon(),
                            _request.zoomBox.getMaxLat(),
                            _request.zoomBox.getMaxLon());
  }

  // Limit list requests to the given maximum time span

  if ((_request.listEndTime - _request.listStartTime) <
      _request.maxListSpanSecs) {
    if (mdvx.compileTimeList()) {
      cerr << "ERROR - ReadVolH: compileTimeList failed" << endl;
      cerr << mdvx.getErrStr();
      return;
    }
    result.timeList = mdvx.getTimeList();
  }
  result.timeListValid = true;

}

//////////////////////////////
// start H vol read in thread

void MdvReader::_startReadVolH() {
  if (_shuttingDown || !_activeHRequestValid ||
      _activeHRequest.generation != _horizGeneration) {
    return;
  }
  if (_readBusyH) {
    return;
  }
  _readBusyH = true;
  const HorizReadRequest request = _activeHRequest;

  // Each request gets its own worker and thread.  The worker performs the
  // blocking MDV call and returns an owned result, which is installed on
  // the MdvReader's Qt thread by the queued completion. Retain the QThread
  // until it finishes so shutdown can wait for it.

  ReadVolH* worker = new ReadVolH(request);
  QThread* thread = new QThread;
  _readThreadsH.insert(thread);
  worker->moveToThread(thread);

  // Stop the worker event loop as soon as the blocking read returns.  The
  // direct connection is intentional: it does not depend on the MdvReader's
  // event loop processing the completion signal first.  Object deletion and
  // removal from the tracked set occur after the thread has actually stopped.

  connect(thread, &QThread::started, worker, &ReadVolH::doRead);
  connect(worker, &ReadVolH::readDone, this, &MdvReader::readDoneH);
  connect(worker, &ReadVolH::readDone, thread, &QThread::quit,
          Qt::DirectConnection);
  connect(thread, &QThread::finished, worker, &ReadVolH::deleteLater);
  connect(thread, &QThread::finished, this, [this, thread]() {
    _readThreadsH.remove(thread);
    thread->deleteLater();
  });
  thread->start();
}

////////////////////////
// done with H vol read

void MdvReader::readDoneH(HorizReadResultPtr result)
{
  if (!result) {
    return;
  }
  const int generation = result->generation;

  // An unattended image job may abandon a request after its bounded wait.
  // The blocking library call cannot be interrupted safely, but its eventual
  // completion must neither publish data nor restart the retry sequence.
  if (generation != _horizGeneration) {
    _readBusyH = false;
    _activeHRequestValid = false;
    // A caller may have queued replacement request details while the
    // superseded blocking read was still running. Report that the worker has
    // released the reader even though its data cannot be published.
    emit horizontalReadComplete(this, generation, false);
    if (!_readBusyH) {
      _startPendingHorizRequest();
    }
    return;
  }

  // Install the worker's result in the display state on this Qt thread.
  // If the read or the installation fails, leave the data invalid and retry
  // the same stored request.  A subsequent user request will replace those
  // details and restart the backoff sequence.

  int iret = result->status;
  if (iret == 0) {
    iret = _handleHorizReadDone(_activeHRequest, *result);
  }
  if (iret || !h_data_valid) {
    h_data_valid = 0;
    _setValidH(false);
    _readBusyH = false;
    _scheduleRetryH();
    emit horizontalReadComplete(this, generation, false);
    return;
  }
  _installedHRequest = _activeHRequest;
  _installedHRequestValid = true;
  _horizCompletedGeneration = generation;
  _setValidH(true);
  if (_gd.debug) {
    cerr << "readDone in ReadVolH worker thread" << endl;
  }
  _readBusyH = false;
  _retryCountH = 0;
  emit horizontalReadComplete(this, generation, true);
}

////////////////////////////////////////////////////////
// advance from a superseded blocking read to the latest requested state

void MdvReader::_startPendingHorizRequest()
{
  if (_shuttingDown || _readBusyH || !_pendingHRequestValid) {
    return;
  }

  const HorizReadRequest request = _pendingHRequest;
  _pendingHRequestValid = false;
  if (request.generation != _horizGeneration) {
    return;
  }

  if (_installedHRequestValid && _timeListValid &&
      _sameHorizDataRequest(request, _installedHRequest)) {
    _publishCachedHorizRequest(request);
    return;
  }

  _activeHRequest = request;
  _activeHRequestValid = true;
  _startReadVolH();
}

////////////////////////////////////////////////////////
// schedule a retry of the most recent horizontal request

void MdvReader::_scheduleRetryH()
{
  if (_shuttingDown) {
    return;
  }

  // Retry indefinitely, but cap the delay so a transient outage recovers
  // without requiring another GUI state change and a long outage does not
  // cause a tight request loop.

  static const int retryDelaysMsecs[] = {
    1000, 2000, 5000, 10000, 30000
  };
  static const int nRetryDelays =
    sizeof(retryDelaysMsecs) / sizeof(retryDelaysMsecs[0]);
  const int delayIndex = std::min(_retryCountH, nRetryDelays - 1);
  const int delayMsecs = retryDelaysMsecs[delayIndex];
  _retryCountH++;

  if (_gd.debug) {
    cerr << "MdvReader: horizontal read failed for " << field_label
         << "; retrying in " << delayMsecs << " ms" << endl;
  }
  _retryTimerH->start(delayMsecs);
}

///////////////////////////////////////////////
// Worker for a vertical-section read

ReadVolV::ReadVolV(const VertReadRequest &request, QObject *parent) :
        QObject(parent),
        _request(request)
{
}

void ReadVolV::doRead()
{
  QMutexLocker libraryReadLock(&mdvLibraryReadMutex);

  VertReadResultPtr result = std::make_shared<VertReadResult>();
  result->status = -1;
  result->page = _request.page;
  result->generation = _request.generation;
  result->sampleSpacingKm = 0.0;
  result->totalLengthKm = 0.0;
  MEM_zero(result->mhdr);
  MEM_zero(result->fhdr);
  MEM_zero(result->vhdr);

  DsURL url(_request.url);
  if (!url.isValid()) {
    result->error = "Invalid MDV URL: " + _request.url;
    emit readDone(result);
    return;
  }

  DsMdvx mdvx;
  mdvx.clearRead();
  mdvx.addReadField(_request.fieldName);

  // Match the horizontal gather policy using only values captured when the
  // request was made.  The worker must not consult mutable movie or field
  // state while a blocking server request is in progress.

  switch (_request.gatherMode) {
    case Params::FIRST_BEFORE_END_OF_FRAME:
      if (_request.isForecast) {
        mdvx.setReadTime(Mdvx::READ_SPECIFIED_FORECAST,
                         _request.url,
                         _request.searchMarginSecs,
                         _request.modelRunTime,
                         _request.requestTime.utime() -
                         _request.modelRunTime);
      } else {
        mdvx.setReadTime(Mdvx::READ_FIRST_BEFORE,
                         _request.url,
                         _request.searchMarginSecs,
                         _request.requestTime.utime() + 1, 0);
      }
      break;

    case Params::FIRST_AFTER_START_OF_FRAME:
      if (_request.isForecast) {
        mdvx.setReadTime(Mdvx::READ_SPECIFIED_FORECAST,
                         _request.url,
                         _request.searchMarginSecs,
                         _request.modelRunTime,
                         _request.requestTime.utime() -
                         _request.modelRunTime);
      } else {
        mdvx.setReadTime(Mdvx::READ_FIRST_AFTER,
                         _request.url,
                         _request.searchMarginSecs,
                         _request.requestTime.utime() - 1, 0);
      }
      break;

    case Params::CLOSEST_TO_FRAME_CENTER:
    default:
      if (_request.isForecast) {
        mdvx.setReadTime(Mdvx::READ_SPECIFIED_FORECAST,
                         _request.url,
                         _request.searchMarginSecs,
                         _request.modelRunTime,
                         _request.requestTime.utime() -
                         _request.modelRunTime);
      } else {
        mdvx.setReadTime(Mdvx::READ_CLOSEST,
                         _request.url,
                         _request.searchMarginSecs,
                         _request.requestTime.utime());
      }
      break;
  }

  mdvx.setReadEncodingType(Mdvx::ENCODING_ASIS);
  mdvx.setReadCompressionType(Mdvx::COMPRESSION_ASIS);
  if (_request.requestCompressedData) {
    mdvx.setReadCompressionType(_request.requestGzipCompression ?
                                Mdvx::COMPRESSION_GZIP_VOL :
                                Mdvx::COMPRESSION_ZLIB);
  }

  for (size_t ii = 0; ii < _request.wayPts.getNPoints(); ++ii) {
    double lat = 0.0;
    double lon = 0.0;
    _request.wayPts.getPoint(ii, lat, lon);
    mdvx.addReadWayPt(lat, lon);
  }

  if (mdvx.readVsection()) {
    result->error = mdvx.getErrStr();
    emit readDone(result);
    return;
  }

  MdvxField *field = mdvx.getFieldByNum(0);
  if (field == nullptr) {
    result->error = "Vertical-section response did not contain the requested field";
    emit readDone(result);
    return;
  }
  // An image (RGBA32) section has no values to draw: keep its headers,
  // so the view can say so, and complete the read without data.
  const bool isImageField =
    field->getFieldHeader().encoding_type == Mdvx::ENCODING_RGBA32;
  if (!isImageField &&
      field->convertType(Mdvx::ENCODING_FLOAT32,
                         Mdvx::COMPRESSION_NONE)) {
    result->error = field->getErrStr();
    emit readDone(result);
    return;
  }
  if (!isImageField && toLinear(*field)) {
    result->error = field->getErrStr();
    emit readDone(result);
    return;
  }

  result->mhdr = mdvx.getMasterHeader();
  result->fhdr = field->getFieldHeader();
  result->vhdr = field->getVlevelHeader();
  if (!isImageField) {
    const size_t nPoints = (size_t) result->fhdr.nx *
                           (size_t) result->fhdr.ny *
                           (size_t) result->fhdr.nz;
    result->data.resize(nPoints);
    memcpy(result->data.data(), field->getVol(), nPoints * sizeof(fl32));
  }

  const vector<Mdvx::vsect_waypt_t> &returned = mdvx.getVsectWayPts();
  for (const Mdvx::vsect_waypt_t &point : returned) {
    result->returnedWayPts.addPoint(point.lat, point.lon);
  }
  if (result->returnedWayPts.getNPoints() < 2) {
    result->returnedWayPts = _request.wayPts;
  }
  result->segments = mdvx.getVsectSegments();
  result->sampleSpacingKm = mdvx.getVsectDxKm();
  result->totalLengthKm = mdvx.getvsectTotalLength();
  if (result->totalLengthKm <= 0.0) {
    for (const Mdvx::vsect_segment_t &segment : result->segments) {
      result->totalLengthKm += segment.length;
    }
  }
  if (result->totalLengthKm <= 0.0) {
    for (size_t ii = 1; ii < result->returnedWayPts.getNPoints(); ++ii) {
      double lat0 = 0.0;
      double lon0 = 0.0;
      double lat1 = 0.0;
      double lon1 = 0.0;
      double segmentLengthKm = 0.0;
      double azimuthDeg = 0.0;
      result->returnedWayPts.getPoint(ii - 1, lat0, lon0);
      result->returnedWayPts.getPoint(ii, lat1, lon1);
      PJGLatLon2RTheta(lat0, lon0, lat1, lon1,
                      &segmentLengthKm, &azimuthDeg);
      result->totalLengthKm += segmentLengthKm;
    }
  }
  result->status = 0;
  emit readDone(result);
}

////////////////////////////////////////////////////////
// start a self-contained vertical-section worker

void MdvReader::_startReadVolV(const VertReadRequest &request)
{
  if (_shuttingDown) {
    return;
  }
  if (_readBusyV) {
    _pendingVRequest = request;
    _pendingVRequestValid = true;
    return;
  }
  _readBusyV = true;

  ReadVolV *worker = new ReadVolV(request);
  QThread *thread = new QThread;
  _readThreadsV.insert(thread);
  worker->moveToThread(thread);

  connect(thread, &QThread::started, worker, &ReadVolV::doRead);
  connect(worker, &ReadVolV::readDone, this, &MdvReader::readDoneV);
  connect(worker, &ReadVolV::readDone, thread, &QThread::quit,
          Qt::DirectConnection);
  connect(thread, &QThread::finished, worker, &ReadVolV::deleteLater);
  connect(thread, &QThread::finished, this, [this, thread]() {
    _readThreadsV.remove(thread);
    thread->deleteLater();
  });
  thread->start();
}

////////////////////////////////////////////////////////
// install the newest vertical-section result on the GUI thread

void MdvReader::readDoneV(VertReadResultPtr result)
{
  // Any completion, current or stale, frees the reader for the pending
  // request, if one is still current.
  _readBusyV = false;
  if (_pendingVRequestValid) {
    _pendingVRequestValid = false;
    if (_pendingVRequest.generation == _vertGeneration) {
      _startReadVolV(_pendingVRequest);
    }
  }

  if (!result || result->generation != _vertGeneration) {
    return;
  }

  _vertCompletedGeneration = result->generation;

  if (result->status != 0) {
    cerr << "ERROR - MdvReader vertical-section read failed for "
         << field_label << endl;
    if (!result->error.empty()) {
      cerr << result->error << endl;
    }
    v_data_valid = 0;
    _setValidV(false);
    emit verticalReadComplete(this);
    return;
  }

  // Replace the complete section atomically from the GUI thread.  VertView
  // will never observe headers from one request with data from another.

  auto section = std::make_shared<VertSection>();
  section->mhdr = result->mhdr;
  section->fhdr = result->fhdr;
  section->vhdr = result->vhdr;
  section->data = std::move(result->data);
  section->wayPts = result->returnedWayPts;
  section->segments = std::move(result->segments);
  section->sampleSpacingKm = result->sampleSpacingKm;
  section->totalLengthKm = result->totalLengthKm;
  _vertSection = std::move(section);
  v_mhdr = result->mhdr;
  v_fhdr = result->fhdr;
  v_vhdr = result->vhdr;
  v_date.set(v_mhdr.time_centroid);
  vunits_label_cols = "km";
  vunits_label_sects = Mdvx::vertTypeZUnits(v_fhdr.vlevel_type);
  v_data_valid = 1;
  _setValidV(true);
  emit verticalReadComplete(this);
}

////////////////////////////////////////////////////////
// accessors for the installed vertical section

const vector<fl32> &MdvReader::horizData() const
{
  static const vector<fl32> empty;
  return _horizPlane ? _horizPlane->fl32Data : empty;
}

const vector<ui32> &MdvReader::horizRgba() const
{
  static const vector<ui32> empty;
  return _horizPlane ? _horizPlane->rgba32Data : empty;
}

const vector<fl32> &MdvReader::vertData() const
{
  static const vector<fl32> empty;
  return _vertSection ? _vertSection->data : empty;
}

const WayPts &MdvReader::getVertWayPts() const
{
  static const WayPts empty;
  return _vertSection ? _vertSection->wayPts : empty;
}

const vector<Mdvx::vsect_segment_t> &MdvReader::getVertSegments() const
{
  static const vector<Mdvx::vsect_segment_t> empty;
  return _vertSection ? _vertSection->segments : empty;
}

FieldStyle MdvReader::fieldStyle() const
{
  FieldStyle style;
  style.colorMap = std::make_shared<const LucidColorMap>(colorMap);
  style.renderMethod = render_method;
  style.overlayLineContours = overlay_line_contours;
  style.contLow = cont_low;
  style.contHigh = cont_high;
  style.contInterv = cont_interv;
  return style;
}

/**********************************************************************
 * VLEVEL_LABEL: Return an appropriate units label for a field's
 *               vertical coordinate system
 */                  
string MdvReader::vlevelLabel() const
{
  switch(h_fhdr.vlevel_type)  {
    case Mdvx::VERT_TYPE_SIGMA_P:
      return("Sigma P");
    case Mdvx::VERT_TYPE_PRESSURE:
      return("mb");
    case Mdvx::VERT_TYPE_Z:
      return("km");
    case Mdvx::VERT_TYPE_SIGMA_Z:
      return("Sigma Z");
    case Mdvx::VERT_TYPE_ETA:
      return("ETA");
    case Mdvx::VERT_TYPE_THETA:
      return("Theta");
    case Mdvx::VERT_TYPE_MIXED:
      return("Mixed");
    case Mdvx::VERT_TYPE_ELEV:
    case Mdvx::VERT_VARIABLE_ELEV:
      return("Deg");
    case Mdvx::VERT_FLIGHT_LEVEL:
      return("FL");
    default:
      return "";
  }
}

/**********************************************************************
 * FIELD_LABEL: Return a Label string for a field in horiz window
 */

string MdvReader::fieldLabelHoriz() const
{

  
  // Convert time to a string
  
  string tlabel = h_date.strfTime(_params.label_time_format);

  char vertLabel[256];
  vertLabel[0] = '\0';
  if (plane < (int) vert.size()) {
    if(units_label_sects == "FL") {
      snprintf(vertLabel, 256,"%03.0f",
               vert[plane].cent);
    } else {
      snprintf(vertLabel, 256 , "%g",
               vert[plane].cent);
    }
  }
  
  char label[2048];
  label[0] = '\0';
  
  if(composite_mode == FALSE) {
    // Check for surface fields 
    if((plane > (int) vert.size() - 1) ||
       ((vert[plane].cent == 0.0) && (h_fhdr.grid_dz == 0)) ||
       h_fhdr.vlevel_type == Mdvx::VERT_TYPE_SURFACE ||
       h_fhdr.vlevel_type == Mdvx::VERT_TYPE_COMPOSITE ||
       ds_fhdr.nz == 1) {  
      snprintf(label,2048,"%s: %s",
               legend_name.c_str(),
               tlabel.c_str());
    } else {
      // Reverse order of label and value if units are "FL" 
      if(units_label_sects == "FL") {
        snprintf(label, 2048, "%s: %s %s %s",
                 legend_name.c_str(),
                 units_label_sects.c_str(),
                 vertLabel,
                 tlabel.c_str());
      } else {
        snprintf(label,2048,"%s: %s %s %s",
                 legend_name.c_str(),
                 vertLabel,
                 units_label_sects.c_str(),
                 tlabel.c_str());
      }
    }
  } else {
    snprintf(label,2048,"%s: All levels %s",
             legend_name.c_str(),
             tlabel.c_str());
  }
  
  return label;
  
}

/**********************************************************************
 * FIELD_LABEL: Return a Label string for a field in vert window
 */

string MdvReader::fieldLabelVert() const
{

  
  // Convert time to a string
  
  string tlabel = v_date.strfTime(_params.label_time_format);
  
  char label[2048];
  label[0] = '\0';
  
  snprintf(label,2048,"%s - %s (%s) %s",
           _params.vsection_title_prefix,
           legend_name.c_str(),
           v_fhdr.units,
           tlabel.c_str());

  return label;
  
}

/*************************************************************************
 * HEIGHT_LABEL: Return the height label
 */
