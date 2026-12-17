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
////////////////////////////////////////////////////////////////
// NcSchemaIo.cc
//
// Generic NetCDF IO for the TitanDP field tables. See NcSchemaIo.hh.
//
// Mike Dixon, EOL, NCAR, Boulder, CO, USA
// Dec 2026
//
////////////////////////////////////////////////////////////////

#include "NcSchemaIo.hh"

#include <algorithm>
#include <chrono>
#include <thread>

namespace titan_dp {
namespace nc {

void check(int status, const std::string &context)
{
  if (status != NC_NOERR) {
    throw Error("netCDF error " + context + ": " + nc_strerror(status), status);
  }
}

/////////////////////////////////////////////////////////////
// File

File::~File()
{
  if (_ncid >= 0) {
    nc_close(_ncid);
  }
}

void File::create(const std::string &path)
{
  close();
  int ncid = -1;
  check(nc_create(path.c_str(), NC_NETCDF4 | NC_CLOBBER, &ncid),
        "creating " + path);
  _ncid = ncid;
  _path = path;
}

int File::open(const std::string &path, bool forWrite)
{
  close();
  int ncid = -1;
  int status = nc_open(path.c_str(), forWrite ? NC_WRITE : NC_NOWRITE, &ncid);
  if (status == NC_NOERR) {
    _ncid = ncid;
    _path = path;
  }
  return status;
}

void File::sync()
{
  check(nc_sync(_ncid), "syncing " + _path);
}

void File::close()
{
  if (_ncid >= 0) {
    int ncid = _ncid;
    _ncid = -1;
    check(nc_close(ncid), "closing " + _path);
  }
}

int openWithRetry(File &file, const std::string &path, bool forWrite,
                  double maxWaitSecs)
{
  // Backoff doubles from 50 ms to 2 s. NC_EHDFERR is also what a
  // damaged file gives, so the wait is bounded: after it, the caller
  // reports the error and carries on (design doc §4.3).
  using Clock = std::chrono::steady_clock;
  Clock::time_point deadline =
    Clock::now() + std::chrono::milliseconds((long) (maxWaitSecs * 1000.0));
  std::chrono::milliseconds delay(50);
  while (true) {
    int status = file.open(path, forWrite);
    if (status != NC_EHDFERR || Clock::now() + delay > deadline) {
      return status;
    }
    std::this_thread::sleep_for(delay);
    delay = std::min(delay * 2, std::chrono::milliseconds(2000));
  }
}

/////////////////////////////////////////////////////////////
// groups, dimensions, attributes

int defGroup(int parent, const std::string &name)
{
  int grp = findGroup(parent, name);
  if (grp < 0) {
    check(nc_def_grp(parent, name.c_str(), &grp), "defining group " + name);
  }
  return grp;
}

int findGroup(int parent, const std::string &name)
{
  int grp = -1;
  if (nc_inq_ncid(parent, name.c_str(), &grp) != NC_NOERR) {
    return -1;
  }
  return grp;
}

int getGroup(int parent, const std::string &name)
{
  int grp = findGroup(parent, name);
  if (grp < 0) {
    throw Error("titan_dp: no group " + name + " in file");
  }
  return grp;
}

int getSubGroup(int root, int parent, const std::string &name)
{
  int grp = findGroup(parent, name);
  if (grp < 0) {
    grp = findGroup(root, name);
  }
  if (grp < 0) {
    throw Error("titan_dp: no group " + name + " in file");
  }
  return grp;
}

int defDim(int grp, const std::string &name, size_t len)
{
  int dimid = -1;
  if (nc_inq_dimid(grp, name.c_str(), &dimid) == NC_NOERR) {
    return dimid;
  }
  check(nc_def_dim(grp, name.c_str(), len == 0 ? NC_UNLIMITED : len, &dimid),
        "defining dimension " + name);
  return dimid;
}

int findDim(int grp, const std::string &name)
{
  int dimid = -1;
  if (nc_inq_dimid(grp, name.c_str(), &dimid) != NC_NOERR) {
    return -1;
  }
  return dimid;
}

size_t dimLen(int grp, int dimid)
{
  size_t len = 0;
  check(nc_inq_dimlen(grp, dimid, &len), "dimension length");
  return len;
}

int findVar(int grp, const std::string &name)
{
  int varid = -1;
  if (nc_inq_varid(grp, name.c_str(), &varid) != NC_NOERR) {
    return -1;
  }
  return varid;
}

void putAtt(int grp, int varid, const std::string &name, const std::string &value)
{
  check(nc_put_att_text(grp, varid, name.c_str(), value.size(), value.c_str()),
        "writing attribute " + name);
}

void putAtt(int grp, int varid, const std::string &name, int32_t value)
{
  int v = value;
  check(nc_put_att_int(grp, varid, name.c_str(), NC_INT, 1, &v),
        "writing attribute " + name);
}

void putAtt(int grp, int varid, const std::string &name, int64_t value)
{
  long long v = value;
  check(nc_put_att_longlong(grp, varid, name.c_str(), NC_INT64, 1, &v),
        "writing attribute " + name);
}

std::string getAttText(int grp, int varid, const std::string &name,
                       const std::string &dflt)
{
  nc_type type;
  size_t len = 0;
  if (nc_inq_att(grp, varid, name.c_str(), &type, &len) != NC_NOERR ||
      type != NC_CHAR) {
    return dflt;
  }
  std::string value(len, '\0');
  if (len > 0) {
    check(nc_get_att_text(grp, varid, name.c_str(), &value[0]),
          "reading attribute " + name);
  }
  return value;
}

/////////////////////////////////////////////////////////////
// variables

namespace detail {

int defVar(const Table &t, const std::string &name, nc_type type,
           int arrayDim, size_t arrayLen, const void *fillValue,
           const std::string &units, const std::string &longName)
{
  int varid = findVar(t.grp, name);
  if (varid >= 0) {
    return varid;
  }
  int dims[2];
  size_t chunks[2];
  int ndims = 0;
  if (t.rowDim >= 0) {
    dims[ndims] = t.rowDim;
    chunks[ndims] = t.chunkRows > 0 ? t.chunkRows : 1024;
    ndims++;
  }
  if (arrayLen > 0) {
    if (arrayDim < 0) {
      throw Error("titan_dp::nc: no dimension for array variable " + name);
    }
    dims[ndims] = arrayDim;
    chunks[ndims] = arrayLen;
    ndims++;
  }
  check(nc_def_var(t.grp, name.c_str(), type, ndims, dims, &varid),
        "defining " + name);

  // Rows are appended along the (unlimited) row dimension, so chunk on
  // it explicitly: the library default for unlimited dimensions is
  // poor for long appends (design doc §4.3).
  if (t.rowDim >= 0) {
    check(nc_def_var_chunking(t.grp, varid, NC_CHUNKED, chunks),
          "chunking " + name);
    if (t.deflateLevel > 0) {
      check(nc_def_var_deflate(t.grp, varid, t.shuffle ? 1 : 0, 1, t.deflateLevel),
            "compressing " + name);
    }
  }
  check(nc_def_var_fill(t.grp, varid, 0, fillValue), "fill value of " + name);
  if (!units.empty()) {
    putAtt(t.grp, varid, "units", units);
  }
  if (!longName.empty()) {
    putAtt(t.grp, varid, "long_name", longName);
  }
  return varid;
}

bool fileArrayLen(const Table &t, int varid, size_t fieldLen, size_t &fileLen)
{
  nc_type type;
  int ndims = 0;
  int dims[NC_MAX_VAR_DIMS];
  check(nc_inq_var(t.grp, varid, nullptr, &type, &ndims, dims, nullptr),
        "inquiring variable");
  if (type == NC_CHAR || type == NC_STRING || type > NC_STRING) {
    return false;   // text or a user-defined type: not a field value
  }
  int expected = (t.rowDim >= 0 ? 1 : 0) + (fieldLen > 0 ? 1 : 0);
  if (ndims != expected) {
    return false;
  }
  fileLen = fieldLen > 0 ? dimLen(t.grp, dims[ndims - 1]) : 0;
  return true;
}

std::string resolve(const Table &t, const std::string &units)
{
  return resolveUnits(units, t.grid != nullptr ? *t.grid : Grid());
}

} // namespace detail

/////////////////////////////////////////////////////////////
// extension columns

void writeExtColumns(const Table &t, const ExtColumnSet &ext,
                     int64_t start, size_t n)
{
  for (size_t icol = 0; icol < ext.nColumns(); icol++) {
    const ExtColumn &col = ext.column(icol);
    float fill = kMissingFloat;
    detail::defVar(t, col.name, NC_FLOAT, -1, 0, &fill,
                   detail::resolve(t, col.units), col.longName);
    if (n == 0) {
      continue;
    }
    if ((size_t) start + n > col.data.size()) {
      throw Error("titan_dp::nc::writeExtColumns: column " + col.name +
                  " is shorter than its table");
    }
    putValues<float>(t, col.name, start, col.data.data() + start, n);
  }
}

void readExtColumns(const Table &t, const std::vector<std::string> &knownNames,
                    int64_t start, size_t n, ExtColumnSet &ext, size_t extStart)
{
  int nvars = 0;
  check(nc_inq_varids(t.grp, &nvars, nullptr), "listing variables");
  std::vector<int> varids(nvars);
  check(nc_inq_varids(t.grp, &nvars, varids.data()), "listing variables");
  for (int varid : varids) {
    char name[NC_MAX_NAME + 1];
    nc_type type;
    int ndims = 0;
    int dims[NC_MAX_VAR_DIMS];
    check(nc_inq_var(t.grp, varid, name, &type, &ndims, dims, nullptr),
          "inquiring variable");
    if (ndims != 1 || dims[0] != t.rowDim ||
        type == NC_CHAR || type == NC_STRING || type > NC_STRING) {
      continue;
    }
    if (std::find(knownNames.begin(), knownNames.end(), name) != knownNames.end()) {
      continue;
    }
    size_t icol = ext.addColumn(name, getAttText(t.grp, varid, "units"),
                                getAttText(t.grp, varid, "long_name"));
    std::vector<float> &data = ext.column(icol).data;
    if (extStart + n > data.size()) {
      throw Error("titan_dp::nc::readExtColumns: extension columns too short");
    }
    if (!getValues<float>(t, name, start, data.data() + extStart, n)) {
      throw Error(std::string("titan_dp::nc::readExtColumns: lost variable ") + name);
    }
  }
}

} // namespace nc
} // namespace titan_dp
