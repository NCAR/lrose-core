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
// NcxxMtCompress.cc
//
// Multi-threaded compression of netCDF-4 files - see NcxxMtCompress.hh
//
/////////////////////////////////////////////////////////////////////////

#include <Ncxx/NcxxMtCompress.hh>

#include <netcdf.h>
#include <hdf5.h>
#include <zlib.h>

#include <algorithm>
#include <atomic>
#include <cerrno>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <iostream>
#include <map>
#include <mutex>
#include <set>
#include <sstream>
#include <thread>
#include <strings.h>
#include <unistd.h>

using namespace std;

#if H5_VERSION_GE(1,10,3)
#define NCXX_MT_COMPRESS_SUPPORTED 1
#else
#define NCXX_MT_COMPRESS_SUPPORTED 0
#endif

namespace {

/////////////////////////////////////////////////
// environment helpers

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

int _envInt(const char *name, int defaultVal)
{
  const char *str = getenv(name);
  if (str == NULL) {
    return defaultVal;
  }
  char *end = NULL;
  long val = strtol(str, &end, 10);
  if (end == str || val < 0) {
    return defaultVal;
  }
  return (int) val;
}

double _now()
{
  return chrono::duration<double>
    (chrono::steady_clock::now().time_since_epoch()).count();
}

string _ncErr(const string &what, int iret)
{
  return what + ": " + nc_strerror(iret);
}

/////////////////////////////////////////////////
// HDF5 shuffle filter, byte for byte as H5Z_filter_shuffle

void _shuffle(const uint8_t *in, uint8_t *out, size_t nelem, size_t esize)
{
  if (esize <= 1) {
    memcpy(out, in, nelem * esize);
    return;
  }
  for (size_t ii = 0; ii < nelem; ii++) {
    for (size_t jj = 0; jj < esize; jj++) {
      out[jj * nelem + ii] = in[ii * esize + jj];
    }
  }
}

/////////////////////////////////////////////////
// a variable copied with direct chunk writes

struct FastVar {
  string fullName;          // "/grp/var", for messages
  string h5Path;            // HDF5 dataset path
  int srcGrp = -1;
  int srcVar = -1;
  int dstGrp = -1;
  int dstVar = -1;
  size_t esize = 0;         // bytes per element
  vector<size_t> dimLen;    // dimension lengths
  vector<size_t> chunk;     // chunk shape in the output file
  vector<uint8_t> fill;     // pad value for edge chunks, one element
  bool shuffle = false;     // shuffle filter in the output pipeline
  int level = 4;            // deflate level
  uint32_t filterMask = 0;  // all filters applied
  hid_t dset = -1;
  // statistics
  size_t nChunks = 0;
  size_t bytesIn = 0;
  size_t bytesOut = 0;
  double tStart = 0.0;
  double tEnd = 0.0;
};

// a variable copied through netCDF

struct SlowVar {
  string fullName;
  int srcGrp = -1;
  int srcVar = -1;
  int dstGrp = -1;
  int dstVar = -1;
};

// state for one compressFile() call

struct Context {
  int srcId = -1;
  int dstId = -1;
  map<int, int> dimMap;      // source dimid -> destination dimid
  bool compressAll = false;
  set<string> wanted;
  size_t minBytes = 65536;
  int level = 4;
  bool shuffle = false;
  vector<FastVar> fast;
  vector<SlowVar> slow;
  string err;
};

/////////////////////////////////////////////////
// type helpers

bool _isFastType(nc_type type)
{
  switch (type) {
    case NC_BYTE:
    case NC_UBYTE:
    case NC_SHORT:
    case NC_USHORT:
    case NC_INT:
    case NC_UINT:
    case NC_INT64:
    case NC_UINT64:
    case NC_FLOAT:
    case NC_DOUBLE:
      return true;
    default:
      return false;
  }
}

bool _hostIsLittleEndian()
{
  uint16_t val = 1;
  uint8_t first;
  memcpy(&first, &val, 1);
  return first == 1;
}

/////////////////////////////////////////////////
// copy all attributes of a variable (or NC_GLOBAL)

int _copyAtts(Context &ctx, int srcGrp, int srcVar,
              int dstGrp, int dstVar, const string &label)
{
  int natts = 0;
  int iret = nc_inq_varnatts(srcGrp, srcVar, &natts);
  if (iret != NC_NOERR) {
    ctx.err = _ncErr("nc_inq_varnatts, " + label, iret);
    return -1;
  }
  for (int ii = 0; ii < natts; ii++) {
    char name[NC_MAX_NAME + 1];
    if ((iret = nc_inq_attname(srcGrp, srcVar, ii, name)) != NC_NOERR) {
      ctx.err = _ncErr("nc_inq_attname, " + label, iret);
      return -1;
    }
    if ((iret = nc_copy_att(srcGrp, srcVar, name, dstGrp, dstVar))
        != NC_NOERR) {
      ctx.err = _ncErr("nc_copy_att, " + label + ", " + name, iret);
      return -1;
    }
  }
  return 0;
}

/////////////////////////////////////////////////
// define a group in the destination: dimensions, attributes,
// variables, then the subgroups, recursively

int _defineGroup(Context &ctx, int srcGrp, int dstGrp, const string &path)
{

  int iret;

  // user-defined types are not supported

  int ntypes = 0;
  if ((iret = nc_inq_typeids(srcGrp, &ntypes, NULL)) != NC_NOERR) {
    ctx.err = _ncErr("nc_inq_typeids, group " + path, iret);
    return -1;
  }
  if (ntypes > 0) {
    ctx.err = "user-defined types are not supported, group " + path;
    return -1;
  }

  // dimensions defined in this group, in creation order

  int ndims = 0;
  nc_inq_dimids(srcGrp, &ndims, NULL, 0);
  vector<int> dimIds(ndims);
  if (ndims > 0) {
    nc_inq_dimids(srcGrp, &ndims, dimIds.data(), 0);
  }
  sort(dimIds.begin(), dimIds.end());

  int nunlim = 0;
  nc_inq_unlimdims(srcGrp, &nunlim, NULL);
  vector<int> unlimIds(nunlim);
  if (nunlim > 0) {
    nc_inq_unlimdims(srcGrp, &nunlim, unlimIds.data());
  }
  set<int> unlimSet(unlimIds.begin(), unlimIds.end());
  set<string> dimNamesHere;

  for (int srcDim : dimIds) {
    char name[NC_MAX_NAME + 1];
    size_t len = 0;
    if ((iret = nc_inq_dim(srcGrp, srcDim, name, &len)) != NC_NOERR) {
      ctx.err = _ncErr("nc_inq_dim, group " + path, iret);
      return -1;
    }
    bool isUnlim = (unlimSet.count(srcDim) > 0);
    int dstDim = -1;
    if ((iret = nc_def_dim(dstGrp, name, isUnlim ? NC_UNLIMITED : len,
                           &dstDim)) != NC_NOERR) {
      ctx.err = _ncErr("nc_def_dim, " + path + name, iret);
      return -1;
    }
    ctx.dimMap[srcDim] = dstDim;
    dimNamesHere.insert(name);
  }

  // group attributes

  if (_copyAtts(ctx, srcGrp, NC_GLOBAL, dstGrp, NC_GLOBAL,
                "group " + path)) {
    return -1;
  }

  // variables, in creation order

  int nvars = 0;
  nc_inq_varids(srcGrp, &nvars, NULL);
  vector<int> varIds(nvars);
  if (nvars > 0) {
    nc_inq_varids(srcGrp, &nvars, varIds.data());
  }
  sort(varIds.begin(), varIds.end());

  int hostEndian = _hostIsLittleEndian() ? NC_ENDIAN_LITTLE : NC_ENDIAN_BIG;

  for (int srcVar : varIds) {

    char name[NC_MAX_NAME + 1];
    nc_type type;
    int nd = 0;
    int srcDims[NC_MAX_VAR_DIMS];
    int natts = 0;
    if ((iret = nc_inq_var(srcGrp, srcVar, name, &type, &nd,
                           srcDims, &natts)) != NC_NOERR) {
      ctx.err = _ncErr("nc_inq_var, group " + path, iret);
      return -1;
    }
    string fullName = path + name;

    // map the dimensions, and find the size

    vector<int> dstDims(nd);
    vector<size_t> dimLen(nd);
    bool hasUnlim = false;
    size_t nelem = 1;
    for (int ii = 0; ii < nd; ii++) {
      auto it = ctx.dimMap.find(srcDims[ii]);
      if (it == ctx.dimMap.end()) {
        ctx.err = "dimension not found for variable " + fullName;
        return -1;
      }
      dstDims[ii] = it->second;
      nc_inq_dimlen(srcGrp, srcDims[ii], &dimLen[ii]);
      nelem *= dimLen[ii];
      // unlimited dims may be defined in an ancestor group
      int nu = 0;
      int grp = srcGrp;
      while (true) {
        nc_inq_unlimdims(grp, &nu, NULL);
        if (nu > 0) {
          vector<int> ids(nu);
          nc_inq_unlimdims(grp, &nu, ids.data());
          if (find(ids.begin(), ids.end(), srcDims[ii]) != ids.end()) {
            hasUnlim = true;
          }
        }
        int parent = -1;
        if (nc_inq_grp_parent(grp, &parent) != NC_NOERR) {
          break;
        }
        grp = parent;
      }
    }

    size_t esize = 0;
    nc_inq_type(srcGrp, type, NULL, &esize);
    size_t nbytes = nelem * esize;

    // current storage and filters on the source variable

    int storage = NC_CONTIGUOUS;
    vector<size_t> chunks(nd > 0 ? nd : 1);
    if (nd > 0) {
      nc_inq_var_chunking(srcGrp, srcVar, &storage, chunks.data());
    }
    int srcShuffle = 0, srcDeflate = 0, srcLevel = 0;
    nc_inq_var_deflate(srcGrp, srcVar, &srcShuffle, &srcDeflate, &srcLevel);
    int fletcher = 0;
    nc_inq_var_fletcher32(srcGrp, srcVar, &fletcher);
    int endian = NC_ENDIAN_NATIVE;
    bool numeric = _isFastType(type);
    if (numeric) {
      nc_inq_var_endian(srcGrp, srcVar, &endian);
    }
    int noFill = 0;
    if (numeric) {
      vector<uint8_t> fillBuf(esize > 0 ? esize : 8);
      nc_inq_var_fill(srcGrp, srcVar, &noFill, fillBuf.data());
    }

    // is it to be compressed?

    bool wanted = false;
    if (ctx.compressAll) {
      wanted = numeric && nbytes >= ctx.minBytes;
    } else {
      wanted = (ctx.wanted.count(fullName) > 0);
    }
    if (srcDeflate) {
      // already compressed by the writer - copy it as it is
      wanted = false;
    }
    bool isFast = (wanted && numeric && nd > 0 && nbytes > 0 &&
                   !hasUnlim && !fletcher &&
                   (endian == NC_ENDIAN_NATIVE || endian == hostEndian));
    // a wanted variable that can't take the fast path (for example
    // one with an unlimited dimension) is defined with deflate and
    // copied through netCDF, single-threaded

    // define the variable

    int dstVar = -1;
    if ((iret = nc_def_var(dstGrp, name, type, nd,
                           nd > 0 ? dstDims.data() : NULL,
                           &dstVar)) != NC_NOERR) {
      ctx.err = _ncErr("nc_def_var, " + fullName, iret);
      return -1;
    }

    // storage

    if (nd > 0) {
      if (storage == NC_CHUNKED) {
        if ((iret = nc_def_var_chunking(dstGrp, dstVar, NC_CHUNKED,
                                        chunks.data())) != NC_NOERR) {
          ctx.err = _ncErr("nc_def_var_chunking, " + fullName, iret);
          return -1;
        }
      } else if (storage == NC_CONTIGUOUS && !wanted) {
        if ((iret = nc_def_var_chunking(dstGrp, dstVar, NC_CONTIGUOUS,
                                        NULL)) != NC_NOERR) {
          ctx.err = _ncErr("nc_def_var_chunking, " + fullName, iret);
          return -1;
        }
      }
#ifdef NC_COMPACT
      else if (storage == NC_COMPACT && !wanted) {
        if ((iret = nc_def_var_chunking(dstGrp, dstVar, NC_COMPACT,
                                        NULL)) != NC_NOERR) {
          ctx.err = _ncErr("nc_def_var_chunking, " + fullName, iret);
          return -1;
        }
      }
#endif
    }

    // filters

    if (srcDeflate) {
      iret = nc_def_var_deflate(dstGrp, dstVar, srcShuffle, 1, srcLevel);
    } else if (wanted) {
      iret = nc_def_var_deflate(dstGrp, dstVar, ctx.shuffle ? 1 : 0,
                                1, ctx.level);
    } else if (srcShuffle) {
      iret = nc_def_var_deflate(dstGrp, dstVar, 1, 0, 0);
    } else {
      iret = NC_NOERR;
    }
    if (iret != NC_NOERR) {
      ctx.err = _ncErr("nc_def_var_deflate, " + fullName, iret);
      return -1;
    }
    if (fletcher) {
      if ((iret = nc_def_var_fletcher32(dstGrp, dstVar, 1)) != NC_NOERR) {
        ctx.err = _ncErr("nc_def_var_fletcher32, " + fullName, iret);
        return -1;
      }
    }
    if (numeric && endian != NC_ENDIAN_NATIVE && endian != hostEndian) {
      if ((iret = nc_def_var_endian(dstGrp, dstVar, endian)) != NC_NOERR) {
        ctx.err = _ncErr("nc_def_var_endian, " + fullName, iret);
        return -1;
      }
    }
    if (numeric && noFill) {
      if ((iret = nc_def_var_fill(dstGrp, dstVar, 1, NULL)) != NC_NOERR) {
        ctx.err = _ncErr("nc_def_var_fill, " + fullName, iret);
        return -1;
      }
    }

    // attributes, including _FillValue

    if (_copyAtts(ctx, srcGrp, srcVar, dstGrp, dstVar, fullName)) {
      return -1;
    }

    // record

    if (isFast) {
      FastVar fv;
      fv.fullName = fullName;
      // netCDF names a variable that has the name of a dimension in
      // its group, but is not that dimension's coordinate variable,
      // with a prefix in HDF5
      bool isCoordVar = false;
      if (nd == 1) {
        char dname[NC_MAX_NAME + 1];
        nc_inq_dimname(srcGrp, srcDims[0], dname);
        isCoordVar = (strcmp(dname, name) == 0);
      }
      string h5Name = name;
      if (!isCoordVar && dimNamesHere.count(name) > 0) {
        h5Name = string("_nc4_non_coord_") + name;
      }
      fv.h5Path = path + h5Name;
      fv.srcGrp = srcGrp;
      fv.srcVar = srcVar;
      fv.dstGrp = dstGrp;
      fv.dstVar = dstVar;
      fv.esize = esize;
      fv.dimLen = dimLen;
      fv.level = ctx.level;
      ctx.fast.push_back(fv);
    } else {
      SlowVar sv;
      sv.fullName = fullName;
      sv.srcGrp = srcGrp;
      sv.srcVar = srcVar;
      sv.dstGrp = dstGrp;
      sv.dstVar = dstVar;
      ctx.slow.push_back(sv);
    }

  } // srcVar

  // subgroups, in creation order

  int ngrps = 0;
  nc_inq_grps(srcGrp, &ngrps, NULL);
  vector<int> grpIds(ngrps);
  if (ngrps > 0) {
    nc_inq_grps(srcGrp, &ngrps, grpIds.data());
  }
  sort(grpIds.begin(), grpIds.end());
  for (int srcSub : grpIds) {
    char name[NC_MAX_NAME + 1];
    nc_inq_grpname(srcSub, name);
    int dstSub = -1;
    if ((iret = nc_def_grp(dstGrp, name, &dstSub)) != NC_NOERR) {
      ctx.err = _ncErr("nc_def_grp, " + path + name, iret);
      return -1;
    }
    if (_defineGroup(ctx, srcSub, dstSub, path + name + "/")) {
      return -1;
    }
  }

  return 0;

}

/////////////////////////////////////////////////
// copy a variable's data through netCDF

int _copySlowVar(Context &ctx, const SlowVar &sv)
{

  int iret;
  nc_type type;
  int nd = 0;
  int dims[NC_MAX_VAR_DIMS];
  if ((iret = nc_inq_var(sv.srcGrp, sv.srcVar, NULL, &type, &nd,
                         dims, NULL)) != NC_NOERR) {
    ctx.err = _ncErr("nc_inq_var, " + sv.fullName, iret);
    return -1;
  }
  size_t esize = 0;
  nc_inq_type(sv.srcGrp, type, NULL, &esize);

  // scalar

  if (nd == 0) {
    vector<uint8_t> buf(esize);
    if ((iret = nc_get_var(sv.srcGrp, sv.srcVar, buf.data())) != NC_NOERR) {
      ctx.err = _ncErr("nc_get_var, " + sv.fullName, iret);
      return -1;
    }
    iret = nc_put_var(sv.dstGrp, sv.dstVar, buf.data());
    if (type == NC_STRING) {
      nc_free_string(1, (char **) buf.data());
    }
    if (iret != NC_NOERR) {
      ctx.err = _ncErr("nc_put_var, " + sv.fullName, iret);
      return -1;
    }
    return 0;
  }

  // current lengths, including unlimited dimensions

  vector<size_t> len(nd);
  size_t nelem = 1;
  for (int ii = 0; ii < nd; ii++) {
    nc_inq_dimlen(sv.srcGrp, dims[ii], &len[ii]);
    nelem *= len[ii];
  }
  if (nelem == 0) {
    return 0;
  }

  // copy in slabs along the first dimension, to bound memory use

  size_t nelemSlab = nelem / len[0];
  const size_t maxBytes = 64 * 1024 * 1024;
  size_t nSlab = max<size_t>(1, maxBytes / max<size_t>(1, nelemSlab * esize));
  nSlab = min(nSlab, len[0]);
  vector<uint8_t> buf(nSlab * nelemSlab * esize);

  vector<size_t> start(nd, 0), count(len);
  for (size_t i0 = 0; i0 < len[0]; i0 += nSlab) {
    start[0] = i0;
    count[0] = min(nSlab, len[0] - i0);
    if ((iret = nc_get_vara(sv.srcGrp, sv.srcVar, start.data(),
                            count.data(), buf.data())) != NC_NOERR) {
      ctx.err = _ncErr("nc_get_vara, " + sv.fullName, iret);
      return -1;
    }
    iret = nc_put_vara(sv.dstGrp, sv.dstVar, start.data(),
                       count.data(), buf.data());
    if (type == NC_STRING) {
      nc_free_string(count[0] * nelemSlab, (char **) buf.data());
    }
    if (iret != NC_NOERR) {
      ctx.err = _ncErr("nc_put_vara, " + sv.fullName, iret);
      return -1;
    }
  }

  return 0;

}

#if NCXX_MT_COMPRESS_SUPPORTED

/////////////////////////////////////////////////
// the work for one chunk

struct ChunkTask {
  size_t varIndex = 0;
  vector<hsize_t> offset;     // element offset of the chunk
  vector<size_t> count;       // elements in the chunk inside the array
  bool isEdge = false;
  vector<uint8_t> raw;        // data read from the source (count)
  vector<uint8_t> out;        // compressed chunk
  bool ok = true;
  string err;
};

// pad, shuffle and deflate one chunk - no library state, so any
// number of these can run at once

void _compressChunk(const FastVar &fv, ChunkTask &task)
{

  size_t nd = fv.chunk.size();
  size_t nelemChunk = 1;
  for (size_t ii = 0; ii < nd; ii++) {
    nelemChunk *= fv.chunk[ii];
  }
  size_t nbytes = nelemChunk * fv.esize;

  // build the full-size chunk: edge chunks are stored at full size,
  // the part outside the array padded with the fill value

  vector<uint8_t> full;
  const uint8_t *src = task.raw.data();
  if (task.isEdge) {
    full.resize(nbytes);
    for (size_t ii = 0; ii < nelemChunk; ii++) {
      memcpy(full.data() + ii * fv.esize, fv.fill.data(), fv.esize);
    }
    // copy rows along the last dimension
    size_t nLast = task.count[nd - 1];
    size_t nRows = 1;
    for (size_t ii = 0; ii + 1 < nd; ii++) {
      nRows *= task.count[ii];
    }
    vector<size_t> idx(nd, 0);
    for (size_t row = 0; row < nRows; row++) {
      // index of this row in the chunk
      size_t rem = row;
      for (int ii = (int) nd - 2; ii >= 0; ii--) {
        idx[ii] = rem % task.count[ii];
        rem /= task.count[ii];
      }
      size_t chunkOff = 0;
      for (size_t ii = 0; ii + 1 < nd; ii++) {
        chunkOff = chunkOff * fv.chunk[ii] + idx[ii];
      }
      chunkOff *= fv.chunk[nd - 1];
      memcpy(full.data() + chunkOff * fv.esize,
             src + row * nLast * fv.esize, nLast * fv.esize);
    }
    src = full.data();
  }

  // shuffle

  vector<uint8_t> shuf;
  if (fv.shuffle && fv.esize > 1) {
    shuf.resize(nbytes);
    _shuffle(src, shuf.data(), nelemChunk, fv.esize);
    src = shuf.data();
  }

  // deflate, as the HDF5 deflate filter does

  uLongf clen = compressBound(nbytes);
  task.out.resize(clen);
  int zret = compress2(task.out.data(), &clen, src, nbytes, fv.level);
  if (zret != Z_OK) {
    task.ok = false;
    task.err = "compress2 failed, variable " + fv.fullName;
    task.out.clear();
    return;
  }
  task.out.resize(clen);
  task.raw.clear();
  task.raw.shrink_to_fit();

}

/////////////////////////////////////////////////
// check a dataset's filter pipeline: deflate, with or without
// shuffle before it, and nothing else

int _checkFilters(Context &ctx, FastVar &fv)
{
  hid_t plist = H5Dget_create_plist(fv.dset);
  if (plist < 0) {
    ctx.err = "H5Dget_create_plist failed, " + fv.fullName;
    return -1;
  }
  int nfilters = H5Pget_nfilters(plist);
  bool ok = true;
  bool hasShuffle = false;
  bool hasDeflate = false;
  for (int ii = 0; ii < nfilters; ii++) {
    unsigned int flags = 0;
    size_t nelmts = 8;
    unsigned int cdValues[8];
    char fname[64];
    unsigned int config = 0;
    H5Z_filter_t id = H5Pget_filter2(plist, ii, &flags, &nelmts, cdValues,
                                     sizeof(fname), fname, &config);
    if (id == H5Z_FILTER_SHUFFLE && ii == 0) {
      hasShuffle = true;
    } else if (id == H5Z_FILTER_DEFLATE && ii == nfilters - 1) {
      hasDeflate = true;
      if (nelmts > 0) {
        fv.level = (int) cdValues[0];
      }
    } else {
      ok = false;
    }
  }
  // the chunk shape in the file
  int rank = H5Pget_chunk(plist, 0, NULL);
  vector<hsize_t> dims(rank > 0 ? rank : 1);
  if (rank > 0) {
    H5Pget_chunk(plist, rank, dims.data());
  }
  H5Pclose(plist);
  if (!ok || !hasDeflate) {
    ctx.err = "unexpected filter pipeline, variable " + fv.fullName;
    return -1;
  }
  if (rank != (int) fv.chunk.size()) {
    ctx.err = "unexpected chunk rank, variable " + fv.fullName;
    return -1;
  }
  for (int ii = 0; ii < rank; ii++) {
    if (dims[ii] != fv.chunk[ii]) {
      ctx.err = "unexpected chunk shape, variable " + fv.fullName;
      return -1;
    }
  }
  fv.shuffle = hasShuffle;
  fv.filterMask = 0;
  return 0;
}

/////////////////////////////////////////////////
// compress and write the fast variables, with a bounded pipeline:
// the calling thread reads chunks from the source with netCDF and
// writes finished chunks with HDF5; the worker threads compress

int _writeFastVars(Context &ctx, const string &dstTmpPath,
                   int nThreads, bool debug)
{

  if (ctx.fast.empty()) {
    return 0;
  }

  hid_t fid = H5Fopen(dstTmpPath.c_str(), H5F_ACC_RDWR, H5P_DEFAULT);
  if (fid < 0) {
    ctx.err = "H5Fopen failed: " + dstTmpPath;
    return -1;
  }

  int iret = 0;
  for (auto &fv : ctx.fast) {
    fv.dset = H5Dopen2(fid, fv.h5Path.c_str(), H5P_DEFAULT);
    if (fv.dset < 0) {
      ctx.err = "H5Dopen2 failed: " + fv.h5Path;
      iret = -1;
      break;
    }
    if (_checkFilters(ctx, fv)) {
      iret = -1;
      break;
    }
  }

  // list the chunks of all the variables

  struct ChunkRef {
    size_t varIndex;
    vector<hsize_t> offset;
  };
  vector<ChunkRef> refs;
  if (iret == 0) {
    for (size_t iv = 0; iv < ctx.fast.size(); iv++) {
      FastVar &fv = ctx.fast[iv];
      size_t nd = fv.dimLen.size();
      vector<size_t> nPerDim(nd);
      size_t total = 1;
      for (size_t ii = 0; ii < nd; ii++) {
        nPerDim[ii] = (fv.dimLen[ii] + fv.chunk[ii] - 1) / fv.chunk[ii];
        total *= nPerDim[ii];
      }
      fv.nChunks = total;
      vector<size_t> idx(nd, 0);
      for (size_t ic = 0; ic < total; ic++) {
        size_t rem = ic;
        for (int ii = (int) nd - 1; ii >= 0; ii--) {
          idx[ii] = rem % nPerDim[ii];
          rem /= nPerDim[ii];
        }
        ChunkRef ref;
        ref.varIndex = iv;
        ref.offset.resize(nd);
        for (size_t ii = 0; ii < nd; ii++) {
          ref.offset[ii] = idx[ii] * fv.chunk[ii];
        }
        refs.push_back(ref);
      }
    }
  }

  // the pipeline

  mutex mtx;
  condition_variable cvTodo, cvDone;
  deque<ChunkTask *> todo, done;
  bool stop = false;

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
      _compressChunk(ctx.fast[task->varIndex], *task);
      {
        lock_guard<mutex> lock(mtx);
        done.push_back(task);
      }
      cvDone.notify_one();
    }
  };

  vector<thread> pool;
  if (iret == 0) {
    for (int ii = 0; ii < nThreads; ii++) {
      pool.emplace_back(worker);
    }
  }

  size_t cap = (size_t) max(2, 4 * nThreads);
  size_t nextRead = 0;
  size_t nWritten = 0;
  size_t inFlight = 0;

  while (iret == 0 && nWritten < refs.size()) {

    // read chunks from the source, up to the queue limit

    while (nextRead < refs.size() && inFlight < cap) {
      const ChunkRef &ref = refs[nextRead];
      FastVar &fv = ctx.fast[ref.varIndex];
      if (fv.tStart == 0.0) {
        fv.tStart = _now();
      }
      ChunkTask *task = new ChunkTask;
      task->varIndex = ref.varIndex;
      task->offset = ref.offset;
      size_t nd = fv.dimLen.size();
      task->count.resize(nd);
      size_t nelem = 1;
      vector<size_t> start(nd);
      for (size_t ii = 0; ii < nd; ii++) {
        start[ii] = ref.offset[ii];
        task->count[ii] = min(fv.chunk[ii], fv.dimLen[ii] - start[ii]);
        if (task->count[ii] != fv.chunk[ii]) {
          task->isEdge = true;
        }
        nelem *= task->count[ii];
      }
      task->raw.resize(nelem * fv.esize);
      int nret = nc_get_vara(fv.srcGrp, fv.srcVar, start.data(),
                             task->count.data(), task->raw.data());
      if (nret != NC_NOERR) {
        ctx.err = _ncErr("nc_get_vara, " + fv.fullName, nret);
        delete task;
        iret = -1;
        break;
      }
      fv.bytesIn += nelem * fv.esize;
      {
        lock_guard<mutex> lock(mtx);
        todo.push_back(task);
      }
      cvTodo.notify_one();
      nextRead++;
      inFlight++;
    }
    if (iret) {
      break;
    }

    // write the finished chunks

    deque<ChunkTask *> finished;
    {
      unique_lock<mutex> lock(mtx);
      cvDone.wait(lock, [&] { return !done.empty(); });
      finished.swap(done);
    }
    for (ChunkTask *task : finished) {
      FastVar &fv = ctx.fast[task->varIndex];
      if (iret == 0) {
        if (!task->ok) {
          ctx.err = task->err;
          iret = -1;
        } else if (H5Dwrite_chunk(fv.dset, H5P_DEFAULT, fv.filterMask,
                                  task->offset.data(), task->out.size(),
                                  task->out.data()) < 0) {
          ctx.err = "H5Dwrite_chunk failed, variable " + fv.fullName;
          iret = -1;
        } else {
          fv.bytesOut += task->out.size();
          fv.tEnd = _now();
        }
      }
      delete task;
      nWritten++;
      inFlight--;
    }

  } // while

  // stop the workers, then free anything left

  {
    lock_guard<mutex> lock(mtx);
    stop = true;
  }
  cvTodo.notify_all();
  for (auto &th : pool) {
    th.join();
  }
  for (ChunkTask *task : todo) {
    delete task;
  }
  for (ChunkTask *task : done) {
    delete task;
  }

  // close

  for (auto &fv : ctx.fast) {
    if (fv.dset >= 0) {
      H5Dclose(fv.dset);
      fv.dset = -1;
    }
  }
  if (H5Fclose(fid) < 0 && iret == 0) {
    ctx.err = "H5Fclose failed: " + dstTmpPath;
    iret = -1;
  }

  if (debug && iret == 0) {
    for (const auto &fv : ctx.fast) {
      double ratio = (fv.bytesOut > 0) ?
        (double) fv.bytesIn / (double) fv.bytesOut : 0.0;
      fprintf(stderr,
              "NcxxMtCompress:   %-30s chunks %6zu  in %10zu  out %10zu  "
              "ratio %5.2f  %.3f s\n",
              fv.fullName.c_str(), fv.nChunks, fv.bytesIn, fv.bytesOut,
              ratio, fv.tEnd - fv.tStart);
    }
  }

  return iret;

}

#endif // NCXX_MT_COMPRESS_SUPPORTED

} // namespace

/////////////////////////////////////////////////
// settings from the environment

bool NcxxMtCompress::isEnabled()
{
#if NCXX_MT_COMPRESS_SUPPORTED
  static const bool enabled = _envBool("NCXX_MT_COMPRESS", false);
  return enabled;
#else
  return false;
#endif
}

int NcxxMtCompress::getNThreads()
{
  static const int nThreads = []() {
    int nn = _envInt("NCXX_MT_COMPRESS_THREADS", 0);
    if (nn <= 0) {
      unsigned int hw = thread::hardware_concurrency();
      nn = (hw == 0) ? 4 : (int) min(hw, 8u);
    }
    return nn;
  }();
  return nThreads;
}

bool NcxxMtCompress::getDebug()
{
  static const bool debug = _envBool("NCXX_MT_COMPRESS_DEBUG", false);
  return debug;
}

/////////////////////////////////////////////////
// copy srcPath to dstPath, compressing the large variables on
// worker threads

int NcxxMtCompress::compressFile(const string &srcPath,
                                 const string &dstPath,
                                 int deflateLevel,
                                 bool shuffle,
                                 const vector<string> &compressVars,
                                 string &errStr,
                                 int nThreads /* = 0 */,
                                 size_t minBytes /* = 65536 */)
{

#if !NCXX_MT_COMPRESS_SUPPORTED

  errStr = "NcxxMtCompress: HDF5 1.10.3 or later is required";
  return -1;

#else

  double t0 = _now();
  bool debug = getDebug();
  if (nThreads <= 0) {
    nThreads = getNThreads();
  }
  if (deflateLevel < 1 || deflateLevel > 9) {
    deflateLevel = 4;
  }

  Context ctx;
  ctx.compressAll = compressVars.empty();
  ctx.wanted.insert(compressVars.begin(), compressVars.end());
  ctx.minBytes = minBytes;
  ctx.level = deflateLevel;
  ctx.shuffle = shuffle;

  string dstTmpPath = dstPath + ".tmp";

  // open the source

  int iret = nc_open(srcPath.c_str(), NC_NOWRITE, &ctx.srcId);
  if (iret != NC_NOERR) {
    errStr = "NcxxMtCompress: " + _ncErr("nc_open " + srcPath, iret);
    return -1;
  }
  int format = 0;
  nc_inq_format(ctx.srcId, &format);
  if (format != NC_FORMAT_NETCDF4 && format != NC_FORMAT_NETCDF4_CLASSIC) {
    nc_close(ctx.srcId);
    errStr = "NcxxMtCompress: not a netCDF-4 file: " + srcPath;
    return -1;
  }

  // create the destination, and define it

  int cmode = NC_NETCDF4 | NC_CLOBBER;
  if (format == NC_FORMAT_NETCDF4_CLASSIC) {
    cmode |= NC_CLASSIC_MODEL;
  }
  iret = nc_create(dstTmpPath.c_str(), cmode, &ctx.dstId);
  if (iret != NC_NOERR) {
    nc_close(ctx.srcId);
    errStr = "NcxxMtCompress: " + _ncErr("nc_create " + dstTmpPath, iret);
    return -1;
  }

  int result = 0;
  if (_defineGroup(ctx, ctx.srcId, ctx.dstId, "/")) {
    result = -1;
  }
  if (result == 0) {
    iret = nc_enddef(ctx.dstId);
    if (iret != NC_NOERR) {
      ctx.err = _ncErr("nc_enddef", iret);
      result = -1;
    }
  }

  // chunk shapes and pad values for the fast variables, as netCDF
  // defined them

  if (result == 0) {
    for (auto &fv : ctx.fast) {
      size_t nd = fv.dimLen.size();
      fv.chunk.resize(nd);
      int storage = 0;
      nc_inq_var_chunking(fv.dstGrp, fv.dstVar, &storage, fv.chunk.data());
      if (storage != NC_CHUNKED) {
        ctx.err = "variable is not chunked: " + fv.fullName;
        result = -1;
        break;
      }
      fv.fill.assign(fv.esize, 0);
      int noFill = 0;
      nc_inq_var_fill(fv.dstGrp, fv.dstVar, &noFill, fv.fill.data());
      if (noFill) {
        fv.fill.assign(fv.esize, 0);
      }
    }
  }
  double t1 = _now();

  // copy the other variables through netCDF

  if (result == 0) {
    for (const auto &sv : ctx.slow) {
      if (_copySlowVar(ctx, sv)) {
        result = -1;
        break;
      }
    }
  }
  double t2 = _now();

  iret = nc_close(ctx.dstId);
  if (iret != NC_NOERR && result == 0) {
    ctx.err = _ncErr("nc_close " + dstTmpPath, iret);
    result = -1;
  }

  // compress and write the fast variables

  if (result == 0) {
    if (_writeFastVars(ctx, dstTmpPath, nThreads, debug)) {
      result = -1;
    }
  }
  double t3 = _now();

  nc_close(ctx.srcId);

  // rename into place

  if (result == 0) {
    if (rename(dstTmpPath.c_str(), dstPath.c_str())) {
      ctx.err = "cannot rename " + dstTmpPath + " to " + dstPath +
        ": " + strerror(errno);
      result = -1;
    }
  }

  if (result != 0) {
    unlink(dstTmpPath.c_str());
    errStr = "NcxxMtCompress: " + ctx.err;
    return -1;
  }

  if (debug) {
    size_t bytesIn = 0, bytesOut = 0;
    for (const auto &fv : ctx.fast) {
      bytesIn += fv.bytesIn;
      bytesOut += fv.bytesOut;
    }
    fprintf(stderr,
            "NcxxMtCompress: %s -> %s\n"
            "NcxxMtCompress:   threads %d, level %d, shuffle %d, "
            "compressed vars %zu, other vars %zu\n"
            "NcxxMtCompress:   define %.3f s, copy other vars %.3f s, "
            "compress %.3f s, total %.3f s\n"
            "NcxxMtCompress:   compressed bytes in %zu, out %zu\n",
            srcPath.c_str(), dstPath.c_str(),
            nThreads, deflateLevel, shuffle ? 1 : 0,
            ctx.fast.size(), ctx.slow.size(),
            t1 - t0, t2 - t1, t3 - t2, _now() - t0,
            bytesIn, bytesOut);
  }

  return 0;

#endif

}
