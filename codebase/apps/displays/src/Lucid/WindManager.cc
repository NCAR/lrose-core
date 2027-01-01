// *=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*
//
// WindManager
//
// *=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*

#include "WindManager.hh"

#include <algorithm>
#include <cmath>
#include <sstream>

#include "MdvReader.hh"

using namespace std;

WindManager::WindManager() :
        QObject(nullptr),
        _params(Params::Instance()),
        _gd(GlobalData::Instance()),
        _enabled(_params.winds_on_at_startup),
        _requestSerial(0),
        _states(_gd.layers.wind.size()),
        _verticalRequestSerial(0),
        _verticalStates(_gd.layers.wind.size()),
        _requestedVLevel(0.0),
        _requestedPage(0)
{
  _gd.layers.wind_vectors = _enabled;
}

void WindManager::setEnabled(bool enabled)
{
  if (_enabled == enabled) {
    return;
  }
  _enabled = enabled;
  _gd.layers.wind_vectors = enabled;

  // A later enable is treated as a new display request. Do not expose a pair
  // retained from an earlier time or height during the intervening disabled
  // period.
  for (LayerState &state : _states) {
    state = LayerState();
  }
  for (VerticalLayerState &state : _verticalStates) {
    state = VerticalLayerState();
  }
}

void WindManager::setLayerEnabled(int index, bool enabled)
{
  if (index < 0 || index >= static_cast<int>(_gd.layers.wind.size())) {
    return;
  }
  _gd.layers.wind[index].active = enabled;
  _states[index] = LayerState();
  _verticalStates[index] = VerticalLayerState();
}

bool WindManager::layerEnabled(int index) const
{
  return index >= 0 && index < static_cast<int>(_gd.layers.wind.size()) &&
    _gd.layers.wind[index].active;
}

int WindManager::requestData(const DateTime &midTime,
                             double vLevel,
                             int page)
{
  ++_requestSerial;
  _requestedTime = midTime;
  _requestedVLevel = vLevel;
  _requestedPage = page;
  for (int ii = 0; ii < static_cast<int>(_gd.layers.wind.size()); ++ii) {
    LayerState &state = _states[ii];
    state = LayerState();
    state.requestSerial = _requestSerial;

    wind_data_t &wind = _gd.layers.wind[ii];
    if (!_enabled || !wind.active || wind.wind_u == nullptr ||
        wind.wind_v == nullptr) {
      continue;
    }

    state.requested = true;
    _connectReaders(ii);
    _startPendingRequests(ii);
    if (_params.debug >= Params::DEBUG_VERBOSE) {
      cerr << "Wind request: layer=" << wind.wind_u->legend_name
           << " time=" << midTime.asString(0)
           << " level=" << vLevel
           << " U=" << wind.wind_u->field_label
           << " V=" << wind.wind_v->field_label << endl;
    }
  }
  return _requestSerial;
}

int WindManager::requestVerticalData(const DateTime &midTime,
                                     int page,
                                     const WayPts &wayPts)
{
  ++_verticalRequestSerial;
  for (int ii = 0; ii < static_cast<int>(_gd.layers.wind.size()); ++ii) {
    VerticalLayerState &state = _verticalStates[ii];
    state = VerticalLayerState();
    state.requestSerial = _verticalRequestSerial;

    wind_data_t &wind = _gd.layers.wind[ii];
    if (!_enabled || !wind.active || wind.wind_u == nullptr ||
        wind.wind_v == nullptr || wayPts.getNPoints() < 2) {
      continue;
    }

    // Request the same route independently from U and V. Their results are
    // never exposed until both current generations have completed and the
    // returned section geometry has been revalidated.
    state.requested = true;
    _connectReaders(ii);
    state.expectedUGeneration =
      wind.wind_u->requestVertSection(midTime, page, wayPts);
    state.expectedVGeneration =
      wind.wind_v->requestVertSection(midTime, page, wayPts);
    if (_params.debug >= Params::DEBUG_VERBOSE) {
      cerr << "Vertical wind request: layer="
           << wind.wind_u->legend_name
           << " time=" << midTime.asString(0)
           << " U=" << wind.wind_u->field_label
           << " V=" << wind.wind_v->field_label << endl;
    }
  }
  return _verticalRequestSerial;
}

void WindManager::invalidate()
{
  ++_requestSerial;
  ++_verticalRequestSerial;
  for (int ii = 0; ii < static_cast<int>(_gd.layers.wind.size()); ++ii) {
    LayerState &state = _states[ii];
    state = LayerState();
    wind_data_t &wind = _gd.layers.wind[ii];
    if (wind.wind_u) {
      wind.wind_u->invalidateTimeList();
    }
    if (wind.wind_v) {
      wind.wind_v->invalidateTimeList();
    }
    _verticalStates[ii] = VerticalLayerState();
  }
}

/////////////////////////////////////////////////////////////
// connect the layer's U and V readers to the completion slots

void WindManager::_connectReaders(int index)
{
  wind_data_t &wind = _gd.layers.wind[index];
  for (MdvReader *reader : {wind.wind_u, wind.wind_v}) {
    connect(reader, &MdvReader::horizontalReadComplete,
            this, &WindManager::_horizontalReadComplete,
            Qt::UniqueConnection);
    connect(reader, &MdvReader::verticalReadComplete,
            this, &WindManager::_verticalReadComplete,
            Qt::UniqueConnection);
  }
}

/////////////////////////////////////////////////////////////
// a U or V horizontal read completed

void WindManager::_horizontalReadComplete(MdvReader *reader,
                                          int generation,
                                          bool success)
{
  bool overlayChanged = false;

  for (int ii = 0; ii < static_cast<int>(_gd.layers.wind.size()); ++ii) {
    LayerState &state = _states[ii];
    wind_data_t &wind = _gd.layers.wind[ii];
    if (!state.requested || !_enabled || !wind.active ||
        (reader != wind.wind_u && reader != wind.wind_v)) {
      continue;
    }

    // A blocking MDV call cannot safely be interrupted. If display state
    // changed while a component was busy, its completion (even of a
    // superseded generation) frees the reader: start the latest stored
    // request now.
    _startPendingRequests(ii);

    // A failed read keeps retrying in MdvReader; a later success for the
    // same generation updates the layer again.
    if (reader == wind.wind_u && generation == state.expectedUGeneration) {
      state.uDone = true;
      state.uOk = success;
    }
    if (reader == wind.wind_v && generation == state.expectedVGeneration) {
      state.vDone = true;
      state.vOk = success;
    }
    if (_updateLayer(ii)) {
      overlayChanged = true;
    }
  }

  if (overlayChanged) {
    emit horizontalWindsChanged();
  }
}

/////////////////////////////////////////////////////////////
// re-evaluate a horizontal layer from its components' completion;
// returns true if its state changed

bool WindManager::_updateLayer(int index)
{
  LayerState &state = _states[index];
  const wind_data_t &wind = _gd.layers.wind[index];
  const bool failed = (state.uDone && !state.uOk) ||
    (state.vDone && !state.vOk);
  const bool complete = state.uDone && state.vDone;
  if (!failed && !complete) {
    return false;
  }

  bool ready = false;
  string error;
  if (failed) {
    error = "one or both component reads failed";
  } else {
    ready = _validatePair(index, error);
  }

  const bool changed = !state.settled || ready != state.ready ||
    error != state.error;
  state.settled = true;
  state.ready = ready;
  state.error = error;

  if (ready && _params.debug >= Params::DEBUG_VERBOSE) {
    cerr << "Wind layer ready: " << wind.wind_u->legend_name
         << " dataTime=" << wind.wind_u->h_date.asString(0)
         << " grid=" << wind.wind_u->h_fhdr.nx << "x"
         << wind.wind_u->h_fhdr.ny << endl;
  }
  if (!error.empty() && _params.debug >= Params::DEBUG_VERBOSE) {
    cerr << "Wind layer " << index << " is not renderable: "
         << error << endl;
  }
  return changed;
}

/////////////////////////////////////////////////////////////
// a U or V vertical-section read completed (MdvReader reports only the
// current generation, after success or failure)

void WindManager::_verticalReadComplete(MdvReader *reader)
{
  bool overlayChanged = false;

  for (int ii = 0; ii < static_cast<int>(_gd.layers.wind.size()); ++ii) {
    VerticalLayerState &state = _verticalStates[ii];
    wind_data_t &wind = _gd.layers.wind[ii];
    if (!state.requested || state.settled || !_enabled || !wind.active ||
        (reader != wind.wind_u && reader != wind.wind_v)) {
      continue;
    }

    const bool generationsComplete =
      state.expectedUGeneration >= 0 && state.expectedVGeneration >= 0 &&
      wind.wind_u->getVertCompletedGeneration() ==
        state.expectedUGeneration &&
      wind.wind_v->getVertCompletedGeneration() ==
        state.expectedVGeneration;
    if (!generationsComplete) {
      continue;
    }

    string error;
    state.ready = _validateVerticalPair(ii, error);
    state.error = error;
    state.settled = true;
    overlayChanged = true;

    if (state.ready && _params.debug >= Params::DEBUG_VERBOSE) {
      cerr << "Vertical wind layer ready: "
           << wind.wind_u->legend_name
           << " dataTime=" << wind.wind_u->v_date.asString(0)
           << " grid=" << wind.wind_u->v_fhdr.nx << "x"
           << wind.wind_u->v_fhdr.nz << endl;
    } else if (!error.empty() && _params.debug >= Params::DEBUG_VERBOSE) {
      cerr << "Vertical wind layer " << ii << " is not renderable: "
           << error << endl;
    }
  }

  if (overlayChanged) {
    emit verticalWindsChanged();
  }
}

void WindManager::_startPendingRequests(int index)
{
  LayerState &state = _states[index];
  wind_data_t &wind = _gd.layers.wind[index];

  // Each generation is recorded only when its worker is actually started.
  // This lets the other component finish independently without ever pairing
  // it with data from a superseded display request.
  if (state.expectedUGeneration < 0 && !wind.wind_u->getReadBusyH()) {
    state.expectedUGeneration = wind.wind_u->requestHorizPlane(
      _requestedTime, _requestedVLevel, _requestedPage);
  }
  if (state.expectedVGeneration < 0 && !wind.wind_v->getReadBusyH()) {
    state.expectedVGeneration = wind.wind_v->requestHorizPlane(
      _requestedTime, _requestedVLevel, _requestedPage);
  }
}

bool WindManager::activeWindsSettled() const
{
  if (!_enabled) {
    return true;
  }
  for (int ii = 0; ii < static_cast<int>(_gd.layers.wind.size()); ++ii) {
    if (_gd.layers.wind[ii].active && !_states[ii].settled) {
      return false;
    }
  }
  return true;
}

bool WindManager::activeVerticalWindsSettled() const
{
  if (!_enabled) {
    return true;
  }
  for (int ii = 0; ii < static_cast<int>(_verticalStates.size()); ++ii) {
    if (_gd.layers.wind[ii].active &&
        (!_verticalStates[ii].requested || !_verticalStates[ii].settled)) {
      return false;
    }
  }
  return true;
}

bool WindManager::layerReady(int index) const
{
  return _enabled && index >= 0 && index < static_cast<int>(_states.size()) &&
    _gd.layers.wind[index].active && _states[index].ready;
}

namespace {

WindStyle layerStyle(const wind_data_t &wind)
{
  WindStyle style;
  style.markerType = wind.marker_type;
  style.lineWidth = wind.line_width;
  style.unitsScaleFactor = wind.units_scale_factor;
  style.dataUnitsScaleToMps = wind.data_units_scale_to_mps;
  style.referenceSpeed = wind.reference_speed;
  style.colorName = wind.color_name;
  style.unitsLabel = wind.units_label ? wind.units_label : "";
  style.legendName = wind.wind_u ? wind.wind_u->legend_name : "";
  return style;
}

} // namespace

vector<WindLayerDisplay> WindManager::horizontalLayers() const
{
  vector<WindLayerDisplay> layers;
  for (int ii = 0; ii < layerCount(); ++ii) {
    if (!layerReady(ii)) {
      continue;
    }
    const wind_data_t &wind = _gd.layers.wind[ii];
    WindLayerDisplay layer;
    layer.u = wind.wind_u->getHorizPlane();
    layer.v = wind.wind_v->getHorizPlane();
    layer.style = layerStyle(wind);
    layers.push_back(std::move(layer));
  }
  return layers;
}

vector<VertWindLayerDisplay> WindManager::verticalLayers() const
{
  vector<VertWindLayerDisplay> layers;
  for (int ii = 0; ii < layerCount(); ++ii) {
    if (!verticalLayerReady(ii)) {
      continue;
    }
    const wind_data_t &wind = _gd.layers.wind[ii];
    VertWindLayerDisplay layer;
    layer.u = wind.wind_u->getVertSection();
    layer.v = wind.wind_v->getVertSection();
    layer.style = layerStyle(wind);
    layers.push_back(std::move(layer));
  }
  return layers;
}

bool WindManager::verticalLayerReady(int index) const
{
  return _enabled && index >= 0 &&
    index < static_cast<int>(_verticalStates.size()) &&
    _gd.layers.wind[index].active && _verticalStates[index].ready;
}

int WindManager::layerCount() const
{
  return static_cast<int>(_states.size());
}

const string &WindManager::layerError(int index) const
{
  static const string empty;
  if (index < 0 || index >= static_cast<int>(_states.size())) {
    return empty;
  }
  return _states[index].error;
}

bool WindManager::_validatePair(int index, string &error) const
{
  const wind_data_t &wind = _gd.layers.wind[index];
  const MdvReader *u = wind.wind_u;
  const MdvReader *v = wind.wind_v;
  if (!u->isValidH() || !v->isValidH()) {
    error = "one or both component reads failed";
    return false;
  }

  const Mdvx::field_header_t &uh = u->h_fhdr;
  const Mdvx::field_header_t &vh = v->h_fhdr;
  if (uh.nx < 1 || uh.ny < 1 || uh.nx != vh.nx || uh.ny != vh.ny) {
    error = "U and V grid dimensions differ";
    return false;
  }
  const size_t expected = static_cast<size_t>(uh.nx) *
    static_cast<size_t>(uh.ny);
  if (u->horizData().size() != expected ||
      v->horizData().size() != expected) {
    error = "U or V data size does not match its grid";
    return false;
  }
  if (uh.proj_type != vh.proj_type ||
      u->proj.getPjgMath() != v->proj.getPjgMath() ||
      !_nearlyEqual(uh.grid_minx, vh.grid_minx) ||
      !_nearlyEqual(uh.grid_miny, vh.grid_miny) ||
      !_nearlyEqual(uh.grid_dx, vh.grid_dx) ||
      !_nearlyEqual(uh.grid_dy, vh.grid_dy) ||
      !_nearlyEqual(uh.proj_origin_lat, vh.proj_origin_lat) ||
      !_nearlyEqual(uh.proj_origin_lon, vh.proj_origin_lon)) {
    error = "U and V grid geometry differs";
    return false;
  }
  if (!_nearlyEqual(u->h_vhdr.level[0], v->h_vhdr.level[0])) {
    error = "U and V vertical levels differ";
    return false;
  }
  if (u->h_date.utime() != v->h_date.utime()) {
    ostringstream out;
    out << "U and V data times differ (" << u->h_date.utime()
        << " versus " << v->h_date.utime() << ")";
    error = out.str();
    return false;
  }
  return true;
}

bool WindManager::_validateVerticalPair(int index, string &error) const
{
  const wind_data_t &wind = _gd.layers.wind[index];
  const MdvReader *u = wind.wind_u;
  const MdvReader *v = wind.wind_v;
  if (!u->isValidV() || !v->isValidV()) {
    error = "one or both component section reads failed";
    return false;
  }

  const Mdvx::field_header_t &uh = u->v_fhdr;
  const Mdvx::field_header_t &vh = v->v_fhdr;
  if (uh.nx < 1 || uh.nz < 1 || uh.ny != 1 || vh.ny != 1 ||
      uh.nx != vh.nx || uh.nz != vh.nz) {
    error = "U and V section dimensions differ";
    return false;
  }
  const size_t expected = static_cast<size_t>(uh.nx) * uh.nz;
  if (u->vertData().size() != expected ||
      v->vertData().size() != expected) {
    error = "U or V section data size does not match its grid";
    return false;
  }
  if (uh.proj_type != Mdvx::PROJ_VSECTION ||
      vh.proj_type != Mdvx::PROJ_VSECTION ||
      uh.vlevel_type != vh.vlevel_type ||
      !_nearlyEqual(uh.grid_minx, vh.grid_minx) ||
      !_nearlyEqual(uh.grid_dx, vh.grid_dx) ||
      !_nearlyEqual(u->getVertTotalLengthKm(),
                    v->getVertTotalLengthKm())) {
    error = "U and V section geometry differs";
    return false;
  }
  for (int iz = 0; iz < uh.nz; ++iz) {
    if (!_nearlyEqual(u->v_vhdr.level[iz], v->v_vhdr.level[iz])) {
      error = "U and V vertical levels differ";
      return false;
    }
  }
  if (u->v_date.utime() != v->v_date.utime()) {
    ostringstream out;
    out << "U and V section data times differ (" << u->v_date.utime()
        << " versus " << v->v_date.utime() << ")";
    error = out.str();
    return false;
  }
  return true;
}

bool WindManager::_nearlyEqual(double lhs, double rhs)
{
  const double scale = max({1.0, fabs(lhs), fabs(rhs)});
  return fabs(lhs - rhs) <= 1.0e-6 * scale;
}
