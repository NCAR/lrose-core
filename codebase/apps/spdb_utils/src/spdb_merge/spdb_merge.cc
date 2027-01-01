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
/*********************************************************************
 * spdb_merge.cc: Program to Merge SPDB files 
 * F. Hage. 3/99
 *
 *********************************************************************/

#include <cstdio>
#include <iostream>
#include <cstdlib>
#include <ctime>

#include <toolsa/os_config.h>
#include <toolsa/str.h>
#include <toolsa/umisc.h>
#include <toolsa/utim.h>
#include <Spdb/DsSpdb.hh>
using namespace std;

// Work with sets that span this interval - secs
#define INTERVAL_TIME 3600

/////////////////////////////////////////////////////////////////////


static int parse_args(int argc, char **argv);
static void tidy_and_exit(int sig);

// Set by parse_args() - Used by main();
string input1_db_url;
string input2_db_url;
string output_db_url;

char *start_time_string;
char *end_time_string;

/*********************************************************************
 * MAIN()
 */

int main(int argc, char **argv)
{
  // basic declarations
  DsSpdb output_spdb;
  output_spdb.setAppName("spdb_merge");

  time_t start_time, end_time;
  time_t begin_time, span_time;

  if (parse_args(argc, argv) != 0) exit(-1);

  //
  // Get start and end times for data base
  //
  start_time = UTIMstring_US_to_time(start_time_string );
  end_time = UTIMstring_US_to_time(end_time_string );

  printf("Start time: %s",asctime(gmtime(&start_time)));
  printf("End time: %s",asctime(gmtime(&end_time)));

  // Sanity check
  if(start_time == 0 || end_time == 0 || (start_time >= end_time)) {
       fprintf( stderr, " Start time or end_time is bad\n");
       tidy_and_exit( -1 );
  }

  // Add-unique mode: keep every entry of both inputs, including
  // entries that share (valid_time, data_type, data_type2), as in
  // add-mode data bases such as lightning. Only identical entries,
  // e.g. the same entry in both inputs, are stored once.
  // (Over mode collapsed such entries to the last one.)

  output_spdb.setPutMode(Spdb::putModeAddUnique);

  string inputUrls[2] = { input1_db_url, input2_db_url };
  int iret = 0;

  // Process database

  begin_time = start_time;
  while( begin_time < end_time )
  {
     span_time = begin_time + INTERVAL_TIME;
     if( span_time > end_time ) span_time = end_time;

     output_spdb.clearPutChunks();     // Start each span with a clean output buffer

     // the product id and label come from the first input with data

     int pr_id = 0;
     string pr_label;

     for (int in = 0; in < 2; in++) {

       DsSpdb input_spdb;
       if (input_spdb.getInterval(inputUrls[in], begin_time, span_time)) {
         fprintf(stderr,
                 "Problems getting Interval from source %d between %s and %s\n",
                 in + 1,
                 utimstr(begin_time), utimstr(span_time));
         fprintf(stderr, "%s\n", input_spdb.getErrStr().c_str());
         iret = -1;
         continue;
       }

       int nchunks = input_spdb.getNChunks();
       if (nchunks <= 0) {
         continue;
       }
       printf("Read %d chunks from source %d\n", nchunks, in + 1);

       if (pr_id == 0) {
         pr_id = input_spdb.getProdId();
         pr_label = input_spdb.getProdLabel();
       }
       if (input_spdb.getLeadTimeStorage() != Spdb::LEAD_TIME_NOT_APPLICABLE) {
         output_spdb.setLeadTimeStorage(input_spdb.getLeadTimeStorage());
       }

       // copy the chunks with their aux refs: write time, tag
       // and compression state are kept

       output_spdb.addPutChunks(nchunks,
                                input_spdb.getChunkRefs(),
                                input_spdb.getAuxRefs(),
                                input_spdb.getChunkData());

     } // in

     // WRITE
     if (output_spdb.nPutChunks() > 0 &&
         output_spdb.put(output_db_url, pr_id, pr_label)) {
	fprintf(stderr,
		"Problems Putting Interval between %s and %s\n",
		utimstr(begin_time), utimstr(span_time));
        fprintf(stderr, "%s\n", output_spdb.getErrStr().c_str());
        iret = -1;
     }

     // Move to the next time span
     begin_time = span_time + 1;
     
  }// End of while( begin_time < end_time )
    
  tidy_and_exit(iret);
}


/*******************************************************************
 * parse_args() - Parse the command line arguments.
 *
 * Returns 0 if successful and command line is proper, returns -1
 * if the program should exit.
 */

static int parse_args(int argc, char **argv)
{
  int error_flag = 0;
  char usage[BUFSIZ];
  char *tptr;
  
  // load up usage string

  if (argc == 6) {
      input1_db_url = argv[1];
      input2_db_url = argv[2];
      output_db_url = argv[3];

      start_time_string = argv[4];
      end_time_string = argv[5];

      if((tptr = strchr(start_time_string,'_')) == NULL) {
	  error_flag = 1;
      } else {
	  *tptr = ' '; // replace the underscore with a space
      }

      if((tptr = strchr(end_time_string,'_')) == NULL) {
	  error_flag = 1;
      } else {
	  *tptr = ' '; // replace the underscore with a space
      }
  } else {
     error_flag = 1;
  }

  if(error_flag) {
     sprintf(usage, "%s %s %s",
	  "Usage:", argv[0], "input1_db_url input2_db_url out_db_url start_time end_time\n" 
	  "Times use the format: hour:min_month/day/year\n"
	  "\n");
      fputs(usage,stderr);
      return -1;
  }

  return(0);
}

/************************************************************************
 * tidy_and_exit()
 */

static void tidy_and_exit(int sig)
{
   // free memory associated with SPDB calls

   // close output file

  exit(sig);
}
