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
////////////////////////////////////////////////////////////////////////////////
// Fmq.hh
// Fmq class - File Message Queue
//
// Mike Dixon, RAL, NCAR, Boulder, CO, 80307, USA
//
// Jan 2009
//
////////////////////////////////////////////////////////////////////////////////
                                 
#include <cassert>
#include <cinttypes>
#include <cstdarg>
#include <vector>
#include <dataport/bigend.h>
#include <toolsa/MsgLog.hh>
#include <toolsa/TaStr.hh>
#include <toolsa/pmu.h>
#include <toolsa/file_io.h>
#include <toolsa/uusleep.h>
#include <toolsa/safe_snprintf.hh>
#include <toolsa/mem.h>
#include <didss/Fmq.hh>
#include <climits>

using namespace std;

#define BOOL_STR(a) ((a)? "true" : "false")
#define MSG_STR_LEN 8192

// constructor
   
Fmq::Fmq()   
{
  
  _debug = false;
  _openMode = READ_WRITE;
  _openPosition = END;
  _compress = false;
  _numSlots = 0;
  _bufSize = 0;
  _msecSleep = -1;
  _msecBlockingReadTimeout = -1;

  _format = FmqFormat::UNKNOWN;
  _createFormat = FmqFormat::V64;

  _dev = NULL;
  _msgLog = NULL;

  _createdOnOpen = false;
  _server = false;
  _compressMethod = TA_COMPRESSION_GZIP;

  MEM_zero(_stat);
  MEM_zero(_slot);

  _slots = NULL;
  _nslotsAlloc = 0;

  _entry = NULL;
  _nEntryAlloc = 0;

  _lastIdRead = -1;
  _lastSlotRead = -1; 
  _blockingWrite = false;
  _singleWriter = false;
  _lastSlotWritten = 0;

  setHeartbeat(PMU_auto_register);

  _registerWithDmap = false;
  _dmapRegIntervalSecs = 5;
  _dmapPrevRegTime = 0;

}

// destructor

Fmq::~Fmq()
{

  if (_dev) {
    closeMsgQueue();
  }

  _free_slots();
  _free_entry();

}

/////////////////////////////////////////////////////////////
// The following init functions allow you to set up a Fmq in 
// one of the following 4 modes:
//   CREATE, READ_WRITE, READ_ONLY,
//   BLOCKING_READ_ONLY, BLOCKING_READ_WRITE
// These specialized init functions all call the generic init()
// function. However, they omit the arguments which are not
// necessary for the particular type of init desired.  If any
// of these methods are overridden, the underlying Fmq method
// must be called.
// 
// It is important to note that these apply to the Open()
// methods only, not the read or write.

// The following arguments are used in the init functions:
//
//   fmqPath: URL for local/remote FMQ
//   procName: name of your program, for error logging
//   debug: debug flag, for debug logging
//   openPosition: for read opens, whether to position the
//                 queue at the start or end, or ready to
//                 read last item
//   compress: for writes, do compression or not?
//             Compression method defaults to GZIP.
//             See setCompressionMethod().
//   numSlots: for creates, number of slots in queue.
//   bufSize: for creates, total size of data buffer.
//   msecSleep: for blocking reads, number of milli-seconds
//              to wait while polling.
//   msgLog: optional pointer to a message log. If NULL, a log
//           is created by this object.

// initCreate()
// Create an FMQ, opening the files in mode "w+". Any existing
// queue is overwritten.
// Returns 0 on success, -1 on error
  
int Fmq::initCreate(const char* fmqPath, 
		    const char* procName, 
		    bool debug /* = false*/,
		    bool compress /* = false*/, 
		    int32_t numSlots /* = 1024*/,
		    int64_t bufSize /* = 10000*/,
		    MsgLog *msgLog /* = NULL */)
  
{
  return (init(fmqPath, procName, debug, CREATE, END,
	       compress, numSlots, bufSize, -1, msgLog));
}

/////////////////////////////////////////////////////////////
// initReadWrite()
// If FMQ already exists, it is opened in mode "r+".
// If not it is created by opening in mode "w+".
//
// msecSleep is used for any subsequent blocking reads.
// If msecSleep is set to -1, 10 msecs will be used for
//  local disk access and 500 msecs for remote access.
//
// Returns 0 on success, -1 on error
 
int Fmq::initReadWrite(const char* fmqPath, 
		       const char* procName, 
		       bool debug /* = false*/,
		       openPosition position /* = END*/,
		       bool compress /* = false*/, 
		       int32_t numSlots /* = 1024*/,
		       int64_t bufSize /* = 10000*/,
		       int msecSleep /* = -1*/,
		       MsgLog *msgLog /* = NULL */)
  
{
  return (init(fmqPath, procName, debug, READ_WRITE, position,
	       compress, numSlots, bufSize, msecSleep, msgLog));
}

/////////////////////////////////////////////////////////////
// initReadOnly()
// Open for reading, in mode "r".
// If no queue exists, returns an error.
//
// msecSleep is used for any subsequent blocking reads.
// If msecSleep is set to -1, 10 msecs will be used for
//  local disk access and 500 msecs for remote access.
//
// Returns 0 on success, -1 on error
  
int Fmq::initReadOnly(const char* fmqPath, 
		      const char* procName, 
		      bool debug /* = false*/,
		      openPosition position /* = END*/,
		      int32_t msecSleep /* = -1*/,
		      MsgLog *msgLog /* = NULL */)
  
{
  return (init(fmqPath, procName, debug, READ_ONLY, position,
	       false, 1024, 10000, msecSleep, msgLog));
}

/////////////////////////////////////////////////////////////
// initReadBlocking()
// If queue exists, opens for reading, in mode "r".
// If the queue does not exist, blocks while waiting for it to be
// created by another process. While waiting, registers with procmap
// if PMU module has been initialized.
//
// msecSleep is used for any blocking reads.
// If msecSleep is set to -1, 10 msecs will be used for
//  local disk access and 500 msecs for remote access.
//
// Returns 0 on success, -1 on error

//
// Note - if the queue does not exist, and we have to wait for
// it, then the openPosition will be set to Fmq::START no
// matter what the input argument is set to, since in this case
// we definitely want to read from the start and not miss anything
// that was written to the queue when it was initialized.
// This subtlety was implemented March 2006. Prior to this, the
// first entry written to a queue may have been missed. Niles Oien.
//

int
Fmq::initReadBlocking(const char* fmqPath, 
		      const char* procName, 
		      bool debug /* = false*/,
		      openPosition position /* = END*/,
		      int32_t msecSleep /* = -1*/,
		      MsgLog *msgLog /* = NULL */)
  
{
  return (init(fmqPath, procName, debug, BLOCKING_READ_ONLY, position,
	       false, 1024, 10000, msecSleep, msgLog));
}

/////////////////////////////////////////////////////////////
// initReadWriteBlocking()
// If queue exists, opens for reading, in mode "r+".
// If the queue does not exist, blocks while waiting for it to be
// created by another process. While waiting, registers with procmap
// if PMU module has been initialized.
//
// msecSleep is used for any blocking reads.
// If msecSleep is set to -1, 10 msecs will be used for
//  local disk access and 500 msecs for remote access.
//
// Returns 0 on success, -1 on error
 
//
// See comments above for initReadBlocking() about the setting of
// the open position - they apply to initReadWriteBlocking as well.
//

int
Fmq::initReadWriteBlocking(const char* fmqPath, 
			   const char* procName, 
			   bool debug /* = false*/,
			   openPosition position /* = END*/,
			   int32_t msecSleep /* = -1*/,
			   MsgLog *msgLog /* = NULL */)
  
{
  return (init(fmqPath, procName, debug, BLOCKING_READ_WRITE, position,
	       false, 1024, 10000, msecSleep, msgLog));
}

/////////////////////////////////////////////////////////////
// generic init() - allows full control of the init
// Returns 0 on success, -1 on error

int
Fmq::init(const char* fmqPath,
	  const char *procName,
	  bool debug,
	  openMode mode, 
	  openPosition position, 
	  bool compress,
	  int32_t numSlots,
	  int64_t bufSize,
	  int32_t msecSleep,
	  MsgLog *msgLog)
{

  initErrStr();

  // check bounds of arguments
  if ((numSlots < 1) || (numSlots >= INT32_MAX)) {
    _print_error("init", "number of slots (%d)  outside of valid bounds (0, INT32_MAX)", numSlots);
    return -1;
  }

  if ((bufSize < 1) || (bufSize >= INT64_MAX)) {
    _print_error("init", "buffer size (%" PRId64 ")  outside of valid bounds (0, INT64_MAX)", bufSize);
    return -1;
  }

  if ((msecSleep < -1) || (msecSleep >= INT32_MAX)) {
    _print_error("init", "number of milli-seconds (%d) to sleep outside of valid bounds (-1, INT32_MAX)", msecSleep);
    return -1;
  }

  // initialize

  _fmqPath = fmqPath;
  _progName = procName;
  _debug = debug;
  _openMode = mode;
  _openPosition = position;
  _compress = compress;
  _numSlots = numSlots;
  _bufSize = bufSize;
  _msecSleep = msecSleep;
  _msgLog = msgLog;

  _init_status(_numSlots, _bufSize);
  _format = FmqFormat::UNKNOWN;

  // create the device for low-level read/write
  
  if (_dev) {
    delete _dev;
    _dev = NULL;
  }

  _print_info("init", "initializing FMQ, path: %s", _fmqPath.c_str());
  if (isShmemQueue(fmqPath)) {
    _print_info("init", "Using shared memory for message queue");
    _dev = new FmqDeviceShmem(fmqPath, numSlots, bufSize, _heartbeatFunc);
  } else {
    _dev = new FmqDeviceFile(fmqPath, numSlots, bufSize, _heartbeatFunc);
  }
  
  // open the queue

  _createdOnOpen = false;
  if (_open(mode, numSlots, bufSize)) {
    delete _dev;
    _dev = NULL;
    return -1;
  }
  
  // Set the starting postion. If the queue did not exist previously,
  // then we force the position at the start.
  
  if ((_openPosition == START) || _createdOnOpen) {
    if (seek(FMQ_SEEK_START)) {
      return -1;
    }
  } else {
    if (seek(FMQ_SEEK_END)) {
      return -1;
    }
  }

  return 0;

}

// Closing the fmq
// returns 0 on success, -1 on failure
  
int
Fmq::closeMsgQueue()
{

  if (_dev) {
    delete _dev;
    _dev = NULL;
  }
  return 0;

}

/////////////////////////////////////////////////////////////////
/////////////////////////////////////////////////////////////////
// set methods
/////////////////////////////////////////////////////////////////
/////////////////////////////////////////////////////////////////

/////////////////////////////////////////////////////////////////
// setting the compression method
// only use GZIP compression, others are deprecated
// Returns 0 on success, -1 on error

int Fmq::setCompressionMethod(ta_compression_method_t method)
{
  if (method == TA_COMPRESSION_NONE) {
    _compressMethod = TA_COMPRESSION_NONE;
  } else {
    _compressMethod = TA_COMPRESSION_GZIP;
  }
  return 0;
}

/////////////////////////////////////////////////////////
// Set the write to block when queue is full.
// Returns 0 on success, -1 on error

int Fmq::setBlockingWrite()
{
  _blockingWrite = true;
  return 0;
}

/////////////////////////////////////////////////////////
// Setting flag to indicate that there is only a single writer
// so the locking is not necessary
// Returns 0 on success, -1 on error

int Fmq::setSingleWriter()
{
  _singleWriter = true;
  return 0;
}

/////////////////////////////////////////////////////////////////
// Set the heartbeat function. This function will be called while
// the 'blocking' open and read calls are waiting.
//
// If set_heartbeat is not called, no heartbeat function will be
// called.

void Fmq::setHeartbeat(TA_heartbeat_t heartbeat_func)
  
{
  _heartbeatFunc = heartbeat_func;
}

// Sets the flag which indicates the object is being
// used by a server.

void Fmq::setServer()
{
  _server = true;
}

/////////////////////////////////////////////////////////
// set data mapper registration - this is off by default
// specify the registration interval in seconds

int Fmq::setRegisterWithDmap(bool doReg,
			     int regIntervalSecs)

{
  _registerWithDmap = doReg;
  _dmapRegIntervalSecs = regIntervalSecs;
  _dmapPrevRegTime = 0;
  return 0;
}
 
////////////////////////////////////////////////////////////////
// Seek to a position in the queue.
// Options are:
//   SEEK_START: start of queue
//   SEEK_END: end of queue, after last entry
//   SEEK_LAST: ready to read last entry
//   SEEK_BACK: go back by 1 entry

int Fmq::seek(Fmq::seekPosition position)
{

  initErrStr();

  if (!_dev) {
    cerr << "ERROR - FmqQueue::seek" << endl;
    cerr << "Queue not open, must call init functions: " << _fmqPath << endl;
    return -1;
  }

  int status = 0;
  
  switch(position) {
    case FMQ_SEEK_START:
      status = _seek_start();
      break;
    case FMQ_SEEK_END:
      status = _seek_end();
      break;
    case FMQ_SEEK_LAST:
      status = _seek_last();
      break;
    case FMQ_SEEK_BACK:
      status = _seek_back();
      break;
  }

  return(status);

}

////////////////////////////////////////////////////////////
//  Seek to a given ID.
//  Positions the FMQ so that the next read will be the first
//  slot AFTER the specified ID.
//
//  To read the actual ID, call this function followed by a
//  call to Fmq::seek(Fmq::FMQ_SEEK_BACK).
//
//  Sets read pointers only - no affect on writes.
//
//  Return value:
//    0 on success, -1 on error.

int Fmq::seekToId(int32_t id)

{

  // get slot of requested ID

  int32_t slot;
  if (_find_slot_for_id (id, &slot)) {
    _print_error("_seek_to_id",
		 "Cannot find slot for id: %d", _stat.youngest_id);
    return -1;
  }

  _lastIdRead = id;
  _lastSlotRead = slot;

  return 0;

}

//////////////////////////////////////////////////////////////
// Read a message from the fmq.
// If type is specified, reads next message of the given type.
// If msecs_sleep is positive, waits up to that number of millisecs
// for a message.
// If msecs_sleep is non-positive, does not wait.
// Sets *gotOne if a message was read.
// Returns 0 on success, -1 on error

int Fmq::readMsg(bool *gotOne, int32_t type /*= -1*/, int32_t msecs_sleep /* = -1 */)

{

  initErrStr();

  if (!_dev) {
    cerr << "ERROR - Fmq::readMsg" << endl;
    cerr << "  Fmq path: " << _fmqPath << endl;
    cerr << "  Queue not open, must call init functions" << endl;
    return -1;
  }
  
  assert(gotOne);
  
  int status;
  int readFlag;
  if (msecs_sleep > 0) {
    status = _read_non_blocking(&readFlag, type, msecs_sleep);
  } else {
    status = _read(&readFlag, type);
  }
  *gotOne = readFlag ? true : false;
  
  return(status);

}

////////////////////////////////////////////////////////////////////
// Read a message from the fmq.
// If type is specified, reads next message of the given type.
// Blocks until message is available. While blocking registers with
// procmap if PMU module has been initialized.
// Returns 0 on success, -1 on error

int Fmq::readMsgBlocking(int32_t type)
{

  initErrStr();

  if (!_dev) {
    cerr << "ERROR - Fmq::readMsgBlocking" << endl;
    cerr << "  Fmq path: " << _fmqPath << endl;
    cerr << "  Queue not open, must call init functions" << endl;
    return -1;
  }

  int iret = _read_blocking(_msecSleep, type);
  if (iret == 0) {
    _doRegisterWithDmap();
  }
  return iret;

}

//////////////////////////////////////////////////////
// Writes a message to the fmq
// Returns 0 on success, -1 on error
  
int Fmq::writeMsg(int32_t type, int32_t subType,
		  const void *msg, int64_t msgLen)
{

  initErrStr();

  if (!_dev) {
    cerr << "ERROR - Fmq::writeMsg" << endl;
    cerr << "  Fmq path: " << _fmqPath << endl;
    cerr << "  Queue not open, must call init functions" << endl;
    return -1;
  }

  int iret = _write((void *) msg, msgLen, type, subType);
  if (iret == 0) {
    _doRegisterWithDmap();
  }
  return iret;

}

/////////////////////////////////////////////////////////
// Writing precompressed msg
// Returns 0 on success, -1 on error

int Fmq::writeMsgPreCompressed(int32_t type, int32_t subType,
			       const void *msg, int64_t msgLen,
			       int64_t uncompressedLen)
{

  initErrStr();

  if (!_dev) {
    cerr << "ERROR - Fmq::writeMsgPreCompressed" << endl;
    cerr << "  Fmq path: " << _fmqPath << endl;
    cerr << "  Queue not open, must call init functions" << endl;
    return -1;
  }

  return (_write_precompressed((void *) msg, msgLen,
			       type, subType,
			       uncompressedLen));
}

//////////////////////////////////////////////////////////////
// Is this a shared-memory-based queue?
// inspect fmqPath to find out.
// If the fileName is of the form "shmem_xxxxxxxx", then this
// is a shared memory queue with a key of xxxxxxxx.
// If so, compute the key and return 0.
// Otherwise return -1.

int Fmq::getShmemKey(const string &fmqPath, key_t &key)

{

  Path path(fmqPath);
  string fileName = path.getFile();

  // sanity check

  if(fileName.size() < 1) {
    return -1;
  }

  // check for 'shmem' substring
  
  if (fileName.find("shmem") == string::npos) {
    return -1;
  }

  // tokenize, breaking on '_'

  vector<string> toks;
  TaStr::tokenize(fileName, "_", toks);
  if (toks.size() < 1) {
    return -1;
  }

  // try to get keyval from last token

  int keyval;
  string lastTok = toks[toks.size()-1];
  if (sscanf(lastTok.c_str(), "%d", &keyval) == 1) {
    key = keyval;
    return 0;
  } else {
    return -1;
  }

}

bool Fmq::isShmemQueue(const string &fmqPath)

{
  key_t key;
  if (getShmemKey(fmqPath, key) == 0) {
    return true;
  } else {
    return false;
  }
}

////////////////////////////////////////////////////////////
// PRINTING
////////////////////////////////////////////////////////////

////////////////////////////////////////////////////////////
// Print out the status struct.

void Fmq::FmqPrintStat(FILE *out) const
  
{

  fprintf(out, "\n");
  fprintf(out, "FMQ STATUS - %s\n", _fmqPath.c_str());
  fprintf(out, "==========\n");
  fprintf(out, "\n");
  
  // _stat is held in the 64-bit form whatever the layout: print the
  // cookie stored on disk, and the layout

  fprintf(out, "  magic_cookie: %d (%s layout)\n",
          (_format == FmqFormat::V32) ? Q_MAGIC_STAT_32 : _stat.magic_cookie,
          (_format == FmqFormat::V32) ? "32-bit" :
          (_format == FmqFormat::V64) ? "64-bit" : "unknown");
  fprintf(out, "  youngest_id: %d\n", _stat.youngest_id);
  fprintf(out, "  youngest_slot: %d\n", _stat.youngest_slot);
  fprintf(out, "  oldest_slot: %d\n", _stat.oldest_slot);
  fprintf(out, "  nslots: %d\n", _stat.nslots);
  fprintf(out, "  buf_size: %" PRId64 "\n", _stat.buf_size);
  fprintf(out, "  begin_insert: %" PRId64 "\n", _stat.begin_insert);
  fprintf(out, "  end_insert: %" PRId64 "\n", _stat.end_insert);
  fprintf(out, "  begin_append: %" PRId64 "\n", _stat.begin_append);
  fprintf(out, "  append_mode: %s\n", BOOL_STR(_stat.append_mode));
  fprintf(out, "  time_written: %s\n", utimstr(_stat.time_written));
  fprintf(out, "  blocking_write: %d\n", _stat.blocking_write);
  fprintf(out, "  last_id_read: %d\n", _stat.last_id_read);
  fprintf(out, "  checksum: %d\n", _stat.checksum);

  fprintf(out, "\n");
  fprintf(out, "\n");

}

////////////////////////////////////////////////////////////
// Print out the latest slot read.

void Fmq::print_slot_read(FILE *out) const
     
{
  _print_slot(out, "LATEST SLOT READ", _lastSlotRead);
}

////////////////////////////////////////////////////////////
// Print out the latest slot written.

void Fmq::print_slot_written( FILE *out) const
     
{
  _print_slot(out, "LATEST SLOT WRITTEN", _stat.youngest_slot);
}

///////////////////////////////////////////////////////////
//  Debugging printout - will work for invalid
//  FMQ files.
//
//  Print out the status and slot structs.
//  Opens and closes the files.
//  Returns 0 on success, -1 on failure.


int Fmq::print_debug(const char *fmqPath,
		     const char *progName,
		     FILE *out)
     
{

  Fmq qq;
  if (qq.initReadOnly(fmqPath, progName)) {
    cerr << "ERROR - Fmq::print_debug" << endl;
    cerr << "  Cannot  initialize read-only" << endl;
    cerr << "  fmqPath: " << fmqPath << endl;
    cerr << "  app: " << progName << endl;
    return -1;
  }

  
  fprintf(out, "\n");
  fprintf(out, "FMQ STATUS\n");
  fprintf(out, "==========\n");
  fprintf(out, "\n");

  /*
   * check if valid
   */
  
  if (qq._check_buffer_sizes()) {
    fprintf(out, "FMQ %s is not valid\n", fmqPath);
    if (qq._open_device("r")) {
      qq._print_error("fmq_print_debug",
		      "Cannot open files\n");
      return -1;
    }
  } else {
    fprintf(out, "FMQ %s is valid\n\n", fmqPath);
  }
  
  /*
   * read in status struct
   */
  
  if (qq._read_stat()) {
    qq._print_error("fmq_print_debug",
		     "Cannot read in stat struct\n");
    return -1;
  }
  
  /*
   * read in slots
   */
  
  if (qq._alloc_slots(qq._stat.nslots)) {
    return -1;
  }

  if (qq._read_slots()) {
    qq._print_error("fmq_print_debug ",
		     "Cannot read in slot structs array\n");
    return -1;
  }
  
  /*
   * print status
   */

  qq.FmqPrintStat(out);

  /*
   * print slots
   */
  
  fprintf(out,
	  "*** slot_num, active, id, time, msg_len, "
	  "stored_len, offset, type, subtype ***\n");

  Fmq::q_slot_t *slot = qq._slots;
  for (int islot = 0; islot < qq._stat.nslots; islot++, slot++) {
    qq._basic_print_slot(islot, slot, out);
  }
  
  fprintf(out, "\n");
  fprintf(out, "\n");
  
  return 0;

}

////////////////////////////////////////////////////////////
// INITIALIZATION
////////////////////////////////////////////////////////////

////////////////////////////////////////////////////////////
// initialize status
//

void Fmq::_init_status(int32_t nslots, int64_t buf_size)

{
  
  MEM_zero(_stat);
  _stat.magic_cookie = Q_MAGIC_STAT;
  _stat.youngest_id = -1;
  _stat.youngest_slot = -1;
  _stat.oldest_slot = -1;
  _stat.nslots = nslots;
  _stat.buf_size = buf_size;
  _stat.begin_insert = 0;
  _stat.end_insert = 0;
  _stat.begin_append = 0;
  _stat.append_mode = 1;

}

////////////////////////////////////////////////////////////
// MEMORY MANAGEMENT
////////////////////////////////////////////////////////////

////////////////////////////////////////////////////////////
// Fmq::_alloc_slots()
//
// Memory alloc for slots.
//
///

int Fmq::_alloc_slots(int32_t nslots)
     
{

  if (_nslotsAlloc < nslots) {

    if (_slots != NULL) {
      delete[] _slots;
    }
    _slots = new q_slot_t[nslots];

    _nslotsAlloc = nslots;
    
  } // if (_nslotsAlloc < nslots)

  return 0;

}


////////////////////////////////////////////////////////////
// Fmq::_free_slots()
//
// Memory free for slots.
//
///

void Fmq::_free_slots()
     
{

  if (_slots != NULL) {

    delete[] _slots;
    _slots = NULL;
    _nslotsAlloc = 0;

  }

}

////////////////////////////////////////////////////////////
// free_oldest_slot()
//
// Free up the oldest slot, and increase the free space in
// the insert region.
///

int Fmq::_free_oldest_slot()
  
{

  int32_t oldest_slot = _stat.oldest_slot;
  q_slot_t *oldest_ptr = _slots + oldest_slot;

  // update oldest slot

  _read_slot(oldest_slot);

  // consistency check

  if (oldest_ptr->offset != _stat.end_insert) {

    fprintf(stderr, "===============================\n");
    fprintf(stderr,
	    "free_oldest_slot: "
	    "Offset mismatch: end_insert %" PRId64 ", "
	    "oldset_slot offset %" PRId64 "\n",
	    _stat.end_insert, oldest_ptr->offset);
    fprintf(stderr, "\n");
    FmqPrintStat(stderr);
    fprintf(stderr, "\n");
    _pretty_print_slot(oldest_slot, oldest_ptr, stderr);
    fprintf(stderr, "===============================\n");
    
    // re-initialize the queue
    _clear();
    return -1;

  }

  _stat.end_insert += oldest_ptr->stored_len;

  // Check whether the insert region has merged with the append
  // region. If so, merge both into the append region, and
  // set the insert region to length 0 at the start of the file.

  if (_stat.end_insert >= _stat.begin_append) {

    _stat.begin_append = _stat.begin_insert;
    _stat.begin_insert = 0;
    _stat.end_insert = 0;
    _stat.append_mode = 1;
    
  }

  _stat.oldest_slot =
    _next_slot(_stat.oldest_slot);

  // Zero out the slot and save it to file.
  
  MEM_zero(*oldest_ptr);
  if (_write_slot(oldest_slot)) {
    _print_error("free_oldest_slot",
		 "Cannot write slot %d\n", oldest_slot);
    return -1;
  }

  return 0;

}

////////////////////////////////////////////////////////////
// Fmq::_alloc_entry
//
// Memory alloc for msg entry
//
///

void Fmq::_alloc_entry(int64_t msg_len)
     
{

  int64_t nbytes_padded;
  int64_t nbytes_needed;

  // compute padded length, to keep the total length aligned to
  // 32-bit words
  
  nbytes_padded = (((msg_len - 1) / sizeof(si32)) + 1) * sizeof(si32);
  nbytes_needed = nbytes_padded + Q_NBYTES_EXTRA;
  
  if (_nEntryAlloc == 0) {
    _entry = new ui08[nbytes_needed];
    _nEntryAlloc = nbytes_needed;
  } else if (nbytes_needed > _nEntryAlloc) {
    delete[] _entry;
    _entry = new ui08[nbytes_needed];
    _nEntryAlloc = nbytes_needed;
  }
  memset(_entry, 0, nbytes_needed);
  
}

////////////////////
// Fmq::_free_entry
//
// Memory free for msg entry.
//
///

void Fmq::_free_entry()
     
{

  if (_entry != NULL) {
    delete[] _entry;
    _entry = NULL;
    _nEntryAlloc = 0;
  }
  
}

////////////////////////////////////////////////////////////
// OPEN
////////////////////////////////////////////////////////////

//////////////////////////////////////////////////////////////////
// open()
//
// This is the open method used when the call is truly local - i.e.
// called directly by the application itself. The blocking opens
// called here will register with procmap.

int
  Fmq::_open(Fmq::openMode mode, int32_t numSlots, int64_t bufSize)
{
  
  int status = 0;

  switch(mode) {
    case Fmq::CREATE:
      status = _open_create(numSlots, bufSize);
      break;
    case Fmq::READ_WRITE:
      status = _open_rdwr(numSlots, bufSize);
      break;
    case Fmq::READ_ONLY:
      status = _open_rdonly();
      break;
    case Fmq::BLOCKING_READ_ONLY: 
      status = _open_blocking(-1);
      break;
    case Fmq::BLOCKING_READ_WRITE: 
      status = _open_blocking_rdwr(-1);
      break;
  }

  if (status) {
    return -1;
  }
  
  return 0;

}

////////////////////////////////////////////////////////////
//  _open_create()
//
//  Creates the FMQ by opening in mode "w+".
//
//  Return value:
//    0 on success, -1 on failure
///

int Fmq::_open_create(int32_t nslots, int64_t buf_size)
     
{

  // open, creating the files write/read
    
  if (_open_device("w+")) {
    return -1;
  }

  // initialize files
  
  _lock_device();
  int iret = _prepare_for_writing(nslots, buf_size);
  _unlock_device();
  if (iret) {
    _print_error("_open_create", "Cannot initialize the queue: %s",
                 _fmqPath.c_str());
    return -1;
  }

  _createdOnOpen = true;

  return 0;

}

////////////////////////////////////////////////////////////
//  Fmq::_open_rdwr()
//
//  If FMQ exists and is valid, opens in mode "r+".
//  If FMQ does not exist, creates it by opening in mode "w+"
//  Otherwise, returns error.
//
//  Return value:
//    0 on success, -1 on failure
///

int Fmq::_open_rdwr(int32_t nslots, int64_t buf_size)
     
{

  // if files do not exist, do create instead

  if (_check_device_exists()) {
    return (_open_create(nslots, buf_size));
  }

  // open the files

  if (_open_device("r+")) {
    return -1;
  }

  // If the stat file is not a queue of either layout - an unknown
  // magic cookie (e.g. zeroed or overwritten), or too short to hold
  // one (e.g. truncated when a disk filled) - re-create the queue
  // with the requested sizes. Builds before the 64-bit update did
  // not check the cookie and re-initialized such a queue in
  // _check_and_clear(); without this a writer would fail until the
  // files were removed by hand. Needs the sizes to create with.

  if (_format == FmqFormat::UNKNOWN && _detect_format()) {
    if (nslots <= 0 || buf_size <= 0) {
      return -1;
    }
    fprintf(stderr, "WARNING  %s:Fmq::_open_rdwr\n", _progName.c_str());
    fprintf(stderr, "  FMQ path '%s'\n", _fmqPath.c_str());
    fprintf(stderr, "  Stat file is not a valid FMQ, re-creating the queue\n");
    _close_device();
    return _open_create(nslots, buf_size);
  }

  // read in status and slots

  if (_read_stat()) {
    return -1;
  }

  if (_read_slots()) {
    return -1;
  }

  // check the fmq files, and clear as required
  
  if (_check_and_clear()) {
    return -1;
  }

  return 0;

}

////////////////////////////////////////////////////////////
//  Fmq::_open_rdonly()
//
//  If FMQ exists and is valid, opens the files mode "r".
//  Otherwise, returns error.
//
//  Return value:
//    0 on success, -1 on failure
///

int Fmq::_open_rdonly ()

{

  if (_check_device_exists()) {
    _print_error("_open_rdonly",
		 "FMQ does not yet exist: %s\n", _fmqPath.c_str());
    if (_msecSleep <= 1000) {
      umsleep(1000);
    } else {
      umsleep(_msecSleep);
    }
    return -1;
  }

  // open the files

  if (_open_device("r")) {
    return -1;
  }

  // read in status and slots

  if (_read_stat()) {
    return -1;
  }

  if (_read_slots()) {
    return -1;
  }

  // set last_slot_read to 1 less than oldest_slot

  _lastSlotRead = _prev_slot(_stat.oldest_slot);
  
  return 0;

}

////////////////////////////////////////////////////////////
//  Fmq::_open_rdwr_nocreate()
//
//  If FMQ exists and is valid, opens the files mode "r+".
//  Otherwise, returns error.
//
//  Used for reading in blocking operations.
//
//  Return value:
//    0 on success, -1 on failure
///

int Fmq::_open_rdwr_nocreate()

{

  if (_check_device_exists()) {
    return -1;
  }

  // open the files

  if (_open_device("r+")) {
    return -1;
  }

  // read in status and slots

  if (_read_stat()) {
    return -1;
  }

  if (_read_slots()) {
    return -1;
  }

  // set last_slot_read to 1 less than oldest_slot

  _lastSlotRead = _prev_slot(_stat.oldest_slot);
  
  return 0;

}

////////////////////////////////////////////////////////////
//  Fmq::_open_blocking()
//
//  If valid FMQ does not exist, waits until it does,
//  and then opens opens the files mode "r", i.e. rdonly.
//
//  While waiting, calls heartbeat function if required.
//
//  Return value:
//    0 on success, -1 on failure
///

int Fmq::_open_blocking(int msecs_sleep)

{
  
  while (true) {
    
    if (_open_rdonly ()) {

      if (_heartbeatFunc != NULL) {
	_heartbeatFunc("In FMQ::_open_blocking()");
      }

      // no FMQ yet - sleep as requested
      
      if (msecs_sleep < 0) {
	umsleep(1000);
      } else if (msecs_sleep > 0) {
	umsleep(msecs_sleep);
      }

    } else {

      return 0;

    }

  } // while (forever)
  
  // never reach this return - only for compiler warnings
  
  return -1;

}

////////////////////////////////////////////////////////////
/////////////////////////////
//  Fmq::_open_blocking_rdwr()
//
//  If valid FMQ does not exist, waits until it does,
//  and then opens opens the files mode "r+", i.e. read-write.
//
//  While waiting, calls heartbeat function if required.
//
//  Return value:
//    0 on success, -1 on failure
///

int Fmq::_open_blocking_rdwr(int msecs_sleep)

{
  
  while (true) {
    
    if (_open_rdwr_nocreate()) {
      
      if (_heartbeatFunc != NULL) {
	_heartbeatFunc("In FMQ::_open_blocking()");
      }

      // no FMQ yet - sleep 1 sec

      if (msecs_sleep < 0) {
	umsleep(1000);
      } else if (msecs_sleep > 0) {
	umsleep(msecs_sleep);
      }

    } else {

      return 0;

    }

  } // while (forever)
  
  // never reach this return - only for compiler warnings
  
  return -1;

}

/////////////////////////////////////////////////////////////////
// FILE CLOSE
/////////////////////////////////////////////////////////////////     

////////////////////////////////////////////////////////////
//  Fmq::_close()
//
//  Close the FMQ status and buffer files.
//  Free up memory associated with the files.
//
//  Return value:
//    0 on success, -1 on failure
///

void Fmq::_close()

{

  _free_slots();
  _free_entry();
  _close_device();

}

////////////////////////////////////////////////////////////
//  Fmq::_clear()
//
//  Clear the the FMQ status and buffer files.
//  Free up memory associated with the files.
//
//  Return value:
//    0 on success, -1 on failure
///

int Fmq::_clear()

{

  _free_slots();
  _free_entry();
  
  _lock_device();
  if (_prepare_for_writing(_stat.nslots, _stat.buf_size)) {
    _unlock_device();
    return -1;
  }
  _unlock_device();

  return 0;

}

/////////////////////////////////////////////////////////////////
// SEEK
/////////////////////////////////////////////////////////////////     

////////////////////////////////////////////////////////////
//  Fmq::_seek_end()
//
//  Seek to the end of the FMQ.
//
//  Sets read pointers only - no affect on writes.
//
//  Only messages written after this call
//  will be available for read.
//
//  Return value:
//    0 on success, -1 on error.
///

int Fmq::_seek_end ()

{

  int32_t last_slot_read;

  if (_find_slot_for_id(_stat.youngest_id,
			&last_slot_read)) {
    _print_error("_seek_end",
		 "Cannot find slot for id: %d", _stat.youngest_id);
    return -1;
  }

  _lastIdRead = _stat.youngest_id;
  _lastSlotRead = last_slot_read;

  // in the case of blocking writes, update the last_id_read
  // in the file status block

  if (_stat.blocking_write) {
    if (_update_last_id_read()) {
      return -1;
    }
  }

  return 0;

}

////////////////////////////////////////////////////////////
//  Fmq::_seek_last()
//
//  This positions for reading the last entry.
//  Seek to the end of the FMQ, minus 1 slot.
//
//  Sets read pointers only - no affect on writes.
//
//  Return value:
//    0 on success, -1 on error.
///

int Fmq::_seek_last ()

{
  
  int32_t last_slot_read;

  if (_find_slot_for_id (_stat.youngest_id,
			 &last_slot_read)) {
    _print_error("_seek_last",
		 "Cannot find slot for id: %d", _stat.youngest_id);
    return -1;
  }

  _lastIdRead = _prev_id(_stat.youngest_id);
  _lastSlotRead = _prev_slot(last_slot_read);

  return 0;

}

////////////////////////////////////////////////////////////
//  Fmq::_seek_start()
//
//  Seek to the start of the FMQ.
//
//  Sets read pointers only - no affect on writes.
//
//  Set the read pointer to just before the oldest
//  record, so that the entire buffer will be
//  available for reads.
//
//  Return value:
//    0 on success, -1 on error.
///

int Fmq::_seek_start ()

{

  _lastSlotRead = _prev_slot(_stat.oldest_slot);
  _lastIdRead = -1;

  return 0;

}

////////////////////////////////////////////////////////////
//  Fmq::_seek_back()
//
//  Seek back by 1 entry.
//
//  Sets read pointers only - no affect on writes.
//
//  Return value:
//    0 on success, -1 on error.
///

int Fmq::_seek_back ()

{

  if (_lastIdRead == -1) {
    return 0;
  }

  if (_lastIdRead == 0) {
    _lastIdRead = -1;
    _lastSlotRead = -1;
    return 0;
  }
    
  _lastIdRead = _prev_id(_lastIdRead);
  _lastSlotRead = _prev_slot(_lastSlotRead);

  return 0;

}

/////////////////////////////////////////////////////////////////
// READ
/////////////////////////////////////////////////////////////////     

////////////////////////////////////////////////////////////
// Fmq::_read()
//
// Reads the next message from FMQ.
//
// If type is non-negative, read until the correct message type
// is found. A type of -1 indicates all types are accepted.
//
// Sets msg_read true if msg read, false if not.
//
// Returns 0 on success, -1 on failure.
///

int Fmq::_read(int32_t*msg_read, int32_t type)
     
{

  if (type < 0) {

    return (_read_next(msg_read));

  } else {

    while (_read_next(msg_read) == 0) {
      if (*msg_read == false) {
	return 0;
      } else if (type == _slot.type) {
	return 0;
      }
    }

  }

  return -1;

}

////////////////////////////////////////////////////////////
//  Fmq::_read_blocking()
//
//  This function reads a message from an FMQ - it blocks until
//  a message is received. Registers with procmap while
//  waiting.
//
//   Parameters:
//
//    msecs_sleep - number of millisecs to sleep between reads
//                  while waiting for a message to arrive.
//    If set to -1, default of 10 msecs will be used.
//
//    type - if type is non-negative, read until the correct message
//           type is found.
//           A type of -1 indicates all types are accepted.
//
//  Return value:
//    0 on success, -1 on failure.
///

int Fmq::_read_blocking (int msecs_sleep, int32_t type)
     
{

  int msg_read;
  int sleepTotalMsecs = 0;
  if (msecs_sleep < 0) {
    msecs_sleep = 10;
  }

  while (true) {

    if(_read_next(&msg_read)) {
      return -1; // error
    }
    
    if (msg_read) {

      // message read
      if (type < 0) {
	// accept all types
	return 0;
      } else if (type == _slot.type) {
	// type is as requested
	return 0;
      }

      sleepTotalMsecs = 0;

    } else {

      umsleep(msecs_sleep);
      sleepTotalMsecs += msecs_sleep;

      if (_msecBlockingReadTimeout > 0 && 
          sleepTotalMsecs > _msecBlockingReadTimeout) {
        _errStr += "Fmq _read_blocking timed out\n";
        return -1;
      }
    
    } // if (msg_read)
      
    // no message of correct type - send heartbeat
    
    if (_heartbeatFunc != NULL) {
      _heartbeatFunc("In FMQ::_read_blocking()");
    }
    
  } // while (forever)

  return -1; // to satisfy compiler

}


////////////////////////////////////////////////////////////
//  Fmq::_read_non_blocking()
//
//  This function reads a message from an FMQ - waiting 
//  msecs_sleep until a message arrives.
//
//   Parameters:
//
//    msecs_sleep - number of millisecs to sleep between reads
//                  while waiting for a message to arrive.
//    If set to -1, default of 10 msecs will be used.
//
//    type - if type is non-negative, read until the correct message
//           type is found.
//           A type of -1 indicates all types are accepted.
//
//  Return value:
//    0 on success, -1 on failure.
///

int Fmq::_read_non_blocking (int32_t*msg_read, int32_t type, int msecs_sleep)
     
{

  assert(msg_read);
  *msg_read = 0;
  struct timeval tv;
  gettimeofday(&tv, NULL);
  double startTime = tv.tv_sec + (double) tv.tv_usec / 1.0e6;
  double endTime = startTime + msecs_sleep / 1.0e3;
  int32_t count = 0;
  
  while (true) {
    
    if (count > 0) {
      gettimeofday(&tv, NULL);
      double now = tv.tv_sec + (double) tv.tv_usec / 1.0e6;
      if (now > endTime) {
        return 0;
      }
    }
    count++;

    *msg_read = 0;
    if(_read_next(msg_read)) {
      return -1; // error
    }
    
    if (*msg_read) {
      
      // message read
      
      if (type < 0) {

	// accept all types
        
	return 0;
        
      } else if (type == _slot.type) {
        
	// type is as requested
	
	return 0;
	
      }

    } else {
      
      umsleep(10);
      
      if (_heartbeatFunc != NULL) {
        _heartbeatFunc("In FMQ::_read_blocking()");
      }
      
    } // if (msg_read)
    
  } // while (forever)

  return -1; // to satisfy compiler

}


////////////////////////////////////////////////////////////
//  Fmq::_read_stat()
//
//  Reads in stat struct, store in handle.
//
//  Return value:
//    0 on success, -1 on failure.
///

int Fmq::_read_stat ()

{

  if (_format == FmqFormat::UNKNOWN && _detect_format()) {
    return -1;
  }

  // try 5 times to read the status struct, using the checksum to
  // ensure it is correctly read

  q_stat_t status;
  MEM_zero(status);
  int32_t storedChecksum = 0;
  int32_t expectedChecksum = 0;
  int32_t storedCookie = 0;

  for (int ii = 0; ii < 5; ii++) {

    // seek to start of status file

    if (_seek_device(FmqDevice::STAT_IDENT, 0)) {
      _print_error("_read_stat",
                   "Cannot seek to start of status buffer");
      return -1;
    }

    if (_format == FmqFormat::V32) {

      // read the 32-bit struct, check it as stored, convert

      q_stat_32_t status_32;
      if (_read_device(FmqDevice::STAT_IDENT, &status_32, sizeof(status_32))) {
        _print_error("_read_stat",
                     "Cannot read 32-bit status struct");
        return -1;
      }
      be_to_stat_32(&status_32);
      storedCookie = status_32.magic_cookie;
      storedChecksum = status_32.checksum;
      expectedChecksum = _compute_stat_checksum(&status_32);
      stat_32_to_64(&status_32, &status);
      _add_stat_checksum(&status);

    } else {

      if (_read_device(FmqDevice::STAT_IDENT, &status, sizeof(status))) {
        _print_error("_read_stat",
                     "Cannot read status struct");
        return -1;
      }
      be_to_stat_64(&status);
      storedCookie = status.magic_cookie;
      storedChecksum = status.checksum;
      expectedChecksum = _compute_stat_checksum(&status);

    }

    // The layout is detected once per open, but a writer may
    // re-create the queue in the other layout while we hold it open,
    // e.g. a rebuilt writer replacing a legacy 32-bit queue. The
    // struct would then be decoded with the wrong layout, giving
    // garbage sizes and offsets. Fail instead, so that the caller
    // re-opens the queue and the layout is detected again - the same
    // policy as for a queue re-created with a different size.

    int32_t expectedCookie =
      (_format == FmqFormat::V32) ? Q_MAGIC_STAT_32 : Q_MAGIC_STAT_64;
    if (storedCookie != expectedCookie) {
      _print_error("_read_stat",
                   "Stat magic cookie %d does not match the %s layout "
                   "the queue was opened with (cookie %d)\n"
                   "The queue has probably been re-created - re-open it",
                   storedCookie,
                   (_format == FmqFormat::V32) ? "32-bit" : "64-bit",
                   expectedCookie);
      return -1;
    }

    // copy to handle

    _stat = status;

    // checksum check - a stored 0 means the writer did not set one

    if (storedChecksum == 0 || storedChecksum == expectedChecksum) {
      return 0;
    }

  } // ii

  // checksum error

  fprintf(stderr,
	  "WARNING - _read_stat, stat checksum error\n"
	  "checksum is %d, should be %d\n",
	  storedChecksum, expectedChecksum);
  fprintf(stderr, "  Could not resolve bad checksum, continuing anyway ...\n");
  FmqPrintStat(stderr);

  return 0;

}

////////////////////////////////////////////////////////////
//  Fmq::_read_slots()
//
//  Reads in slot structs array
//
//  Return value:
//    0 on success, -1 on failure.
///

int Fmq::_read_slots ()
{

  if (_format == FmqFormat::UNKNOWN) {
    _print_error("_read_slots", "Queue format not yet detected");
    return -1;
  }

  // make sure there are enough slots allocated

  _alloc_slots(_stat.nslots);

  if (_format == FmqFormat::V32) {

    // seek to start of slots in status file

    if (_seek_device(FmqDevice::STAT_IDENT, sizeof(q_stat_32_t))) {
      _print_error("_read_slots",
		   "Cannot seek to start of slots in status buffer");
      return -1;
    }

    // read the 32-bit slots, convert into the 64-bit array

    std::vector<q_slot_32_t> slots_32(_stat.nslots);
    int64_t nbytes = (int64_t) sizeof(q_slot_32_t) * _stat.nslots;
    if (_read_device(FmqDevice::STAT_IDENT, slots_32.data(), nbytes)) {
      _print_error("_read_slots", "Cannot read slots");
      return -1;
    }

    for (int32_t ii = 0; ii < _stat.nslots; ii++) {
      be_to_slot_32(&slots_32[ii]);
      slot_32_to_64(&slots_32[ii], &_slots[ii]);
      _add_slot_checksum(&_slots[ii]);
    }

  } else {

    // seek to start of slots in status file

    if (_seek_device(FmqDevice::STAT_IDENT, sizeof(q_stat_64_t))) {
      _print_error("_read_slots",
		   "Cannot seek to start of slots in status buffer");
      return -1;
    }

    int64_t nbytes = (int64_t) sizeof(q_slot_64_t) * _stat.nslots;
    if (_read_device(FmqDevice::STAT_IDENT, _slots, nbytes)) {
      _print_error("_read_slots", "Cannot read slots");
      return -1;
    }

    // swap slot byte order

    for (int32_t ii = 0; ii < _stat.nslots; ii++) {
      be_to_slot_64(&_slots[ii]);
    }

  }

  return 0;

}

////////////////////////////////////////////////////////////
//  Fmq::_read_slot()
//
//  Reads in slot struct.
//
//  Return value:
//    0 on success, -1 on failure.
///

int Fmq::_read_slot ( int32_t slot_num)

{

  if (_format == FmqFormat::UNKNOWN) {
    _print_error("_read_slot", "Queue format not yet detected");
    return -1;
  }

  // Make sure we have a valid slot number

  if (slot_num < 0 || slot_num >= _stat.nslots) {
    _print_error("_read_slot",
		 "Invalid slot number %d, nslots = %d\n"
		 "Make sure writer is not re-creating FMQ repeatedly",
		 slot_num, _stat.nslots);
    FmqPrintStat(stderr);
    return -1;
  }
  
  _alloc_slots(_stat.nslots);
  q_slot_t *slot = _slots + slot_num;

  // try 5 times to read the slot struct, using the checksum to
  // ensure it is correctly read

  int32_t storedChecksum = 0;
  int32_t expectedChecksum = 0;

  for (int ii = 0; ii < 5; ii++) {

    if (_format == FmqFormat::V32) {

      // seek to given slot

      int64_t offset = sizeof(q_stat_32_t) + (int64_t) slot_num * sizeof(q_slot_32_t);
      if (_seek_device(FmqDevice::STAT_IDENT, offset)) {
        _print_error("_read_slot",
                     "Cannot seek to slot %d in status file",
                     slot_num);
        return -1;
      }

      // read the 32-bit slot, check it as stored, convert

      q_slot_32_t slot_32;
      if (_read_device(FmqDevice::STAT_IDENT, &slot_32, sizeof(slot_32))) {
        _print_error("_read_slot",
                     "Cannot read slot %d in status file",
                     slot_num);
        return -1;
      }
      be_to_slot_32(&slot_32);
      storedChecksum = slot_32.checksum;
      expectedChecksum = _compute_slot_checksum(&slot_32);
      slot_32_to_64(&slot_32, slot);
      _add_slot_checksum(slot);

    } else {

      // seek to given slot

      int64_t offset = sizeof(q_stat_64_t) + (int64_t) slot_num * sizeof(q_slot_64_t);
      if (_seek_device(FmqDevice::STAT_IDENT, offset)) {
        _print_error("_read_slot",
                     "Cannot seek to slot %d in status file",
                     slot_num);
        return -1;
      }

      // read in slot

      if (_read_device(FmqDevice::STAT_IDENT, slot, sizeof(q_slot_64_t))) {
        _print_error("_read_slot",
                     "Cannot read slot %d in status file",
                     slot_num);
        return -1;
      }
      be_to_slot_64(slot);
      storedChecksum = slot->checksum;
      expectedChecksum = _compute_slot_checksum(slot);

    }

    // a stored 0 means the slot is being written - retry

    if (storedChecksum == 0) {
      continue;
    }

    // checksum check

    if (storedChecksum == expectedChecksum) {
      return 0;
    }

  } // ii

  // checksum error

  fprintf(stderr,
	  "WARNING - _read_slot - slot checksum error\n"
	  "checksum is %d, should be %d\n",
	  storedChecksum, expectedChecksum);
  fprintf(stderr, "  Could not resolve bad checksum, continuing anyway ...\n");
  _basic_print_slot(slot_num, slot, stderr);

  return 0;

}

////////////////////////////////////////////////////////////
//  read_next()
//
//  Reads next message, if available
//
//  Sets msg_read true if msg read, false if not.
//
//  Returns 0 on success, -1 on failure.
///

int Fmq::_read_next(int32_t *msg_read)
     
{
  int32_t next_slot, slot_read;

  *msg_read = false;

  if (_read_stat()) {
    return -1;
  }

  // special case - no messages written yet
  
  if (_stat.youngest_id == -1) {
    _lastIdRead = -1;
    _lastSlotRead = -1;
    return 0;
  }

  // check if a new message has been written since the
  // last read

  if (_lastIdRead == _stat.youngest_id) {
    return 0;
  }
  
  // get msg for next logical slot

  next_slot = _next_slot(_lastSlotRead);

  if (_read_msg_for_slot(next_slot)) {

    // no valid message for the next logical slot, so the buffer has
    // probably overflowed. The best option is to move ahead to
    // the youngest slot and start reading from there

    if (_read_msg_for_slot(_stat.youngest_slot)) {
      return -1;
    }

    slot_read = _stat.youngest_slot;

  } else {

    slot_read = next_slot;
    
  }

  // In blocked mode, if we have skipped data tell the user about it.
  // Not on the first read from a queue that was empty when opened
  // (_lastIdRead -1): nothing has been read, so nothing was skipped.

  if (_stat.blocking_write && _slot.id >= 0 && _lastIdRead >= 0) {
    int32_t prev_id = _prev_id(_slot.id);
    if (prev_id != _lastIdRead) {
      fprintf(stderr, "!!!!!!!!!!!!!!!!!!!! WARNING !!!!!!!!!!!!!!!!!!!!!!!\n"
	      "Data was skipped even though the fmq is in blocking mode.\n"
	      "You should decrease the number of slots, possibly to be as low as 10.\n"
	      "Only increase buffer size if problems persist after minimizing the number of slots.\n"
	      "You must ensure that the slots wrap BEFORE the\n"
	      "buffer wraps. Almost always the number of slots needs to\n"
	      "be decreased to achieve this, rather than increasing the buffer size.\n");
      fprintf(stderr, "read_next - Fmq: %s\n", _fmqPath.c_str());
      FmqPrintStat(stderr);
      fprintf(stderr, "!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!\n");
    }
  }
  
  _lastSlotRead = slot_read;
  _lastIdRead = _slot.id;
  *msg_read = true;

  // in the case of blocking writes, update the last_id_read
  // in the file status block

  if (_stat.blocking_write) {
    if (_update_last_id_read()) {
      return -1;
    }
  }

  return 0;

}

////////////////////////////////////////////////////////////
// Fmq::_read_msg_for_slot()
//
// Reads the message for the given slot.
//
// Returns 0 on success, -1 on failure.
//
///

int Fmq::_read_msg_for_slot( int32_t slot_num)

{

  int32_t prev_id;
  q_slot_t *slot;

  if (_read_slot(slot_num)) {
    return -1;
  }

  slot = _slots + slot_num;
  prev_id = _prev_id(slot->id);

  if (slot->active &&
      (_lastIdRead == -1 || prev_id == _lastIdRead)) {

    // read in message
    
    if (_read_msg(slot_num)) {
      // failed
      _lastSlotRead = slot_num;
      _lastIdRead = slot->id;
      return -1;
    }

  } else {

    _lastSlotRead = slot_num;
    _lastIdRead = -1;
    return -1;

  }

  return 0;

}

////////////////////////////////////////////////////////////
//  read_msg()
//
//  Reads in msg for a given slot.
//
//  Return value:
//    0 on success, -1 on failure.
///

int Fmq::_read_msg (int32_t slot_num)

{

  // Make sure we have a valid slot number.

  if (slot_num >= _stat.nslots) {
    _print_error("read_msg",
		 "Invalid slot number %d, nslots = %d\n"
		 "Make sure writer is not re-creating FMQ repeatedly",
		 slot_num, _stat.nslots);
    return -1;
  }
  
  q_slot_t *slot = _slots + slot_num;

  // seek to start of message

  if (_seek_device(FmqDevice::BUF_IDENT, slot->offset)) {
    _print_error("_read_msg",
		 "Cannot seek to msg in buf file.");
    return -1;
  }

  // alloc space for entry

  _alloc_entry(slot->stored_len);
     
  // read in message

  if (_read_device(FmqDevice::BUF_IDENT, _entry, slot->stored_len)) {
    _print_error("read_msg",
		 "Cannot read message from buf file, "
		 "slot, len, offset: %d, %" PRId64 ", %" PRId64,
		 slot_num, slot->stored_len, slot->offset);
    return -1;
  }
  
  // check the magic cookie and slot number fields.
  //
  // Entry is comprised of following:
  //      si32         si32                             si32
  // --------------------------------------------------------
  // | magic cookie |  slot_num  | -- message -- | pad |  id  |
  // --------------------------------------------------------
  //
  // Pad is for si32 alignment.

  // check magic cookie
  
  si32 *iptr = (si32 *) _entry;

  si32 magic_cookie = BE_to_si32(iptr[0]);

  if (magic_cookie != Q_MAGIC_BUF) {
    _print_error("_read_msg",
		 "Magic cookie not correct in message area, "
		 "slot_num, len, offset, magic_cookie, desired magic_cookie: "
		 "%d, %" PRId64 ", %" PRId64 ", %d, %d",
		 slot_num, slot->stored_len, slot->offset,
		 magic_cookie, Q_MAGIC_BUF);
    return -1;
  }

  // check slot_num

  si32 slot_num_check = BE_to_si32(iptr[1]);

  if (slot_num_check != slot_num) {
    _print_error("_read_msg",
		 "Start check slot_num not correct in message area, "
		 "len, offset: %" PRId64 ", %" PRId64 ", "
		 "expected slot_num %d, "
		 "slot_num in file %d",
		 slot->stored_len, slot->offset,
		 slot_num, slot_num_check);
    // COMMENTING OUT ERROR RETURN - CHECK ON THIS - MIKE
    // return -1;
  }

  // check id

  int64_t id_posn = (slot->stored_len / sizeof(si32)) - 1;
  si32 id_check = BE_to_si32(iptr[id_posn]);
  
  if (id_check != slot->id) {
    _print_error("_read_msg",
		 "End check id not correct in message area, "
		 "len, offset: %" PRId64 ", %" PRId64 ", "
		 "expected id %d, "
		 "id in file %d",
		 slot->stored_len, slot->offset,
		 slot->id, id_check);
    return -1;
  }

  // set msg pointer, uncompressing as necessary
  // If this is a server, decompression is not done becuse this is
  // done at the client end.

  if (slot->compress) {
    if (_server) {
      // leave data compressed for server to pass on
      _msgBuf.free();
      int64_t msg_len = slot->stored_len - 2 * sizeof(si32);
      if (_add_read_msg(iptr + 2, msg_len, true)) {
        cerr << "ERROR - _read_msg" << endl;
        return -1;
      }
    } else {
      // uncompress the data
      _msgBuf.free();
      void *compressed_msg = (void *) (iptr + 2);
      ui64 nfull;
      void *umsg = ta_decompress(compressed_msg, &nfull);
      if (umsg == NULL || static_cast<int64_t>(nfull) != slot->msg_len) {
        _print_error("read_msg",
		     "Error on decompression, expected %" PRId64 " bytes, "
		     "got %" PRIu64 " bytes",
		     slot->msg_len, nfull);
	if (umsg != NULL) {
	  ta_compress_free(umsg);
	}
	return -1;
      }
      // the length was checked against the slot above; the
      // uncompressed message may be larger than the buffer
      int64_t msg_len = slot->msg_len;
      int iret = _add_read_msg(umsg, msg_len, false);
      ta_compress_free(umsg);
      if (iret) {
        cerr << "ERROR - _read_msg" << endl;
        return -1;
      }
    }
  } else {
    // data not compressed
    _msgBuf.free();
    int64_t msg_len = slot->msg_len;
    if (_add_read_msg(iptr + 2, msg_len, true)) {
      cerr << "ERROR - _read_msg" << endl;
      return -1;
    }
  }

  // set len and latest slot read.

  _slot = _slots[slot_num];

  return 0;

}

////////////////////////////////////////////////////////////
//  load_read_msg
//
//  Given a read message, load up the object
//  This is used by the FmqMgrClient class, which
//  reads from a socket and then loads up the handle.
//

int Fmq::_load_read_msg(int32_t msg_type,
			int32_t msg_subtype,
			int32_t msg_id,
			int64_t msg_time,
			void *msg,
			int64_t stored_len,
			int32_t compressed,
			int64_t uncompressed_len)
     
{

  uint64_t nfull;

  _slot.type    = msg_type;
  _slot.subtype = msg_subtype;
  _slot.id      = msg_id;
  _slot.time    = msg_time;

  if (compressed) {

    void *dmsg = ta_decompress(msg, &nfull);
    
    if (dmsg == NULL || (int64_t) nfull != uncompressed_len) {
      _print_error("load_read_msg",
		   "Error on decompression, expected %" PRId64 " bytes, "
		   "got %" PRIu64 " bytes",
		   uncompressed_len, nfull);
      if (dmsg != NULL) {
        ta_compress_free(dmsg);
      }
      return -1;
    }

    _slot.msg_len = uncompressed_len;
    _slot.stored_len = stored_len;
    _msgBuf.free();
    _msgBuf.add(dmsg, uncompressed_len);
    ta_compress_free(dmsg);
    
  } else {

    _slot.msg_len = stored_len;
    _slot.stored_len = stored_len;
    _msgBuf.free();
    _msgBuf.add(msg, stored_len);

  }
  
  return 0;

}

////////////////////////////////////////////////////////////
//  Add a message to the msg buffer on read
//  Checks for valid length: not negative, and, for a message as
//  stored (limitToBuf), not larger than the buffer.
//  The limit is the buffer size in the status struct: _bufSize is
//  the buf file size when the queue was opened, 0 for a queue
//  created by this object.
//  Return value:
//    0 on success, -1 on failure

int Fmq::_add_read_msg(void *msg, int64_t msg_size, bool limitToBuf)
{
  if (msg_size < 0 || (limitToBuf && msg_size > _stat.buf_size)) {
    cerr << "ERROR - Fmq::_add_read_msg" << endl;
    cerr << "  fmq path: " << _fmqPath << endl;
    cerr << "  bad message size on read: " << msg_size << endl;
    cerr << "  max message size: " << _stat.buf_size << endl;
    return -1;
  }
  _msgBuf.add(msg, msg_size);
  return 0;
}

////////////////////////////////////////////////////////////
// WRITE
////////////////////////////////////////////////////////////

////////////////////////////////////////////////////////////
//  prepare for writing
//
//  Return value:
//    0 on success, -1 on failure
///

int Fmq::_prepare_for_writing(int32_t nslots, int64_t buf_size)
     

{

  si08 last_byte;

  // a new queue is written in the layout set by setCreateFormat(),
  // 64-bit by default; a queue being re-initialised keeps the layout
  // it was opened in

  if (_format == FmqFormat::UNKNOWN) {
    _format = (_createFormat == FmqFormat::V32) ?
      FmqFormat::V32 : FmqFormat::V64;
  }

  // allocate status and slots memory

  if (_alloc_slots(nslots)) {
    return -1;
  }

  _init_status(nslots, buf_size);

  _lastIdRead = -1;
  _lastSlotRead = -1;
  _lastSlotWritten = -1;

  // initialize slots
  
  memset(_slots, 0, nslots * sizeof(q_slot_t));

  // seek to start of buf file

  if (_seek_device(FmqDevice::BUF_IDENT, 0)) {
    _print_error("init_files",
		 "Cannot seek to start of buf file");
    return -1;
  }

  // write magic cookie

  int32_t magic_cookie = BE_from_si32(Q_MAGIC_BUF);
  if (_write_device(FmqDevice::BUF_IDENT, &magic_cookie, sizeof(si32))) {
    _print_error("init_files",
		 "Cannot write magic cookie at start of buf file");
    return -1;
  }
  
  // seek to 1 byte from end of file
  
  if (_seek_device(FmqDevice::BUF_IDENT, buf_size - 1)) {
    _print_error("init_files",
		 "Cannot seek to end of buf file");
    return -1;
  }

  // write byte at end of file to set file size

  last_byte = -1;
  if (_write_device(FmqDevice::BUF_IDENT, &last_byte, sizeof(si08))) {
    _print_error("init_files",
		 "Cannot write byte at end of buf file");
    return -1;
  }

  // write out slots and status

  for (int32_t islot = 0; islot < nslots; islot++) {
    if (_write_slot(islot)) {
      _print_error("init_files",
		   "Cannot write slot struct %d", islot);
      return -1;
    }
  } // islot

  if (_write_stat()) {
    _print_error("init_files",
		 "Cannot write stat struct");
    return -1;
  }
  
  return 0;

}

////////////////////////////////////////////////////////////
//  Fmq::_write()
//
//  This function writes a message to an FMQ.
//
//  Provides file locking layer
//
//  Return value:
//    0 on success, -1 on error.
//

int Fmq::_write(void *msg, int64_t msg_len,
		int32_t msg_type, int32_t msg_subtype)
  
{


  if (_lock_device() != 0) {
    _print_error("_write", "Error locking for read/write");
    return -1;
  }
  
  int iret = _write_msg(msg, msg_len, msg_type, msg_subtype, false, msg_len);
  _unlock_device();
  
  return (iret);
  
}

////////////////////////////////////////////////////////////
//  Fmq::_write_precompressed()
//
//  This function writes a pre-compressed message to an FMQ.
//
//  Provides file locking layer
//
//  Return value:
//    0 on success, -1 on error.
///

int Fmq::_write_precompressed(void *msg, int64_t msg_len,
			      int32_t msg_type, int32_t msg_subtype,
			      int64_t uncompressed_len)
  
{

  if (_lock_device() != 0) {
    _print_error("_write_precompressed",
		 "Error locking for read/write");
    return -1;
  }
  
  int iret = _write_msg(msg, msg_len, msg_type, msg_subtype,
		    true, uncompressed_len);
  _unlock_device();
  
  return (iret);

}

////////////////////////////////////////////////////////////
//  Fmq::_write_stat()
//
//  Writes out stat struct
//
//  Return value:
//    0 on success, -1 on failure.
///

int Fmq::_write_stat()

{

  // seek to start of stat file
  
  if (_seek_device(FmqDevice::STAT_IDENT, 0)) {
    return -1;
  }
    
  if (_format != FmqFormat::V32) {
    
    // make local copy of stat struct
    // set byte order to BigEnd
    
    q_stat_64_t stat = _stat;
    stat.time_written = time(NULL);
    _add_stat_checksum(&stat);
    be_from_stat_64(&stat);
    
    // write
    
    if (_write_device(FmqDevice::STAT_IDENT, &stat, sizeof(stat))) {
      _print_error("_write_stat", "Cannot write stat info.");
      return -1;
    }

  } else {

    // 32-bit writes for legacy fmqs
    
    q_stat_32_t stat32;
    stat_64_to_32(&_stat, &stat32);
    stat32.time_written = time(NULL);
    _add_stat_checksum(&stat32);
    be_from_stat_32(&stat32);
    
    if (_write_device(FmqDevice::STAT_IDENT, &stat32, sizeof(stat32))) {
      _print_error("_write_stat", "Cannot write stat 32 info.");
      return -1;
    }
    
  }

  return 0;

}

////////////////////////////////////////////////////////////
//  Fmq::_write_slot()
//
//  Writes out slot struct to stat file
//
//  Return value:
//    0 on success, -1 on failure.
///

int Fmq::_write_slot (int32_t slot_num)

{

  // Make sure we have a valid slot number

  if (slot_num >= _stat.nslots) {
    _print_error("_write_slot",
		 "Invalid slot number %d, nslots = %d",
		 slot_num, _stat.nslots);
    return -1;
  }
  
  if (slot_num >= _nslotsAlloc) {
    _print_error("_write_slot",
		 "Too few slots allocated.  "
		 "allocated = %d, needed = %d",
		 _nslotsAlloc, slot_num + 1);
    return -1;
  }
  
  if (_format != FmqFormat::V32) {
    
    // seek to slot

    int64_t offset = sizeof(q_stat_64_t) + slot_num * sizeof(q_slot_64_t);
    if (_seek_device(FmqDevice::STAT_IDENT, offset)) {
      _print_error("_write_slot",
                   "Cannot seek to slot posn, offset %" PRId64 ".", offset);
      return -1;
    }

    // make local copy of slot struct
    // set byte order to BigEnd
    
    q_slot_t slot = _slots[slot_num];
    _add_slot_checksum(&slot);
    be_from_slot_64(&slot);
    
    // write slot
    
    if (_write_device(FmqDevice::STAT_IDENT, &slot, sizeof(slot))) {
      _print_error("_write_slot",
                   "Cannot write slot info, slot num %d.",
                   (int) slot_num);
      return -1;
    }

  } else {

    // 32-bit writes for legacy fmqs
    
    // seek to slot
    
    int64_t offset = sizeof(q_stat_32_t) + slot_num * sizeof(q_slot_32_t);
    if (_seek_device(FmqDevice::STAT_IDENT, offset)) {
      _print_error("_write_slot",
                   "Cannot seek to slot posn, offset %" PRId64 ".", offset);
      return -1;
    }

    q_slot_32_t slot32;
    slot_64_to_32(&_slots[slot_num], &slot32);
    
    _add_slot_checksum(&slot32);
    be_from_slot_32(&slot32);
    
    // write slot
    
    if (_write_device(FmqDevice::STAT_IDENT, &slot32, sizeof(slot32))) {
      _print_error("_write_slot",
                   "Cannot write 32-bit slot info, slot num %d.",
                   (int) slot_num);
      return -1;
    }

  }
  
  return 0;

}

////////////////////////////////////////////////////////////
//  _write_msg()
//
//  This function writes a message to an FMQ.
//
//  Parameters:
//    handle - FMQ handle
//    msg - message array
//    msg_len - message length in bytes
//    msg_type - user-defined and used message type
//    msg_subtype - user-defined and used message subtype
//
//  Note: the type and subtype are not used by the FMQ module but
//        are passed through so the reading routine can determine
//        something about the message from the header.
//
//  Return value:
//    0 on success, -1 on error.
///

int Fmq::_write_msg(void *msg, int64_t msg_len,
		    int32_t msg_type, int32_t msg_subtype,
		    int64_t pre_compressed, int64_t uncompressed_len)

{

  // read in status struct 
  
  if (_read_stat()) {
    return -1;
  }

  // compute the slot position for writing
  
  int32_t write_slot = _next_slot(_stat.youngest_slot);
  int32_t write_id = _next_id(_stat.youngest_id);
  
  // in blocking write operation, wait if we have caught up
  
  if (_blockingWrite) {
  
    int32_t overwrite_id = write_id - _stat.nslots;
    if (overwrite_id < 0) {
      overwrite_id += Q_MAX_ID;
    }

    while (overwrite_id == _stat.last_id_read) {

      _unlock_device();
      if (_heartbeatFunc != NULL) {
        _heartbeatFunc("_write - blocked ...");
      }
      umsleep(200);
      _lock_device();
      if (_read_stat()) {
        return -1;
      }

    } // while

    _stat.blocking_write = true;

  } // if (_blockingWrite)

  // if the write_slot is the same as the oldest slot, the slot
  // array is cycling faster than the buffer. Therefore, free
  // up the oldest slot

  if (write_slot == _stat.oldest_slot) {
    if (_free_oldest_slot()) {
      return -1;
    }
  }

  // compress if required
  
  bool do_compress;
  if (_compress && !pre_compressed && (msg != NULL)) {
    do_compress = true;
  } else {
    do_compress = false;
  }

  uint64_t clen = 0;
  void *cmsg = nullptr;
  if (do_compress) {
    if ((cmsg = ta_compress(_compressMethod,
			    msg, msg_len, &clen)) == NULL) {
      _print_error("_write_msg",
		   "Message compression failed.");
      return -1;
    }
  } else {
    clen = msg_len;
    cmsg = msg;
  }

  // a V32 slot holds msg_len in 32 bits: refuse a message whose
  // (uncompressed) length does not fit, rather than truncate it

  if (_format == FmqFormat::V32 && msg_len > (int64_t) INT32_MAX) {
    _print_error("_write_msg",
		 "Message length %" PRId64 " too large for a 32-bit layout FMQ\n"
		 "  (max %d); re-create the queue in the 64-bit layout",
		 (int64_t) msg_len, INT32_MAX);
    if (do_compress) {
      ta_compress_free(cmsg);
    }
    return -1;
  }

  // compute padded length: the 64-bit layout keeps the total length
  // aligned to 64-bit words; the 32-bit layout pads the message to
  // 32-bit words, as the toolsa FMQ library did

  int64_t stored_len;
  if (_format == FmqFormat::V32) {
    int64_t nbytes_padded =
      (clen == 0) ? (int64_t) sizeof(si32) :
      ((((int64_t) clen - 1) / (int64_t) sizeof(si32)) + 1) * (int64_t) sizeof(si32);
    stored_len = nbytes_padded + Q_NBYTES_EXTRA;
  } else {
    stored_len = (((clen + Q_NBYTES_EXTRA - 1) / sizeof(si64)) + 1) * sizeof(si64);
  }
  
  // check that message will fit in buffer
  
  if (stored_len > _stat.buf_size) {
    _print_error("_write_msg",
		 "Message size %" PRIu64 " bytes too large for FMQ\n"
		 "Max msg len %" PRId64,
		 clen, _stat.buf_size - Q_NBYTES_EXTRA);
    if (do_compress) {
      ta_compress_free(cmsg);
    }
    return -1;
  }

  // make space for message

  while (1) {
    int64_t avail = _space_avail(stored_len);
    if (avail < 0) {
      return -1;
    }
    if (avail) {
      break;
    }
  }
  
  if (_alloc_slots(_stat.nslots)) {
    return -1;
  }

  // write the message

  int64_t offset = 0;
  if (_stat.append_mode) {
    offset = _stat.begin_append;
  } else {
    offset = _stat.begin_insert;
  }

  // #define DEBUG_PRINT
#ifdef DEBUG_PRINT
  fprintf(stderr, "bi, ei, ba, am, ln, ys, os, off: "
          "%9" PRId64 " %9" PRId64 " %9" PRId64 " %2d %8" PRId64
          " %5d %5d %9" PRId64 "\n",
          _stat.begin_insert,
          _stat.end_insert,
          _stat.begin_append,
          _stat.append_mode,
          stored_len,
          _stat.youngest_slot,
          _stat.oldest_slot,
          offset);
#endif
  
  int iret = _write_msg_to_slot(write_slot, write_id, cmsg, clen,
                                stored_len, offset);
  if (do_compress) {
    ta_compress_free(cmsg);
  }
  if (iret) {
    return -1;
  }
  
  // load up slot info and write out

  q_slot_t *slot = _slots + write_slot;
  slot->active = true;
  slot->id = write_id;
  slot->time = (int64_t) time(NULL);
  slot->msg_len = uncompressed_len;
  slot->stored_len = stored_len;
  slot->offset = offset;
  slot->type = msg_type;
  slot->subtype = msg_subtype;

  if (msg != NULL) {
    slot->compress = _compress;
  } else {
    slot->compress = false;
  }

  if (_write_slot(write_slot)) {
    slot->active = false;
    return -1;
  }

  _slot = _slots[write_slot];

  // update status data and write out

  _stat.youngest_slot = write_slot;
  if (_stat.oldest_slot == -1) {
    _stat.oldest_slot = write_slot;
  }
  if (_stat.append_mode) {
    _stat.begin_append += stored_len;
  } else {
    _stat.begin_insert += stored_len;
  }
  _stat.youngest_id = write_id;
  
  if (_write_stat()) {
    return -1;
  }

  return 0;

}

////////////////////////////////////////////////////////////
//  write_msg()
//
//  Writes out msg for a given slot.
//
//  Return value:
//    0 on success, -1 on failure.
///

int Fmq::_write_msg_to_slot(int32_t write_slot, int32_t write_id,
			    void *msg, int64_t msg_len,
                            int64_t stored_len, int64_t offset)
     
{

  // seek to start of message
  
  if (_seek_device(FmqDevice::BUF_IDENT, offset)) {
    _print_error("write_msg",
		 "Cannot seek to msg in buf file.");
    return -1;
  }

  // alloc space for entry
  
  _alloc_entry(stored_len);

  // set values in entry
     
  int32_t magic_cookie = BE_from_si32(Q_MAGIC_BUF);
  int32_t slot_num = BE_from_si32(write_slot);
  int32_t id = BE_from_si32(write_id);

  int32_t *iptr = (si32 *) _entry;
  iptr[0] = magic_cookie;
  iptr[1] = slot_num;
  int64_t id_posn = (stored_len / sizeof(si32)) - 1;
  iptr[id_posn] = id;

  // copy the message in

  memcpy(iptr + 2, msg, static_cast<size_t>(msg_len));
  
  // write out entry
  
  if (_write_device(FmqDevice::BUF_IDENT, _entry, stored_len)) {
    _print_error("write_msg",
		 "Cannot write message to buf file, "
		 "slot_num, len, offset: %d, %" PRId64 ", %" PRId64,
		 write_slot, msg_len, offset);
    return -1;
  }
  
  return 0;

}

//////////////////////////////////////////////////////////////////////////
// DEVICE-LEVEL methods

// open at the device level
// returns 0 on success, -1 on failure

int Fmq::_open_device(const char *mode)
{

  if (_dev == NULL) {
    _print_error("_open_device", "Device object NULL");
    return -1;
  }
  
  if (_dev->do_open(mode)) {
    _print_error("_open_device", _dev->getErrStr().c_str());
    return -1;
  }

  _bufSize = _dev->get_size(FmqDevice::BUF_IDENT);

  return 0;

}

// close at the device level

void Fmq::_close_device()
{
  if (_dev == NULL) {
    _print_error("_close_device", "Device object NULL");
    return;
  }
  
  _dev->do_close();

}

// seek at the device level
// returns 0 on success, -1 on failure

int Fmq::_seek_device(FmqDevice::ident_t id, off_t offset)
{
  if (_dev == NULL) {
    _print_error("_seek_device", "Device object NULL");
    return 0;
  }
  
  off_t result = _dev->do_seek(id, offset);
  if (result != offset) {
    _print_error("_seek_device", _dev->getErrStr().c_str());
    return -1;
  }
  return 0;

}

// read at the device level
// returns 0 on success, -1 on failure

int Fmq::_read_device(FmqDevice::ident_t id, void *mess, int64_t len)
{
  if (_dev == NULL) {
    _print_error("_read_device", "Device object NULL");
    return -1;
  }
  int64_t result = _dev->do_read(id, mess, len);
  if (result != len) {
    _print_error("_read_device", _dev->getErrStr().c_str());
    return -1;
  }
  return 0;

}

// write at the device level
// returns 0 on success, -1 on failure

int Fmq::_write_device(FmqDevice::ident_t id, const void *mess, int64_t len)
{

  if (_dev == NULL) {
    _print_error("_write_device", "Device object NULL");
    return -1;
  }

  int64_t result = _dev->do_write(id, mess, len);
  if (result != len) {
    _print_error("_write_device", _dev->getErrStr().c_str());
    return -1;
  }
  return 0;
  
}

// lock at the device level
// returns 0 on success, -1 on failure

int Fmq::_lock_device()
{

  if (_singleWriter) {
    // locking not required
    return 0;
  }

  if (_dev == NULL) {
    _print_error("_lock_device", "Device object NULL");
    return -1;
  }

  int result = _dev->lock();
  if (result) {
    _print_error("_lock_device", _dev->getErrStr().c_str());
    return -1;
  }
  return 0;

}

int Fmq::_unlock_device()
{

  if (_singleWriter) {
    // locking not actie
    return 0;
  }

  if (_dev == NULL) {
    _print_error("_unlock_device", "Device object NULL");
    return -1;
  }
  
  return _dev->unlock();

}

// checking at the device level
// returns 0 on success, -1 on failure

int Fmq::_check_device_exists()
{
  
  if (_dev == NULL) {
    _print_error("_device_exists", "Device object NULL");
    return -1;
  }
  
  return _dev->check_exists();

}

// are the buffers the correct size?
// returns 0 on success, -1 on failure

int Fmq::_check_buffer_sizes()
{

  if (_dev == NULL) {
    _print_error("_check_device_sizes", "Device object NULL");
    return -1;
  }
  
  int32_t nslots = _stat.nslots;
  int64_t expectedStatSize = sizeof(q_stat_64_t) + nslots * sizeof(q_slot_64_t);
  if (_format == FmqFormat::V32) {
    expectedStatSize = sizeof(q_stat_32_t) + nslots * sizeof(q_slot_32_t);
  }
  int64_t expectedBufSize = _stat.buf_size;

  if (_dev->check_size(FmqDevice::STAT_IDENT, expectedStatSize)) {
    _errStr += _dev->getErrStr();
    return -1;
  }

  if (_dev->check_size(FmqDevice::BUF_IDENT, expectedBufSize)) {
    _errStr += _dev->getErrStr();
    return -1;
  }

  return 0;

}

// update last id read at the device level

int Fmq::_update_last_id_read()
{
  
  if (_dev == NULL) {
    _print_error("_update_last_id_read", "Device object NULL");
    return -1;
  }
  
  // the field sits at a different offset in the two stat layouts

  int64_t offsetInStat = offsetof(q_stat_64_t, last_id_read);
  int32_t expectedCookie = Q_MAGIC_STAT_64;
  if (_format == FmqFormat::V32) {
    offsetInStat = offsetof(q_stat_32_t, last_id_read);
    expectedCookie = Q_MAGIC_STAT_32;
  }

  // the device checks the cookie, under the lock, before writing:
  // a queue re-created in the other layout since it was opened would
  // otherwise get 4 bytes written into the wrong field

  if (_dev->update_last_id_read(offsetInStat, _lastIdRead, expectedCookie)) {
    _print_error("_update_last_id_read",
                 "Cannot update last_id_read, FMQ: %s\n"
                 "  The queue may have been re-created - re-open it\n%s",
                 _fmqPath.c_str(), _dev->getErrStr().c_str());
    return -1;
  }
  return 0;

}

////////////////////////////////////////////////////////////
//  Fmq::_check()
//
//  Checks that the FMQ files are valid.
//  Assumes files exist and are open.
//
//  Return value:
//    0 on success, -1 if file is corrupted
///

int Fmq::_check()

{

  int32_t slot_num;

  // are the buffers the correct size?

  if (_check_buffer_sizes()) {
    _print_error("_check", "Buffer sizes incorrect");
    return -1;
  }

  // check that the youngest id has a slot
  
  if (_find_slot_for_id (_stat.youngest_id,
			 &slot_num)) {
    _print_error("_check",
		 "Cannot read in slot for youngest_id: %d",
		 _stat.youngest_id);
    return -1;
  }
  
  // check all msgs

  if (_slots == NULL) {
    _print_error("_check",
		 "_slots array not yet allocated");
    return -1;
  }

  q_slot_t *slot = _slots;
  for (int32_t islot = 0; islot < _stat.nslots; islot++, slot++) {

    // Check whether this slot should be active or not.
    
    bool should_be_active = _slot_in_active_region(islot);
    
    if (slot->active && !should_be_active) {
      _print_error("_check",
		   "Slot %d is active, should be inactive",
		   islot);
      return -1;
    }
    
    if (!slot->active && should_be_active) {
      _print_error("_check",
		   "Slot %d is inactive, should be active",
		   islot);
      return -1;
    }
    
    if (slot->active && should_be_active) {
      if (_read_msg_for_slot(islot)) {
        _print_error("_check",
		     "Cannot read slot num: %d",
		     islot);
        return -1;
      }
    }
    
  }

  return 0;

}

////////////////////////////////////////////////////////////
//  Fmq::_check_and_clear()
//
//  Checks that the FMQ files are not corrupted.
//  Assumes the files are open.
//  If corrupted, clears the buffers ready for fresh start.
//
//  Return value:
//    0 on success, -1 on failure
//

int Fmq::_check_and_clear()

{

  // check the file for corruption

  if (_check()) {

    // clear the queue buffer and files
    // ready to start clean
    
    if (_clear()) {
      return -1;
    }

    fprintf(stderr, "WARNING  %s:Fmq::_check_and_clear\n", _progName.c_str());
    fprintf(stderr, "  FMQ path '%s'\n", _fmqPath.c_str());
    fprintf(stderr, "  FMQ check failed\n");
    fprintf(stderr, "  FMQ re-initialized\n");
    
  }

  return 0;

}

////////////////////////////////////////////////////////////
//  Compute checksum for stat struct
//
//  Returns checksum
///

int Fmq::_compute_stat_checksum(const q_stat_t *stat)

{

  int sum = 0;
  
  sum += stat->magic_cookie;
  sum += ~stat->youngest_id;
  sum += stat->youngest_slot;
  sum += ~stat->oldest_slot;
  sum += stat->nslots;
  sum += stat->buf_size;
  sum += ~stat->begin_insert;
  sum += stat->end_insert;
  sum += ~stat->begin_append;
  sum += stat->append_mode;
  sum += stat->time_written;
  sum += ~stat->blocking_write;

  return sum;

}

int Fmq::_compute_stat_checksum(const q_stat_32_t *stat)

{

  int sum = 0;
  
  sum += stat->magic_cookie;
  sum += ~stat->youngest_id;
  sum += stat->youngest_slot;
  sum += ~stat->oldest_slot;
  sum += stat->nslots;
  sum += stat->buf_size;
  sum += ~stat->begin_insert;
  sum += stat->end_insert;
  sum += ~stat->begin_append;
  sum += stat->append_mode;
  sum += stat->time_written;
  sum += ~stat->blocking_write;

  return sum;

}

////////////////////////////////////////////////////////////
//  Compute checksum for slot struct
//
//  Returns checksum
///

int Fmq::_compute_slot_checksum(const q_slot_t *slot)

{

  int sum = 0;
  
  sum += slot->active;
  sum += ~slot->id;
  sum += slot->time;
  sum += ~slot->msg_len;
  sum += slot->stored_len;
  sum += slot->offset;
  sum += ~slot->type;
  sum += slot->subtype;
  sum += ~slot->compress;

  return sum;

}

int Fmq::_compute_slot_checksum(const q_slot_32_t *slot)

{

  int sum = 0;
  
  sum += slot->active;
  sum += ~slot->id;
  sum += slot->time;
  sum += ~slot->msg_len;
  sum += slot->stored_len;
  sum += slot->offset;
  sum += ~slot->type;
  sum += slot->subtype;
  sum += ~slot->compress;

  return sum;

}

////////////////////////////////////////////////////////////
//  Add a checksum to stat struct
///

void Fmq::_add_stat_checksum(q_stat_t *stat)
{
  int32_t sum = _compute_stat_checksum(stat);
  stat->checksum = sum;
}

void Fmq::_add_stat_checksum(q_stat_32_t *stat)
{
  int32_t sum = _compute_stat_checksum(stat);
  stat->checksum = sum;
}

////////////////////////////////////////////////////////////
//  Add a checksum to slot struct
///

void Fmq::_add_slot_checksum(q_slot_t *slot)
{
  int32_t sum = _compute_slot_checksum(slot);
  slot->checksum = sum;
}

void Fmq::_add_slot_checksum(q_slot_32_t *slot)
{
  int32_t sum = _compute_slot_checksum(slot);
  slot->checksum = sum;
}

////////////////////////////////////////////////////////////
//  Check checksum on stat struct
//
//  Return value:
//    0 on success, -1 on failure.
///

int Fmq::_check_stat_checksum(const q_stat_t *stat)
{
  if (stat->checksum == 0) {
    // backward compatibility
    return 0;
  }
  int32_t sum = _compute_stat_checksum(stat);
  if (sum != stat->checksum) {
    return -1;
  }
  return 0;
}

int Fmq::_check_stat_checksum(const q_stat_32_t *stat)
{
  if (stat->checksum == 0) {
    // backward compatibility
    return 0;
  }
  int32_t sum = _compute_stat_checksum(stat);
  if (sum != stat->checksum) {
    return -1;
  }
  return 0;
}

////////////////////////////////////////////////////////////
//  Check checksum on slot struct
//
//  Return value:
//    0 on success, -1 on failure.
///

int Fmq::_check_slot_checksum(const q_slot_t *slot)
{
  if (slot->checksum == 0) {
    // backward compatibility
    return 0;
  }
  int32_t sum = _compute_slot_checksum(slot);
  if (sum != slot->checksum) {
    return -1;
  }
  return 0;
}

int Fmq::_check_slot_checksum(const q_slot_32_t *slot)
{
  if (slot->checksum == 0) {
    // backward compatibility
    return 0;
  }
  int32_t sum = _compute_slot_checksum(slot);
  if (sum != slot->checksum) {
    return -1;
  }
  return 0;
}

////////////////////////////////////////////////////////////
//  Get the magic cookie
//
//  Return value:
//    0 for success and -1 for failure
///

int Fmq::_get_magic_cookie(int32_t& cookie)

{
  // seek to start of status file
    
  if (_seek_device(FmqDevice::STAT_IDENT, 0)) {
    _print_error("_get_magic_cookie", "Cannot seek to start of status buffer");
    return -1;
  }

  // read magic cookie to see if the stat struct is 64-bit or 32-bit

  int32_t magic_cookie;
  if (_read_device(FmqDevice::STAT_IDENT, &magic_cookie, sizeof(int32_t))) {
    _print_error("_get_magic_cookie", "Cannot read magic cookie");
    return -1;
  }

  // swap magic cookie
  magic_cookie = BE_to_si32(magic_cookie);

  // seek start again
  if (_seek_device(FmqDevice::STAT_IDENT, 0)) {
    _print_error("_get_magic_cookie",
		 "Cannot seek to start of status buffer");
    return -1;
  }

  cookie = magic_cookie;
  return 0;
}

////////////////////////////////////////////////////////////
//  Detect the layout of an existing queue from its stat magic
//  cookie, and record it in _format. Done once per open; the
//  layout of a queue does not change while it is open.
//
//  Return value:
//    0 on success, -1 if the cookie is not a known FMQ format
///

int Fmq::_detect_format()

{

  int32_t magic_cookie;
  if (_get_magic_cookie(magic_cookie)) {
    return -1;
  }

  if (magic_cookie == Q_MAGIC_STAT_64) {
    _format = FmqFormat::V64;
  } else if (magic_cookie == Q_MAGIC_STAT_32) {
    _format = FmqFormat::V32;
  } else {
    _print_error("_detect_format",
                 "Stat magic cookie %d is neither the 64-bit (%d) "
                 "nor the 32-bit (%d) FMQ format",
                 magic_cookie, Q_MAGIC_STAT_64, Q_MAGIC_STAT_32);
    return -1;
  }

  return 0;

}



////////////////////////////////////////////////////////////
// SEARCH
////////////////////////////////////////////////////////////

////////////////////////////////////////////////////////////
// Fmq::_prev_slot()
//
// Returns the slot number before the one given.
//
///

int32_t Fmq::_prev_slot (int32_t slot_num)
  
{
  // an empty queue has oldest_slot -1: keep -1 (nothing read), so
  // that the next read starts at slot 0, where the first message goes
  if (slot_num < 0) {
    return -1;
  }
  if (slot_num == 0) {
    return (_stat.nslots - 1);
  } else {
    return (slot_num - 1);
  }
}

////////////////////////////////////////////////////////////
// Fmq::_next_slot()
//
// Returns the slot number following the one given.
//
///

int32_t Fmq::_next_slot(int32_t slot_num)

{
  if (slot_num >= _stat.nslots - 1) {
    return 0;
  } else {
    return (slot_num + 1);
  }
}

////////////////////////////////////////////////////////////
// Fmq::_prev_id()
//
// Returns the id number before the one given.
//
///

int32_t Fmq::_prev_id(int32_t id)

{
  if (id == 0) {
    return (Q_MAX_ID - 1);
  } else {
    return (id - 1);
  }
}

////////////////////////////////////////////////////////////
// Fmq::_next_id()
//
// Returns the id number following the one given.
//
///

int32_t Fmq::_next_id(int32_t id)

{
  if (id == Q_MAX_ID - 1) {
    return 0;
  } else {
    return (id + 1);
  }
}

////////////////////////////////////////////////////////////
// Fmq::_find_slot_for_id()
//
// Loads the slot number for the given id.
//
// Returns 0 on success, -1 on error.
//
///

int32_t Fmq::_find_slot_for_id(int32_t search_id, int32_t *slot_p)
  
{

  // special case - search_id is -1, no messages yet.
  // return slot num of -1.

  if (search_id == -1) {
    *slot_p = -1;
    return 0;
  }

  if (_read_slots()) {
    return -1;
  }

  q_slot_t *slot = _slots;
  for (int32_t islot = 0; islot < _stat.nslots; islot++, slot++) {
    
    if (search_id == slot->id) {
      *slot_p = islot;
      return 0;
    }

  } 

  return -1;

}

////////////////////////////////////////////////////////////
// Fmq::_slot_in_active_region()
//
// Checks if the given slot is within the active
// region or not.
//
// This is based upon the settings of oldest_slot and youngest_slot.
// If oldest_slot is less than youngest_slot, then the active area
// is between the two, inclusive of the two.
// Otherwise, it is the inactive area which is between them.
// See fmq.doc.
//
// Return value:
//   true if YES, false if NO.
///

bool Fmq::_slot_in_active_region (int32_t slot_num)

{

  // case in which no slots have yet been used - both oldest
  // and youngest are -1
  
  if (_stat.youngest_slot < 0 ||
      _stat.oldest_slot < 0) {
    return false;
  }

  if (_stat.youngest_slot >= _stat.oldest_slot) {
    
    if (slot_num >= _stat.oldest_slot && slot_num <= _stat.youngest_slot) {
      return true;
    } else {
      return false;
    }
    
  } else {
    
    if (slot_num >= _stat.oldest_slot || slot_num <= _stat.youngest_slot) {
      return true;
    } else {
      return false;
    }
    
  }

}

////////////////////////////////////////////////////////////
// SPACE AVAILABILITY
////////////////////////////////////////////////////////////

////////////////////////////////////////////////////////////
// Check space availability
//
// Returns true if space available, false otherwise if not,
// -1 on error.
//
// Toggles between append and insert mode as applicable.
// In append mode, the space to be used occurs after the
// begin_append offset. In insert mode, the space to be
// used occurs between the begin_insert and end_insert
// offsets.
///

int64_t Fmq::_space_avail(int64_t stored_len)

{

  if (_stat.append_mode) {

    int64_t space = _stat.buf_size - _stat.begin_append;

    if (space >= stored_len) {
      return true;
    } else {
      _stat.append_mode = false;
      return false;
    }

  } else {

    int64_t space = _stat.end_insert - _stat.begin_insert;

    if (space >= stored_len) {
      return true;
    } else {
      if (_free_oldest_slot()) {
        return -1;
      }
      return false;
    }

  } // if (_stat.append_mode)

}

////////////////////////////////////////////////////////////
// Fmq::_fraction_used()
//
// Computes the fraction of the available
// space used in terms of slots and buffer.
//
// returns 0 on success, -1 on failure.
///

int Fmq::_fraction_used(double *slot_fraction_p,
			      double *buffer_fraction_p)

{

  // read in status struct
  
  if (_read_stat()) {
    return -1;
  }

  // read in slots array

  if (_read_slots()) {
    return -1;
  }

  // count the active slots

  int32_t nslots_active = 0;
  int64_t nbytes_active = 0;
  q_slot_t *slot = _slots;
  for (int32_t islot = 0; islot < _stat.nslots; islot++, slot++) {
    if (slot->active) {
      nslots_active++;
      nbytes_active += slot->stored_len;
    }
  } 

  double slot_fraction =
    (double) nslots_active / (double) _stat.nslots;

  double buffer_fraction =
    (double) nbytes_active / (double) _stat.buf_size;

  *slot_fraction_p = slot_fraction;
  *buffer_fraction_p = buffer_fraction;

  return 0;

}

////////////////////////////////////////////////////////////
// PRINTING
////////////////////////////////////////////////////////////

////////////////////////////////////////////////////////////
//  print_slot()
//
//  Prints out a slot.
///

void Fmq::_print_slot(FILE *out, const char *label, int num) const
  
{
  
  fprintf(out,
	  "%s - %d: active %d, id %d, time %s, msg_len %" PRId64 ", "
	  "stored_len %" PRId64 ", offset %" PRId64 ", type %d, subtype %d, "
          "compress %s, checksum %d\n",
	  label, num,
	  _slot.active, 
	  _slot.id, 
	  utimstr(_slot.time), 
	  _slot.msg_len, 
	  _slot.stored_len, 
	  _slot.offset, 
	  _slot.type, 
	  _slot.subtype,
	  BOOL_STR(_slot.compress),
          _slot.checksum);
  
}

////////////////////////////////////////////////////////////
//  Print slots
///

void Fmq::_print_slots(FILE *out) const
     
{
  q_slot_t *slot = _slots;
  for (int32_t islot = 0; islot < _stat.nslots; islot++, slot++) {
    _basic_print_slot(islot, slot, out);
  }
}

////////////////////////////////////////////////////////////
//  Print slots
///

void Fmq::_print_active_slots(FILE *out) const
     
{
  q_slot_t *slot = _slots;
  for (int32_t islot = 0; islot < _stat.nslots; islot++, slot++) {
    if (slot->active) {
      _basic_print_slot(islot, slot, out);
    }
  }
}

////////////////////////////////////////////////////////////
//  Print slot
///

void Fmq::_basic_print_slot(int32_t slot_num, q_slot_t *slot, FILE *out) const
     
{

  fprintf(out, "%d ", slot_num);
  fprintf(out, "%d ", slot->active);
  fprintf(out, "%d ", slot->id);
  fprintf(out, "%s ", utimstr(slot->time));
  fprintf(out, "%" PRId64 " ", slot->msg_len);
  fprintf(out, "%" PRId64 " ", slot->stored_len);
  fprintf(out, "%" PRId64 " ", slot->offset);
  fprintf(out, "%d ", slot->type);
  fprintf(out, "%d ", slot->subtype);
  fprintf(out, "%d ", slot->compress);
  fprintf(out, "%d ", slot->checksum);
  fprintf(out, "\n");
    
}

void Fmq::_pretty_print_slot(int32_t slot_num, q_slot_t *slot, FILE *out) const
     
{

  fprintf(out, "======== slot num %d ========\n", slot_num);
  fprintf(out, "  active: %d \n", slot->active);
  fprintf(out, "  id: %d \n", slot->id);
  fprintf(out, "  time: %s \n", utimstr(slot->time));
  fprintf(out, "  msg_len: %" PRId64 " \n", slot->msg_len);
  fprintf(out, "  stored_len: %" PRId64 " \n", slot->stored_len);
  fprintf(out, "  offset: %" PRId64 " \n", slot->offset);
  fprintf(out, "  type: %d \n", slot->type);
  fprintf(out, "  subtype: %d \n", slot->subtype);
  fprintf(out, "  compress: %d \n", slot->compress);
  fprintf(out, "  checksum: %d \n", slot->checksum);
  fprintf(out, "\n");
    
}

////////////////////////////////////////////////////////////
// ERROR PRINTING
////////////////////////////////////////////////////////////

///////////////////////////
// initialize error string

void Fmq::initErrStr() const

{

  _errStr.clear();

  char errTxt[MSG_STR_LEN];

  safe_snprintf(errTxt, "ERROR - FMQ, fmq path: %s\n", _fmqPath.c_str());
  _errStr += errTxt;

}

////////////////////////////////////////////////////////////
// Handle error message.
// (a) Add to _errStr.
// (b) If _debug is true, print to msgLog if non-null,
//     otherwise to stderr.

void Fmq::_print_error(const char *routine, const char *format, ...) const
     
{

  va_list args;
  char errTxt[MSG_STR_LEN];

  if (routine != NULL) {
    safe_snprintf(errTxt, "ERROR - %s:Fmq::%s\n", _progName.c_str(), routine);
    _errStr += errTxt;
    safe_snprintf(errTxt, "Fmq path: %s\n", _fmqPath.c_str());
    _errStr += errTxt;
  }

  if (format != NULL) {
    va_start (args, format);
    vsnprintf(errTxt, sizeof(errTxt), format, args);
    _errStr += errTxt;
    _errStr += "\n";
    va_end (args);
  }

  if (_debug) {
    if (_msgLog != NULL) {
      _msgLog->postMsg(ERROR, "%s\n", _errStr.c_str());
    } else {
      fprintf(stderr, "%s\n", _errStr.c_str());
    }
  }

}

////////////////////////////////////////////////////////////
// Fmq::_print_debug_msg
//
// Prints message to stderr if debug is set.
//
// If format is not NULL, it is used to print the remaining
// args in the var_args list.
//
///

void Fmq::_print_info(const char *routine, const char *format, ...) const
  
{

  if (!_debug) {
    return;
  }

  if (routine != NULL) {
    if (_msgLog == NULL) {
      fprintf(stderr, "INFO: %s:Fmq::%s\n", _progName.c_str(), routine);
      fprintf(stderr, "INFO: fmqPath: %s\n", _fmqPath.c_str());
    } else {
      _msgLog->postMsg(INFO, "%s:Fmq::%s\n", _progName.c_str(), routine);
      _msgLog->postMsg(INFO, "fmqPath: %s\n", _fmqPath.c_str());
    }
  }

  va_list args;
  char infoTxt[MSG_STR_LEN];
  
  if (format != NULL) {
    va_start (args, format);
    vsnprintf(infoTxt, sizeof(infoTxt), format, args);
    va_end (args);
  }

  if (_msgLog == NULL) {
    fprintf(stderr, "INFO: %s\n", infoTxt);
  } else {
    _msgLog->postMsg(INFO, "%s\n", infoTxt);
  }

}

////////////////////////////////////////////////////////////
// BYTE SWAPPING
////////////////////////////////////////////////////////////

////////////////////////////////////////////////////////////
// BE to host for Fmq::_stat
///

void Fmq::be_to_stat_32(q_stat_32_t *stat)
{
  BE_to_array_32((ui08 *) stat, sizeof(q_stat_32_t));
}


void Fmq::be_to_stat_64(q_stat_64_t *stat)
{
  BE_to_array_32((ui08 *) stat, Q_NUM_INT_STAT_64*sizeof(si32));
  BE_to_array_64((ui08 *) &(stat->buf_size) , Q_NUM_LONG_STAT_64*sizeof(si64));
}


////////////////////////////////////////////////////////////
// BE from host for Fmq::_stat
///

void Fmq::be_from_stat_32(q_stat_32_t *stat)
{
  BE_from_array_32((ui08 *) stat, sizeof(q_stat_32_t));
}

void Fmq::be_from_stat_64(q_stat_64_t *stat)
{
  BE_from_array_32(stat, Q_NUM_INT_STAT_64*sizeof(si32));
  BE_from_array_64(&(stat->buf_size), Q_NUM_LONG_STAT_64*sizeof(si64));
}


////////////////////////////////////////////////////////////
// BE to host for Fmq::_slot
///

void Fmq::be_to_slot_32(q_slot_32_t *slot)
{
  BE_to_array_32((ui08 *) slot, sizeof(q_slot_32_t));
}

void Fmq::be_to_slot_64(q_slot_64_t *slot)
{
  BE_to_array_32(slot, Q_NUM_INT_SLOT_64*sizeof(si32));
  BE_to_array_64(&slot->time, Q_NUM_LONG_SLOT_64*sizeof(si64));
}

////////////////////////////////////////////////////////////
// BE from host for Fmq::_slot
///

void Fmq::be_from_slot_32(q_slot_32_t *slot)
{
  BE_from_array_32((ui08 *) slot, sizeof(q_slot_32_t));
}

void Fmq::be_from_slot_64(q_slot_64_t *slot)
{
  BE_from_array_32((ui08 *) slot, Q_NUM_INT_SLOT_64*sizeof(si32));
  BE_from_array_64((ui08 *) &(slot->time), Q_NUM_LONG_SLOT_64*sizeof(si64));
}

////////////////////////////////////////////////////////////
// Convert 64-bit to 32-bit structs
///

void Fmq::stat_64_to_32(q_stat_64_t *stat64, q_stat_32_t *stat32)
{

  stat32->magic_cookie = Q_MAGIC_STAT_32;
  
  stat32->youngest_id = stat64->youngest_id;
  stat32->youngest_slot = stat64->youngest_slot;
  stat32->oldest_slot = stat64->oldest_slot;
  stat32->nslots = stat64->nslots;
  stat32->buf_size = static_cast<int32_t>(stat64->buf_size);
  stat32->begin_insert = static_cast<int32_t>(stat64->begin_insert);
  stat32->end_insert = static_cast<int32_t>(stat64->end_insert);
  stat32->begin_append = static_cast<int32_t>(stat64->begin_append);
  stat32->append_mode = stat64->append_mode;
  stat32->time_written = static_cast<int32_t>(stat64->time_written);
  stat32->blocking_write = stat64->blocking_write;
  stat32->last_id_read = stat64->last_id_read;
  stat32->checksum = stat64->checksum;

}

void Fmq::slot_64_to_32(q_slot_64_t *slot64, q_slot_32_t *slot32)
{

  slot32->active = slot64->active;
  slot32->id = slot64->id;
  slot32->time = static_cast<int32_t>(slot64->time);
  slot32->msg_len = static_cast<int32_t>(slot64->msg_len);
  slot32->stored_len = static_cast<int32_t>(slot64->stored_len);
  slot32->offset = static_cast<int32_t>(slot64->offset);
  slot32->type = slot64->type;
  slot32->subtype = slot64->subtype;
  slot32->compress = slot64->compress;
  slot32->checksum = slot64->checksum;

}

////////////////////////////////////////////////////////////
// Convert 32-bit to 64-bit structs
// The checksum is not carried over: it is recomputed for the
// 64-bit struct by the caller.
///

void Fmq::stat_32_to_64(const q_stat_32_t *stat32, q_stat_64_t *stat64)
{

  MEM_zero(*stat64);

  stat64->magic_cookie = Q_MAGIC_STAT_64;

  stat64->youngest_id = stat32->youngest_id;
  stat64->youngest_slot = stat32->youngest_slot;
  stat64->oldest_slot = stat32->oldest_slot;
  stat64->nslots = stat32->nslots;
  stat64->buf_size = stat32->buf_size;
  stat64->begin_insert = stat32->begin_insert;
  stat64->end_insert = stat32->end_insert;
  stat64->begin_append = stat32->begin_append;
  stat64->append_mode = stat32->append_mode;
  stat64->time_written = stat32->time_written;
  stat64->blocking_write = stat32->blocking_write;
  stat64->last_id_read = stat32->last_id_read;

}

void Fmq::slot_32_to_64(const q_slot_32_t *slot32, q_slot_64_t *slot64)
{

  MEM_zero(*slot64);

  slot64->active = slot32->active;
  slot64->id = slot32->id;
  slot64->time = slot32->time;
  slot64->msg_len = slot32->msg_len;
  slot64->stored_len = slot32->stored_len;
  slot64->offset = slot32->offset;
  slot64->type = slot32->type;
  slot64->subtype = slot32->subtype;
  slot64->compress = slot32->compress;

}

////////////////////////////////////////////////////////////
// DATA MAPPER
////////////////////////////////////////////////////////////

////////////////////////////////////////////////////////////
// do registration with data mapper

int Fmq::_doRegisterWithDmap()
  
{
  
  if (!_registerWithDmap) {
    return 0;
  }

  time_t now = time(NULL);
  double secsSinceLastReg = (double) now - (double) _dmapPrevRegTime;
  int iret = 0;
  if (secsSinceLastReg >= _dmapRegIntervalSecs) {
    _dmapRegLatestInfo(now);
    _dmapPrevRegTime = now;
  }

  return iret;
  
}

////////////////////////////////////////////////////////////
// Register the latest info with the data mapper.
//
// The base class is in libs/didss, below libs/dsserver which holds
// the data mapper client (DmapAccess), so here this does nothing.
// DsFmq (libs/Fmq) overrides it; so must any other subclass whose
// users call setRegisterWithDmap().

void Fmq::_dmapRegLatestInfo(time_t now)
{
  (void) now;
}

////////////////////////////////////////////////////////////
// Fraction of the slots and of the buffer in use.
// Reads the status and slots from the open queue.
// Returns 0 on success, -1 on error.

int Fmq::fractionUsed(double *slot_fraction_p,
                      double *buffer_fraction_p)
{
  return _fraction_used(slot_fraction_p, buffer_fraction_p);
}

////////////////////////////////////////////////////////////
// RECOVERY FROM CORRUPTED BUFFERS - not currently used
////////////////////////////////////////////////////////////

////////////////////////////////////////////////////////////
//  Fmq::_check_and_recover()
//
//  Checks that the FMQ files are valid, performs recovery
//  if possible.
//
//  Assumes the files are not open.
//
//  Return value:
//    0 on success, -1 on failure
///

int Fmq::_check_and_recover ()

{

  int iret = 0;

  if (_check_device_exists()) {
    return -1;
  }

  // open the files

  if (_open_rdwr(0, 0)) {
    return -1;
  }

  // check the file for corruption

  if (_check()) {

    // recover the FMQ if possible
    
    _lock_device();
    iret = _recover();
    _unlock_device();

  } // if _check(....)

  _close();

  return iret;

}

////////////////////////////////////////////////////////////
//  Fmq::_recover()
//
//  Recover the FMQ from a corrupted state.
//
//  Return value:
//    0 on success, -1 on failure.
///

int Fmq::_recover ()

{

  int32_t done;
  int32_t append_mode;
  int32_t ids_wrap = false;
  int32_t zero_present;
  int32_t max_present;
  int32_t maxId;

  int32_t nslots = _stat.nslots;
  int32_t youngest_id = 0, oldest_id = 0;
  int32_t youngest_slot_num = 0, oldest_slot_num = 0;
  int64_t begin_insert = 0, end_insert = 0, begin_append = 0;

  q_slot_t *slot = NULL;
  
  _print_info("_recover", "Recovering Fmq: %s", _fmqPath.c_str());
  
  // do the ID's wrap?
  // They do if both 0 and MAX are present.

  zero_present = false;
  max_present = false;
  slot = _slots;
  for (int32_t islot = 0; islot < nslots; islot++, slot++) {
    if (slot->id == 0) {
      zero_present = true;
    }
    if (slot->id == Q_MAX_ID - 1) {
      max_present = true;
    }
  }
  if (zero_present && max_present) {
    ids_wrap = true;
  }

  // find youngest_id and youngest_slot_num, respecting the fact that the
  // IDs may have wrapped

  maxId = Q_MAX_ID;
  if (ids_wrap) {
    maxId = nslots;
  }
  youngest_id = -1;
  slot = _slots;
  for (int32_t islot = 0; islot < nslots; islot++, slot++) {
    if (slot->active && slot->id > youngest_id && slot->id < maxId) {
      youngest_id = slot->id;
      youngest_slot_num = islot;
    }
  }

  if (youngest_id == -1) {
    return -1;
  }

  // Find oldest_slot_num by moving back through the slots, checking
  // that the previous slot number is correct. If this pattern
  // breaks, the oldest valid slot has been found.

  oldest_slot_num = youngest_slot_num;
  oldest_id = youngest_id;
  done = false;

  while (!done) {
    int32_t prev_slot_num = _prev_slot(oldest_slot_num);
    int32_t prev_id = _prev_id(oldest_id);
    q_slot_t *prev_slot = _slots + prev_slot_num;
    if (prev_slot->id != prev_id) {
      done = true;
    } else {
      oldest_slot_num = prev_slot_num;
      oldest_id = prev_id;
    }
  }
  
  if (_debug) {
    _print_info(NULL, "--> Original  youngest, oldest: %d, %d",
		_stat.youngest_slot, _stat.oldest_slot);
    _print_info(NULL, "--> Recovered youngest, oldest: %d, %d",
		youngest_slot_num, oldest_slot_num);
  }

  _stat.youngest_slot = youngest_slot_num;
  _stat.oldest_slot = oldest_slot_num;

  // set all other messages inactive

  slot = _slots;
  for (int32_t islot = 0; islot < nslots; islot++, slot++) {
    if (!_slot_in_active_region(islot) && slot->active) {
      _print_error("_recover",
		   "Setting slot %d inactive", islot);
      MEM_zero(*slot);
      if (_write_slot(islot)) {
        return -1;
      }
    }
  }

  ////////////////////////////////////////////////////////////
  // Determine the begin and end of the insert and append regions,
  // and whether the buffer is in append mode.
  //
  // The following rules are applied:
  //
  //   1. If the youngest slot stores its message closest to the end
  //      of the buffer, the FMQ is in append mode. Otherwise it is
  //      in insert mode (!append_mode).
  //
  //   2. The append region starts at the end of the active slot which
  //      is closest to the end of the buffer file.
  //
  //   3. In insert mode, the insert region starts at the end of the
  //      youngest slot. In append mode, the insert region starts at
  //      that start of the file.
  //
  //   4. The insert region ends at the start of the oldest slot.
  ///

  // check for append mode

  append_mode = true;
  begin_append = 0;
  begin_insert = 0;
  end_insert = 0;

  {
    q_slot_t *youngest_slot = _slots + youngest_slot_num;
    q_slot_t *oldest_slot = _slots + oldest_slot_num;
    int64_t youngest_end = youngest_slot->offset + youngest_slot->stored_len;
    slot = _slots;
    for (int32_t islot = 0; islot < nslots; islot++, slot++) {
      if(slot->active) {
        int64_t end = slot->offset + slot->stored_len;
        if (begin_append > end) {
          begin_append = end;
        }
        if (end > youngest_end) {
          append_mode = false;
          break;
        }
      }
    }
    if (!append_mode) {
      begin_insert = youngest_slot->offset + youngest_slot->stored_len;
    }
    end_insert = oldest_slot->offset;
  }
  
  _print_info(NULL, "--> Original BI, EI, BA, AM: %" PRId64 ", %" PRId64 ", %" PRId64 ", %d",
	      _stat.begin_insert, _stat.end_insert,
	      _stat.begin_append, _stat.append_mode);
  _print_info(NULL, "--> Recovered BI, EI, BA, AM: %" PRId64 ", %" PRId64 ", %" PRId64 ", %d",
	      begin_insert, end_insert, begin_append, append_mode);

  _stat.begin_insert = begin_insert;
  _stat.end_insert = end_insert;
  _stat.begin_append = begin_append;
  _stat.append_mode = append_mode;

  if (_write_stat()) {
    return -1;
  }

  return 0;

}
