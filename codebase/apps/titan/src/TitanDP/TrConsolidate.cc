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
// TrConsolidate.cc
//
// TrConsolidate class
//
// Mike Dixon, RAP, NCAR,
// P.O.Box 3000, Boulder, CO, 80307-3000, USA
//
// April 1999
//
///////////////////////////////////////////////////////////////

#include "TrConsolidate.hh"
#include <rapmath/math_macros.h>
using namespace std;

//////////////
// constructor
//

TrConsolidate::TrConsolidate(const string &prog_name, const Params &params) :
  Worker(prog_name, params)

{

}

/////////////
// destructor
//

TrConsolidate::~TrConsolidate()

{

}

/****************************************************************************
 * run
 *
 * Storms which merge and/or split may have different complex track numbers.
 * These complex tracks must be combined.
 *
 * This routine searches for groups of storms which are part of a
 * common merger/split. The complex tracks in this group are
 * consolidated.
 *
 * Returns 0 on success, -1 on failure.
 *
 ****************************************************************************/

int TrConsolidate::run(titan_dp::TrackSet &tracks,
		       vector<TrStorm*> &storms1,
		       vector<TrStorm*> &storms2,
		       vector<TrackUtime> &track_utime)
  
{

  /*
   * initialize storms2 array for checking
   */
  
  for (size_t jstorm = 0; jstorm < storms2.size(); jstorm++) {
    storms2[jstorm]->status.checked = false;
  }
  
  /*
   * loop through each storm2 entry
   */
  
  for (size_t jstorm = 0; jstorm < storms2.size(); jstorm++) {
    
    TrStorm &storm = *storms2[jstorm];
    
    if (!storm.status.checked &&
	(storm.status.has_merger || storm.status.has_split)) {
      
      storm.status.checked = true;
      _complexNums.clear();
      _storm1Nums.clear();

      for (int kstorm = 0; kstorm < storm.status.n_match; kstorm++) {
	
	/*
	 * search recursively to find all complex tracks in the
	 * merger / split
	 */
	
	if (_params.debug >= Params::DEBUG_VERBOSE) {
	  fprintf(stderr, "STARTING_SEARCH ....\n");
	}

	_process_storms1_entry(storms1, storms2,
			       storm.match_array[kstorm].storm_num, jstorm);
      } /* kstorm */
      
      if (_params.debug >= Params::DEBUG_VERBOSE) {
	fprintf(stderr, "#### COMMON COMPLEX NUMS - Storm2 array %ld ####\n",
		(long) jstorm);
	for (size_t i = 0; i < _complexNums.size(); i++) {
	  fprintf(stderr, "%d/%d", _storm1Nums[i], _complexNums[i]);
	  if (i == _complexNums.size() - 1) {
	    fprintf(stderr, "\n");
	  } else {
	    fprintf(stderr, " ");
	  }
	} /* i */
      }
      
      /*
       * find min complex num
       */

      int min_complex = 999999999;
      for (size_t i = 0; i < _complexNums.size(); i++) {
	min_complex = MIN(min_complex, _complexNums[i]);
      }

      /*
       * consolidate the tracks, using the min complex number
       */
      
      for (size_t i = 0; i < _complexNums.size(); i++) {
	if (_complexNums[i] != min_complex) {
	  if (_consolidate(tracks, storms1, min_complex,
			   _complexNums[i], track_utime)) {
	    return (-1);
	  }
	}
      } /* i */
      
    } /*  if (!storm.status.checked) */

  } /* jstorm */
  
 return (0);

}

/****************************************************************************
 * _consolidate()
 *
 * Consolidates the file entries for two complex storm tracks - this
 * is required when two complex tracks merge, forming one complex
 * track. The consolidation is done in favor of the first track, which
 * is the older of the two.
 *
 * The higher complex track is removed; the complex tracks after it
 * keep their order in the list of complex track numbers.
 *
 * Returns 0 on success, -1 on failure.
 *
 ****************************************************************************/

int TrConsolidate::_consolidate(titan_dp::TrackSet &tracks,
				vector<TrStorm*> &storms1,
				int lower_track_num,
				int higher_track_num,
				vector<TrackUtime> &track_utime)

{

  int ntracks1, ntracks2, n_simple_tracks;
  int start_scan, end_scan;
  int start_time, end_time;

  if (_params.debug >= Params::DEBUG_VERBOSE) {
    fprintf(stderr, "\nConsolidating complex tracks %d and %d\n",
	    lower_track_num, higher_track_num);
  }

  /*
   * check that first track is older
   */

  if (lower_track_num >= higher_track_num) {

    fprintf(stderr, "ERROR - %s:TrConsolidate.\n",
	    _progName.c_str());
    fprintf(stderr, "Tracks given in wrong order.\n");
    fprintf(stderr, "First track num %ld\n", (long) lower_track_num);
    fprintf(stderr, "Second track num %ld\n", (long) higher_track_num);
    return (-1);
    
  }

  if (!tracks.isComplex(lower_track_num) ||
      !tracks.isComplex(higher_track_num)) {
    fprintf(stderr, "ERROR - %s:TrConsolidate.\n", _progName.c_str());
    fprintf(stderr, "Complex track %d or %d not found.\n",
	    lower_track_num, higher_track_num);
    return (-1);
  }

  /*
   * the two track structs, and the simple tracks of the higher one,
   * copied since the higher complex track is removed below
   */

  titan_dp::ComplexTrackRow &ctparams1 = tracks.complex(lower_track_num);
  const titan_dp::ComplexTrackRow ctparams2 = tracks.complex(higher_track_num);
  ntracks1 = ctparams1.n_simple_tracks;
  ntracks2 = ctparams2.n_simple_tracks;
  n_simple_tracks = ntracks1 + ntracks2;

  titan_dp::Span<const int32_t> span2 =
    tracks.simplesForComplex(higher_track_num);
  vector<int32_t> simples2(span2.begin(), span2.end());
  
  /*
   * compute scan and time values for the consolidated track
   */

  if (ctparams1.start_scan < ctparams2.start_scan) {

    start_scan = ctparams1.start_scan;
    start_time = ctparams1.start_time;

  } else {

    start_scan = ctparams2.start_scan;
    start_time = ctparams2.start_time;

  } /* if (ctparams1.start_scan < ctparams2.start_scan) */

  if (ctparams1.end_scan > ctparams2.end_scan) {

    end_scan = ctparams1.end_scan;
    end_time = ctparams1.end_time;

  } else {

    end_scan = ctparams2.end_scan;
    end_time = ctparams2.end_time;

  } /* if (ctparams1.end_scan > ctparams2.end_scan) */

  /*
   * put consolidated values into track number 1. v5 Titan did not
   * set the end scan here, and scaled the duration by 86400 as if the
   * times were in days; both fixed in M10. The update of the current
   * scan, which follows, sets both again for a track that continues.
   */
  
  ctparams1.start_scan = start_scan;
  ctparams1.end_scan = end_scan;
  ctparams1.duration_in_scans = end_scan - start_scan + 1;
  ctparams1.start_time = start_time;
  ctparams1.end_time = end_time;

  if (ctparams1.duration_in_scans > 1) {
    ctparams1.duration_in_secs =
      (si32) ((double) (end_time - start_time)
	      * (ctparams1.duration_in_scans /
		 (ctparams1.duration_in_scans - 1.0)) + 0.5);
  } else {
    ctparams1.duration_in_secs = 0;
  }
  
  track_utime[lower_track_num].start_complex = start_time;
  track_utime[lower_track_num].end_complex = end_time;
  
  /*
   * move the simple tracks of complex track 2 to track 1, changing
   * the complex track number in the simple params and in each of
   * their entries, then sort the list of simple tracks
   */

  for (size_t isimple = 0; isimple < simples2.size(); isimple++) {

    int simple_num = simples2[isimple];
    tracks.addSimpleToComplex(simple_num, lower_track_num);

    titan_dp::Span<const int64_t> entries = tracks.stormsForSimple(simple_num);
    for (size_t ientry = 0; ientry < entries.size(); ientry++) {
      tracks.entry(entries[ientry]).complex_track_num = lower_track_num;
    }
    
  } /* isimple */

  tracks.sortSimplesForComplex(lower_track_num);
  if (tracks.complex(lower_track_num).n_simple_tracks != n_simple_tracks) {
    fprintf(stderr, "ERROR - %s:TrConsolidate.\n", _progName.c_str());
    fprintf(stderr, "Complex track %d: %d simple tracks, expected %d.\n",
	    lower_track_num, tracks.complex(lower_track_num).n_simple_tracks,
	    n_simple_tracks);
    return (-1);
  }

  /*
   * remove the higher complex track; the complex tracks after it keep
   * their order in the list of complex track numbers
   */
  
  tracks.removeComplex(higher_track_num);

  /*
   * update storms entries for complex track number
   */

  for (size_t istorm = 0; istorm < storms1.size(); istorm++) {
    if (storms1[istorm]->track.status.complex_track_num == higher_track_num) {
      storms1[istorm]->track.status.complex_track_num = lower_track_num;
      storms1[istorm]->track.status.n_simple_tracks = n_simple_tracks;
    }
  }

  return (0);

}

/*************************
 * _process_storms1_entry()
 *
 * Process storms1 entry for complex nums
 */

void TrConsolidate::_process_storms1_entry(vector<TrStorm*> &storms1,
					   vector<TrStorm*> &storms2,
					   int storm1_num,
					   int storm2_num)

{

  if (_params.debug >= Params::DEBUG_VERBOSE) {
    fprintf(stderr,
	    "PROCESS_STORMS1_ENTRY: storm1_num, storm2_num: %d, %d\n",
	    storm1_num, storm2_num);
  }
  
  TrStorm &storm1 = *storms1[storm1_num];

  bool already_in_list = false;
  for (size_t i = 0; i < _complexNums.size(); i++) {
    if (_complexNums[i] == storm1.track.status.complex_track_num) {
      already_in_list = true;
      break;
    }
  } /* i */

  if (!already_in_list) {
    _complexNums.push_back(storm1.track.status.complex_track_num);
    _storm1Nums.push_back(storm1_num);
  }

  for (int istorm = 0; istorm < storm1.status.n_match; istorm++) {
    if (storm1.match_array[istorm].storm_num != storm2_num) {
      _process_storms2_entry(storms1, storms2, storm1_num,
			     storm1.match_array[istorm].storm_num);
    }
  } /* istorm */

  return;

}

/*************************
 * _process_storms2_entry()
 *
 * Process storms2 entry for complex nums
 */

void TrConsolidate::_process_storms2_entry(vector<TrStorm*> &storms1,
					   vector<TrStorm*> &storms2,
					   int storm1_num,
					   int storm2_num)

{

  if (_params.debug >= Params::DEBUG_VERBOSE) {
    fprintf(stderr,
	    "PROCESS_STORMS2_ENTRY: storm1_num, storm2_num: %d, %d\n",
	    storm1_num, storm2_num);
  }
	  
  TrStorm &storm2 = *storms2[storm2_num];

  if (!storm2.status.checked) {
    
    storm2.status.checked = true;

    for (int jstorm = 0; jstorm < storm2.status.n_match; jstorm++) {
      if (storm2.match_array[jstorm].storm_num != storm1_num) {
	_process_storms1_entry(storms1, storms2,
			       storm2.match_array[jstorm].storm_num,
			       storm2_num);
      }
    } /* jstorm */

  } /* if (!storm2.status.checked) */

  return;

}

