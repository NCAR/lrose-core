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
// TitanDialog.hh
//
// The Titan settings and summary windows (docs/titan/TitanDP_plan.md
// §4.4), opened from the Titan menu on the main menu bar (present
// with titan_active). Each is a non-modal dialog, parented to the
// main window, and shown and raised on its own. One class, one page
// per window:
//  - kPlanView, "Plan view settings": how the storms and tracks are
//    drawn;
//  - kSelection, "Track selection settings": what a selected track
//    includes, click selection, how the selected track is shown, and
//    a table of the tracks at the current scan, from which a track
//    can also be selected;
//  - kData, "Data summary": the data directory, the read status, the
//    days and scans loaded, and the catalog of the columns in the
//    files.
// The fourth window of the menu, Time history, is TitanHistWindow.
//
// Each window shows and edits TitanManager's state, and follows its
// signals; it holds no TITAN data of its own. A window builds and
// updates only its own page's widgets.
//
// EOL, NCAR, Boulder CO
//
// Dec 2026
//
/////////////////////////////////////////////////////////////

#ifndef TitanDialog_HH
#define TitanDialog_HH

#include <QDialog>

class QButtonGroup;
class QCheckBox;
class QComboBox;
class QLabel;
class QPushButton;
class QLineEdit;
class QSpinBox;
class QTableWidget;
class TitanManager;

class TitanDialog : public QDialog {

  Q_OBJECT

public:

  // the windows; the values index GuiManager's array of them
  enum class Page { kPlanView = 0, kSelection = 1, kData = 2 };

  TitanDialog(TitanManager *manager, Page page, QWidget *parent);

  Page page() const { return _page; }

private:

  TitanManager *_manager;
  Page _page;

  // the Track selection and Data summary windows are widened once,
  // when their table first has rows, to show the table's columns in
  // full (the height scrolls)
  bool _widthFitted = false;
  void _fitWidthToTable();

  // Data summary
  QLineEdit *_dirEdit = nullptr;
  QLabel *_statusLabel = nullptr;
  QLabel *_rangeLabel = nullptr;
  QLabel *_daysLabel = nullptr;
  QLabel *_tracksLabel = nullptr;
  QTableWidget *_columnTable = nullptr;

  // Track selection settings
  QButtonGroup *_trackTypeGroup = nullptr;
  QSpinBox *_partialPastSpin = nullptr;
  QSpinBox *_partialFutureSpin = nullptr;
  QCheckBox *_clickSelectCheck = nullptr;
  QButtonGroup *_tracksShownGroup = nullptr;
  QSpinBox *_dimSpin = nullptr;
  QLabel *_selectionLabel = nullptr;
  QPushButton *_clearButton = nullptr;
  QLabel *_trackTableLabel = nullptr;
  QTableWidget *_trackTable = nullptr;
  bool _fillingSelection = false;

  // Plan view settings
  QCheckBox *_showCheck = nullptr;
  QComboBox *_shapeCombo = nullptr;
  QCheckBox *_fillCheck = nullptr;
  QCheckBox *_currentCheck = nullptr;
  QComboBox *_pastCombo = nullptr;
  QSpinBox *_pastMinsSpin = nullptr;
  QComboBox *_futureCombo = nullptr;
  QSpinBox *_futureMinsSpin = nullptr;
  QComboBox *_forecastCombo = nullptr;
  QSpinBox *_forecastStepsSpin = nullptr;
  QSpinBox *_forecastMinsSpin = nullptr;
  QCheckBox *_trackVectorsCheck = nullptr;
  QCheckBox *_forecastVectorsCheck = nullptr;
  QComboBox *_annotCombo = nullptr;
  QComboBox *_annotIndexCombo = nullptr;
  // set while the widgets are filled from the options, so that
  // filling them does not send the options back
  bool _fillingPlanView = false;

  QWidget *_createDataPage();
  void _applyDir();
  void _updateStatus();
  void _updateRange();
  void _updateData();

  QWidget *_createSelectionPage();
  void _fillSelectionOptions();
  void _applySelectionOptions();
  void _updateSelection();
  void _updateTrackTable();

  QWidget *_createPlanViewPage();
  void _fillPlanView();
  void _fillAnnotationChoices();
  void _fillAnnotationIndexes();
  void _applyPlanView();

};

#endif
