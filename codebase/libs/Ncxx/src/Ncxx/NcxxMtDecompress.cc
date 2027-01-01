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
// NcxxMtDecompress.cc
//
// Multi-threaded decompression of netCDF-4 variables on read -
// see NcxxMtDecompress.hh
//
/////////////////////////////////////////////////////////////////////////

#include <Ncxx/NcxxMtDecompress.hh>
#include <Ncxx/NcxxMtCompress.hh>

#include <netcdf.h>
#include <hdf5.h>
#include <zlib.h>

#include <algorithm>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <mutex>
#include <thread>
#include <vector>
#include <strings.h>

using namespace std;

#if H5_VERSION_GE(1,10,5)
#define NCXX_MT_DECOMPRESS_SUPPORTED 1
#else
#define NCXX_MT_DECOMPRESS_SUPPORTED 0
#endif

namespace {

bool _envBool(const char *name, bool defaultVal)
{
  const char *str = getenv(name);
  if (str == NULL) {
    return defaultVal;
  }
  if (!strcasecmp(str, "TRUE")) {
    return true;
  }
  if (!strcasecmp(str, "FALSE")) {
    return false;
  }
  return defaultVal;
}

#if NCXX_MT_DECOMPRESS_SUPPORTED

double _now()
{
  return chrono::duration<double>
    (chrono::steady_clock::now().time_since_epoch()).count();
}

// HDF5 native type for a netCDF atomic type, or -1

hid_t _nativeType(nc_type type)
{
  switch (type) {
    case NC_BYTE: return H5T_NATIVE_SCHAR;
    case NC_UBYTE: return H5T_NATIVE_UCHAR;
    case NC_SHORT: return H5T_NATIVE_SHORT;
    case NC_USHORT: return H5T_NATIVE_USHORT;
    case NC_INT: return H5T_NATIVE_INT;
    case NC_UINT: return H5T_NATIVE_UINT;
    case NC_INT64: return H5T_NATIVE_LLONG;
    case NC_UINT64: return H5T_NATIVE_ULLONG;
    case NC_FLOAT: return H5T_NATIVE_FLOAT;
    case NC_DOUBLE: return H5T_NATIVE_DOUBLE;
    default: return -1;
  }
}

// HDF5 shuffle filter, reversed: byte planes back to elements

void _unshuffle(const uint8_t *in, uint8_t *out, size_t nelem, size_t esize)
{
  for (size_t jj = 0; jj < esize; jj++) {
    const uint8_t *plane = in + jj * nelem;
    for (size_t ii = 0; ii < nelem; ii++) {
      out[ii * esize + jj] = plane[ii];
    }
  }
}

// layout shared by all chunks of one read

struct Layout {
  size_t nd = 0;
  size_t esize = 0;
  vector<size_t> start;      // request start
  vector<size_t> count;      // request count
  vector<size_t> chunk;      // chunk shape
  size_t chunkBytes = 0;     // bytes in a full chunk
  bool shuffle = false;
  int shuffleIndex = -1;     // position in the filter pipeline
  int deflateIndex = -1;
  vector<uint8_t> fill;      // one element
  uint8_t *out = NULL;       // caller's buffer
};

struct ChunkTask {
  vector<hsize_t> offset;    // chunk offset in elements
  bool allocated = true;     // false: holds the fill value
  uint32_t filterMask = 0;   // filters skipped for this chunk
  vector<uint8_t> stored;    // bytes as stored in the file
  bool ok = true;
  string err;
};

// copy the part of a chunk that the request covers into the output.
// chunkData is a full chunk, or NULL for the fill value.

void _scatter(const Layout &lay, const vector<hsize_t> &offset,
              const uint8_t *chunkData)
{
  size_t nd = lay.nd;
  vector<size_t> lo(nd), hi(nd);
  for (size_t ii = 0; ii < nd; ii++) {
    lo[ii] = max((size_t) offset[ii], lay.start[ii]);
    hi[ii] = min((size_t) offset[ii] + lay.chunk[ii],
                 lay.start[ii] + lay.count[ii]);
    if (hi[ii] <= lo[ii]) {
      return;
    }
  }
  size_t runLen = hi[nd - 1] - lo[nd - 1];
  size_t runBytes = runLen * lay.esize;
  vector<size_t> idx(lo);
  while (true) {
    // offsets of this run in the chunk and in the output
    size_t cOff = 0, oOff = 0;
    for (size_t ii = 0; ii < nd; ii++) {
      cOff = cOff * lay.chunk[ii] + (idx[ii] - offset[ii]);
      oOff = oOff * lay.count[ii] + (idx[ii] - lay.start[ii]);
    }
    uint8_t *dst = lay.out + oOff * lay.esize;
    if (chunkData != NULL) {
      memcpy(dst, chunkData + cOff * lay.esize, runBytes);
    } else {
      for (size_t kk = 0; kk < runLen; kk++) {
        memcpy(dst + kk * lay.esize, lay.fill.data(), lay.esize);
      }
    }
    // next run: step the dimensions before the last one
    int dd = (int) nd - 2;
    for (; dd >= 0; dd--) {
      if (++idx[dd] < hi[dd]) {
        break;
      }
      idx[dd] = lo[dd];
    }
    if (dd < 0) {
      break;
    }
  }
}

// inflate one chunk and copy it out - no library state except zlib,
// so any number of these can run at once

void _decompressChunk(const Layout &lay, ChunkTask &task)
{

  if (!task.allocated) {
    _scatter(lay, task.offset, NULL);
    return;
  }

  // filters are undone in reverse order: deflate, then shuffle

  const uint8_t *data = task.stored.data();
  size_t nbytes = task.stored.size();

  vector<uint8_t> inflated;
  bool deflated = !(task.filterMask & (1u << lay.deflateIndex));
  if (deflated) {
    inflated.resize(lay.chunkBytes);
    uLongf dlen = lay.chunkBytes;
    int zret = uncompress(inflated.data(), &dlen, data, nbytes);
    if (zret != Z_OK || dlen != lay.chunkBytes) {
      task.ok = false;
      task.err = "uncompress failed";
      return;
    }
    data = inflated.data();
    nbytes = dlen;
  }
  if (nbytes != lay.chunkBytes) {
    task.ok = false;
    task.err = "unexpected chunk size";
    return;
  }

  vector<uint8_t> unshuf;
  if (lay.shuffle && lay.esize > 1 &&
      !(task.filterMask & (1u << lay.shuffleIndex))) {
    unshuf.resize(lay.chunkBytes);
    _unshuffle(data, unshuf.data(), lay.chunkBytes / lay.esize, lay.esize);
    data = unshuf.data();
  }

  _scatter(lay, task.offset, data);

}

// HDF5 objects, closed on return

struct H5Handles {
  hid_t fid = -1, dset = -1, dcpl = -1, ftype = -1, space = -1;
  ~H5Handles() {
    H5E_BEGIN_TRY {
      if (space >= 0) H5Sclose(space);
      if (ftype >= 0) H5Tclose(ftype);
      if (dcpl >= 0) H5Pclose(dcpl);
      if (dset >= 0) H5Dclose(dset);
      if (fid >= 0) H5Fclose(fid);
    } H5E_END_TRY;
  }
};

#endif // NCXX_MT_DECOMPRESS_SUPPORTED

} // namespace

/////////////////////////////////////////////////
// settings from the environment

bool NcxxMtDecompress::isEnabled()
{
#if NCXX_MT_DECOMPRESS_SUPPORTED
  static const bool enabled = _envBool("NCXX_MT_DECOMPRESS", false);
  return enabled;
#else
  return false;
#endif
}

bool NcxxMtDecompress::getDebug()
{
  static const bool debug = _envBool("NCXX_MT_DECOMPRESS_DEBUG", false);
  return debug;
}

/////////////////////////////////////////////////
// read a hyperslab

int NcxxMtDecompress::readVara(int ncid, int varid,
                               const size_t *start, const size_t *count,
                               int memType, void *buf,
                               string &reason,
                               int nThreads /* = 0 */,
                               size_t minBytes /* = 262144 */)
{

  reason.clear();

#if !NCXX_MT_DECOMPRESS_SUPPORTED

  reason = "HDF5 1.10.5 or later is required";
  return 1;

#else

  double t0 = _now();

  // the variable, as netCDF sees it

  nc_type varType;
  int ndims;
  if (nc_inq_var(ncid, varid, NULL, &varType, &ndims, NULL, NULL)) {
    reason = "nc_inq_var failed";
    return 1;
  }
  if (varType != memType) {
    reason = "memory type differs from the variable type";
    return 1;
  }
  hid_t nativeType = _nativeType(varType);
  if (nativeType < 0) {
    reason = "unsupported type";
    return 1;
  }
  if (ndims < 1) {
    reason = "scalar variable";
    return 1;
  }
  size_t esize = 0;
  nc_inq_type(ncid, varType, NULL, &esize);

  size_t nelem = 1;
  for (int ii = 0; ii < ndims; ii++) {
    nelem *= count[ii];
  }
  if (nelem == 0) {
    reason = "empty request";
    return 1;
  }
  if (nelem * esize < minBytes) {
    reason = "request smaller than minBytes";
    return 1;
  }

  // file format and mode: only netCDF-4 files open read-only, so that
  // everything netCDF knows is already in the file

  int format = 0, mode = 0;
  if (nc_inq_format_extended(ncid, &format, &mode) ||
      format != NC_FORMATX_NC4 || (mode & NC_WRITE)) {
    reason = "not a netCDF-4 file open read-only";
    return 1;
  }

  // storage and filters, as netCDF sees them

  int storage = 0;
  if (nc_inq_var_chunking(ncid, varid, &storage, NULL) ||
      storage != NC_CHUNKED) {
    reason = "not chunked";
    return 1;
  }
  int shuffle = 0, deflate = 0, level = 0;
  if (nc_inq_var_deflate(ncid, varid, &shuffle, &deflate, &level) ||
      !deflate) {
    reason = "not deflated";
    return 1;
  }

  // HDF5 dataset path: group path, then the variable name, with
  // netCDF's prefix for a variable named like a dimension that it
  // is not the coordinate of

  size_t plen = 0;
  if (nc_inq_path(ncid, &plen, NULL)) {
    reason = "nc_inq_path failed";
    return 1;
  }
  string path(plen, '\0');
  nc_inq_path(ncid, NULL, &path[0]);
  size_t glen = 0;
  if (nc_inq_grpname_full(ncid, &glen, NULL)) {
    reason = "nc_inq_grpname_full failed";
    return 1;
  }
  string grp(glen, '\0');
  nc_inq_grpname_full(ncid, NULL, &grp[0]);
  char varName[NC_MAX_NAME + 1];
  nc_inq_varname(ncid, varid, varName);
  string dsPath = (grp == "/" ? string("") : grp) + "/";

  H5Handles h5;
  int iret = 0;
  Layout lay;
  size_t nAllocated = 0, nFill = 0, bytesStored = 0;
  vector<ChunkTask *> tasks;

  H5E_BEGIN_TRY {

    h5.fid = H5Fopen(path.c_str(), H5F_ACC_RDONLY, H5P_DEFAULT);
    if (h5.fid < 0) {
      reason = "H5Fopen failed: " + path;
      iret = 1;
    }

    if (iret == 0) {
      string prefixed = dsPath + "_nc4_non_coord_" + varName;
      if (H5Lexists(h5.fid, prefixed.c_str(), H5P_DEFAULT) > 0) {
        dsPath = prefixed;
      } else {
        dsPath += varName;
      }
      h5.dset = H5Dopen2(h5.fid, dsPath.c_str(), H5P_DEFAULT);
      if (h5.dset < 0) {
        reason = "H5Dopen2 failed: " + dsPath;
        iret = 1;
      }
    }

    // type and byte order must match native memory

    if (iret == 0) {
      h5.ftype = H5Dget_type(h5.dset);
      if (h5.ftype < 0 || H5Tequal(h5.ftype, nativeType) <= 0) {
        reason = "stored type is not native";
        iret = 1;
      }
    }

    // the request must lie inside the dataset's extent

    if (iret == 0) {
      h5.space = H5Dget_space(h5.dset);
      if (h5.space < 0 ||
          H5Sget_simple_extent_ndims(h5.space) != ndims) {
        reason = "dataset rank differs";
        iret = 1;
      } else {
        vector<hsize_t> extent(ndims);
        H5Sget_simple_extent_dims(h5.space, extent.data(), NULL);
        for (int ii = 0; ii < ndims; ii++) {
          if (start[ii] + count[ii] > extent[ii]) {
            reason = "request beyond the dataset extent";
            iret = 1;
          }
        }
      }
    }

    // chunking, filters and fill value

    if (iret == 0) {
      h5.dcpl = H5Dget_create_plist(h5.dset);
      vector<hsize_t> chunk(ndims);
      if (h5.dcpl < 0 || H5Pget_layout(h5.dcpl) != H5D_CHUNKED ||
          H5Pget_chunk(h5.dcpl, ndims, chunk.data()) != ndims) {
        reason = "dataset is not chunked";
        iret = 1;
      } else {
        lay.nd = ndims;
        lay.esize = esize;
        lay.start.assign(start, start + ndims);
        lay.count.assign(count, count + ndims);
        lay.chunk.assign(chunk.begin(), chunk.end());
        lay.chunkBytes = esize;
        for (int ii = 0; ii < ndims; ii++) {
          lay.chunkBytes *= chunk[ii];
        }
        lay.out = (uint8_t *) buf;
      }
    }

    if (iret == 0) {
      int nf = H5Pget_nfilters(h5.dcpl);
      for (int ii = 0; ii < nf && iret == 0; ii++) {
        unsigned int flags = 0;
        size_t nelems = 0;
        char fname[64];
        H5Z_filter_t id = H5Pget_filter2(h5.dcpl, ii, &flags, &nelems,
                                         NULL, sizeof(fname), fname, NULL);
        if (id == H5Z_FILTER_SHUFFLE && lay.deflateIndex < 0 &&
            lay.shuffleIndex < 0) {
          lay.shuffle = true;
          lay.shuffleIndex = ii;
        } else if (id == H5Z_FILTER_DEFLATE && lay.deflateIndex < 0) {
          lay.deflateIndex = ii;
        } else {
          reason = "unsupported filter pipeline";
          iret = 1;
        }
      }
      if (iret == 0 && lay.deflateIndex < 0) {
        reason = "no deflate filter";
        iret = 1;
      }
    }

    H5D_fill_time_t fillTime = H5D_FILL_TIME_IFSET;
    H5D_fill_value_t fillStatus = H5D_FILL_VALUE_UNDEFINED;
    if (iret == 0) {
      lay.fill.assign(esize, 0);
      H5Pget_fill_time(h5.dcpl, &fillTime);
      H5Pfill_value_defined(h5.dcpl, &fillStatus);
      if (fillStatus != H5D_FILL_VALUE_UNDEFINED) {
        if (H5Pget_fill_value(h5.dcpl, nativeType, lay.fill.data()) < 0) {
          reason = "H5Pget_fill_value failed";
          iret = 1;
        }
      }
    }

    // list the chunks the request covers, with their storage

    if (iret == 0) {
      vector<size_t> first(ndims), nPerDim(ndims);
      size_t total = 1;
      for (int ii = 0; ii < ndims; ii++) {
        first[ii] = start[ii] / lay.chunk[ii];
        size_t last = (start[ii] + count[ii] - 1) / lay.chunk[ii];
        nPerDim[ii] = last - first[ii] + 1;
        total *= nPerDim[ii];
      }
      tasks.reserve(total);
      for (size_t ic = 0; ic < total && iret == 0; ic++) {
        ChunkTask *task = new ChunkTask;
        tasks.push_back(task);
        task->offset.resize(ndims);
        size_t rem = ic;
        for (int ii = ndims - 1; ii >= 0; ii--) {
          task->offset[ii] = (first[ii] + rem % nPerDim[ii]) * lay.chunk[ii];
          rem /= nPerDim[ii];
        }
        unsigned filterMask = 0;
        haddr_t addr = HADDR_UNDEF;
        hsize_t size = 0;
        if (H5Dget_chunk_info_by_coord(h5.dset, task->offset.data(),
                                       &filterMask, &addr, &size) < 0) {
          reason = "H5Dget_chunk_info_by_coord failed";
          iret = 1;
        } else if (addr == HADDR_UNDEF || size == 0) {
          task->allocated = false;
          nFill++;
        } else {
          task->filterMask = filterMask;
          task->stored.resize(size);
          nAllocated++;
        }
      }
      // unwritten chunks read as the fill value, unless the
      // fill value is undefined or never written: leave those to HDF5
      if (iret == 0 && nFill > 0 &&
          (fillStatus == H5D_FILL_VALUE_UNDEFINED ||
           fillTime == H5D_FILL_TIME_NEVER)) {
        reason = "unwritten chunks without a defined fill value";
        iret = 1;
      }
    }

  } H5E_END_TRY;

  if (iret) {
    for (ChunkTask *task : tasks) {
      delete task;
    }
    return iret;
  }

  // the pipeline: this thread reads the stored chunks, the workers
  // inflate them and copy them out

  if (nThreads <= 0) {
    nThreads = NcxxMtCompress::getNThreads();
  }
  nThreads = (int) min((size_t) nThreads, max((size_t) 1, tasks.size()));

  mutex mtx;
  condition_variable cvTodo, cvDone;
  deque<ChunkTask *> todo;
  size_t nDone = 0;
  bool stop = false;
  bool failed = false;
  string failReason;

  auto worker = [&]() {
    while (true) {
      ChunkTask *task = NULL;
      {
        unique_lock<mutex> lock(mtx);
        cvTodo.wait(lock, [&] { return stop || !todo.empty(); });
        if (todo.empty()) {
          return;
        }
        task = todo.front();
        todo.pop_front();
      }
      _decompressChunk(lay, *task);
      task->stored.clear();
      task->stored.shrink_to_fit();
      {
        lock_guard<mutex> lock(mtx);
        if (!task->ok && !failed) {
          failed = true;
          failReason = task->err;
        }
        nDone++;
      }
      cvDone.notify_one();
    }
  };

  vector<thread> pool;
  for (int ii = 0; ii < nThreads; ii++) {
    pool.emplace_back(worker);
  }

  size_t cap = (size_t) max(2, 4 * nThreads);
  double tRead = 0.0;
  for (size_t it = 0; it < tasks.size(); it++) {
    ChunkTask *task = tasks[it];
    // wait for room in the queue
    {
      unique_lock<mutex> lock(mtx);
      cvDone.wait(lock, [&] { return failed || (it - nDone) < cap; });
      if (failed) {
        break;
      }
    }
    if (task->allocated) {
      double tr = _now();
      uint32_t mask = 0;
      herr_t hret;
      H5E_BEGIN_TRY {
        hret = H5Dread_chunk(h5.dset, H5P_DEFAULT, task->offset.data(),
                             &mask, task->stored.data());
      } H5E_END_TRY;
      tRead += _now() - tr;
      if (hret < 0) {
        lock_guard<mutex> lock(mtx);
        failed = true;
        failReason = "H5Dread_chunk failed";
        break;
      }
      task->filterMask = mask;
      bytesStored += task->stored.size();
    }
    {
      lock_guard<mutex> lock(mtx);
      todo.push_back(task);
    }
    cvTodo.notify_one();
  }

  {
    lock_guard<mutex> lock(mtx);
    stop = true;
  }
  cvTodo.notify_all();
  for (auto &th : pool) {
    th.join();
  }
  for (ChunkTask *task : tasks) {
    delete task;
  }

  if (failed) {
    reason = failReason + ", dataset " + dsPath;
    return 1;
  }

  if (getDebug()) {
    fprintf(stderr,
            "NcxxMtDecompress: %-30s chunks %5zu (fill %zu)  stored %10zu  "
            "out %10zu  threads %d  h5read %.3f s  total %.3f s\n",
            dsPath.c_str(), nAllocated + nFill, nFill, bytesStored,
            nelem * esize, nThreads, tRead, _now() - t0);
  }

  return 0;

#endif

}
