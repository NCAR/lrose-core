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
#include <cmath>

#include <QButtonGroup>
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
#include <QRadioButton>
#include <QScreen>
#include <QScrollBar>
#include <QStyle>
#include <QTableWidget>
#include <QVBoxLayout>

#include <toolsa/DateTime.hh>

#include "TitanManager.hh"

using namespace std;

TitanDialog::TitanDialog(TitanManager *manager, Page page,
                         QWidget *parent) :
        QDialog(parent),
        _manager(manager),
        _page(page)
{
  // the page's own layout supplies the margins
  QVBoxLayout *layout = new QVBoxLayout(this);
  layout->setContentsMargins(0, 0, 0, 0);

  switch (_page) {

    case Page::kPlanView:
      setWindowTitle("Titan plan view settings");
      layout->addWidget(_createPlanViewPage());
      // the annotation choices are the columns of the files read
      connect(_manager, &TitanManager::dataChanged,
              this, &TitanDialog::_fillPlanView);
      _fillPlanView();
      break;

    case Page::kSelection:
      setWindowTitle("Titan track selection settings");
      setMinimumSize(520, 480);
      layout->addWidget(_createSelectionPage());
      // the selection, and the track table at the scan shown
      connect(_manager, &TitanManager::dataChanged,
              this, &TitanDialog::_updateSelection);
      connect(_manager, &TitanManager::selectionChanged,
              this, &TitanDialog::_updateSelection);
      connect(_manager, &TitanManager::currentScanChanged,
              this, &TitanDialog::_updateSelection);
      connect(_manager, &TitanManager::optionsChanged,
              this, &TitanDialog::_updateSelection);
      _fillSelectionOptions();
      _updateSelection();
      break;

    case Page::kData:
      setWindowTitle("Titan data summary");
      setMinimumSize(520, 480);
      layout->addWidget(_createDataPage());
      connect(_manager, &TitanManager::statusChanged, this,
              [this](const QString &, bool) { _updateStatus(); });
      connect(_manager, &TitanManager::dataChanged,
              this, &TitanDialog::_updateData);
      connect(_manager, &TitanManager::timeRangeChanged,
              this, &TitanDialog::_updateRange);
      _updateStatus();
      _updateRange();
      _updateData();
      break;

  }

  _fitWidthToTable();

}

/////////////////////////////////////////////////////////////
// Widen the window, once, to the width its table needs: each column
// at the wider of its contents and its label, plus the table's frame
// and vertical scroll bar, and the page's margins; never narrower
// than the window's own size hint, never wider than 90% of the
// screen. The Data summary is fitted when its table first has rows,
// the Track selection window at once; a window is shown at that
// width, or, if already shown, widened (not narrowed).

void TitanDialog::_fitWidthToTable()
{
  if (_widthFitted) {
    return;
  }
  QTableWidget *table = nullptr;
  if (_page == Page::kSelection) {
    table = _trackTable;
  } else if (_page == Page::kData) {
    table = _columnTable;
  }
  // the track table's width is set mostly by its labels (its cells
  // are short numbers), so it is fitted even while empty; the column
  // catalog's by its names and descriptions, so it waits for rows
  if (table == nullptr ||
      (_page == Page::kData && table->rowCount() == 0)) {
    return;
  }
  _widthFitted = true;

  // the header sizes each section to the wider of its contents and
  // its label; the stretched last section (the Data summary's
  // descriptions) is measured unstretched
  table->ensurePolished();
  QHeaderView *header = table->horizontalHeader();
  const bool stretch = header->stretchLastSection();
  header->setStretchLastSection(false);
  header->resizeSections(QHeaderView::ResizeToContents);
  int tableWidth = 0;
  for (int col = 0; col < table->columnCount(); col++) {
    if (!table->isColumnHidden(col)) {
      tableWidth += header->sectionSize(col);
    }
  }
  header->setStretchLastSection(stretch);
  tableWidth += 2 * table->frameWidth();
  tableWidth += table->verticalScrollBar()->sizeHint().width();
  if (table->verticalHeader()->isVisible()) {
    tableWidth += table->verticalHeader()->width();
  }
  const int margins =
    style()->pixelMetric(QStyle::PM_LayoutLeftMargin) +
    style()->pixelMetric(QStyle::PM_LayoutRightMargin);

  int wanted = std::max(sizeHint().width(), tableWidth + margins + 4);
  QScreen *scr = screen();
  if (scr) {
    wanted = std::min(wanted, (int) (scr->availableGeometry().width() * 0.9));
  }
  if (isVisible()) {
    if (wanted > width()) {
      resize(wanted, height());
    }
  } else {
    resize(wanted, std::max(minimumHeight(), sizeHint().height()));
  }
}

QWidget *TitanDialog::_createDataPage()
{
  QWidget *tab = new QWidget(this);
  QVBoxLayout *layout = new QVBoxLayout(tab);

  QFormLayout *form = new QFormLayout;

  // the directory, applied explicitly: each change starts a read
  QHBoxLayout *dirRow = new QHBoxLayout;
  _dirEdit = new QLineEdit(QString::fromStdString(_manager->dataDir()), tab);
  _dirEdit->setToolTip("Directory of the TitanDP day files"
                       " (YYYYMMDD.titandp.storms.nc, YYYYMMDD.titandp.tracks.nc)");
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
  layout->addWidget(new QLabel("Properties in the files:", tab));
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
  _fitWidthToTable();

}

/////////////////////////////////////////////////////////////
// Plan view settings: how the storms and tracks are drawn. Every change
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

} // namespace

/////////////////////////////////////////////////////////////
// Track selection settings: what a selected track includes, how it is picked
// and shown, and the tracks at the current scan. The settings apply
// at once (TitanManager::setOptions); the selection itself is held by
// the manager, set by a click in the plan view or a row of the table.

namespace {

// a table cell that sorts by its number, shown rounded
class NumberItem : public QTableWidgetItem {
public:
  NumberItem(double value, int decimals) :
          QTableWidgetItem(QString::number(value, 'f', decimals)),
          _value(value) {
    setTextAlignment(Qt::AlignRight | Qt::AlignVCenter);
  }
  bool operator<(const QTableWidgetItem &other) const override {
    const NumberItem *num = dynamic_cast<const NumberItem *>(&other);
    return num ? _value < num->_value : QTableWidgetItem::operator<(other);
  }
private:
  double _value;
};

// the track table's columns
enum TrackColumn {
  kColComplex, kColSimple, kColAge, kColVolume, kColArea, kColDbzMax,
  kColTop, kColSpeed, kNTrackCols
};

// storm identity, kept in the first cell of each row
constexpr int kDayRole = Qt::UserRole;
constexpr int kStormRole = Qt::UserRole + 1;

} // namespace

QWidget *TitanDialog::_createSelectionPage()
{
  QWidget *tab = new QWidget(this);
  QVBoxLayout *layout = new QVBoxLayout(tab);

  // what a selected track includes
  QGroupBox *typeBox = new QGroupBox("A selected track includes", tab);
  QVBoxLayout *typeLayout = new QVBoxLayout(typeBox);
  _trackTypeGroup = new QButtonGroup(typeBox);
  const struct { TitanDisplayOptions::TrackType type; const char *label;
                 const char *tip; } kTypes[] = {
    { TitanDisplayOptions::TrackType::kComplex, "Complex track",
      "Every simple track of the storm's complex track" },
    { TitanDisplayOptions::TrackType::kSimple, "Simple track",
      "The storm's simple track only" },
    { TitanDisplayOptions::TrackType::kPartial, "Partial track",
      "The simple tracks connected to the storm's through mergers and"
      " splits within the periods before and after the current scan"
      " (as Rview); it follows the current scan" },
  };
  for (const auto &tt : kTypes) {
    QRadioButton *button = new QRadioButton(tt.label, typeBox);
    button->setToolTip(tt.tip);
    _trackTypeGroup->addButton(button, (int) tt.type);
    typeLayout->addWidget(button);
  }
  QHBoxLayout *partialRow = new QHBoxLayout;
  partialRow->addSpacing(24);
  partialRow->addWidget(new QLabel("Partial: past", typeBox));
  _partialPastSpin = makeSpin(typeBox, 0, 1440, " min");
  partialRow->addWidget(_partialPastSpin);
  partialRow->addWidget(new QLabel("future", typeBox));
  _partialFutureSpin = makeSpin(typeBox, 0, 1440, " min");
  partialRow->addWidget(_partialFutureSpin);
  partialRow->addStretch(1);
  typeLayout->addLayout(partialRow);
  layout->addWidget(typeBox);

  // picking and showing
  QGroupBox *showBox = new QGroupBox("Selecting and showing", tab);
  QVBoxLayout *showLayout = new QVBoxLayout(showBox);
  _clickSelectCheck =
    new QCheckBox("Select by clicking on a storm in the plan view", showBox);
  _clickSelectCheck->setToolTip("A storm of the current scan: the one"
                                " under the click, else the nearest"
                                " centroid within a few pixels");
  showLayout->addWidget(_clickSelectCheck);
  _tracksShownGroup = new QButtonGroup(showBox);
  QRadioButton *allButton =
    new QRadioButton("All tracks, the others dimmed to", showBox);
  QRadioButton *selButton = new QRadioButton("Selected track only", showBox);
  _tracksShownGroup->addButton(allButton,
                               (int) TitanDisplayOptions::TracksShown::kAll);
  _tracksShownGroup->addButton(selButton,
                               (int) TitanDisplayOptions::TracksShown::kSelected);
  _dimSpin = makeSpin(showBox, 0, 100, " %");
  _dimSpin->setToolTip("Opacity of the other tracks while a track is"
                       " selected; 100 % for no dimming");
  QHBoxLayout *allRow = new QHBoxLayout;
  allRow->addWidget(allButton);
  allRow->addWidget(_dimSpin);
  allRow->addStretch(1);
  showLayout->addLayout(allRow);
  showLayout->addWidget(selButton);
  layout->addWidget(showBox);

  // the selection
  QHBoxLayout *selRow = new QHBoxLayout;
  _selectionLabel = new QLabel(tab);
  _selectionLabel->setWordWrap(true);
  _selectionLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
  _clearButton = new QPushButton("Clear", tab);
  selRow->addWidget(_selectionLabel, 1);
  selRow->addWidget(_clearButton, 0, Qt::AlignTop);
  layout->addLayout(selRow);
  connect(_clearButton, &QPushButton::clicked, this,
          [this]() { _manager->clearSelection(); });

  // the tracks at the current scan; a click on a row selects its track
  _trackTableLabel = new QLabel(tab);
  layout->addWidget(_trackTableLabel);
  _trackTable = new QTableWidget(0, kNTrackCols, tab);
  _trackTable->setHorizontalHeaderLabels(
    { "Complex", "Simple", "Age (min)", "Volume (km3)", "Area (km2)",
      "Max dBZ", "Top (km)", "Speed (km/hr)" });
  _trackTable->verticalHeader()->setVisible(false);
  _trackTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
  _trackTable->setSelectionMode(QAbstractItemView::NoSelection);
  _trackTable->setSortingEnabled(true);
  _trackTable->sortByColumn(kColVolume, Qt::DescendingOrder);
  _trackTable->horizontalHeader()->setSectionResizeMode(
    QHeaderView::ResizeToContents);
  layout->addWidget(_trackTable, 1);
  connect(_trackTable, &QTableWidget::cellClicked, this,
          [this](int row, int) {
            QTableWidgetItem *item = _trackTable->item(row, kColComplex);
            if (item) {
              _manager->selectStorm(item->data(kDayRole).toInt(),
                                    item->data(kStormRole).toLongLong());
            }
          });

  // settings apply at once
  connect(_trackTypeGroup, &QButtonGroup::idClicked,
          this, [this](int) { _applySelectionOptions(); });
  connect(_tracksShownGroup, &QButtonGroup::idClicked,
          this, [this](int) { _applySelectionOptions(); });
  connect(_clickSelectCheck, &QCheckBox::toggled,
          this, &TitanDialog::_applySelectionOptions);
  for (QSpinBox *spin : { _partialPastSpin, _partialFutureSpin, _dimSpin }) {
    connect(spin, QOverload<int>::of(&QSpinBox::valueChanged),
            this, &TitanDialog::_applySelectionOptions);
  }

  return tab;
}

void TitanDialog::_fillSelectionOptions()
{
  const TitanDisplayOptions &opts = _manager->options();
  _fillingSelection = true;
  _trackTypeGroup->button((int) opts.trackType)->setChecked(true);
  _partialPastSpin->setValue(opts.partialPastSecs / 60);
  _partialFutureSpin->setValue(opts.partialFutureSecs / 60);
  _clickSelectCheck->setChecked(opts.clickToSelect);
  _tracksShownGroup->button((int) opts.tracksShown)->setChecked(true);
  _dimSpin->setValue((int) std::lround(opts.unselectedOpacity * 100.0));
  const bool partial =
    opts.trackType == TitanDisplayOptions::TrackType::kPartial;
  _partialPastSpin->setEnabled(partial);
  _partialFutureSpin->setEnabled(partial);
  _fillingSelection = false;
}

void TitanDialog::_applySelectionOptions()
{
  if (_fillingSelection) {
    return;
  }
  TitanDisplayOptions opts = _manager->options();
  opts.trackType =
    (TitanDisplayOptions::TrackType) _trackTypeGroup->checkedId();
  opts.partialPastSecs = _partialPastSpin->value() * 60;
  opts.partialFutureSecs = _partialFutureSpin->value() * 60;
  opts.clickToSelect = _clickSelectCheck->isChecked();
  opts.tracksShown =
    (TitanDisplayOptions::TracksShown) _tracksShownGroup->checkedId();
  opts.unselectedOpacity = _dimSpin->value() / 100.0;
  const bool partial =
    opts.trackType == TitanDisplayOptions::TrackType::kPartial;
  _partialPastSpin->setEnabled(partial);
  _partialFutureSpin->setEnabled(partial);
  _manager->setOptions(opts);
}

// the selection's description, and the track table

void TitanDialog::_updateSelection()
{
  const TitanSelection &sel = _manager->selection();
  std::shared_ptr<const TitanSnapshot> snap = _manager->snapshot();
  _clearButton->setEnabled(sel.valid);

  if (!sel.valid || !snap) {
    _selectionLabel->setText("No track selected. Click on a storm in the"
                             " plan view, or on a row of the table.");
  } else {
    const int iday = sel.dayIndex(*snap);
    QString text = QString("Selected: complex track %1, simple track %2,"
                           " of %3")
      .arg(sel.complexNum).arg(sel.simpleNum)
      .arg(QString::fromStdString(DateTime::strn(sel.dayTime).substr(0, 10)));
    if (iday >= 0) {
      const titan_dp::TrackSet &ts = snap->days()[iday]->ts;
      const titan_dp::ComplexTrackRow &ct = ts.complex(sel.complexNum);
      text += QString("\nComplex track %1 to %2 (%3 min), %4 simple tracks")
        .arg(QString::fromStdString(DateTime::strn(ct.start_time)))
        .arg(QString::fromStdString(DateTime::strn(ct.end_time).substr(11)))
        .arg((ct.end_time - ct.start_time) / 60)
        .arg(ts.simplesForComplex(sel.complexNum).size());
      TitanSelectedTracks tracks = _manager->selectedTracks();
      if (_manager->options().trackType ==
          TitanDisplayOptions::TrackType::kPartial) {
        text += QString("\nPartial track at this scan: %1 simple track(s)")
          .arg(tracks.simples().size());
      }
    }
    _selectionLabel->setText(text);
  }

  _updateTrackTable();
}

// The storms of the scan shown that have track entries, one row each,
// with the selected track's rows highlighted.

void TitanDialog::_updateTrackTable()
{
  std::shared_ptr<const TitanSnapshot> snap = _manager->snapshot();
  const int scanIndex = _manager->currentScan();

  _trackTable->setSortingEnabled(false);
  _trackTable->setRowCount(0);
  if (!snap || scanIndex < 0 || scanIndex >= snap->nScans()) {
    _trackTableLabel->setText("Tracks at the current scan: no scan shown");
    _trackTable->setSortingEnabled(true);
    return;
  }

  const TitanScanRef &ref = snap->scan(scanIndex);
  const TitanDay &day = *snap->days()[ref.iday];
  const TitanSelectedTracks selected = _manager->selectedTracks();
  const QBrush highlight(QColor(255, 255, 150));
  const int nStorms = (int) day.ds.storms(ref.iscan).size();
  for (int ii = 0; ii < nStorms; ii++) {
    const int64_t stormIndex = day.ds.stormIndex(ref.iscan, ii);
    if (!day.ts.hasEntry(stormIndex)) {
      continue;
    }
    const titan_dp::EntryRow &entry = day.ts.entry(stormIndex);
    const titan_dp::GpropsRow &gp = day.ds.storm(stormIndex);
    const int row = _trackTable->rowCount();
    _trackTable->insertRow(row);
    QTableWidgetItem *first = new NumberItem(entry.complex_track_num, 0);
    first->setData(kDayRole, ref.iday);
    first->setData(kStormRole, (qlonglong) stormIndex);
    _trackTable->setItem(row, kColComplex, first);
    _trackTable->setItem(row, kColSimple,
                         new NumberItem(entry.simple_track_num, 0));
    _trackTable->setItem(row, kColAge,
                         new NumberItem(entry.history_in_secs / 60.0, 0));
    _trackTable->setItem(row, kColVolume, new NumberItem(gp.volume, 1));
    _trackTable->setItem(row, kColArea, new NumberItem(gp.proj_area, 1));
    _trackTable->setItem(row, kColDbzMax, new NumberItem(gp.dbz_max, 1));
    _trackTable->setItem(row, kColTop, new NumberItem(gp.top, 1));
    _trackTable->setItem(row, kColSpeed,
                         new NumberItem(entry.dval_dt.smoothed_speed, 0));
    if (selected.contains(ref.iday, entry)) {
      for (int col = 0; col < kNTrackCols; col++) {
        _trackTable->item(row, col)->setBackground(highlight);
      }
    }
  }
  _trackTable->setSortingEnabled(true);
  _trackTableLabel->setText(
    QString("Tracks at the current scan, %1 (%2 storms); click a row to"
            " select its track:")
    .arg(QString::fromStdString(DateTime::strn(ref.time)))
    .arg(_trackTable->rowCount()));
  _fitWidthToTable();
}

QWidget *TitanDialog::_createPlanViewPage()
{
  QWidget *tab = new QWidget(this);
  QVBoxLayout *layout = new QVBoxLayout(tab);

  _showCheck = new QCheckBox("Show TITAN in the plan view", tab);
  layout->addWidget(_showCheck);

  // storms
  QGroupBox *stormsBox = new QGroupBox("Storms", tab);
  QFormLayout *stormsForm = new QFormLayout(stormsBox);
  _shapeCombo = new QComboBox(stormsBox);
  _shapeCombo->addItems({ "Ellipse", "Polygon", "Outline", "Node" });
  _shapeCombo->setToolTip("Ellipse or polygon of the projected area, the"
                          " outline of its grid cells, or a small circle"
                          " at the centroid");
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
  _annotCombo->setToolTip("The choices of titan_annotation_choices, then"
                          " every storm property of the files (see the Data"
                          " summary window)");
  annotForm->addRow("Value", _annotCombo);
  _annotIndexCombo = new QComboBox(annotBox);
  _annotIndexCombo->setToolTip("The element of a 2-D property");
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

// The annotation choices: none, the params' choices
// (titan_annotation_choices, as TitanDisplayOptions holds them), then
// the snapshot's storm columns by name. An item's data is its spec,
// as titan_annotation spells it: a choice may name an element of a
// 2-D column ("name[k]"). The option's choice is kept even if the
// files lack it (it is then drawn blank), so a later read can supply
// it.

namespace {

bool isComputedAnnotation(const string &name)
{
  return name == TitanDisplayOptions::kTrackNumbers ||
    name == TitanDisplayOptions::kSpeed;
}

QString columnLabel(const TitanColumn &col)
{
  QString label = QString::fromStdString(col.name);
  if (!col.units.empty()) {
    label += QString(" (%1)").arg(QString::fromStdString(col.units));
  }
  return label;
}

} // namespace

void TitanDialog::_fillAnnotationChoices()
{
  const TitanDisplayOptions &opts = _manager->options();
  std::shared_ptr<const TitanSnapshot> snap = _manager->snapshot();

  _annotCombo->clear();
  _annotCombo->addItem("None", QString());

  // the params' choices
  for (const TitanDisplayOptions::AnnotationChoice &choice :
         opts.annotationChoices) {
    string name;
    long index = -1;
    TitanDisplayOptions::splitAnnotationSpec(choice.spec, name, index);
    const TitanColumn *col =
      (snap && !isComputedAnnotation(name)) ? snap->stormColumn(name) : nullptr;
    QString label = QString::fromStdString(choice.label);
    if (label.isEmpty()) {
      label = col ? columnLabel(*col) : QString::fromStdString(name);
      if (index >= 0) {
        label.replace(QString::fromStdString(name),
                      QString::fromStdString(choice.spec));
      }
    }
    const bool missing = snap && !isComputedAnnotation(name) &&
      (col == nullptr || (index >= 0 && (size_t) index >= col->width));
    if (missing) {
      label += " (not in the files)";
    }
    _annotCombo->addItem(label, QString::fromStdString(choice.spec));
    if (col) {
      QString tip = QString::fromStdString(col->longName);
      if (index >= 0 && (size_t) index < col->labels.size()) {
        tip += ": " + QString::fromStdString(col->labels[index]);
      }
      _annotCombo->setItemData(_annotCombo->count() - 1, tip, Qt::ToolTipRole);
    }
  }

  // every storm column of the files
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
    _annotCombo->addItem(columnLabel(*col), QString::fromStdString(col->name));
    _annotCombo->setItemData(_annotCombo->count() - 1,
                             QString::fromStdString(col->longName),
                             Qt::ToolTipRole);
  }

  // the current option: a choice naming its element if there is one,
  // else the column
  const TitanColumn *col = snap ? snap->stormColumn(opts.annotation) : nullptr;
  QString spec = QString::fromStdString(
    opts.annotationSpec((col && col->is2D()) ||
                        (!col && opts.annotationIndex > 0)));
  QString name = QString::fromStdString(opts.annotation);
  int index = _annotCombo->findData(spec);
  if (index < 0) {
    index = _annotCombo->findData(name);
  }
  if (index < 0) {
    _annotCombo->addItem(spec + " (not in the files)", spec);
    index = _annotCombo->count() - 1;
  }
  _annotCombo->setCurrentIndex(index);
}

// the element choices of a 2-D column, labelled from dp_params where
// the files label them; the element a choice names, else the option's

void TitanDialog::_fillAnnotationIndexes()
{
  const TitanDisplayOptions &opts = _manager->options();
  std::shared_ptr<const TitanSnapshot> snap = _manager->snapshot();
  string name;
  long specIndex = -1;
  TitanDisplayOptions::splitAnnotationSpec(
    _annotCombo->currentData().toString().toStdString(), name, specIndex);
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
  if (specIndex >= 0 && (size_t) specIndex < col->width) {
    _annotIndexCombo->setCurrentIndex((int) specIndex);
  } else if (name == opts.annotation && opts.annotationIndex < col->width) {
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
  long specIndex = -1;
  TitanDisplayOptions::splitAnnotationSpec(
    _annotCombo->currentData().toString().toStdString(),
    opts.annotation, specIndex);
  if (_annotIndexCombo->isEnabled()) {
    opts.annotationIndex =
      (size_t) std::max(0, _annotIndexCombo->currentIndex());
  } else {
    // no element choices (the column is not in the files): keep the
    // element the choice names
    opts.annotationIndex = specIndex < 0 ? 0 : (size_t) specIndex;
  }
  _pastMinsSpin->setEnabled(opts.past == TitanDisplayOptions::Extent::kLimited);
  _futureMinsSpin->setEnabled(opts.future ==
                              TitanDisplayOptions::Extent::kLimited);
  _manager->setOptions(opts);
}
