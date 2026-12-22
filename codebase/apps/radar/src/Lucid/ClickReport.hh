// *=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*
// ** Copyright UCAR (c) 1990 - 2016
// ** University Corporation for Atmospheric Research (UCAR)
// ** National Center for Atmospheric Research (NCAR)
// ** Boulder, Colorado, USA
// ** BSD licence applies - redistribution and use in source and binary
// ** forms, with or without modification, are permitted provided that
// ** the following conditions are met:
// ** 1) If the software is modified to produce derivative works, such
// ** modified software should be clearly marked, so as not to confuse it
// ** with the version available from UCAR.
// ** 2) Redistributions of source code must retain the above copyright
// ** notice, this list of conditions and the following disclaimer.
// ** 3) Redistributions in binary form must reproduce the above copyright
// ** notice, this list of conditions and the following disclaimer in the
// ** documentation and/or other materials provided with the distribution.
// ** 4) Neither the name of UCAR nor the names of its contributors, if any,
// ** may be used to endorse or promote products derived from this software
// ** without specific prior written permission.
// ** DISCLAIMER: THIS SOFTWARE IS PROVIDED "AS IS" AND WITHOUT ANY EXPRESS
// ** OR IMPLIED WARRANTIES, INCLUDING, WITHOUT LIMITATION, THE IMPLIED
// ** WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE.
// *=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*

#ifndef ClickReport_HH
#define ClickReport_HH

#include <ctime>
#include <string>
#include <vector>

// One row per recent field, in the order the fields were last shown, so
// the list stays the same as the cursor moves. A field with no value at
// the location has hasValue false and text "missing" (missing or bad data)
// or "no data" (outside its grid or section).
struct ClickReportField {
  std::string name;
  std::string units;
  double value = 0.0;
  bool hasValue = true;
  // When set, shown in place of value (e.g. "R, G, B, A" for an image).
  std::string text;
};

// Snapshot of displayed data at a user-selected location. Keeping the report
// independent of the dialog lets each view own its coordinate sampling while
// GuiManager remains responsible for presentation.
struct ClickReport {
  // The views share one dialog. A report made by a click takes the dialog
  // for its view; a refresh, when new data arrive, is shown only while the
  // dialog belongs to the view that sent it.
  enum class Source { Horizontal, Vertical };
  Source source = Source::Horizontal;
  bool fromClick = false;
  time_t dataTime = 0;
  double latitude = 0.0;
  double longitude = 0.0;
  double height = 0.0;
  std::string heightLabel = "Height";
  std::string heightUnits;
  double x = 0.0;
  double y = 0.0;
  std::string xLabel = "X";
  std::string yLabel = "Y";
  std::string xUnits;
  std::string yUnits;
  bool showHeight = true;
  bool showX = true;
  bool showY = true;
  std::vector<ClickReportField> fields;
};

#endif
