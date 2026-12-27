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
// TitanRenderer.hh
//
// Draws the TITAN layer of the plan view (docs/titan_display_plan.md
// §5.1) into a transparent image: for every complex track alive at
// the current scan, the past, current and future storm shapes, the
// forecast shapes, track and forecast vectors, and the annotation of
// the current storms, as Rview draws them.
//
// It works from plain inputs -- the snapshot, the display options,
// the scan and the WorldPlot transform -- and keeps no state, so it
// can be called for any frame (movies included). Called on the GUI
// thread only.
//
// Storm positions are in the storm grid (km, or deg for a lat/lon
// grid). Each outline point is taken to lat/lon through the grid's
// projection, then to the display projection, so the shapes are
// right whatever the two projections.
//
// EOL, NCAR, Boulder CO
//
// Dec 2026
//
/////////////////////////////////////////////////////////////

#ifndef TitanRenderer_HH
#define TitanRenderer_HH

class QImage;
class WorldPlot;
class TitanSnapshot;
struct TitanDisplayOptions;

class TitanRenderer {

public:

  // what was drawn, for the status
  struct Result {
    int nTracks = 0;          // complex tracks drawn
    int nCurrentStorms = 0;   // storms of the current scan drawn
  };

  // Clear image (sized as the plot's canvas) and draw the layer for
  // scan scanIndex of the snapshot; -1 for no scan, which draws only
  // a note saying so.
  static Result render(QImage &image,
                       const WorldPlot &plot,
                       const TitanSnapshot &snapshot,
                       const TitanDisplayOptions &options,
                       int scanIndex);

};

#endif
