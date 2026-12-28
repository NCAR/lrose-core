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
// DataTimes.cc
//
// DataTimes class
//
// Mike Dixon, RAP, NCAR, P.O.Box 3000, Boulder, CO, 80307-3000, USA
//
// November 1998
//
///////////////////////////////////////////////////////////////

#include "DataTimes.hh"
#include <toolsa/umisc.h>
#include <toolsa/pmu.h>
#include <toolsa/DateTime.hh>
#include <cassert>
using namespace std;

///////////////////////////////////////////////////
// constructor 
//

DataTimes::DataTimes(const string &prog_name, const Params &params) :
  Worker(prog_name, params)
  
{
  
  _startTime = 0;
  _endTime = 0;

  _mdvxTimes.setRealtime(_params.input_url,
			 _params.max_realtime_valid_age,
			 PMU_auto_register,
			 _params.input_search_sleep_msecs);

}

/////////////
// destructor
//

DataTimes::~DataTimes()

{

}

//////////////////////////////
// getLatest
//
// Get latest input data time
//
// Forces a read

time_t DataTimes::getLatest()

{

  while (_mdvxTimes.getLatest(_latestTime)) {
    PMU_auto_register("Waiting for latest_data ... ");
    sleep (1);
  }
  return _latestTime;
  
}

//////////////////////////////
// getNext
//
// Get latest input data time
//
// Blocks until new data

time_t DataTimes::getNext()

{

  _mdvxTimes.getNext(_latestTime);
  return _latestTime;
  
}

//////////////////////////////////////////////////////
//
// compute the restart time and related times,
// given the trigger time and restart parameters

void DataTimes::computeRestartTime(time_t trigger_time, 
				   int restart_hour,
				   int restart_min,
				   int overlap_period,
				   time_t &overlap_start_time,
				   time_t &start_time,
				   time_t &restart_time)
  
{

  // first take the trigger time, compute the day
  
  date_time_t stime;
  stime.unix_time = trigger_time;
  uconvert_from_utime(&stime);

  // set the restart hour and min
  
  stime.hour = restart_hour;
  stime.min = restart_min;
  stime.sec = 0;
  uconvert_to_utime(&stime);

  // if ahead of the trigger time, move back by 1 day
  
  if (stime.unix_time > trigger_time) {
    stime.unix_time -= SECS_IN_DAY;
    uconvert_from_utime(&stime);
  }

  // set times

  start_time = stime.unix_time;
  overlap_start_time = start_time - overlap_period;
  restart_time = start_time + SECS_IN_DAY;
  
}

