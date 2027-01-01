// *=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*
//
// WindManager
//
// Coordinates the independently asynchronous U and V readers which together
// form one renderable wind layer.
//
// *=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*

#ifndef WIND_MANAGER_HH
#define WIND_MANAGER_HH

#include <string>
#include <vector>

#include <QObject>

#include <toolsa/DateTime.hh>

#include "GlobalData.hh"
#include "WayPts.hh"
#include "FieldData.hh"

class MdvReader;

// Readiness follows the U and V readers' completion signals. A layer is
// settled once its current pair has completed, or either component has
// failed; it is ready only if both succeeded and agree. Movies and
// automatic images wait for settled layers, so a failed wind read no
// longer holds them until the dependency timeout.

class WindManager : public QObject
{
  Q_OBJECT

public:

  WindManager();

  void setEnabled(bool enabled);
  bool isEnabled() const { return _enabled; }

  void setLayerEnabled(int index, bool enabled);
  bool layerEnabled(int index) const;

  // A U/V pair is associated with one request serial. Results from an older
  // serial may finish, but cannot make the current layer ready for rendering.
  int requestData(const DateTime &midTime, double vLevel, int page);

  // Vertical winds use the same route as the displayed field, but retain an
  // independent request generation because horizontal height changes must
  // not invalidate a complete U/V section.
  int requestVerticalData(const DateTime &midTime, int page,
                          const WayPts &wayPts);
  void invalidate();

  // every active horizontal layer has settled (ready, or failed)
  bool activeWindsSettled() const;
  bool activeVerticalWindsSettled() const;
  bool layerReady(int index) const;
  bool verticalLayerReady(int index) const;
  int layerCount() const;

  // Snapshots of the ready layers, for the renderers: empty when winds
  // are off. A layer whose next request is in flight is not ready.
  vector<WindLayerDisplay> horizontalLayers() const;
  vector<VertWindLayerDisplay> verticalLayers() const;
  int requestSerial() const { return _requestSerial; }
  const std::string &layerError(int index) const;

signals:

  // A horizontal or vertical wind layer has settled or changed: the
  // overlay should be redrawn and readiness rechecked.
  void horizontalWindsChanged();
  void verticalWindsChanged();

private slots:

  void _horizontalReadComplete(MdvReader *reader, int generation,
                               bool success);
  void _verticalReadComplete(MdvReader *reader);

private:

  struct LayerState {
    int requestSerial = -1;
    int expectedUGeneration = -1;
    int expectedVGeneration = -1;
    bool requested = false;
    // completion of the expected generation of each component
    bool uDone = false;
    bool uOk = false;
    bool vDone = false;
    bool vOk = false;
    bool settled = false;
    bool ready = false;
    std::string error;
  };

  struct VerticalLayerState {
    int requestSerial = -1;
    int expectedUGeneration = -1;
    int expectedVGeneration = -1;
    bool requested = false;
    bool settled = false;
    bool ready = false;
    std::string error;
  };

  Params &_params;
  GlobalData &_gd;
  bool _enabled;
  int _requestSerial;
  std::vector<LayerState> _states;
  int _verticalRequestSerial;
  std::vector<VerticalLayerState> _verticalStates;
  DateTime _requestedTime;
  double _requestedVLevel;
  int _requestedPage;

  void _connectReaders(int index);
  bool _updateLayer(int index);
  bool _validatePair(int index, std::string &error) const;
  bool _validateVerticalPair(int index, std::string &error) const;
  void _startPendingRequests(int index);
  static bool _nearlyEqual(double lhs, double rhs);
};

#endif
