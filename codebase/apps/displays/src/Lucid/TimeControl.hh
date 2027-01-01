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
/////////////////////////////////////////////////////////////
// TimeControl.hh
//
// Mike Dixon, EOL, NCAR, P.O.Box 3000, Boulder, CO, 80307-3000, USA
//
// March 2024
//
///////////////////////////////////////////////////////////////
//
// Time controller dialog
//
///////////////////////////////////////////////////////////////

#ifndef TimeControl_HH
#define TimeControl_HH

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

#include <cstdint>
#include <string>
#include <vector>
#include <ctime>

#include <QWidget>
#include <QDialog>
#include <QSlider>
#include <QLabel>
#include <QDateTimeEdit>
#include <QPushButton>
#include <QSpinBox>
#include <QCheckBox>

class QFrame;
class QHBoxLayout;
class QVBoxLayout;
class QTimer;
class GuiManager;
class TimePlotWidget;

struct TimelineFrame
{
  time_t start = 0;
  time_t mid = 0;
  time_t end = 0;
};

#include <toolsa/DateTime.hh>
#include "GlobalData.hh"
#include "Params.hh"

using namespace std;

class DLL_EXPORT TimeControl : public QDialog {
  
  Q_OBJECT

  // The operating mode is the sole authority for timeline ownership. Stop
  // policy is explicit because historical navigation must remain in Archive,
  // while a normal Stop restores the mode which preceded the movie.
  enum class OperatingState {
    LiveArchive,
    LiveRealtime,
    MovieBuilding,
    MoviePlaying
  };
  enum class MovieStopPolicy {
    RestorePreviousMode,
    StayArchive
  };

 public:
  
  // constructor

  TimeControl(GuiManager *parent);
  
  /**
   * @brief Retrieve the singleton instance of this class.
   *
   * @return Returns a pointer to the instance.
   */
  
  static TimeControl *getInstance();
  
  // destructor
  
  virtual ~TimeControl();

  // get info

  bool timeHasChanged();
  DateTime getSelectedTime() const;
  // The middle of the selected frame: the time data reads are made for
  // (MdvReader turns it into the read time for the gather mode).
  DateTime getSelectedFrameMid() const;
  const DateTime &getStartTime() const { return _startTime; }
  DateTime getEndTime() const;
  // The movie definition's frame count; with scan frames the actual
  // frames differ (getFrameCount).
  int getNFramesMovie() const { return _nFramesMovie; }
  // The number of frames in the timeline in use (the movie's while a
  // movie is active).
  int getFrameCount() const;
  double getFrameIntervalSecs() const { return _frameIntervalSecs; }
  int getFrameIndex() const { return _frameIndex; }
  const TimelineFrame *getFrame(int frameIndex) const;
  bool isMovieBuilding() const {
    return _operatingState == OperatingState::MovieBuilding;
  }
  bool isMoviePlaying() const {
    return _operatingState == OperatingState::MoviePlaying;
  }
  bool isMovieActive() const {
    return isMovieBuilding() || isMoviePlaying();
  }

  // Leave cached playback and restore the live display after an external
  // interaction, such as resizing the main window, invalidates movie frames.
  void stopMovie(const char *reason = "external display change") {
    _stopMovie(reason);
  }

  // Configure the single frame used by unattended catalog generation. This
  // keeps legacy frame bounds and Product request intervals synchronized with
  // the requested archive time before the first asynchronous read begins.
  void configureAutomaticImageTime(const DateTime &imageTime);

  // Restore the accepted controller state after a scheduled image batch has
  // temporarily reduced the display to one archive frame.
  void restoreAfterAutomaticImages(const DateTime &startTime,
                                   int frameCount,
                                   double frameIntervalSecs,
                                   int frameIndex,
                                   bool realtime);
  bool isRealtime() const {
    return _operatingState == OperatingState::LiveRealtime;
  }

  // Move the accepted realtime window and selection to the current live edge.
  bool advanceRealtimeToNow();

  // Frames from scan times (docs/titan/TitanDP_plan.md §4.6, the TITAN
  // scans). The movie definition (start, frames x interval) still sets
  // the time span; when scan frames are on, the frames are the scans
  // within the span instead of regular intervals: each frame centred
  // on its scan, its edges halfway to the neighbouring scans, the
  // first and last frames reaching the span's ends, so the timeline
  // range is unchanged. A span with no scans keeps regular frames, as
  // do the climatology modes and the single frame of automatic images.
  //
  // enableScanFrames() shows the on/off control, with its title;
  // without it scan frames are never used. setScanTimes() replaces the
  // scan times (any order); the selection stays on the frame holding
  // the selected time, or on the latest frame in realtime.
  void enableScanFrames(const QString &title, bool on);
  void setScanTimes(std::vector<time_t> times);
  bool scanFramesActive() const;

  // Select the frame whose time (the scan time with scan frames, else
  // the frame start, as the selected time shows) is closest to t, in
  // archive mode; if t is outside the timeline, the span is moved to
  // centre on t first. For a double click in a time-history plot.
  void selectTime(time_t t);

  // the frame of the timeline in use with this mid time; null if none
  const TimelineFrame *frameWithMid(time_t mid) const;

  // convert between Qt and Radx date/time objects
  
  static QDateTime getQDateTime(const DateTime &rtime);

  // set enabled on the GUI
  // controls greyed-out behavior
  
  void setEnabled(bool val); // for archive image generation

  // go back and fwd by 1 time step
  
  void goBack1();
  void goFwd1();

  // Refresh the value-owned availability snapshots rendered below the movie
  // controls. Call only on the GUI thread after readers publish new data.
  void refreshDataAvailability();

  // Called by GuiManager after all layers for the requested frame have been
  // captured into the immutable playback cache.
  void movieFrameRendered(uint64_t buildId, int frameIndex);

  // Abort a build whose fully rendered widget could not be copied into the
  // immutable movie cache.
  void movieFrameCaptureFailed(uint64_t buildId,
                               int frameIndex,
                               const QString &error);

 signals:

  void realtimeModeChanged(bool enabled);

  // The selected time changed: the display needs new data. The change is
  // also recorded for timeHasChanged(), which the request consumes.
  void selectedTimeChanged();

  // The movie timeline (epoch) moved or changed length: time lists and
  // product data covering the old range are out of date. Emitted after
  // _gd.epoch_start/end are updated, and before selectedTimeChanged.
  void timelineRangeChanged(time_t startTime, time_t endTime);

 private:

  // Singleton instance pointer.

  static TimeControl *_instance;
  
  GuiManager *_manager;
  Params &_params;
  GlobalData &_gd;
  

  // GUI elements
  
  QFrame *_timePanel;
  QVBoxLayout *_timeLayout;
  TimePlotWidget *_timePlot;

  QPushButton *_startButton;
  QPushButton *_stopButton;
  QPushButton *_acceptButton;
  QPushButton *_cancelButton;
  QPushButton *_resetButton;
  QPushButton *_outputButton;
  
  QDateTimeEdit *_startTimeEdit;
  QLabel *_endTimeLabel;
  QLabel *_selectedTimeLabel;
  
  QSlider *_timeSlider;
  bool _timeSliderInProgress;
  
  QPushButton *_goBack1Button;
  QPushButton *_goFwd1Button;
  QPushButton *_shiftBack1Button;
  QPushButton *_shiftFwd1Button;
  QPushButton *_shiftBack3Button;
  QPushButton *_shiftFwd3Button;
  
  QSpinBox *_nFramesSelector;
  QDoubleSpinBox *_frameIntervalSelector;
  
  QCheckBox *_realtimeSelector;
  QCheckBox *_sweepSelector;
  QFrame *_scanFramesFrame = nullptr;
  QLabel *_scanFramesTitle = nullptr;
  QCheckBox *_scanFramesSelector = nullptr;
  
  QSpinBox *_loopDwellSelector;
  QSpinBox *_loopDelaySelector;
  
  // gui state - the 'view'
  
  DateTime _guiStartTime;
  int _guiNFramesMovie;
  double _guiFrameIntervalSecs;
  int _guiFrameIndex;

  // accepted state - i.e. the 'model'

  bool _timeHasChanged;
  DateTime _startTime;
  int _nFramesMovie;
  double _frameIntervalSecs;
  int _frameIndex;

  // The first explicit definition edit captures one undo point, including
  // the live/archive mode which owned the timeline before the edit.
  bool _resetDefinitionValid;
  DateTime _resetStartTime;
  int _resetNFramesMovie;
  double _resetFrameIntervalSecs;
  int _resetFrameIndex;
  bool _resetRealtime;
  // TimeControl is the sole owner of accepted frame bounds. Renderers receive
  // immutable frame values through accessors, so GUI edits cannot leave a
  // second GlobalData movie model out of sync.
  vector<TimelineFrame> _timelineFrames;
  // A build and its subsequent playback retain the accepted frame values
  // from Start. Live timeline publications cannot alter this snapshot while
  // asynchronous readers and deferred capture callbacks are in flight.
  vector<TimelineFrame> _movieTimelineFrames;

  // parameters
  
  int _loopDwellMsecs;
  int _loopDelayMsecs;
  bool _isSweep;
  bool _outputAfterBuild;

  // scan frames: offered (enableScanFrames), switched on, suspended
  // for automatic images; the scan times, ascending
  bool _scanFramesEnabled = false;
  bool _useScanFrames = false;
  bool _scanFramesSuspended = false;
  vector<time_t> _scanTimes;

  OperatingState _operatingState;
  // Realtime is inactive while a frozen movie owns the display, but Stop can
  // restore the user's prior live-tracking choice without making it a second
  // concurrently active operating mode.
  bool _resumeRealtimeAfterMovie;
  uint64_t _movieBuildId;
  QTimer *_movieTimer;
  vector<bool> _renderedMovieFrames;
  int _buildingFrameIndex;
  int _playbackFrameIndex;
  int _playbackDirection;
  
  // private methods
  
  void _populateGui();
  
  void _setStartTimeFromEdit(const QDateTime &val);
  void _updateTimesInGui();
  void _updateSelectedTimeInGui();
  void _updateTimePlot();
  void _captureResetDefinition();
  void _updateResetButton();
  void _applyPendingMovieRange(time_t startTime, int nFrames);
  void _shiftPendingMovieRange(int movieDurations);
  void _selectFrameFromTimePlot(int frameIndex);

  double _getGuiMovieDurationSecs() const {
    return _guiNFramesMovie * _guiFrameIntervalSecs;
  }

  DateTime _getGuiEndTime() const;
  DateTime _getGuiSelectedTime() const;
                                      
  void _enableAcceptCancel(bool val);
  void _setMovieDefinitionControlsEnabled(bool enabled);
                                     
  void _computeFrameTimes();
  vector<TimelineFrame> _framesFor(const DateTime &startTime, int nFrames,
                                   double frameIntervalSecs) const;
  vector<TimelineFrame> _guiFrames() const;
  int _guiFrameCount() const;
  static int _frameIndexForTime(const vector<TimelineFrame> &frames,
                                time_t t);
  void _scanFramesChanged(time_t keepTime);
  void _updateScanFramesControl();
  void _publishTimelineRange();
  void _publishSelectedFrame();
  void _transitionTo(OperatingState state);
  void _setRealtimeMode(bool enabled);
  void _enterArchiveModeForTimeChange();
                           
 private slots:

  // actions
  
  void _acceptGuiSelections();
  void _cancelGuiSelections();
  
  void _startMovie();
  void _beginMovieBuild(bool outputAfterBuild);
  void _stopMovie();
  void _stopMovie(
    const char *reason,
    MovieStopPolicy policy = MovieStopPolicy::RestorePreviousMode);
  void _resetMovieDefinition();
  void _outputMovieLoop();
  void _finishMovieOutput();
  void _requestMovieFrame(int frameIndex);
  void _startMoviePlayback();
  void _advanceMoviePlayback();
  void _showPlaybackFrame(int frameIndex, bool firstFrame = false);
  
  // move in time
  
  void _shiftBack1();
  void _shiftBack3();

  void _shiftFwd1();
  void _shiftFwd3();

  // time slider
  
  void _timeSliderActionTriggered(int action);
  void _timeSliderValueChanged(int value);
  void _timeSliderReleased();
  void _timeSliderPressed();
  void _applySliderFrame(int value);

  void _setNFrames(int val);
  void _setFrameIntervalSecs(double val);

#if QT_VERSION >= 0x067000
  void _setRealtime(Qt::CheckState val);
  void _setSweep(Qt::CheckState val);
#else
  void _setRealtime(int val);
  void _setSweep(int val);
#endif

  void _setScanFrames(bool on);
  void _setLoopDwellMsecs(int val);
  void _setLoopDelayMsecs(int val);

};

#endif

