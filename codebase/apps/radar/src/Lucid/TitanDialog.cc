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

#include <QFormLayout>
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
  layout->addWidget(_tabs);

  connect(_manager, &TitanManager::statusChanged, this,
          [this](const QString &, bool) { _updateStatus(); });
  connect(_manager, &TitanManager::dataChanged,
          this, &TitanDialog::_updateData);
  connect(_manager, &TitanManager::timeRangeChanged,
          this, &TitanDialog::_updateRange);

  _updateStatus();
  _updateRange();
  _updateData();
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
