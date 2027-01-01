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
// NcxxMtCompress.hh
//
// Multi-threaded compression of netCDF-4 files.
//
// compressFile() copies a netCDF-4 file that was written without
// compression, applying shuffle/deflate to the large variables. The
// compression runs on worker threads; all netCDF and HDF5 calls stay
// on the calling thread. The compressed chunks are written with
// HDF5 direct chunk writes (H5Dwrite_chunk), so the result is an
// ordinary netCDF-4 file that any reader can open.
//
// See libs/Ncxx/docs/MultiThreadedCompression.md and
// libs/Ncxx/docs/MultiThreadedCompressionPlan.md.
//
// Controlled by environment variables:
//   NCXX_MT_COMPRESS          TRUE/FALSE, default FALSE
//   NCXX_MT_COMPRESS_THREADS  number of threads, 0 or unset = auto
//   NCXX_MT_COMPRESS_DEBUG    TRUE/FALSE, default FALSE
//
/////////////////////////////////////////////////////////////////////////

#ifndef NcxxMtCompress_HH
#define NcxxMtCompress_HH

#include <string>
#include <vector>
#include <cstddef>

class NcxxMtCompress {

public:

  // Settings from the environment (read once, then cached).

  // True if NCXX_MT_COMPRESS is TRUE and the HDF5 library supports
  // direct chunk writes (1.10.3 or later).
  static bool isEnabled();

  // NCXX_MT_COMPRESS_THREADS; 0 or unset means
  // min(hardware concurrency, 8).
  static int getNThreads();

  // NCXX_MT_COMPRESS_DEBUG
  static bool getDebug();

  // Copy srcPath (netCDF-4, written uncompressed) to dstPath,
  // applying deflate (and shuffle, if requested) to the listed
  // variables.
  //
  // Variable names are full paths, e.g. "/DBZ" or "/sweep_0001/DBZ".
  // If compressVars is empty, every numeric variable of at least
  // minBytes is compressed.
  //
  // Everything else is copied as it is: groups, dimensions, attributes,
  // variable definitions, chunking, and any compression already on a
  // variable. A listed variable keeps its chunk shape if it is
  // chunked; otherwise netCDF chooses the chunks, as it does when a
  // writer compresses the variable itself.
  //
  // dstPath is written as dstPath + ".tmp" and then renamed, so
  // readers never see a partly written file.
  //
  // Returns 0 on success, -1 on failure (errStr says why, and dstPath
  // is not created).

  static int compressFile(const std::string &srcPath,
                          const std::string &dstPath,
                          int deflateLevel,
                          bool shuffle,
                          const std::vector<std::string> &compressVars,
                          std::string &errStr,
                          int nThreads = 0,
                          size_t minBytes = 65536);

};

#endif
