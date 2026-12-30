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
///////////////////////////////////////////////////////////////
// TimeControl.cc
//
// Mike Dixon, EOL, NCAR, P.O.Box 3000, Boulder, CO, 80307-3000, USA
//
// Feb 2024
//
///////////////////////////////////////////////////////////////
//
// Wraps a map object, and provides the toggled() method
// for responding to menu selection.
//
///////////////////////////////////////////////////////////////

#include <cassert>
#include <algorithm>
#include <cmath>
#include <QFrame>
#include <QLabel>
#include <QHBoxLayout>
#include <QMessageBox>
#include <QVBoxLayout>
#include <QSignalBlocker>
// #include <QStatusBar>
#include <QTimer>
#include <toolsa/utim.h>
#include "TimeControl.hh"
#include "TimePlotWidget.hh"
#include "GuiManager.hh"
#include "MdvReader.hh"
#include "ProductMgr.hh"

// initialize instance

TimeControl *TimeControl::_instance = nullptr;

// Constructor

TimeControl::TimeControl(GuiManager *parent) :
        QDialog(parent),
        _manager(parent),
        _params(Params::Instance()),
        _gd(GlobalData::Instance())
        
{

  // initialize variables
  
  _timePanel = NULL;
  _timeLayout = NULL;
  _timePlot = NULL;

  _startButton = NULL;
  _stopButton = NULL;
  _acceptButton = NULL;
  _cancelButton = NULL;
  _resetButton = NULL;
  _outputButton = NULL;
  
  _startTimeEdit = NULL;
  _endTimeLabel = NULL;
  _selectedTimeLabel = NULL;

  _timeSlider = NULL;
  _timeSliderInProgress = false;

  _goBack1Button = NULL;
  _goFwd1Button = NULL;
  _shiftBack1Button = NULL;
  _shiftFwd1Button = NULL;
  _shiftBack3Button = NULL;
  _shiftFwd3Button = NULL;
  
  _nFramesSelector = NULL;
  _frameIntervalSelector = NULL;
  _realtimeSelector = NULL;
  _sweepSelector = NULL;
  _loopDwellSelector = NULL;
  _loopDelaySelector = NULL;
  
  _nFramesMovie = _params.n_movie_frames;
  _frameIntervalSecs = _params.frame_interval_secs;
  _operatingState = _params.start_mode == Params::MODE_REALTIME ?
    OperatingState::LiveRealtime : OperatingState::LiveArchive;
  _resetDefinitionValid = false;
  _resetNFramesMovie = 1;
  _resetFrameIntervalSecs = 1.0;
  _resetFrameIndex = 0;
  _resetRealtime = false;

  // Establish the initial accepted timeline here rather than mirroring CIDD's
  // startup calculations in GlobalData. Archive frame-centering retains the
  // original request semantics used by closest-to-frame-center mode.
  time_t initialStart = 0;
  if (isRealtime()) {
    initialStart = time(nullptr) - static_cast<time_t>(
      (_nFramesMovie - 1) * _frameIntervalSecs);
    _frameIndex = std::max(0, _nFramesMovie - 1);
  } else {
    _startTime.set(_params.archive_start_time);
    initialStart = _startTime.utime();
    _frameIndex = 0;
  }
  const int roundingSecs = std::max(1, _params.temporal_rounding);
  initialStart -= initialStart % roundingSecs;
  if (!isRealtime() &&
      _params.gather_data_mode == Params::CLOSEST_TO_FRAME_CENTER) {
    initialStart -= static_cast<time_t>(_frameIntervalSecs / 2.0);
  }
  _startTime.set(initialStart);
  
  _guiStartTime = _startTime;
  _guiNFramesMovie = _nFramesMovie;
  _guiFrameIntervalSecs = _frameIntervalSecs;
  _guiFrameIndex = _frameIndex;
  
  _loopDwellMsecs = _params.movie_dwell_msecs;
  _loopDelayMsecs = _params.loop_delay_msecs;
  
  _isSweep = false;
  _outputAfterBuild = false;
  _resumeRealtimeAfterMovie = false;
  _movieBuildId = 0;
  _movieTimer = new QTimer(this);
  _movieTimer->setSingleShot(true);
  _buildingFrameIndex = -1;
  _playbackFrameIndex = -1;
  _playbackDirection = 1;
  connect(_movieTimer, &QTimer::timeout,
          this, &TimeControl::_advanceMoviePlayback);

  _timeHasChanged = false;
  
  // create the GUI
  
  _populateGui();

  // set the GUI times

  _updateTimesInGui();
  _publishTimelineRange();

  // disable these buttons at startup

  _enableAcceptCancel(false);
  _updateResetButton();

  // GuiManager makes one TimeControl. Should another be made, it is
  // still fully constructed, but the first stays the instance that
  // getInstance() returns.

  if (_instance == nullptr) {
    _instance = this;
  }

}

/*********************************************************************
 * Inst()
 */

TimeControl *TimeControl::getInstance()
{
  return _instance;
}


////////////////////////////
// destructor

TimeControl::~TimeControl()
  
{
  if (_instance == this) {
    _instance = nullptr;
  }
}

//////////////////////////////////////////////
// populate the time panel gui

void TimeControl::_populateGui()
{
  
  setWindowTitle("Time and movie loop controller");
  // QPoint pos(0,0);
  // move(pos);
  // show();

  QVBoxLayout *timeControlLayout = new QVBoxLayout(this);
  timeControlLayout->setSpacing(0);
  timeControlLayout->setContentsMargins(0, 0, 0, 0);
  
  // create time panel
  
  _timePanel = new QFrame(this);
  timeControlLayout->addWidget(_timePanel);
  _timeLayout = new QVBoxLayout;
  _timePanel->setLayout(_timeLayout);
  _timePanel->setStyleSheet("font: bold 10px;"
                            /* "padding: 1px 1px 1px 1px;" */);
  
  // upper section
  
  QFrame *timeUpper = new QFrame(_timePanel);
  QHBoxLayout *timeUpperLayout = new QHBoxLayout;
  timeUpperLayout->setSpacing(3);
  timeUpperLayout->setContentsMargins(0, 0, 0, 0);
  timeUpper->setLayout(timeUpperLayout);
  // timeUpper->setStyleSheet("border: 1px solid black; padding: 1px 1px 1px 1px;");

  // lower section
  
  QFrame *timeLower = new QFrame(_timePanel);
  QHBoxLayout *timeLowerLayout = new QHBoxLayout;
  timeLower->setLayout(timeLowerLayout);
  timeLowerLayout->setSpacing(1);
  timeLowerLayout->setContentsMargins(0, 0, 0, 0);
  // timeLower->setStyleSheet("border: 1px solid black; padding: 1px 1px 1px 1px;");
  
  _timeLayout->addWidget(timeUpper);
  _timeLayout->addWidget(timeLower);

  // Keep the time canvas inside the dialog so it follows the controller's
  // window lifetime, movement, and resizing automatically.
  _timePlot = new TimePlotWidget(_timePanel, _params);
  connect(_timePlot, &TimePlotWidget::rangeEdited,
          this, &TimeControl::_applyPendingMovieRange);
  connect(_timePlot, &TimePlotWidget::frameSelected,
          this, &TimeControl::_selectFrameFromTimePlot);
  _timeLayout->addWidget(_timePlot);
  
  //////////////////////////////////////////////////////////////////////
  // upper panel contents
  //////////////////////////////////////////////////////////////////////

  // start/stop buttons
  
  QFrame *startStopFrame = new QFrame(timeUpper);
  QVBoxLayout *startStopFrameLayout = new QVBoxLayout;
  startStopFrame->setLayout(startStopFrameLayout);
  startStopFrameLayout->setSpacing(2);
  startStopFrameLayout->setContentsMargins(2, 2, 2, 2);
  
  _startButton = new QPushButton(startStopFrame);
  _startButton->setText("Start");
  connect(_startButton, &QPushButton::clicked, this,
          &TimeControl::_startMovie);
  _startButton->setToolTip("Build and start the movie");
  _startButton->setStyleSheet("padding: 2px 4px 2px 4px; "
                             "background-color: seagreen;");
  
  _stopButton = new QPushButton(startStopFrame);
  _stopButton->setText("Stop");
  connect(_stopButton, &QPushButton::clicked, this,
          [this]() { _stopMovie(); });
  _stopButton->setToolTip("Stop building or playing the movie");
  _stopButton->setStyleSheet("padding: 2px 4px 2px 4px; "
                            "background-color: red;");

  startStopFrameLayout->addWidget(_startButton, 0, Qt::AlignTop);
  startStopFrameLayout->addWidget(_stopButton, 0, Qt::AlignTop);

  // realtime?

  QFrame *realtimeFrame = new QFrame(timeUpper);
  QVBoxLayout *realtimeFrameLayout = new QVBoxLayout;
  realtimeFrame->setLayout(realtimeFrameLayout);
  // realtimeFrame->setStyleSheet("background-color: lightgray;");
  realtimeFrameLayout->setSpacing(5);
  realtimeFrameLayout->setContentsMargins(5, 5, 5, 5);
  
  QLabel *realtimeTitle = new QLabel(realtimeFrame);
  realtimeTitle->setText("Realtime?");
  realtimeTitle->setAlignment(Qt::AlignHCenter);

  _realtimeSelector = new QCheckBox(realtimeFrame);
  _realtimeSelector->setChecked(isRealtime());

  realtimeFrameLayout->addWidget(realtimeTitle, 0,
                                 Qt::AlignTop | Qt::AlignCenter);
  realtimeFrameLayout->addWidget(_realtimeSelector, 0,
                                 Qt::AlignBottom | Qt::AlignCenter);
  
#if QT_VERSION >= QT_VERSION_CHECK(6, 7, 0)
  connect(_realtimeSelector, &QCheckBox::checkStateChanged, this,
          &TimeControl::_setRealtime);
#else
  connect(_realtimeSelector, &QCheckBox::stateChanged, this,
          &TimeControl::_setRealtime);
#endif
  
  // sweep in movie mode?

  QFrame *sweepFrame = new QFrame(timeUpper);
  QVBoxLayout *sweepFrameLayout = new QVBoxLayout;
  sweepFrame->setLayout(sweepFrameLayout);
  sweepFrameLayout->setSpacing(5);
  sweepFrameLayout->setContentsMargins(5, 5, 5, 5);
  // sweepFrame->setStyleSheet("background-color: lightgray;");

  QLabel *sweepTitle = new QLabel(sweepFrame);
  sweepTitle->setText("Sweep?");
  sweepTitle->setAlignment(Qt::AlignHCenter);

  _sweepSelector = new QCheckBox(sweepFrame);
  _sweepSelector->setChecked(_isSweep);
  
  sweepFrameLayout->addWidget(sweepTitle, 0,
                              Qt::AlignTop | Qt::AlignCenter);
  sweepFrameLayout->addWidget(_sweepSelector, 0,
                              Qt::AlignBottom | Qt::AlignCenter);
  
#if QT_VERSION >= QT_VERSION_CHECK(6, 7, 0)
  connect(_sweepSelector, &QCheckBox::checkStateChanged, this,
          &TimeControl::_setSweep);
#else
  connect(_sweepSelector, &QCheckBox::stateChanged, this,
          &TimeControl::_setSweep);
#endif

  // frames from scan times, shown only when offered (enableScanFrames)

  _scanFramesFrame = new QFrame(timeUpper);
  QVBoxLayout *scanFramesLayout = new QVBoxLayout;
  _scanFramesFrame->setLayout(scanFramesLayout);
  scanFramesLayout->setSpacing(5);
  scanFramesLayout->setContentsMargins(5, 5, 5, 5);
  _scanFramesTitle = new QLabel(_scanFramesFrame);
  _scanFramesTitle->setAlignment(Qt::AlignHCenter);
  _scanFramesSelector = new QCheckBox(_scanFramesFrame);
  scanFramesLayout->addWidget(_scanFramesTitle, 0,
                              Qt::AlignTop | Qt::AlignCenter);
  scanFramesLayout->addWidget(_scanFramesSelector, 0,
                              Qt::AlignBottom | Qt::AlignCenter);
  connect(_scanFramesSelector, &QCheckBox::toggled,
          this, &TimeControl::_setScanFrames);
  _scanFramesFrame->setVisible(false);

  // loop dwell (msecs)
  
  QFrame *loopDwellFrame = new QFrame(timeUpper);
  QVBoxLayout *loopDwellFrameLayout = new QVBoxLayout;
  loopDwellFrameLayout->setSpacing(2);
  loopDwellFrameLayout->setContentsMargins(2, 2, 2, 2);
  loopDwellFrame->setLayout(loopDwellFrameLayout);
  
  QLabel *loopDwellTitle = new QLabel(loopDwellFrame);
  loopDwellTitle->setText("Dwell (msecs)");
  loopDwellTitle->setAlignment(Qt::AlignHCenter);

  _loopDwellSelector = new QSpinBox(loopDwellFrame);
  _loopDwellSelector->setMinimum(_params.movie_min_dwell_msecs);
  _loopDwellSelector->setMaximum(_params.movie_max_dwell_msecs);
  _loopDwellSelector->setValue(_loopDwellMsecs);
#if QT_VERSION >= 0x067000
  connect(_loopDwellSelector, &QSpinBox::valueChanged,
          this, &TimeControl::_setLoopDwellMsecs);
#else
  connect(_loopDwellSelector, SIGNAL(valueChanged(int)),
          this, SLOT(_setLoopDwellMsecs(int)));
#endif
  
  loopDwellFrameLayout->addWidget(loopDwellTitle, 0, Qt::AlignTop);
  loopDwellFrameLayout->addWidget(_loopDwellSelector, 0, Qt::AlignTop);
  
  // loop delay (msecs)
  
  QFrame *loopDelayFrame = new QFrame(timeUpper);
  QVBoxLayout *loopDelayFrameLayout = new QVBoxLayout;
  loopDelayFrameLayout->setSpacing(2);
  loopDelayFrameLayout->setContentsMargins(2, 2, 2, 2);
  loopDelayFrame->setLayout(loopDelayFrameLayout);
  
  QLabel *loopDelayTitle = new QLabel(loopDelayFrame);
  loopDelayTitle->setText("Delay (msecs)");
  loopDelayTitle->setAlignment(Qt::AlignHCenter);

  _loopDelaySelector = new QSpinBox(loopDelayFrame);
  _loopDelaySelector->setMinimum(0);
  _loopDelaySelector->setMaximum(9999);
  _loopDelaySelector->setValue(_loopDelayMsecs);
#if QT_VERSION >= 0x067000
  connect(_loopDelaySelector, &QSpinBox::valueChanged,
          this, &TimeControl::_setLoopDelayMsecs);
#else
  connect(_loopDelaySelector, SIGNAL(valueChanged(int)),
          this, SLOT(_setLoopDelayMsecs(int)));
#endif
  
  loopDelayFrameLayout->addWidget(loopDelayTitle, 0, Qt::AlignTop);
  loopDelayFrameLayout->addWidget(_loopDelaySelector, 0, Qt::AlignTop);
  
  // start time editor
  
  QFrame *startTimeFrame = new QFrame(timeUpper);
  QVBoxLayout *startTimeFrameLayout = new QVBoxLayout;
  startTimeFrame->setLayout(startTimeFrameLayout);
  startTimeFrameLayout->setSpacing(0);
  startTimeFrameLayout->setContentsMargins(0, 0, 0, 0);
  startTimeFrame->setStyleSheet("border: 1px solid black; "
                                "padding: 2px 2px 2px 2px; ");

  QLabel *startTitle = new QLabel(startTimeFrame);
  startTitle->setText("Movie start time");
  startTitle->setAlignment(Qt::AlignHCenter);
  startTitle->setStyleSheet("background-color: lightgray;");
  
  _startTimeEdit = new QDateTimeEdit(timeUpper);
  _startTimeEdit->setDisplayFormat("yyyy/MM/dd hh:mm:ss");
  _startTimeEdit->setCalendarPopup(true);
  connect(_startTimeEdit, &QDateTimeEdit::dateTimeChanged,
          this, &TimeControl::_setStartTimeFromEdit);
  _startTimeEdit->setToolTip("Start time of movie");
  
  startTimeFrameLayout->addWidget(startTitle, 0, Qt::AlignTop);
  startTimeFrameLayout->addWidget(_startTimeEdit, 0, Qt::AlignTop);
  
  // end time label

  QFrame *endTimeFrame = new QFrame(_timePanel);
  QVBoxLayout *endTimeFrameLayout = new QVBoxLayout;
  endTimeFrame->setLayout(endTimeFrameLayout);
  endTimeFrameLayout->setSpacing(0);
  endTimeFrameLayout->setContentsMargins(0, 0, 0, 0);
  endTimeFrame->setStyleSheet("border: 1px solid black; "
                              "padding: 2px 2px 2px 2px; ");

  QLabel *endTitle = new QLabel(endTimeFrame);
  endTitle->setText("Movie end time");
  endTitle->setAlignment(Qt::AlignHCenter);
  endTitle->setStyleSheet("background-color: lightgray;");

  _endTimeLabel = new QLabel(_timePanel);
  _endTimeLabel->setText("yyyy/MM/dd hh:mm:ss");
  _endTimeLabel->setToolTip("End time of movie");
  
  endTimeFrameLayout->addWidget(endTitle, 0, Qt::AlignTop);
  endTimeFrameLayout->addWidget(_endTimeLabel, 0, Qt::AlignTop);

  // selected time label
  
  QFrame *selectedTimeFrame = new QFrame(_timePanel);
  QVBoxLayout *selectedTimeFrameLayout = new QVBoxLayout;
  selectedTimeFrame->setLayout(selectedTimeFrameLayout);
  selectedTimeFrameLayout->setSpacing(0);
  selectedTimeFrameLayout->setContentsMargins(0, 0, 0, 0);
  selectedTimeFrame->setLineWidth(1);
  selectedTimeFrame->setStyleSheet("border: 1px solid black; "
                                   "padding: 2px 2px 2px 2px; ");

  QLabel *selectedTitle = new QLabel(selectedTimeFrame);
  selectedTitle->setText("Selected time");
  selectedTitle->setAlignment(Qt::AlignHCenter);
  selectedTitle->setStyleSheet("background-color: lightgray;");

  _selectedTimeLabel = new QLabel(_timePanel);
  _selectedTimeLabel->setText("yyyy/MM/dd hh:mm:ss");
  _selectedTimeLabel->setToolTip("This is the selected data time");
  // _setGuiSelectedTime(_guiSelectedTime);
  
  selectedTimeFrameLayout->addWidget(selectedTitle, 0, Qt::AlignTop);
  selectedTimeFrameLayout->addWidget(_selectedTimeLabel, 0, Qt::AlignTop);
  
  // accept/cancel buttons

  QFrame *acceptCancelFrame = new QFrame(timeUpper);
  QVBoxLayout *acceptCancelFrameLayout = new QVBoxLayout;
  acceptCancelFrame->setLayout(acceptCancelFrameLayout);
  acceptCancelFrameLayout->setSpacing(2);
  acceptCancelFrameLayout->setContentsMargins(2, 2, 2, 2);
  
  _acceptButton = new QPushButton(acceptCancelFrame);
  _acceptButton->setText("Accept");
  connect(_acceptButton, &QPushButton::clicked, this,
          &TimeControl::_acceptGuiSelections);
  _acceptButton->setToolTip("Accept the selection");
  _acceptButton->setStyleSheet("padding: 2px 4px 2px 4px; "
                               "background-color: seagreen;");

  _cancelButton = new QPushButton(acceptCancelFrame);
  _cancelButton->setText("Cancel");
  connect(_cancelButton, &QPushButton::clicked, this,
          &TimeControl::_cancelGuiSelections);
  _cancelButton->setToolTip("Cancel the selection");
  _cancelButton->setStyleSheet("padding: 2px 4px 2px 4px; "
                               "background-color: red;");

  acceptCancelFrameLayout->addWidget(_acceptButton, 0, Qt::AlignTop);
  acceptCancelFrameLayout->addWidget(_cancelButton, 0, Qt::AlignTop);

  //////////////////////////////////////////////////////////////////////
  // lower panel contents
  //////////////////////////////////////////////////////////////////////

  // reset and export buttons
  
  QFrame *movieActionFrame = new QFrame(timeLower);
  QHBoxLayout *movieActionFrameLayout = new QHBoxLayout;
  movieActionFrame->setLayout(movieActionFrameLayout);
  movieActionFrameLayout->setSpacing(2);
  movieActionFrameLayout->setContentsMargins(0, 1, 0, 1);

  _resetButton = new QPushButton(movieActionFrame);
  _resetButton->setText("Reset");
  connect(_resetButton, &QPushButton::clicked, this,
          &TimeControl::_resetMovieDefinition);
  _resetButton->setToolTip(
    "Restore the movie definition that preceded the current edits");
  _resetButton->setStyleSheet("padding: 3px 4px 3px 4px;");
  
  _outputButton = new QPushButton(movieActionFrame);
  _outputButton->setText("Export");
  connect(_outputButton, &QPushButton::clicked, this,
          &TimeControl::_outputMovieLoop);
  _outputButton->setToolTip("Export movie frames and create an animation");
  _outputButton->setStyleSheet("padding: 3px 4px 3px 4px; "
                               "background-color: seagreen;");
  
  movieActionFrameLayout->addWidget(_resetButton, 0, Qt::AlignLeft);
  movieActionFrameLayout->addWidget(_outputButton, 0, Qt::AlignLeft);
  
  // fwd and back buttons
  
  QString buttonStyle("padding: 3px 4px 3px 4px; "
                      "background-color: seagreen;");
  
  QFrame *backButtonFrame = new QFrame(timeLower);
  QHBoxLayout *backButtonFrameLayout = new QHBoxLayout;
  backButtonFrame->setLayout(backButtonFrameLayout);
  backButtonFrameLayout->setSpacing(1);
  backButtonFrameLayout->setContentsMargins(0, 1, 0, 1);
  
  _goBack1Button = new QPushButton(backButtonFrame);
  _goBack1Button->setText("<");
  connect(_goBack1Button, &QPushButton::clicked, this, &TimeControl::goBack1);
  _goBack1Button->setToolTip("Go back by 1 frame");
  _goBack1Button->setStyleSheet(buttonStyle);

  _shiftBack1Button = new QPushButton(backButtonFrame);
  _shiftBack1Button->setText("<<");
  connect(_shiftBack1Button, &QPushButton::clicked,
          this, &TimeControl::_shiftBack1);
  _shiftBack1Button->setToolTip(
    "Shift back by 1 movie duration; use Accept to apply");
  _shiftBack1Button->setStyleSheet(buttonStyle);
  
  _shiftBack3Button = new QPushButton(backButtonFrame);
  _shiftBack3Button->setText("<<<");
  connect(_shiftBack3Button, &QPushButton::clicked,
          this, &TimeControl::_shiftBack3);
  _shiftBack3Button->setToolTip(
    "Shift back by 3 movie durations; use Accept to apply");
  _shiftBack3Button->setStyleSheet(buttonStyle);
  
  backButtonFrameLayout->addWidget(_shiftBack3Button, 0, Qt::AlignLeft);
  backButtonFrameLayout->addWidget(_shiftBack1Button, 0, Qt::AlignLeft);
  backButtonFrameLayout->addWidget(_goBack1Button, 0, Qt::AlignLeft);

  QFrame *fwdButtonFrame = new QFrame(timeLower);
  QHBoxLayout *fwdButtonFrameLayout = new QHBoxLayout;
  fwdButtonFrame->setLayout(fwdButtonFrameLayout);
  fwdButtonFrameLayout->setSpacing(1);
  fwdButtonFrameLayout->setContentsMargins(0, 1, 0, 1);
  
  _goFwd1Button = new QPushButton(fwdButtonFrame);
  _goFwd1Button->setText(">");
  connect(_goFwd1Button, &QPushButton::clicked, this, &TimeControl::goFwd1);
  _goFwd1Button->setToolTip("Go forward by 1 frame");
  _goFwd1Button->setStyleSheet(buttonStyle);
    
  _shiftFwd1Button = new QPushButton(fwdButtonFrame);
  _shiftFwd1Button->setText(">>");
  connect(_shiftFwd1Button, &QPushButton::clicked,
          this, &TimeControl::_shiftFwd1);
  _shiftFwd1Button->setToolTip(
    "Shift forward by 1 movie duration; use Accept to apply");
  _shiftFwd1Button->setStyleSheet(buttonStyle);

  _shiftFwd3Button = new QPushButton(fwdButtonFrame);
  _shiftFwd3Button->setText(">>>");
  connect(_shiftFwd3Button, &QPushButton::clicked,
          this, &TimeControl::_shiftFwd3);
  _shiftFwd3Button->setToolTip(
    "Shift forward by 3 movie durations; use Accept to apply");
  _shiftFwd3Button->setStyleSheet(buttonStyle);

  fwdButtonFrameLayout->addWidget(_goFwd1Button, 0, Qt::AlignRight);
  fwdButtonFrameLayout->addWidget(_shiftFwd1Button, 0, Qt::AlignRight);
  fwdButtonFrameLayout->addWidget(_shiftFwd3Button, 0, Qt::AlignRight);

  // time slider
  
  QFrame *timeSliderFrame = new QFrame(timeLower);
  QHBoxLayout *timeSliderFrameLayout = new QHBoxLayout;
  timeSliderFrameLayout->setSpacing(1);
  timeSliderFrameLayout->setContentsMargins(0, 1, 0, 1);
  timeSliderFrame->setLayout(timeSliderFrameLayout);
  // timeSliderFrame->setStyleSheet("border: 1px solid black; ");
  
  _timeSlider = new QSlider(Qt::Horizontal);
  _timeSlider->setFocusPolicy(Qt::StrongFocus);
  _timeSlider->setTickPosition(QSlider::TicksBothSides);
  _timeSlider->setTickInterval(1);
  _timeSlider->setTracking(true);
  _timeSlider->setSingleStep(1);
  _timeSlider->setPageStep(0);
  _timeSlider->setFixedWidth(200);
  _timeSlider->setToolTip("Drag to change time frame");
  _timeSlider->setMinimum(0);
  _timeSlider->setMaximum(std::max(0, getFrameCount() - 1));
  
  // nframes and frame interval

  _nFramesSelector = new QSpinBox(timeSliderFrame);
  _nFramesSelector->setMinimum(1);
  _nFramesSelector->setMaximum(Constants::MAX_FRAMES);
  _nFramesSelector->setPrefix("N frames: ");
  _nFramesSelector->setValue(_nFramesMovie);
  _nFramesSelector->setContentsMargins(2, 2, 2, 2);
#if QT_VERSION >= 0x067000
  connect(_nFramesSelector, &QSpinBox::valueChanged,
          this, &TimeControl::_setNFrames);
#else
  connect(_nFramesSelector, SIGNAL(valueChanged(int)),
          this, SLOT(_setNFrames(int)));
#endif

  _frameIntervalSelector = new QDoubleSpinBox(timeSliderFrame);
  _frameIntervalSelector->setMinimum(1.0);
  _frameIntervalSelector->setMaximum(_params.max_frame_interval_secs);
  _frameIntervalSelector->setDecimals(0);
  _frameIntervalSelector->setPrefix("Interval (secs): ");
  _frameIntervalSelector->setValue(_frameIntervalSecs);
  _frameIntervalSelector->setContentsMargins(2, 2, 2, 2);
#if QT_VERSION >= 0x067000
  connect(_frameIntervalSelector, &QDoubleSpinBox::valueChanged,
          this, &TimeControl::_setFrameIntervalSecs);
#else
  connect(_frameIntervalSelector, SIGNAL(valueChanged(double)),
          this, SLOT(_setFrameIntervalSecs(double)));
#endif

  // connect signals and slots
  
  connect(_timeSlider, &QSlider::actionTriggered,
          this, &TimeControl::_timeSliderActionTriggered);
  
  connect(_timeSlider, &QSlider::valueChanged,
          this, &TimeControl::_timeSliderValueChanged);
  
  connect(_timeSlider, &QSlider::sliderReleased,
          this, &TimeControl::_timeSliderReleased);
  
  connect(_timeSlider, &QSlider::sliderPressed,
          this, &TimeControl::_timeSliderPressed);
  
  timeSliderFrameLayout->addWidget(_nFramesSelector, 0, Qt::AlignLeft);
  timeSliderFrameLayout->addWidget(_timeSlider, 0, Qt::AlignCenter);
  timeSliderFrameLayout->addWidget(_frameIntervalSelector, 0, Qt::AlignRight);

  // add widgets to layouts
  
  int stretch = 0;
  timeUpperLayout->addWidget(startStopFrame, stretch, Qt::AlignLeft);
  timeUpperLayout->addWidget(realtimeFrame, stretch,
                             Qt::AlignLeft | Qt::AlignTop);
  timeUpperLayout->addWidget(sweepFrame, stretch,
                             Qt::AlignLeft | Qt::AlignTop);
  timeUpperLayout->addWidget(_scanFramesFrame, stretch,
                             Qt::AlignLeft | Qt::AlignTop);
  timeUpperLayout->addWidget(loopDwellFrame, stretch, Qt::AlignRight);
  timeUpperLayout->addWidget(loopDelayFrame, stretch, Qt::AlignRight);
  timeUpperLayout->addWidget(startTimeFrame, stretch, Qt::AlignRight);
  timeUpperLayout->addWidget(endTimeFrame, stretch, Qt::AlignRight);
  timeUpperLayout->addWidget(selectedTimeFrame, stretch, Qt::AlignLeft);
  timeUpperLayout->addWidget(acceptCancelFrame, stretch, Qt::AlignRight);
  
  timeLowerLayout->addWidget(movieActionFrame, 0, Qt::AlignLeft);
  timeLowerLayout->addWidget(backButtonFrame, stretch, Qt::AlignLeft);
  timeLowerLayout->addWidget(timeSliderFrame, stretch, Qt::AlignCenter);
  timeLowerLayout->addWidget(fwdButtonFrame, stretch, Qt::AlignRight);

  // QDialog otherwise assigns an automatic default push button, causing
  // Enter used to commit a spin-box edit to invoke Start as a second action.
  // Controller commands should run only when their button is explicitly used.
  const QList<QPushButton *> commandButtons =
    findChildren<QPushButton *>();
  for (QPushButton *button : commandButtons) {
    button->setAutoDefault(false);
    button->setDefault(false);
  }
  
}

////////////////////////////////
// has the time changed?

bool TimeControl::timeHasChanged()
{
  if (_timeHasChanged) {
    _timeHasChanged = false;
    return true;
  } else {
    return false;
  }
}

  ////////////////////////////////
// enable the gui elements

void TimeControl::setEnabled(bool val)
{
  _startTimeEdit->setEnabled(val);
  _goBack1Button->setEnabled(val);
  _goFwd1Button->setEnabled(val);
  _shiftBack1Button->setEnabled(val);
  _shiftFwd1Button->setEnabled(val);
  _shiftBack3Button->setEnabled(val);
  _shiftFwd3Button->setEnabled(val);
}

/////////////////////////////////////////////////////////////
// get the selected time

DateTime TimeControl::getSelectedTime() const
{
  const TimelineFrame *frame = getFrame(_frameIndex);
  return frame ? DateTime(frame->start) : _startTime;
}

DateTime TimeControl::getSelectedFrameMid() const
{
  const TimelineFrame *frame = getFrame(_frameIndex);
  if (frame) {
    return DateTime(frame->mid);
  }
  DateTime mid(_startTime);
  mid += _frameIntervalSecs / 2.0;
  return mid;
}

const TimelineFrame *TimeControl::getFrame(int frameIndex) const
{
  const vector<TimelineFrame> &frames =
    isMovieActive() ? _movieTimelineFrames : _timelineFrames;
  if (frameIndex < 0 || frameIndex >= static_cast<int>(frames.size())) {
    return nullptr;
  }
  return &frames[frameIndex];
}

DateTime TimeControl::_getGuiSelectedTime() const
{
  if (isMovieActive()) {
    const TimelineFrame *frame = getFrame(_guiFrameIndex);
    if (frame) {
      return DateTime(scanFramesActive() ? frame->mid : frame->start);
    }
  }
  if (scanFramesActive()) {
    // with scan frames, the scan time
    const vector<TimelineFrame> frames = _guiFrames();
    if (!frames.empty()) {
      return DateTime(frames[std::clamp(_guiFrameIndex, 0,
                                        (int) frames.size() - 1)].mid);
    }
  }
  DateTime stime(_guiStartTime + _guiFrameIndex * _guiFrameIntervalSecs);
  return stime;
}

/////////////////////////////////////////////////////////////
// get the end time

DateTime TimeControl::getEndTime() const
{
  const TimelineFrame *frame = getFrame(getFrameCount() - 1);
  if (!frame) {
    return _startTime;
  }
  return DateTime(scanFramesActive() ? frame->mid : frame->start);
}

DateTime TimeControl::_getGuiEndTime() const
{
  if (scanFramesActive()) {
    const vector<TimelineFrame> frames = _guiFrames();
    if (!frames.empty()) {
      return DateTime(frames.back().mid);
    }
  }
  DateTime stime(_guiStartTime + (_guiNFramesMovie - 1) * _guiFrameIntervalSecs);
  return stime;
}

int TimeControl::getFrameCount() const
{
  return static_cast<int>(isMovieActive() ? _movieTimelineFrames.size() :
                          _timelineFrames.size());
}

/////////////////////////////////////////////////////////////
// configure a single accepted frame for automatic image output

void TimeControl::configureAutomaticImageTime(const DateTime &imageTime)
{
  if (isMovieActive()) {
    _stopMovie("automatic image time configuration",
               MovieStopPolicy::StayArchive);
  }

  // Centre the single frame on the target time, as CIDD did for its
  // archive start, so the data gathered for the frame (closest to its
  // centre, by default) are those nearest the image's nominal time.
  // one regular frame, even with scan frames on
  _scanFramesSuspended = true;
  _startTime = imageTime;
  _startTime -= _frameIntervalSecs / 2.0;
  _nFramesMovie = 1;
  _frameIndex = 0;
  _guiStartTime = _startTime;
  _guiNFramesMovie = _nFramesMovie;
  _guiFrameIntervalSecs = _frameIntervalSecs;
  _guiFrameIndex = _frameIndex;
  _computeFrameTimes();

  _publishTimelineRange();
  emit timelineRangeChanged(_gd.epoch_start, _gd.epoch_end);

  _updateTimesInGui();
  _enableAcceptCancel(false);
  _timeHasChanged = true;
  emit selectedTimeChanged();
}

/////////////////////////////////////////////////////////////
// restore accepted display state after a scheduled output batch

void TimeControl::restoreAfterAutomaticImages(const DateTime &startTime,
                                              int frameCount,
                                              double frameIntervalSecs,
                                              int frameIndex,
                                              bool realtime)
{
  if (isMovieActive()) {
    _stopMovie("automatic image state restoration",
               MovieStopPolicy::StayArchive);
  }

  _scanFramesSuspended = false;
  _startTime = startTime;
  _nFramesMovie = std::max(1, frameCount);
  _frameIntervalSecs = std::max(1.0, frameIntervalSecs);
  _frameIndex = std::clamp(frameIndex, 0, _nFramesMovie - 1);
  _guiStartTime = _startTime;
  _guiNFramesMovie = _nFramesMovie;
  _guiFrameIntervalSecs = _frameIntervalSecs;
  _guiFrameIndex = _frameIndex;
  _setRealtimeMode(realtime);
  _computeFrameTimes();
  _publishTimelineRange();
  emit timelineRangeChanged(_gd.epoch_start, _gd.epoch_end);
  _updateTimesInGui();
  _enableAcceptCancel(false);
  _timeHasChanged = true;
  emit selectedTimeChanged();
}

/////////////////////////////////////////////////////////////////////
// accept or cancel gui selections
// data retrieval does not change until the selections are accepted

void TimeControl::_acceptGuiSelections()
{
  // Stop showing an immutable cached frame before a manual controller edit
  // requests live data again. During build/playback the movie state owns the
  // displayed image and therefore bypasses this path.
  if (!isMovieActive()) {
    _manager->stopMoviePlayback();
  }
  const bool movieRangeChanged = _startTime != _guiStartTime ||
    _nFramesMovie != _guiNFramesMovie ||
    fabs(_frameIntervalSecs - _guiFrameIntervalSecs) > 1.0e-6;
  _startTime = _guiStartTime;
  _nFramesMovie = _guiNFramesMovie;
  _frameIntervalSecs = _guiFrameIntervalSecs;
  _frameIndex = _guiFrameIndex;
  _enableAcceptCancel(false);
  _computeFrameTimes();

  // Publish the accepted movie limits back to the controls as one coherent
  // update. Blocking the editable start-time signal prevents this model-to-
  // view synchronization from being mistaken for another pending user edit.
  if (_startTimeEdit && _endTimeLabel) {
    const QSignalBlocker startBlocker(_startTimeEdit);
    _startTimeEdit->setDateTime(getQDateTime(_startTime));
    _endTimeLabel->setText(getEndTime().asString(0).c_str());
  }
  if (movieRangeChanged) {
    // Keep the legacy request epoch synchronized with this dialog. Its end is
    // the end of the final frame, matching the canvas band and CIDD semantics.
    _publishTimelineRange();
    emit timelineRangeChanged(_gd.epoch_start, _gd.epoch_end);
  } else {
    _publishSelectedFrame();
  }
  _timeHasChanged = true;
  emit selectedTimeChanged();
}

void TimeControl::_cancelGuiSelections()
{
  const bool restoreMode = _resetDefinitionValid;
  const bool restoreRealtime = _resetRealtime;
  _guiStartTime = _startTime;
  _guiNFramesMovie = _nFramesMovie;
  _guiFrameIntervalSecs = _frameIntervalSecs;
  _guiFrameIndex = _frameIndex;
  _updateTimesInGui();
  const QSignalBlocker framesBlocker(_nFramesSelector);
  const QSignalBlocker intervalBlocker(_frameIntervalSelector);
  const QSignalBlocker sliderBlocker(_timeSlider);
  _nFramesSelector->setValue(_guiNFramesMovie);
  _frameIntervalSelector->setValue(_guiFrameIntervalSecs);
  _timeSlider->setMaximum(std::max(0, _guiFrameCount() - 1));
  _timeSlider->setSliderPosition(_guiFrameIndex);
  _resetDefinitionValid = false;
  _enableAcceptCancel(false);
  _computeFrameTimes();
  _updateResetButton();
  if (restoreMode) {
    _setRealtimeMode(restoreRealtime);
  }
}

////////////////////////////////////////////////////////
// start/stop the movie, output movie loop to file

void TimeControl::_startMovie()
{
  _beginMovieBuild(false);
}

void TimeControl::_beginMovieBuild(bool outputAfterBuild)
{
  if (_guiNFramesMovie < 1) {
    return;
  }

  _movieTimer->stop();
  _manager->cancelMovieBuild();
  _manager->stopMoviePlayback();
  _acceptGuiSelections();
  _movieTimelineFrames = _timelineFrames;
  if (_movieTimelineFrames.empty()) {
    return;
  }

  // A movie is a frozen archive snapshot. Leaving realtime here stops its
  // cadence and makes the checkbox accurately describe the display owner.
  // Retain only the transition preference; realtime itself remains inactive.
  _resumeRealtimeAfterMovie = isRealtime();
  _transitionTo(OperatingState::MovieBuilding);
  _outputAfterBuild = outputAfterBuild;
  _setMovieDefinitionControlsEnabled(false);
  _manager->movieStateChanged();
  _renderedMovieFrames.assign(_movieTimelineFrames.size(), false);
  _buildingFrameIndex = -1;
  _playbackFrameIndex = -1;
  _playbackDirection = 1;
  _timePlot->setRenderedFrames(_renderedMovieFrames, -1);
  _movieBuildId = _manager->prepareMovieBuild(
    static_cast<int>(_movieTimelineFrames.size()));
  _startButton->setEnabled(false);
  _outputButton->setEnabled(false);
  _requestMovieFrame(0);
}

void TimeControl::_stopMovie()
{
  _stopMovie("Stop button");
}

void TimeControl::_stopMovie(const char *reason, MovieStopPolicy policy)
{
  if (!isMovieActive()) {
    return;
  }
  const bool resumeRealtime =
    policy == MovieStopPolicy::RestorePreviousMode &&
    _resumeRealtimeAfterMovie;
  _resumeRealtimeAfterMovie = false;

  if (_params.debug) {
    cerr << "Movie build: stopping movie reason=" << reason
         << " state=" << static_cast<int>(_operatingState)
         << " expectedFrame=" << _buildingFrameIndex + 1 << endl;
  }
  _movieTimer->stop();
  _manager->cancelMovieBuild();
  _movieBuildId = 0;
  _transitionTo(OperatingState::LiveArchive);
  _outputAfterBuild = false;
  _setMovieDefinitionControlsEnabled(true);
  _enableAcceptCancel(false);
  _manager->movieStateChanged();
  _buildingFrameIndex = -1;
  _playbackFrameIndex = -1;
  _startButton->setEnabled(true);
  _outputButton->setEnabled(true);
  _timePlot->setRenderedFrames(std::vector<bool>(), -1);
  _movieTimelineFrames.clear();

  // Return ownership of the canvas to the live layers whenever either movie
  // construction or playback stops. Refresh at the selected movie time so we
  // do not expose data retained from the last frame constructed underneath
  // the immutable playback image.
  _manager->restoreLiveDisplayAfterMovie();
  _timeHasChanged = true;
  emit selectedTimeChanged();
  // _manager->statusBar()->showMessage("Movie stopped", 3000);
  if (resumeRealtime) {
    // Entering realtime schedules one immediate update, replacing the movie
    // frame selection with the current live edge and forcing a fresh reload.
    _setRealtimeMode(true);
  }
}

////////////////////////////////////////////////////////
// restore the pre-edit movie definition and fit its complete range

void TimeControl::_resetMovieDefinition()
{
  if (isMovieActive()) {
    return;
  }

  if (_resetDefinitionValid) {
    const bool restoreRealtime = _resetRealtime;
    _guiStartTime = _resetStartTime;
    _guiNFramesMovie = _resetNFramesMovie;
    _guiFrameIntervalSecs = _resetFrameIntervalSecs;
    _guiFrameIndex = std::clamp(
      _resetFrameIndex, 0, std::max(0, _guiFrameCount() - 1));

    // Publish the interdependent controls as one definition. Their normal
    // edit handlers must not observe a partially restored range.
    const QSignalBlocker startBlocker(_startTimeEdit);
    const QSignalBlocker framesBlocker(_nFramesSelector);
    const QSignalBlocker intervalBlocker(_frameIntervalSelector);
    const QSignalBlocker sliderBlocker(_timeSlider);
    _startTimeEdit->setDateTime(getQDateTime(_guiStartTime));
    _nFramesSelector->setValue(_guiNFramesMovie);
    _frameIntervalSelector->setValue(_guiFrameIntervalSecs);
    _timeSlider->setMaximum(std::max(0, _guiFrameCount() - 1));
    _timeSlider->setSliderPosition(_guiFrameIndex);
    _acceptGuiSelections();
    _setRealtimeMode(restoreRealtime);
  }

  _resetDefinitionValid = false;
  // Accepting the restored definition updates the controller timeline but
  // does not normally republish controls which already drove the time plot.
  // Reset changes those controls under signal blockers, so synchronize the
  // plot's movie bounds before fitting its view to the restored range.
  _updateTimePlot();
  _timePlot->fitMovie();
  _updateResetButton();
}

void TimeControl::_requestMovieFrame(int frameIndex)
{
  if (!isMovieBuilding() || frameIndex < 0 ||
      frameIndex >= static_cast<int>(_movieTimelineFrames.size()) ||
      _movieBuildId == 0) {
    return;
  }

  _buildingFrameIndex = frameIndex;
  _guiFrameIndex = frameIndex;
  _frameIndex = frameIndex;
  if (_params.debug) {
    cerr << "Movie build: requesting frame " << frameIndex + 1
         << " of " << _movieTimelineFrames.size()
         << " buildId=" << _movieBuildId
         << " at " << _getGuiSelectedTime().asString(0) << endl;
  }
  {
    const QSignalBlocker sliderBlocker(_timeSlider);
    _timeSlider->setSliderPosition(frameIndex);
  }
  _updateSelectedTimeInGui();
  // Frame construction advances only the selection within the immutable
  // Start snapshot. It must not rebuild the accepted live timeline while
  // asynchronous readers are resolving the previous frame.
  _publishSelectedFrame();
  _timeHasChanged = true;
  emit selectedTimeChanged();
  _timePlot->setRenderedFrames(_renderedMovieFrames, frameIndex);
  _manager->beginMovieFrameBuild(_movieBuildId, frameIndex);
}

void TimeControl::movieFrameRendered(uint64_t buildId, int frameIndex)
{
  if (_params.debug) {
    cerr << "Movie build: received captured frame " << frameIndex + 1
         << " buildId=" << buildId
         << " state=" << static_cast<int>(_operatingState)
         << " expectedFrame=" << _buildingFrameIndex + 1
         << " cacheSize=" << _renderedMovieFrames.size() << endl;
  }
  if (!isMovieBuilding() ||
      buildId != _movieBuildId ||
      frameIndex != _buildingFrameIndex || frameIndex < 0 ||
      frameIndex >= static_cast<int>(_renderedMovieFrames.size())) {
    if (_params.debug) {
      cerr << "Movie build: rejected captured frame " << frameIndex + 1
           << " because controller state changed before delivery" << endl;
    }
    return;
  }

  _renderedMovieFrames[frameIndex] = true;
  if (_params.debug) {
    cerr << "Movie build: captured frame " << frameIndex + 1
         << " of " << _nFramesMovie << endl;
  }
  _buildingFrameIndex = -1;
  _timePlot->setRenderedFrames(_renderedMovieFrames, -1);
  if (frameIndex + 1 < static_cast<int>(_movieTimelineFrames.size())) {
    _requestMovieFrame(frameIndex + 1);
  } else if (_outputAfterBuild) {
    _finishMovieOutput();
  } else {
    _startMoviePlayback();
  }
}

/////////////////////////////////////////////////////////////
// leave Building state when a ready frame cannot be captured

void TimeControl::movieFrameCaptureFailed(uint64_t buildId,
                                          int frameIndex,
                                          const QString &error)
{
  if (!isMovieBuilding() ||
      buildId != _movieBuildId ||
      frameIndex != _buildingFrameIndex) {
    return;
  }

  // const QString message = tr("Movie frame %1 capture failed: %2")
  //   .arg(frameIndex + 1).arg(error);

  // Use the normal stop path so cached playback, disabled controls, and the
  // live data request are restored together. Replace its routine Stop message
  // with the actionable failure after that cleanup has completed.
  _stopMovie("frame capture failure");
  // _manager->statusBar()->showMessage(message, 15000);
}

void TimeControl::_startMoviePlayback()
{
  _transitionTo(OperatingState::MoviePlaying);
  _manager->movieStateChanged();
  _buildingFrameIndex = -1;
  _playbackDirection = 1;
  // _manager->statusBar()->showMessage("Movie ready", 3000);
  _outputButton->setEnabled(true);
  _showPlaybackFrame(0, true);
}

void TimeControl::_showPlaybackFrame(int frameIndex, bool firstFrame)
{
  if (!isMoviePlaying()) {
    return;
  }
  if (!_manager->showMovieFrame(frameIndex)) {
    // A missing cached frame would otherwise leave the movie in Playing
    // state with its timer stopped. Stop it so the controls and the live
    // display are restored.
    cerr << "WARNING - TimeControl: movie frame " << frameIndex + 1
         << " is not available, stopping playback" << endl;
    _stopMovie("movie frame unavailable");
    return;
  }

  _playbackFrameIndex = frameIndex;
  _frameIndex = frameIndex;
  _guiFrameIndex = frameIndex;
  _publishSelectedFrame();
  {
    const QSignalBlocker sliderBlocker(_timeSlider);
    _timeSlider->setSliderPosition(frameIndex);
  }
  _updateSelectedTimeInGui();

  const int lastFrame = getFrameCount() - 1;
  const bool endpoint = !firstFrame &&
    ((!_isSweep && frameIndex == lastFrame) ||
     (_isSweep && ((_playbackDirection > 0 && frameIndex == lastFrame) ||
                   (_playbackDirection < 0 && frameIndex == 0))));
  _movieTimer->start(endpoint ? _loopDelayMsecs : _loopDwellMsecs);
}

void TimeControl::_advanceMoviePlayback()
{
  if (!isMoviePlaying() || getFrameCount() < 1) {
    return;
  }
  if (getFrameCount() == 1) {
    _showPlaybackFrame(0);
    return;
  }

  const int lastFrame = getFrameCount() - 1;
  int nextFrame = _playbackFrameIndex;
  if (_isSweep) {
    if (_playbackFrameIndex >= lastFrame) {
      _playbackDirection = -1;
    } else if (_playbackFrameIndex <= 0) {
      _playbackDirection = 1;
    }
    nextFrame += _playbackDirection;
  } else {
    nextFrame = (_playbackFrameIndex >= lastFrame) ? 0 :
                _playbackFrameIndex + 1;
  }
  _showPlaybackFrame(nextFrame);
}

void TimeControl::_outputMovieLoop()
{
  if (isMovieBuilding()) {
    // _manager->statusBar()->showMessage(
    //   "Wait for the current movie build to finish", 3000);
    return;
  }

  if (isMoviePlaying()) {
    // _manager->statusBar()->showMessage("Writing movie loop images");
    QString message;
    const bool success = _manager->exportMovieLoop(message);
    if (success) {
      QMessageBox::information(this, tr("Movie loop saved"), message);
    } else {
      QMessageBox::warning(this, tr("Movie loop output"), message);
    }
    return;
  }

  _beginMovieBuild(true);
}

void TimeControl::_finishMovieOutput()
{
  // _manager->statusBar()->showMessage("Writing movie loop images");
  QString message;
  const bool success = _manager->exportMovieLoop(message);

  // Output builds use the same immutable cache as playback, but ownership of
  // the live canvases returns immediately after the files have been written.
  _stopMovie("movie export completed");
  if (success) {
    QMessageBox::information(this, tr("Movie loop saved"), message);
  } else {
    QMessageBox::warning(this, tr("Movie loop output"), message);
  }
}

/////////////////////////////////////////////////////////////////////
// grab the start time from the editor widget

void TimeControl::_setStartTimeFromEdit(const QDateTime &val)
{
  _captureResetDefinition();
  _enterArchiveModeForTimeChange();
  QDate dd = val.date();
  QTime tt = val.time();
  _guiStartTime.set(dd.year(), dd.month(), dd.day(),
                    tt.hour(), tt.minute(), tt.second());
  _endTimeLabel->setText(_getGuiEndTime().asString(0).c_str());
  _updateSelectedTimeInGui();
  _enableAcceptCancel(true);
}

////////////////////////////////////////////////////////
// update GUI times from start time

void TimeControl::_updateTimesInGui()
{

  if (!_startTimeEdit) {
    return;
  }

  QDateTime qtime = getQDateTime(_guiStartTime);
  const QSignalBlocker startBlocker(_startTimeEdit);
  _startTimeEdit->setDateTime(qtime);
  
  // the pending frames may differ in number (scan frames)
  const int nGuiFrames = std::max(1, _guiFrameCount());
  _guiFrameIndex = std::clamp(_guiFrameIndex, 0, nGuiFrames - 1);
  if (_timeSlider) {
    const QSignalBlocker sliderBlocker(_timeSlider);
    _timeSlider->setMaximum(nGuiFrames - 1);
    _timeSlider->setSliderPosition(_guiFrameIndex);
  }

  _endTimeLabel->setText(_getGuiEndTime().asString(0).c_str());
  _selectedTimeLabel->setText(_getGuiSelectedTime().asString(0).c_str());

  _computeFrameTimes();
  _updateTimePlot();
  _updateScanFramesControl();

}

////////////////////////////////////////////////////////
// update GUI selected time

void TimeControl::_updateSelectedTimeInGui()
{
  if (!_selectedTimeLabel) {
    return;
  }
  _selectedTimeLabel->setText(_getGuiSelectedTime().asString(0).c_str());
  _updateTimePlot();
}

////////////////////////////////////////////////////////
// update the compact time plot from pending GUI state

void TimeControl::_updateTimePlot()
{
  if (_timePlot) {
    vector<time_t> edges;
    if (scanFramesActive()) {
      const vector<TimelineFrame> frames =
        isMovieActive() ? _movieTimelineFrames : _guiFrames();
      for (const TimelineFrame &frame : frames) {
        edges.push_back(frame.start);
      }
      if (!frames.empty()) {
        edges.push_back(frames.back().end);
      }
    }
    _timePlot->setFrameEdges(edges);
    _timePlot->setMovieState(_guiStartTime.utime(), _guiNFramesMovie,
                             _guiFrameIntervalSecs, _guiFrameIndex);
  }
  _updateResetButton();
}

////////////////////////////////////////////////////////
// retain one undo point before a movie definition is altered

void TimeControl::_captureResetDefinition()
{
  if (_resetDefinitionValid) {
    return;
  }
  _resetStartTime = _startTime;
  _resetNFramesMovie = _nFramesMovie;
  _resetFrameIntervalSecs = _frameIntervalSecs;
  _resetFrameIndex = _frameIndex;
  _resetRealtime = isRealtime();
  _resetDefinitionValid = true;
  _updateResetButton();
}

////////////////////////////////////////////////////////
// expose Reset only while it has an observable effect

void TimeControl::_updateResetButton()
{
  if (!_resetButton) {
    return;
  }
  const bool enabled = _resetDefinitionValid && !isMovieActive();
  _resetButton->setEnabled(enabled);
  _resetButton->setStyleSheet(
    enabled ? "padding: 3px 4px 3px 4px; background-color: seagreen;" :
              "padding: 3px 4px 3px 4px; background-color: lightgray;");
}

////////////////////////////////////////////////////////
// refresh grid and symbolic-product availability rows

void TimeControl::refreshDataAvailability()
{
  if (!_timePlot) {
    return;
  }

  TimePlotSeries gridSeries;
  time_t selectedGridTime = 0;
  const int fieldIndex = _manager->getSelectedFieldIndex();
  if (fieldIndex >= 0 && fieldIndex < _gd.num_datafields) {
    const MdvReader *reader = _gd.mread[fieldIndex];
    if (reader) {
      gridSeries.label = reader->legend_name;
      gridSeries.times = reader->getTimeList();
      selectedGridTime = reader->h_date.utime();
    }
  }
  _timePlot->setGridSeries(gridSeries, selectedGridTime);

  vector<TimePlotSeries> productSeries;
  if (_gd.prod.products_on && _gd.prod_mgr) {
    for (int ii = 0; ii < _gd.prod_mgr->get_num_products(); ++ii) {
      const Product *product = _gd.prod_mgr->getProduct(ii);
      if (!product || !product->_active) {
        continue;
      }
      TimePlotSeries series;
      series.label = product->_prodInfo.menu_label;
      series.times = product->getAvailableTimes();
      productSeries.push_back(std::move(series));
    }
  }
  _timePlot->setProductSeries(productSeries);
}

////////////////////////////////////////////////////////
// select and immediately accept a frame clicked in the time plot

void TimeControl::_selectFrameFromTimePlot(int frameIndex)
{
  if (frameIndex < 0 || frameIndex >= _guiFrameCount() ||
      frameIndex == _guiFrameIndex) {
    return;
  }

  if (isMovieActive()) {
    _stopMovie("time-plot frame selection", MovieStopPolicy::StayArchive);
  }
  _enterArchiveModeForTimeChange();

  _guiFrameIndex = frameIndex;
  {
    const QSignalBlocker sliderBlocker(_timeSlider);
    _timeSlider->setSliderPosition(frameIndex);
  }
  _updateSelectedTimeInGui();
  _acceptGuiSelections();
}

////////////////////////////////////////////////////////
// apply any frame-aligned plot gesture as one pending movie definition

void TimeControl::_applyPendingMovieRange(time_t startTime, int nFrames)
{
  if (nFrames < 1 || nFrames > Constants::MAX_FRAMES) {
    return;
  }
  if (isMovieActive()) {
    _stopMovie("time-plot range edit", MovieStopPolicy::StayArchive);
  }
  _captureResetDefinition();
  _enterArchiveModeForTimeChange();

  const DateTime selectedTime = _getGuiSelectedTime();
  _guiStartTime.set(startTime);
  _guiNFramesMovie = nFrames;
  if (scanFramesActive()) {
    _guiFrameIndex = _frameIndexForTime(_guiFrames(), selectedTime.utime());
  } else {
    _guiFrameIndex = std::clamp(
      static_cast<int>(llround((selectedTime.utime() - startTime) /
                               _guiFrameIntervalSecs)),
      0, nFrames - 1);
  }

  // All drag gestures change several interdependent controls. Block their
  // signals so observers see one coherent pending movie definition and only
  // Accept publishes it to readers and external coordinate clients.
  const QSignalBlocker startBlocker(_startTimeEdit);
  const QSignalBlocker framesBlocker(_nFramesSelector);
  const QSignalBlocker sliderBlocker(_timeSlider);
  _startTimeEdit->setDateTime(getQDateTime(_guiStartTime));
  _nFramesSelector->setValue(_guiNFramesMovie);
  _timeSlider->setMaximum(std::max(0, _guiFrameCount() - 1));
  _timeSlider->setSliderPosition(_guiFrameIndex);
  _endTimeLabel->setText(_getGuiEndTime().asString(0).c_str());
  _selectedTimeLabel->setText(_getGuiSelectedTime().asString(0).c_str());
  _updateTimePlot();
  _enableAcceptCancel(true);
}

////////////////////////////////////////////////////////
// go back by 1 time step
// accepted immediately

void TimeControl::goBack1()
{
  if (isMovieActive()) {
    _stopMovie("previous-frame action", MovieStopPolicy::StayArchive);
  }
  // change index
  if (_guiFrameIndex == 0) {
    return;
  } else if (_guiFrameIndex < 0) {
    _guiFrameIndex = 0;
  } else {
    _guiFrameIndex -= 1;
  }
  _enterArchiveModeForTimeChange();
  // move slider
  _timeSliderInProgress = true;
  _timeSlider->setSliderPosition(_guiFrameIndex);
  _timeSliderInProgress = false;
  // update GUI
  _updateSelectedTimeInGui();
  // accepte updated time
  _acceptGuiSelections();
}

/////////////////////////////////////////////////////////////
// stage a whole-range shift without publishing new request times

void TimeControl::_shiftPendingMovieRange(int movieDurations)
{
  if (movieDurations == 0) {
    return;
  }
  if (isMovieActive()) {
    _stopMovie("movie-range shift", MovieStopPolicy::StayArchive);
  }

  // Repeated button presses accumulate in the pending view, but retain one
  // reset point so Cancel restores the complete pre-edit definition and mode.
  _captureResetDefinition();
  _enterArchiveModeForTimeChange();
  _guiStartTime += _getGuiMovieDurationSecs() * movieDurations;

  // Keep the selected frame at the same relative position in the shifted
  // range. Only Accept publishes the new bounds to readers and Products.
  _updateTimesInGui();
  _enableAcceptCancel(true);
}

/////////////////////////////////////////////////
// shift back by movie duration

void TimeControl::_shiftBack1()
{
  _shiftPendingMovieRange(-1);
}

/////////////////////////////////////////////////
// shift back by 3 movie durations

void TimeControl::_shiftBack3()
{
  _shiftPendingMovieRange(-3);
}

/////////////////////////////////////////////////
// go fwd by 1 time step
// accepted immediately

void TimeControl::goFwd1()
{
  if (isMovieActive()) {
    _stopMovie("next-frame action", MovieStopPolicy::StayArchive);
  }
  // change index
  const int nFrames = _guiFrameCount();
  if (_guiFrameIndex == nFrames - 1) {
    return;
  } else if (_guiFrameIndex >= nFrames) {
    _guiFrameIndex = nFrames - 1;
  } else {
    _guiFrameIndex += 1;
  }
  _enterArchiveModeForTimeChange();
  // move slider
  _timeSliderInProgress = true;
  _timeSlider->setSliderPosition(_guiFrameIndex);
  _timeSliderInProgress = false;
  // update GUI
  _updateSelectedTimeInGui();
  // accept new time
  _acceptGuiSelections();
}

/////////////////////////////////////////////////
// shift fwd by one movie duration

void TimeControl::_shiftFwd1()
{
  _shiftPendingMovieRange(1);
}

/////////////////////////////////////////////////
// shift fwd by 3 movie durations

void TimeControl::_shiftFwd3()
{
  _shiftPendingMovieRange(3);
}

// trap time slider trigger - no action for now

void TimeControl::_timeSliderActionTriggered(int action) {
  if (_params.debug >= Params::DEBUG_VERBOSE) {
    switch (action) {
      case QAbstractSlider::SliderNoAction:
        cerr << "SliderNoAction action in _timeSliderActionTriggered" << endl;
        break;
      case QAbstractSlider::SliderSingleStepAdd: 
        cerr << "SliderSingleStepAdd action in _timeSliderActionTriggered" << endl;
        break; 
      case QAbstractSlider::SliderSingleStepSub:	
        cerr << "SliderSingleStepSub action in _timeSliderActionTriggered" << endl;
        break;
      case QAbstractSlider::SliderPageStepAdd:
        cerr << "SliderPageStepAdd action in _timeSliderActionTriggered" << endl;
        break;	
      case QAbstractSlider::SliderPageStepSub:
        cerr << "SliderPageStepSub action in _timeSliderActionTriggered" << endl;
        break;	
      case QAbstractSlider::SliderToMinimum:
        cerr << "SliderToMinimum action in _timeSliderActionTriggered" << endl;
        break;	
      case QAbstractSlider::SliderToMaximum:
        cerr << "SliderToMaximum action in _timeSliderActionTriggered" << endl;
        break;	
      case QAbstractSlider::SliderMove:
        cerr << "SliderMove action in _timeSliderActionTriggered" << endl;
        break;
      default: 
        cerr << "unknown action in _timeSliderActionTriggered" << endl;
    }
    cerr << "timeSliderActionTriggered, value: "
         << _timeSlider->value() << endl;
  }

  // A drag (SliderMove) is applied on release. Keyboard, wheel and page
  // steps have no press or release: apply each one at once, as a release
  // would. Qt has moved sliderPosition, but not yet value, at this point.
  if (action == QAbstractSlider::SliderNoAction ||
      action == QAbstractSlider::SliderMove || _timeSliderInProgress) {
    return;
  }
  const int position = _timeSlider->sliderPosition();
  if (position < 0 || position > _guiFrameCount() - 1) {
    return;
  }
  if (isMovieActive()) {
    _stopMovie("time slider step", MovieStopPolicy::StayArchive);
  }
  _enterArchiveModeForTimeChange();
  _guiFrameIndex = position;
  _applySliderFrame(position);
} 

// trap change in slider position

void TimeControl::_timeSliderValueChanged(int value) 
{
  if (value < 0 || value > _guiFrameCount() - 1) {
    return;
  }
  if (_params.debug >= Params::DEBUG_VERBOSE) {
    cerr << "Time slider changed, value: " << value << endl;
  }
  _guiFrameIndex = value;
  _updateSelectedTimeInGui();
  if (_timeSliderInProgress) {
    return;
  }
}

void TimeControl::_timeSliderReleased() 
{
  int value = _timeSlider->value();
  if (_params.debug >= Params::DEBUG_VERBOSE) {
    cerr << "Time slider released, value: " << value << endl;
  }
  if (value < 0 || value > _guiFrameCount() - 1) {
    return;
  }
  _timeSliderInProgress = false;
  _applySliderFrame(value);
}

// make the slider's frame the selected one

void TimeControl::_applySliderFrame(int value)
{
  _frameIndex = value;
  _updateSelectedTimeInGui();
  _acceptGuiSelections();
  _timeHasChanged = true;
  emit selectedTimeChanged();
}

void TimeControl::_timeSliderPressed() 
{
  if (isMovieActive()) {
    _stopMovie("time slider press", MovieStopPolicy::StayArchive);
  }
  _enterArchiveModeForTimeChange();
  int value = _timeSlider->value();
  if (_params.debug >= Params::DEBUG_VERBOSE) {
    cerr << "Time slider pressed, value: " << value << endl;
  }
  _timeSliderInProgress = true;
}

//////////////////////////////////////////////////
// set number of movie frames
// needs user to accept for it to take effect

void TimeControl::_setNFrames(int val) 
{
  if (val < 1) {
    return;
  }
  _captureResetDefinition();
  _guiNFramesMovie = val;
  // the slider range and selection follow in _updateTimesInGui
  _updateTimesInGui();
  _enableAcceptCancel(true);
}

//////////////////////////////////////////////
// set frame interval
// needs user to accept for it to take effect

void TimeControl::_setFrameIntervalSecs(double val) 
{
  if (val < 1) {
    return;
  }
  _captureResetDefinition();
  _guiFrameIntervalSecs = val;
  _updateTimesInGui();
  _enableAcceptCancel(true);
}

//////////////////////////////////////////////
// compute the frame times

void TimeControl::_computeFrameTimes()
{
  _timelineFrames = _framesFor(_startTime, _nFramesMovie, _frameIntervalSecs);
  _frameIndex = std::clamp(_frameIndex, 0,
                           std::max(0, (int) _timelineFrames.size() - 1));
}

// The frames of a movie definition: regular, or the climatology
// frames; or, with scan frames active, one frame per scan in the
// span, tiling it (see enableScanFrames).

vector<TimelineFrame> TimeControl::_framesFor(const DateTime &startTime,
                                              int nFrames,
                                              double frameIntervalSecs) const
{
  vector<TimelineFrame> frames;
  frames.reserve(nFrames);

  UTIMstruct frameDate;
  if (_params.climo_mode == Params::CLIMO_YEARLY_INTERVAL) {
    UTIMunix_to_date(startTime.utime(), &frameDate);
  }

  for (int ii = 0; ii < nFrames; ++ii) {
    TimelineFrame frame;
    switch (_params.climo_mode) {
      case Params::CLIMO_DAILY_INTERVAL:
        frame.start = static_cast<time_t>(
          startTime.utime() + ii * 1440.0 * 60.0);
        frame.mid = static_cast<time_t>(
          frame.start + _params.climo_frame_span_mins * 30.0);
        frame.end = static_cast<time_t>(
          frame.start + _params.climo_frame_span_mins * 60.0);
        break;

      case Params::CLIMO_YEARLY_INTERVAL:
        frameDate.year += ii == 0 ? 0 : 1;
        frame.start = UTIMdate_to_unix(&frameDate);
        frame.mid = static_cast<time_t>(
          frame.start + _params.climo_frame_span_mins * 30.0);
        frame.end = static_cast<time_t>(
          frame.start + _params.climo_frame_span_mins * 60.0);
        break;

      case Params::CLIMO_REGULAR_INTERVAL:
      default:
        frame.start = static_cast<time_t>(
          startTime.utime() + ii * frameIntervalSecs + 0.5);
        frame.mid = static_cast<time_t>(
          startTime.utime() + (ii + 0.5) * frameIntervalSecs + 0.5);
        frame.end = static_cast<time_t>(
          frame.start + frameIntervalSecs + 0.5);
        break;
    }
    frames.push_back(frame);
  }

  if (!scanFramesActive() || frames.empty()) {
    return frames;
  }

  const time_t spanStart = frames.front().start;
  const time_t spanEnd = frames.back().end;
  auto first = std::lower_bound(_scanTimes.begin(), _scanTimes.end(),
                                spanStart);
  auto last = std::lower_bound(first, _scanTimes.end(), spanEnd);
  if (first == last) {
    return frames;   // no scans in the span: regular frames
  }
  vector<TimelineFrame> scanFrames;
  scanFrames.reserve(last - first);
  for (auto it = first; it != last; ++it) {
    TimelineFrame frame;
    frame.mid = *it;
    frame.start = (it == first) ? spanStart : *(it - 1) + (*it - *(it - 1)) / 2;
    frame.end = (it + 1 == last) ? spanEnd : *it + (*(it + 1) - *it) / 2;
    scanFrames.push_back(frame);
  }
  return scanFrames;
}

vector<TimelineFrame> TimeControl::_guiFrames() const
{
  return _framesFor(_guiStartTime, _guiNFramesMovie, _guiFrameIntervalSecs);
}

int TimeControl::_guiFrameCount() const
{
  if (isMovieActive()) {
    return static_cast<int>(_movieTimelineFrames.size());
  }
  if (!scanFramesActive()) {
    return _guiNFramesMovie;
  }
  return static_cast<int>(_guiFrames().size());
}

// the frame holding t: the last whose start is at or before t, so a
// time before the first frame gives 0

int TimeControl::_frameIndexForTime(const vector<TimelineFrame> &frames,
                                    time_t t)
{
  int index = 0;
  for (size_t ii = 0; ii < frames.size(); ii++) {
    if (frames[ii].start <= t) {
      index = static_cast<int>(ii);
    }
  }
  return index;
}

const TimelineFrame *TimeControl::frameWithMid(time_t mid) const
{
  const vector<TimelineFrame> &frames =
    isMovieActive() ? _movieTimelineFrames : _timelineFrames;
  for (const TimelineFrame &frame : frames) {
    if (frame.mid == mid) {
      return &frame;
    }
  }
  return nullptr;
}

void TimeControl::_publishTimelineRange()
{
  if (_timelineFrames.empty()) {
    return;
  }

  _gd.epoch_start = _timelineFrames.front().start;
  _gd.epoch_end = _timelineFrames.back().end;
  if (_gd.coord_expt) {
    _gd.coord_expt->epoch_start = _gd.epoch_start;
    _gd.coord_expt->epoch_end = _gd.epoch_end;
  }
  _publishSelectedFrame();
}

void TimeControl::_publishSelectedFrame()
{
  const TimelineFrame *frame = getFrame(_frameIndex);
  if (!frame || !_gd.coord_expt) {
    return;
  }
  _gd.coord_expt->time_min = frame->start;
  _gd.coord_expt->time_max = frame->end;
  _gd.coord_expt->time_cent = frame->mid;
}

////////////////////////////////////////////////////////
// move the accepted realtime window to the current time

bool TimeControl::advanceRealtimeToNow()
{
  if (!isRealtime() || isMovieActive() ||
      _nFramesMovie < 1) {
    return false;
  }

  const int liveFrame = _nFramesMovie - 1;
  // The dialog is an editable view of the accepted timeline. A realtime tick
  // must not commit or discard movie-definition edits which the user has not
  // yet accepted; Start deliberately accepts those values as one operation.
  const bool pendingGuiEdits =
    _guiStartTime != _startTime ||
    _guiNFramesMovie != _nFramesMovie ||
    fabs(_guiFrameIntervalSecs - _frameIntervalSecs) > 1.0e-6 ||
    _guiFrameIndex != _frameIndex;

  time_t startTime = time(nullptr) - static_cast<time_t>(
    liveFrame * _frameIntervalSecs);
  const int roundingSecs = std::max(1, _params.temporal_rounding);
  startTime -= startTime % roundingSecs;
  const bool rangeChanged = _startTime.utime() != startTime;

  _startTime.set(startTime);
  _frameIndex = liveFrame;
  _computeFrameTimes();
  // the live edge is the last frame, which with scan frames is the
  // latest scan, not frame liveFrame of the definition
  _frameIndex = std::max(0, (int) _timelineFrames.size() - 1);
  _publishTimelineRange();

  if (rangeChanged) {
    emit timelineRangeChanged(_gd.epoch_start, _gd.epoch_end);
  }

  if (!pendingGuiEdits) {
    _guiStartTime = _startTime;
    _guiNFramesMovie = _nFramesMovie;
    _guiFrameIntervalSecs = _frameIntervalSecs;
    _guiFrameIndex = _frameIndex;
    {
      const QSignalBlocker sliderBlocker(_timeSlider);
      _timeSlider->setSliderPosition(_frameIndex);
    }
    _updateTimesInGui();
    _enableAcceptCancel(false);
  }
  _timeHasChanged = true;
  emit selectedTimeChanged();
  return true;
}

////////////////////////////////////////////////////////
// make one authoritative operating-state transition

void TimeControl::_transitionTo(OperatingState state)
{
  if (_operatingState == state) {
    return;
  }

  const bool wasRealtime = isRealtime();
  const bool willBeRealtime = state == OperatingState::LiveRealtime;
  _operatingState = state;

  // Movie states are archive-owned from the perspective of readers and
  // coordinate clients. Only a change in that live/archive classification
  // starts or stops the realtime cadence; Building -> Playing is internal.
  if (wasRealtime == willBeRealtime) {
    return;
  }
  if (_realtimeSelector) {
    const QSignalBlocker realtimeBlocker(_realtimeSelector);
    _realtimeSelector->setChecked(willBeRealtime);
  }
  if (_gd.coord_expt) {
    _gd.coord_expt->runtime_mode = willBeRealtime ?
      RUNMODE_REALTIME : RUNMODE_ARCHIVE;
    _gd.coord_expt->time_seq_num++;
  }
  cerr << (willBeRealtime ? "Realtime mode" : "Archive mode") << endl;
  emit realtimeModeChanged(willBeRealtime);
}

////////////////////////////////////////////////////////
// handle a user or restoration request for a live mode

void TimeControl::_setRealtimeMode(bool enabled)
{
  if (isMovieActive()) {
    return;
  }
  _transitionTo(enabled ? OperatingState::LiveRealtime :
                          OperatingState::LiveArchive);
}

////////////////////////////////////////////////////////
// make historical navigation an explicit archive operation

void TimeControl::_enterArchiveModeForTimeChange()
{
  if (isRealtime()) {
    _setRealtimeMode(false);
  }
}

// realtime mode?

#if QT_VERSION >= 0x067000
void TimeControl::_setRealtime(Qt::CheckState val)
{
  _setRealtimeMode(val == Qt::Checked);
}
#else
void TimeControl::_setRealtime(int val)
{
  _setRealtimeMode(val != 0);
}
#endif

// sweep mode?

#if QT_VERSION >= 0x067000
void TimeControl::_setSweep(Qt::CheckState val)
{
  if (val == Qt::Checked) {
    _isSweep = true;
    cerr << "Sweep mode" << endl;
  } else {
    _isSweep = false;
    cerr << "Not sweep mode" << endl;
  }
}
#else
void TimeControl::_setSweep(int val)
{
  if (val == 0) {
    _isSweep = false;
    cerr << "Not sweep mode" << endl;
  } else {
    _isSweep = true;
    cerr << "Sweep mode" << endl;
  }
}
#endif

////////////////////////////////////////////////
// loop dwell and delay

void TimeControl::_setLoopDwellMsecs(int val) 
{
  _loopDwellMsecs = val;
  cerr << "_loopDwellMsecs: " << _loopDwellMsecs << endl;
}

void TimeControl::_setLoopDelayMsecs(int val) 
{
  _loopDelayMsecs = val;
  cerr << "_loopDelayMsecs: " << _loopDelayMsecs << endl;
}

///////////////////////////////////
// enable accept and cancel buttons

void TimeControl::_enableAcceptCancel(bool val)
{
  _acceptButton->setEnabled(val);
  _cancelButton->setEnabled(val);
  if (val) {
    _acceptButton->setStyleSheet("background-color: seagreen;");
    _cancelButton->setStyleSheet("background-color: red;");
  } else {
    _acceptButton->setStyleSheet("background-color: lightgray;");
    _cancelButton->setStyleSheet("background-color: lightgray;");
  }
}

////////////////////////////////////////////////////////
// prevent accepted movie bounds from changing underneath cached frames

void TimeControl::_setMovieDefinitionControlsEnabled(bool enabled)
{
  // Timeline gestures deliberately stop the movie before applying their
  // change. Direct editors remain frozen until Stop so Accept cannot alter
  // frame spacing or bounds partway through construction or playback.
  _startTimeEdit->setEnabled(enabled);
  _nFramesSelector->setEnabled(enabled);
  _frameIntervalSelector->setEnabled(enabled);
  _realtimeSelector->setEnabled(enabled);
  _scanFramesSelector->setEnabled(enabled);
  _updateResetButton();
  if (!enabled) {
    _acceptButton->setEnabled(false);
    _cancelButton->setEnabled(false);
  }
}

////////////////////////////////////////////////////////
// convert between Qt and Radx date/time objects

QDateTime TimeControl::getQDateTime(const DateTime &rtime)
{
  QDate date(rtime.getYear(), 
             rtime.getMonth(),
             rtime.getDay());
  QTime time(rtime.getHour(),
             rtime.getMin(),
             rtime.getSec());
  QDateTime qtime(date, time);
  return qtime;
}


////////////////////////////////////////////////////////
// frames from scan times

void TimeControl::enableScanFrames(const QString &title, bool on)
{
  _scanFramesEnabled = true;
  _scanFramesTitle->setText(title);
  _scanFramesFrame->setVisible(true);
  {
    const QSignalBlocker blocker(_scanFramesSelector);
    _scanFramesSelector->setChecked(on);
  }
  _setScanFrames(on);
}

bool TimeControl::scanFramesActive() const
{
  return _scanFramesEnabled && _useScanFrames && !_scanFramesSuspended &&
    _params.climo_mode == Params::CLIMO_REGULAR_INTERVAL;
}

void TimeControl::setScanTimes(std::vector<time_t> times)
{
  std::sort(times.begin(), times.end());
  times.erase(std::unique(times.begin(), times.end()), times.end());
  if (times == _scanTimes) {
    return;
  }
  // keep the selected time, read before the frames change
  const time_t keepTime = getSelectedFrameMid().utime();
  _scanTimes = std::move(times);
  if (scanFramesActive()) {
    _scanFramesChanged(keepTime);
  } else {
    _updateScanFramesControl();
  }
}

void TimeControl::_setScanFrames(bool on)
{
  const time_t keepTime = getSelectedFrameMid().utime();
  if (on == _useScanFrames) {
    _updateScanFramesControl();
    return;
  }
  _useScanFrames = on;
  _scanFramesChanged(keepTime);
}

// The frames changed with the scan times or the switch: recompute
// them, keep the selection on the frame holding keepTime (the latest
// frame in realtime), and redraw if the selected frame changed. The
// span is unchanged, so the timeline range is too. A movie keeps its
// frozen frames.

void TimeControl::_scanFramesChanged(time_t keepTime)
{
  if (isMovieActive()) {
    _updateScanFramesControl();
    return;
  }
  const TimelineFrame *before = getFrame(_frameIndex);
  const TimelineFrame oldFrame = before ? *before : TimelineFrame();
  const bool guiPending = _guiStartTime != _startTime ||
    _guiNFramesMovie != _nFramesMovie ||
    fabs(_guiFrameIntervalSecs - _frameIntervalSecs) > 1.0e-6;

  _computeFrameTimes();
  _frameIndex = isRealtime() ?
    std::max(0, (int) _timelineFrames.size() - 1) :
    _frameIndexForTime(_timelineFrames, keepTime);
  if (!guiPending) {
    _guiFrameIndex = _frameIndex;
  }
  _updateTimesInGui();
  _publishSelectedFrame();

  const TimelineFrame *after = getFrame(_frameIndex);
  if (after && (after->start != oldFrame.start ||
                after->mid != oldFrame.mid || after->end != oldFrame.end)) {
    _timeHasChanged = true;
    emit selectedTimeChanged();
  }
}

void TimeControl::_updateScanFramesControl()
{
  if (!_scanFramesSelector || !_scanFramesEnabled) {
    return;
  }
  QString tip;
  if (_params.climo_mode != Params::CLIMO_REGULAR_INTERVAL) {
    tip = "Not available in the climatology modes";
  } else if (!_useScanFrames) {
    tip = "One frame per scan within the movie span, instead of regular"
      " frames";
  } else if (scanFramesActive() && _guiFrameCount() > 0) {
    const vector<TimelineFrame> frames = _guiFrames();
    const bool fromScans = !frames.empty() &&
      std::binary_search(_scanTimes.begin(), _scanTimes.end(),
                         frames.front().mid);
    tip = fromScans ?
      QString("%1 frames, one per scan in the movie span").arg(frames.size()) :
      QString("No scans in the movie span: regular frames");
  }
  _scanFramesSelector->setToolTip(tip);
  _scanFramesTitle->setToolTip(tip);
}

////////////////////////////////////////////////////////
// select the frame closest to a time

void TimeControl::selectTime(time_t t)
{
  if (isMovieActive()) {
    _stopMovie("time selection", MovieStopPolicy::StayArchive);
  }
  _enterArchiveModeForTimeChange();

  // Pending edits are dropped: the accepted definition, moved if t is
  // outside its span so that t falls in the middle frame.
  _guiStartTime = _startTime;
  _guiNFramesMovie = _nFramesMovie;
  _guiFrameIntervalSecs = _frameIntervalSecs;
  vector<TimelineFrame> frames = _guiFrames();
  if (frames.empty() || t < frames.front().start || t >= frames.back().end) {
    time_t start = t - static_cast<time_t>(
      (_nFramesMovie / 2 + 0.5) * _frameIntervalSecs);
    const int roundingSecs = std::max(1, _params.temporal_rounding);
    start -= start % roundingSecs;
    _guiStartTime.set(start);
    frames = _guiFrames();
  }
  // the frame whose time is closest to t: the scan time with scan
  // frames, else the frame start
  const bool scans = scanFramesActive();
  int best = _frameIndexForTime(frames, t);
  double bestDiff = std::numeric_limits<double>::infinity();
  for (size_t ii = 0; ii < frames.size(); ii++) {
    const time_t frameTime = scans ? frames[ii].mid : frames[ii].start;
    const double diff = fabs((double) frameTime - (double) t);
    if (diff < bestDiff) {
      bestDiff = diff;
      best = (int) ii;
    }
  }
  _guiFrameIndex = best;
  _updateTimesInGui();
  _acceptGuiSelections();
}
