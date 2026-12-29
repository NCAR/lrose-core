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
/*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*/

// RCS info
//   $Author: dixon $
//   $Locker:  $
//   $Date: 2016/03/03 18:08:49 $
//   $Id: GenericQueue.cc,v 1.4 2016/03/03 18:08:49 dixon Exp $
//   $Revision: 1.4 $
//   $State: Exp $
 
/**-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-**/
/*********************************************************************
 * GenericQueue.cc: class implementing a generic message queue.  This
 *                  queue handles message common to several applications
 *                  like the trigger message.
 *
 * RAP, NCAR, Boulder CO
 *
 * June 2000
 *
 * Nancy Rehak
 *
 *********************************************************************/

#include <dataport/bigend.h>
#include <cstdint>
#include <cstring>
#include <Fmq/GenericQueue.hh>
#include <toolsa/pmu.h>
#include <toolsa/str.h>
#include <toolsa/DateTime.hh>
#include <toolsa/MsgLog.hh>
using namespace std;


/**********************************************************************
 * Constructors
 */

GenericQueue::GenericQueue() :
  DsFmq()
{
  // Do nothing
}

/**********************************************************************
 * Destructor
 */

GenericQueue::~GenericQueue(void)
{
  // Do nothing
}
  

/**********************************************************************
 * fireTrigger() - Fire the trigger message.
 *
 * Returns 0 on success, -1 on error.
 */

int GenericQueue::fireTrigger(const string &says_who,
			      si64 trigger_time, si64 forecast_time)
{

  // Write the 32-bit layout, which builds from before the 64-bit
  // update can read, whenever the values fit in it: times within the
  // si32 range (up to 2038) and says_who shorter than NAME_LEN_32.
  // Otherwise write the 64-bit layout, which only newer builds read.
  // nextTrigger() reads both, telling them apart by length.

  bool fits32 =
    trigger_time >= INT32_MIN && trigger_time <= INT32_MAX &&
    forecast_time >= INT32_MIN && forecast_time <= INT32_MAX &&
    says_who.size() < (size_t) NAME_LEN_32;

  if (fits32) {
    trigger_32_t trigger;
    memset(&trigger, 0, sizeof(trigger));
    trigger.trigger_time = BE_from_si32((si32) trigger_time);
    trigger.forecast_time = BE_from_si32((si32) forecast_time);
    STRncopy(trigger.says_who, says_who.c_str(), NAME_LEN_32);
    return writeMsg(TRIGGER_MSG, 0, (void*)(&trigger), sizeof(trigger));
  }

  trigger_64_t trigger;
  memset(&trigger, 0, sizeof(trigger));
  trigger.trigger_time = BE_from_si64(trigger_time);
  trigger.forecast_time = BE_from_si64(forecast_time);
  STRncopy(trigger.says_who, says_who.c_str(), NAME_LEN_64);
  return writeMsg(TRIGGER_MSG, 0, (void*)(&trigger), sizeof(trigger));

}


/**********************************************************************
 * nextTrigger() - Read the next trigger message.
 *
 * Returns 0 on success, -1 on error.
 */

int GenericQueue::nextTrigger(string &says_who,
			      si64 *trigger_time, si64 *forecast_time)
{
  bool gotMsg;
  int status;                                            

  status = readMsg( &gotMsg, TRIGGER_MSG );
  if (status == -1 || !gotMsg || getMsgLen() == 0)
  {
    return( -1 );                                               
  }
  else
  {
    // Decode the trigger message
    // Do the necessary byte swapping

    if (getMsgLen() == sizeof(trigger_64_t)) {
      trigger_64_t trigger;
      memcpy(&trigger, getMsg(), sizeof(trigger));
      *trigger_time = BE_to_si64(trigger.trigger_time);
      *forecast_time = BE_to_si64(trigger.forecast_time);
      trigger.says_who[NAME_LEN_64 - 1] = '\0';
      says_who = trigger.says_who;
    }
    else if (getMsgLen() == sizeof(trigger_32_t)) {
      trigger_32_t trigger;
      memcpy(&trigger, getMsg(), sizeof(trigger));
      *trigger_time = BE_to_si32(trigger.trigger_time);
      *forecast_time = BE_to_si32(trigger.forecast_time);
      trigger.says_who[NAME_LEN_32 - 1] = '\0';
      says_who = trigger.says_who;
    }
    else {
      // neither a 64-bit nor a 32-bit trigger message
      return -1;
    }



    return 0;  
  }
}
