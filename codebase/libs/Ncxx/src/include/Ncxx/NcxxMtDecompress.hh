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
// ** WARRANTIES OF MERCHANTIBILITY AND FITNESS FOR A PARTICULAR PURPOSE.
// *=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*=*
/////////////////////////////////////////////////////////////////////////
// NcxxMtDecompress.hh
//
// Multi-threaded decompression of netCDF-4 variables on read.
//
// readVara() is a drop-in for nc_get_vara() on a file that netCDF has
// open read-only. It opens the same file with HDF5, reads the stored
// (compressed) chunks that the request covers with H5Dread_chunk on the
// calling thread, and inflates them (zlib, plus shuffle if used) on
// worker threads, each copying its part into the caller's buffer.
// All HDF5 and netCDF calls stay on the calling thread.
//
// It handles only the common case: a chunked variable compressed with
// deflate (optionally after shuffle), read into its own native type.
// For anything else it returns 1 without touching the buffer's meaning,
// and the caller must then read with nc_get_vara as usual.
//
// Environment:
//   NCXX_MT_DECOMPRESS        TRUE to enable (default FALSE)
//   NCXX_MT_COMPRESS_THREADS  thread count, shared with NcxxMtCompress
//                             (0 or unset: min(cores, 8))
//   NCXX_MT_DECOMPRESS_DEBUG  TRUE to print per-read details
//
// Requires HDF5 1.10.5 or later; otherwise isEnabled() returns false.
//
/////////////////////////////////////////////////////////////////////////

#ifndef NcxxMtDecompress_HH
#define NcxxMtDecompress_HH

#include <string>
#include <cstddef>

class NcxxMtDecompress {

public:

  /// Is multi-threaded decompression enabled (NCXX_MT_DECOMPRESS)?

  static bool isEnabled();

  /// Debug printing on (NCXX_MT_DECOMPRESS_DEBUG)?

  static bool getDebug();

  /// Read a hyperslab of a variable, like nc_get_vara().
  ///
  ///   ncid, varid: netCDF group/file id and variable id
  ///   start, count: hyperslab, one entry per dimension
  ///   memType: netCDF type of buf - must equal the variable's type
  ///   buf: output, count[0] * ... * count[n-1] values
  ///   nThreads: 0 means NcxxMtCompress::getNThreads()
  ///   minBytes: smaller requests are not handled
  ///
  /// Returns:
  ///    0 - done, buf holds the same data nc_get_vara would return
  ///    1 - not handled; reason in reason. buf may have been partly
  ///        written: read it with nc_get_vara instead.

  static int readVara(int ncid, int varid,
                      const size_t *start, const size_t *count,
                      int memType, void *buf,
                      std::string &reason,
                      int nThreads = 0,
                      size_t minBytes = 262144);

};

#endif
