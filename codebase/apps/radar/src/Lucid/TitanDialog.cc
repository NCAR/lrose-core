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
// TitanDialog.cc
//
// EOL, NCAR, Boulder CO
//
// Dec 2026
//
/////////////////////////////////////////////////////////////

#include "TitanDialog.hh"

#include <algorithm>

#include <QCheckBox>
#include <QComboBox>
#include <QFormLayout>
#include <QGroupBox>
#include <QSpinBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QTabWidget>
#include <QTableWidget>
#include <QVBoxLayout>

#include <toolsa/DateTime.hh>

#include "TitanManager.hh"

using namespace std;

TitanDialog::TitanDialog(TitanManager *manager, QWidget *parent) :
        QDialog(parent),
        _manager(manager)
{
  setWindowTitle("TITAN");
  setMinimumSize(520, 480);

  QVBoxLayout *layout = new QVBoxLayout(this);
  _tabs = new QTabWidget(this);
  _tabs->addTab(_createDataTab(), "Data");
  _tabs->addTab(_createPlanViewTab(), "Plan view");
  layout->addWidget(_tabs);

  connect(_manager, &TitanManager::statusChanged, this,
          [this](const QString &, bool) { _updateStatus(); });
  connect(_manager, &TitanManager::dataChanged,
          this, &TitanDialog::_updateData);
  // the annotation choices are the columns of the files read
  connect(_manager, &TitanManager::dataChanged,
          this, &TitanDialog::_fillPlanView);
  connect(_manager, &TitanManager::timeRangeChanged,
          this, &TitanDialog::_updateRange);

  _updateStatus();
  _updateRange();
  _updateData();
  _fillPlanView();
}

QWidget *TitanDialog::_createDataTab()
{
  QWidget *tab = new QWidget(this);
  QVBoxLayout *layout = new QVBoxLayout(tab);

  QFormLayout *form = new QFormLayout;

  // the directory, applied explicitly: each change starts a read
  QHBoxLayout *dirRow = new QHBoxLayout;
  _dirEdit = new QLineEdit(QString::fromStdString(_manager->dataDir()), tab);
  _dirEdit->setToolTip("Directory of the TitanDP day files"
                       " (YYYYMMDD.storms.nc, YYYYMMDD.tracks.nc)");
  QPushButton *applyButton = new QPushButton("Apply", tab);
  QPushButton *reloadButton = new QPushButton("Reload", tab);
  reloadButton->setToolTip("Read the days again");
  dirRow->addWidget(_dirEdit, 1);
  dirRow->addWidget(applyButton);
  dirRow->addWidget(reloadButton);
  form->addRow("Directory", dirRow);
  connect(applyButton, &QPushButton::clicked, this, &TitanDialog::_applyDir);
  connect(_dirEdit, &QLineEdit::returnPressed, this, &TitanDialog::_applyDir);
  connect(reloadButton, &QPushButton::clicked, this,
          [this]() { _manager->reload(); });

  _statusLabel = new QLabel(tab);
  _statusLabel->setWordWrap(true);
  _statusLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
  form->addRow("Status", _statusLabel);

  _rangeLabel = new QLabel(tab);
  form->addRow("Timeline", _rangeLabel);

  _daysLabel = new QLabel(tab);
  _daysLabel->setWordWrap(true);
  form->addRow("Days", _daysLabel);

  _tracksLabel = new QLabel(tab);
  form->addRow("Tracks", _tracksLabel);

  layout->addLayout(form);

  // the column catalog: what the files hold, for the annotation and,
  // later, the plots
  layout->addWidget(new QLabel("Columns in the files:", tab));
  _columnTable = new QTableWidget(0, 4, tab);
  _columnTable->setHorizontalHeaderLabels({ "Name", "Units", "Kind",
                                            "Description" });
  _columnTable->verticalHeader()->setVisible(false);
  _columnTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
  _columnTable->setSelectionBehavior(QAbstractItemView::SelectRows);
  _columnTable->horizontalHeader()->setStretchLastSection(true);
  _columnTable->setSortingEnabled(true);
  layout->addWidget(_columnTable, 1);

  return tab;
}

void TitanDialog::_applyDir()
{
  _manager->setDataDir(_dirEdit->text().trimmed().toStdString());
}

void TitanDialog::_updateStatus()
{
  QString text = _manager->status();
  if (_manager->readInFlight()) {
    text = "Reading ...";
  }
  _statusLabel->setText(text);
  _statusLabel->setStyleSheet(_manager->statusIsError() ? "color: red;" : "");
}

void TitanDialog::_updateRange()
{
  if (_manager->startTime() > 0) {
    _rangeLabel->setText(
      QString::fromStdString(DateTime::strn(_manager->startTime()) + " to " +
                             DateTime::strn(_manager->endTime())));
  } else {
    _rangeLabel->clear();
  }
}

void TitanDialog::_updateData()
{

  _dirEdit->setText(QString::fromStdString(_manager->dataDir()));

  std::shared_ptr<const TitanSnapshot> snap = _manager->snapshot();
  _columnTable->setSortingEnabled(false);
  _columnTable->setRowCount(0);
  if (!snap) {
    _daysLabel->setText("none read");
    _tracksLabel->clear();
    return;
  }

  // the days, with their scans
  QStringList days;
  int nSimple = 0, nComplex = 0;
  for (const auto &day : snap->days()) {
    int nUsed = day->ds.nScans() - day->firstScan;
    days << QString("%1 (%2 scans%3)")
      .arg(QString::fromStdString(DateTime::strn(day->dayTime).substr(0, 10)))
      .arg(nUsed)
      .arg(day->firstScan > 0 ?
           QString(", %1 overlap dropped").arg(day->firstScan) : QString());
    nSimple += day->ts.nSimple();
    nComplex += day->ts.nComplex();
  }
  _daysLabel->setText(days.isEmpty() ? QString("no files for the timeline")
                      : days.join(", "));
  _tracksLabel->setText(QString("%1 simple, %2 complex (tracks restart at"
                                " each day)").arg(nSimple).arg(nComplex));

  // the catalog, storm columns then layer columns
  auto addRows = [this](const vector<TitanColumn> &cols) {
    for (const TitanColumn &col : cols) {
      int row = _columnTable->rowCount();
      _columnTable->insertRow(row);
      QString kind = TitanColumn::sourceLabel(col.source);
      if (col.is2D()) {
        kind += QString(", %1 x %2").arg(col.width)
          .arg(QString::fromStdString(col.dimName));
      }
      QString desc = QString::fromStdString(col.longName);
      if (!col.labels.empty()) {
        desc += QString(" [%1 ... %2]")
          .arg(QString::fromStdString(col.labels.front()))
          .arg(QString::fromStdString(col.labels.back()));
      }
      _columnTable->setItem(row, 0, new QTableWidgetItem(
                              QString::fromStdString(col.name)));
      _columnTable->setItem(row, 1, new QTableWidgetItem(
                              QString::fromStdString(col.units)));
      _columnTable->setItem(row, 2, new QTableWidgetItem(kind));
      _columnTable->setItem(row, 3, new QTableWidgetItem(desc));
    }
  };
  addRows(snap->stormColumns());
  addRows(snap->layerColumns());
  _columnTable->resizeColumnsToContents();

}

/////////////////////////////////////////////////////////////
// Plan view tab: how the storms and tracks are drawn. Every change
// is applied at once (TitanManager::setOptions), and the plan view
// redraws.

namespace {

void addExtentItems(QComboBox *combo)
{
  combo->addItem("Off");
  combo->addItem("Limited");
  combo->addItem("All");
}

int extentIndex(TitanDisplayOptions::Extent extent)
{
  switch (extent) {
    case TitanDisplayOptions::Extent::kOff: return 0;
    case TitanDisplayOptions::Extent::kAll: return 2;
    default: return 1;
  }
}

TitanDisplayOptions::Extent extentFromIndex(int index)
{
  switch (index) {
    case 0: return TitanDisplayOptions::Extent::kOff;
    case 2: return TitanDisplayOptions::Extent::kAll;
    default: return TitanDisplayOptions::Extent::kLimited;
  }
}

QSpinBox *makeSpin(QWidget *parent, int min, int max, const QString &suffix)
{
  QSpinBox *spin = new QSpinBox(parent);
  spin->setRange(min, max);
  spin->setSuffix(suffix);
  return spin;
}

// Rview's annotation choices, offered first; any other storm column
// follows
struct AnnotationChoice {
  const char *name;
  const char *label;
};
const AnnotationChoice kRviewChoices[] = {
  { TitanDisplayOptions::kTrackNumbers, "Track numbers" },
  { TitanDisplayOptions::kSpeed, "Speed (km/hr)" },
  { "dbz_max", "Max dBZ" },
  { "top", "Tops (km)" },
  { "vil_from_maxz", "VIL (kg/m2)" },
};

} // namespace

QWidget *TitanDialog::_createPlanViewTab()
{
  QWidget *tab = new QWidget(this);
  QVBoxLayout *layout = new QVBoxLayout(tab);

  _showCheck = new QCheckBox("Show TITAN in the plan view", tab);
  layout->addWidget(_showCheck);

  // storms
  QGroupBox *stormsBox = new QGroupBox("Storms", tab);
  QFormLayout *stormsForm = new QFormLayout(stormsBox);
  _shapeCombo = new QComboBox(stormsBox);
  _shapeCombo->addItems({ "Ellipse", "Polygon", "Runs", "Node" });
  _shapeCombo->setToolTip("Ellipse or polygon of the projected area, its"
                          " runs of grid cells, or a small circle at the"
                          " centroid");
  _fillCheck = new QCheckBox("Fill", stormsBox);
  QHBoxLayout *shapeRow = new QHBoxLayout;
  shapeRow->addWidget(_shapeCombo);
  shapeRow->addWidget(_fillCheck);
  shapeRow->addStretch(1);
  stormsForm->addRow("Shape", shapeRow);

  _currentCheck = new QCheckBox("Current scan", stormsBox);
  stormsForm->addRow("", _currentCheck);

  _pastCombo = new QComboBox(stormsBox);
  addExtentItems(_pastCombo);
  _pastMinsSpin = makeSpin(stormsBox, 1, 1440, " min");
  QHBoxLayout *pastRow = new QHBoxLayout;
  pastRow->addWidget(_pastCombo);
  pastRow->addWidget(_pastMinsSpin);
  pastRow->addStretch(1);
  stormsForm->addRow("Past", pastRow);

  _futureCombo = new QComboBox(stormsBox);
  addExtentItems(_futureCombo);
  _futureMinsSpin = makeSpin(stormsBox, 1, 1440, " min");
  QHBoxLayout *futureRow = new QHBoxLayout;
  futureRow->addWidget(_futureCombo);
  futureRow->addWidget(_futureMinsSpin);
  futureRow->addStretch(1);
  stormsForm->addRow("Future", futureRow);

  _forecastCombo = new QComboBox(stormsBox);
  addExtentItems(_forecastCombo);
  _forecastCombo->setToolTip("Limited: only storms with a valid forecast");
  _forecastStepsSpin = makeSpin(stormsBox, 1, 20, " steps");
  _forecastMinsSpin = makeSpin(stormsBox, 1, 120, " min");
  QHBoxLayout *forecastRow = new QHBoxLayout;
  forecastRow->addWidget(_forecastCombo);
  forecastRow->addWidget(_forecastStepsSpin);
  forecastRow->addWidget(new QLabel("of", stormsBox));
  forecastRow->addWidget(_forecastMinsSpin);
  forecastRow->addStretch(1);
  stormsForm->addRow("Forecast", forecastRow);
  layout->addWidget(stormsBox);

  // vectors
  QGroupBox *vectorsBox = new QGroupBox("Vectors", tab);
  QHBoxLayout *vectorsRow = new QHBoxLayout(vectorsBox);
  _trackVectorsCheck = new QCheckBox("Track", vectorsBox);
  _trackVectorsCheck->setToolTip("Between successive storms of each track,"
                                 " and from parents to children");
  _forecastVectorsCheck = new QCheckBox("Forecast", vectorsBox);
  vectorsRow->addWidget(_trackVectorsCheck);
  vectorsRow->addWidget(_forecastVectorsCheck);
  vectorsRow->addStretch(1);
  layout->addWidget(vectorsBox);

  // annotation of the current storms
  QGroupBox *annotBox = new QGroupBox("Annotation of the current storms", tab);
  QFormLayout *annotForm = new QFormLayout(annotBox);
  _annotCombo = new QComboBox(annotBox);
  _annotCombo->setMaxVisibleItems(25);
  _annotCombo->setToolTip("Rview's choices, then every storm column of"
                          " the files (see the Data tab)");
  annotForm->addRow("Value", _annotCombo);
  _annotIndexCombo = new QComboBox(annotBox);
  _annotIndexCombo->setToolTip("The element of a 2-D column");
  annotForm->addRow("Element", _annotIndexCombo);
  layout->addWidget(annotBox);

  layout->addStretch(1);

  // any change applies the whole set
  for (QCheckBox *check : { _showCheck, _fillCheck, _currentCheck,
                            _trackVectorsCheck, _forecastVectorsCheck }) {
    connect(check, &QCheckBox::toggled, this, &TitanDialog::_applyPlanView);
  }
  for (QComboBox *combo : { _shapeCombo, _pastCombo, _futureCombo,
                            _forecastCombo, _annotIndexCombo }) {
    connect(combo, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, &TitanDialog::_applyPlanView);
  }
  for (QSpinBox *spin : { _pastMinsSpin, _futureMinsSpin,
                          _forecastStepsSpin, _forecastMinsSpin }) {
    connect(spin, QOverload<int>::of(&QSpinBox::valueChanged),
            this, &TitanDialog::_applyPlanView);
  }
  connect(_annotCombo, QOverload<int>::of(&QComboBox::currentIndexChanged),
          this, [this](int) {
            if (_fillingPlanView) {
              return;
            }
            _fillingPlanView = true;
            _fillAnnotationIndexes();
            _fillingPlanView = false;
            _applyPlanView();
          });

  return tab;
}

// the widgets from the manager's options

void TitanDialog::_fillPlanView()
{
  const TitanDisplayOptions &opts = _manager->options();
  _fillingPlanView = true;
  _showCheck->setChecked(opts.show);
  _shapeCombo->setCurrentIndex((int) opts.shape);
  _fillCheck->setChecked(opts.fill);
  _currentCheck->setChecked(opts.plotCurrent);
  _pastCombo->setCurrentIndex(extentIndex(opts.past));
  _pastMinsSpin->setValue(opts.pastPeriodSecs / 60);
  _futureCombo->setCurrentIndex(extentIndex(opts.future));
  _futureMinsSpin->setValue(opts.futurePeriodSecs / 60);
  _forecastCombo->setCurrentIndex(extentIndex(opts.forecast));
  _forecastStepsSpin->setValue(opts.nForecastSteps);
  _forecastMinsSpin->setValue(opts.forecastIntervalSecs / 60);
  _trackVectorsCheck->setChecked(opts.trackVectors);
  _forecastVectorsCheck->setChecked(opts.forecastVectors);
  _pastMinsSpin->setEnabled(opts.past == TitanDisplayOptions::Extent::kLimited);
  _futureMinsSpin->setEnabled(opts.future ==
                              TitanDisplayOptions::Extent::kLimited);
  _fillAnnotationChoices();
  _fillAnnotationIndexes();
  _fillingPlanView = false;
}

// The annotation choices: none, Rview's, then the snapshot's storm
// columns by name. The option's choice is kept even if the files lack
// it (it is then drawn blank), so a later read can supply it.

void TitanDialog::_fillAnnotationChoices()
{
  const TitanDisplayOptions &opts = _manager->options();
  std::shared_ptr<const TitanSnapshot> snap = _manager->snapshot();

  _annotCombo->clear();
  _annotCombo->addItem("None", QString());
  for (const AnnotationChoice &choice : kRviewChoices) {
    _annotCombo->addItem(choice.label, QString(choice.name));
  }
  _annotCombo->insertSeparator(_annotCombo->count());
  vector<const TitanColumn *> cols;
  if (snap) {
    for (const TitanColumn &col : snap->stormColumns()) {
      cols.push_back(&col);
    }
  }
  std::sort(cols.begin(), cols.end(),
            [](const TitanColumn *a, const TitanColumn *b) {
              return a->name < b->name;
            });
  for (const TitanColumn *col : cols) {
    QString label = QString::fromStdString(col->name);
    if (!col->units.empty()) {
      label += QString(" (%1)").arg(QString::fromStdString(col->units));
    }
    _annotCombo->addItem(label, QString::fromStdString(col->name));
    _annotCombo->setItemData(_annotCombo->count() - 1,
                             QString::fromStdString(col->longName),
                             Qt::ToolTipRole);
  }

  QString current = QString::fromStdString(opts.annotation);
  int index = _annotCombo->findData(current);
  if (index < 0) {
    _annotCombo->addItem(current + " (not in the files)", current);
    index = _annotCombo->count() - 1;
  }
  _annotCombo->setCurrentIndex(index);
}

// the element choices of a 2-D column, labelled from dp_params where
// the files label them

void TitanDialog::_fillAnnotationIndexes()
{
  const TitanDisplayOptions &opts = _manager->options();
  std::shared_ptr<const TitanSnapshot> snap = _manager->snapshot();
  string name = _annotCombo->currentData().toString().toStdString();
  const TitanColumn *col = snap ? snap->stormColumn(name) : nullptr;

  _annotIndexCombo->clear();
  if (col == nullptr || !col->is2D()) {
    _annotIndexCombo->setEnabled(false);
    return;
  }
  _annotIndexCombo->setEnabled(true);
  for (size_t ii = 0; ii < col->width; ii++) {
    QString label = QString::number(ii);
    if (ii < col->labels.size()) {
      label += ": " + QString::fromStdString(col->labels[ii]);
    }
    _annotIndexCombo->addItem(label);
  }
  if (name == opts.annotation && opts.annotationIndex < col->width) {
    _annotIndexCombo->setCurrentIndex((int) opts.annotationIndex);
  }
}

// the options from the widgets

void TitanDialog::_applyPlanView()
{
  if (_fillingPlanView) {
    return;
  }
  TitanDisplayOptions opts = _manager->options();
  opts.show = _showCheck->isChecked();
  opts.shape = (TitanDisplayOptions::Shape) _shapeCombo->currentIndex();
  opts.fill = _fillCheck->isChecked();
  opts.plotCurrent = _currentCheck->isChecked();
  opts.past = extentFromIndex(_pastCombo->currentIndex());
  opts.pastPeriodSecs = _pastMinsSpin->value() * 60;
  opts.future = extentFromIndex(_futureCombo->currentIndex());
  opts.futurePeriodSecs = _futureMinsSpin->value() * 60;
  opts.forecast = extentFromIndex(_forecastCombo->currentIndex());
  opts.nForecastSteps = _forecastStepsSpin->value();
  opts.forecastIntervalSecs = _forecastMinsSpin->value() * 60;
  opts.trackVectors = _trackVectorsCheck->isChecked();
  opts.forecastVectors = _forecastVectorsCheck->isChecked();
  opts.annotation = _annotCombo->currentData().toString().toStdString();
  opts.annotationIndex = _annotIndexCombo->isEnabled() ?
    (size_t) std::max(0, _annotIndexCombo->currentIndex()) : 0;
  _pastMinsSpin->setEnabled(opts.past == TitanDisplayOptions::Extent::kLimited);
  _futureMinsSpin->setEnabled(opts.future ==
                              TitanDisplayOptions::Extent::kLimited);
  _manager->setOptions(opts);
}
