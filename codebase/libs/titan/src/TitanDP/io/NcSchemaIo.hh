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
// NcSchemaIo.hh
//
// Private header of the TitanDP serializer (design doc §3.4): generic
// NetCDF IO driven by the field tables in titan/dp/Fields.hh.
//
//  - defineColumns<Row>(): one variable per leaf field, with an
//    explicit NetCDF type per C++ type (float, double, int, int64),
//    units, long_name, _FillValue, chunking and deflate.
//  - writeColumns<Row>(): rows [start, start + n) of every variable,
//    one nc_put_vara call per variable (columnar IO).
//  - readColumns<Row>(): the reverse, tolerant: a variable missing from
//    the file gives missing values; a variable of a different numeric
//    type is converted by the netCDF library (old TitanFile files store
//    some int64 offsets as int).
//  - extension columns: written as float variables on the row
//    dimension, 2-D columns on (row, dim); on read, any numeric 1-D or
//    2-D variable on the row dimension that no field claims is loaded
//    as an extension column.
//  - DpParams: scalar and 1-D variables in their own group.
//
// The netCDF C API is used directly, rather than Ncxx: it has typed
// start/count calls for every type the model uses (including int64 as
// long long), per-variable chunking and deflate, and plain status
// codes, so a locked file (NC_EHDFERR at open) can be told apart and
// retried (design doc §4.3). Helpers throw nc::Error; the public
// reader and writer classes catch it and return a status.
//
// Not installed: included only by the io/*.cc files.
//
// Mike Dixon, EOL, NCAR, Boulder, CO, USA
// Dec 2026
//
////////////////////////////////////////////////////////////////

#ifndef TITANDP_NCSCHEMAIO_HH
#define TITANDP_NCSCHEMAIO_HH

#include <array>
#include <cstdint>
#include <stdexcept>
#include <string>
#include <type_traits>
#include <vector>
#include <netcdf.h>
#include <titan/dp/Constants.hh>
#include <titan/dp/DpParams.hh>
#include <titan/dp/ExtColumns.hh>
#include <titan/dp/Fields.hh>
#include <titan/dp/Grid.hh>

namespace titan_dp {
namespace nc {

/////////////////////////////////////////////////////////////
// errors

class Error : public std::runtime_error {
public:
  Error(const std::string &what, int status = NC_NOERR) :
          std::runtime_error(what), _status(status) {}
  int status() const { return _status; }
private:
  int _status;
};

// throw Error if status is not NC_NOERR, naming the context

void check(int status, const std::string &context);

/////////////////////////////////////////////////////////////
// An open netCDF-4 file. Closes the file on destruction, so a file is
// never left open (and locked) when an exception unwinds.

class File {
public:
  File() = default;
  ~File();
  File(const File &) = delete;
  File &operator=(const File &) = delete;

  // create (clobbering), as netCDF-4
  void create(const std::string &path);

  // Open an existing file. Returns the netCDF status rather than
  // throwing, so the caller can retry a locked file.
  int open(const std::string &path, bool forWrite);

  void sync();
  void close();

  bool isOpen() const { return _ncid >= 0; }
  int id() const { return _ncid; }
  const std::string &path() const { return _path; }

private:
  int _ncid = -1;
  std::string _path;
};

// Open a file, retrying with backoff for up to maxWaitSecs while the
// open fails with NC_EHDFERR, which is how HDF5 reports a file locked
// by another process (the T6 test: a reader holding the file blocks
// the writer, and the reverse). Returns the last status.

int openWithRetry(File &file, const std::string &path, bool forWrite,
                  double maxWaitSecs);

/////////////////////////////////////////////////////////////
// groups, dimensions, attributes

// define a group, or return the existing one
int defGroup(int parent, const std::string &name);

// a group by name, or -1
int findGroup(int parent, const std::string &name);

// a group by name; throws if absent
int getGroup(int parent, const std::string &name);

// A subgroup of parent, or, failing that, a group of that name in the
// root group. TitanFile (libs/titan/src/file_io) writes every group at
// the root, though TitanData.pdf nests gprops etc. in storms and
// simple etc. in tracks; this lets the readers take both. Throws if
// neither exists.
int getSubGroup(int root, int parent, const std::string &name);

// define a dimension (len 0: unlimited), or return the existing one
int defDim(int grp, const std::string &name, size_t len);

// Define a fixed dimension of length len > 0 in grp, or return the
// one visible from grp (its own or a parent's); throws if that one
// has another length. For dimensions shared between groups.
int defFixedDim(int grp, const std::string &name, size_t len);

// a dimension visible from grp (its own or a parent's), or -1
int findDim(int grp, const std::string &name);

size_t dimLen(int grp, int dimid);

// a variable by name, or -1
int findVar(int grp, const std::string &name);

// attributes; varid NC_GLOBAL for a group attribute
void putAtt(int grp, int varid, const std::string &name, const std::string &value);
void putAtt(int grp, int varid, const std::string &name, int32_t value);
void putAtt(int grp, int varid, const std::string &name, int64_t value);
std::string getAttText(int grp, int varid, const std::string &name,
                       const std::string &dflt = "");

/////////////////////////////////////////////////////////////
// type traits: C++ field type -> netCDF type, buffer type, calls

template <class T> struct Traits;

template <> struct Traits<float> {
  using Buf = float;
  static constexpr nc_type type = NC_FLOAT;
  static constexpr float missing = kMissingFloat;
  static int put(int g, int v, const size_t *s, const size_t *c, const Buf *b)
  { return nc_put_vara_float(g, v, s, c, b); }
  static int get(int g, int v, const size_t *s, const size_t *c, Buf *b)
  { return nc_get_vara_float(g, v, s, c, b); }
};

template <> struct Traits<double> {
  using Buf = double;
  static constexpr nc_type type = NC_DOUBLE;
  static constexpr double missing = kMissingDouble;
  static int put(int g, int v, const size_t *s, const size_t *c, const Buf *b)
  { return nc_put_vara_double(g, v, s, c, b); }
  static int get(int g, int v, const size_t *s, const size_t *c, Buf *b)
  { return nc_get_vara_double(g, v, s, c, b); }
};

template <> struct Traits<int32_t> {
  using Buf = int;
  static constexpr nc_type type = NC_INT;
  static constexpr int32_t missing = kMissingInt32;
  static int put(int g, int v, const size_t *s, const size_t *c, const Buf *b)
  { return nc_put_vara_int(g, v, s, c, b); }
  static int get(int g, int v, const size_t *s, const size_t *c, Buf *b)
  { return nc_get_vara_int(g, v, s, c, b); }
};

// int64_t is long on LP64, so it goes through a long long buffer
template <> struct Traits<int64_t> {
  using Buf = long long;
  static constexpr nc_type type = NC_INT64;
  static constexpr int64_t missing = kMissingInt64;
  static int put(int g, int v, const size_t *s, const size_t *c, const Buf *b)
  { return nc_put_vara_longlong(g, v, s, c, b); }
  static int get(int g, int v, const size_t *s, const size_t *c, Buf *b)
  { return nc_get_vara_longlong(g, v, s, c, b); }
};

// A field value is either a scalar or a fixed array of scalars
// (PolyArray, WeightsArray), which becomes a second dimension.

template <class V> struct ColTraits {
  using Elem = V;
  static constexpr size_t len = 0;   // scalar: no second dimension
  static Elem *data(V &v) { return &v; }
  static const Elem *data(const V &v) { return &v; }
};

template <class E, size_t N> struct ColTraits<std::array<E, N>> {
  using Elem = E;
  static constexpr size_t len = N;
  static Elem *data(std::array<E, N> &v) { return v.data(); }
  static const Elem *data(const std::array<E, N> &v) { return v.data(); }
};

/////////////////////////////////////////////////////////////
// Where a table lives in the file, and how its variables are stored.

struct Table {
  int grp = -1;
  int rowDim = -1;       // -1: scalars (params), one row, no dimension
  int polyDim = -1;      // second dimension of PolyArray fields
  int weightsDim = -1;   // second dimension of WeightsArray fields
  size_t chunkRows = 0;  // chunk length on the row dimension, 0: default
  int deflateLevel = 0;  // 0: no compression
  bool shuffle = false;
  const Grid *grid = nullptr;  // resolves the units tokens; nullptr: km
  // group in which the second dimensions of 2-D extension columns are
  // defined, so tables and the dp_params group under it share them;
  // -1: grp
  int extDimGrp = -1;
};

namespace detail {

template <class V>
int arrayDim(const Table &t)
{
  if constexpr (std::is_same_v<V, PolyArray>) {
    return t.polyDim;
  } else if constexpr (std::is_same_v<V, WeightsArray>) {
    return t.weightsDim;
  } else {
    return -1;
  }
}

// define one variable on the table's dimensions, with the storage
// settings and attributes; nothing is done if it exists already
int defVar(const Table &t, const std::string &name, nc_type type,
           int arrayDim, size_t arrayLen, const void *fillValue,
           const std::string &units, const std::string &longName);

// start/count for rows [start, start + n), plus the array dimension
inline void startCount(const Table &t, int64_t start, size_t n, size_t arrayLen,
                       size_t *starts, size_t *counts)
{
  int i = 0;
  if (t.rowDim >= 0) {
    starts[i] = (size_t) start;
    counts[i] = n;
    i++;
  }
  if (arrayLen > 0) {
    starts[i] = 0;
    counts[i] = arrayLen;
  }
}

// Check that a file variable's shape and type fit a field of array
// length fieldLen (0: scalar). For an array field, fileLen is set to
// the file's array length, which may differ. False if it doesn't fit.
bool fileArrayLen(const Table &t, int varid, size_t fieldLen, size_t &fileLen);

std::string resolve(const Table &t, const std::string &units);

} // namespace detail

/////////////////////////////////////////////////////////////
// Define the variables of Row's field table in t.grp.

template <class Row>
void defineColumns(const Table &t)
{
  forEachField<Row>([&](const FieldInfo &info, auto acc) {
    using V = typename decltype(acc)::value_type;
    using CT = ColTraits<V>;
    using TR = Traits<typename CT::Elem>;
    typename TR::Buf fill = (typename TR::Buf) TR::missing;
    detail::defVar(t, info.name, TR::type, detail::arrayDim<V>(t), CT::len,
                   &fill, detail::resolve(t, info.units), info.longName);
  });
}

// Write rows [start, start + n) of every field from rows[0 .. n).
// For a scalars table (rowDim < 0), n must be 1.

template <class Row>
void writeColumns(const Table &t, int64_t start, const Row *rows, size_t n)
{
  if (n == 0) {
    return;
  }
  if (t.rowDim < 0 && n != 1) {
    throw Error("titan_dp::nc::writeColumns: a scalars table has one row");
  }
  forEachField<Row>([&](const FieldInfo &info, auto acc) {
    using V = typename decltype(acc)::value_type;
    using CT = ColTraits<V>;
    using TR = Traits<typename CT::Elem>;
    int varid = findVar(t.grp, info.name);
    if (varid < 0) {
      throw Error("titan_dp::nc::writeColumns: no variable " + info.name);
    }
    size_t width = CT::len > 0 ? CT::len : 1;
    std::vector<typename TR::Buf> buf(n * width);
    for (size_t i = 0; i < n; i++) {
      const auto *p = CT::data(acc(rows[i]));
      for (size_t j = 0; j < width; j++) {
        buf[i * width + j] = (typename TR::Buf) p[j];
      }
    }
    size_t starts[2], counts[2];
    detail::startCount(t, start, n, CT::len, starts, counts);
    check(TR::put(t.grp, varid, starts, counts, buf.data()),
          "writing " + info.name);
  });
}

// Read rows [start, start + n) of every field into rows[0 .. n).
// Tolerant (design doc §3.4): a field whose variable is missing, or
// has a shape that doesn't fit, gets missing values; an array variable
// shorter than the field fills the leading elements. The names of the
// fields are appended to fieldNames, if given, so the caller can find
// the variables no field claims.

template <class Row>
void readColumns(const Table &t, int64_t start, size_t n, Row *rows,
                 std::vector<std::string> *fieldNames = nullptr)
{
  if (n == 0) {
    return;
  }
  forEachField<Row>([&](const FieldInfo &info, auto acc) {
    using V = typename decltype(acc)::value_type;
    using CT = ColTraits<V>;
    using TR = Traits<typename CT::Elem>;
    using Elem = typename CT::Elem;
    if (fieldNames != nullptr) {
      fieldNames->push_back(info.name);
    }
    size_t width = CT::len > 0 ? CT::len : 1;
    int varid = findVar(t.grp, info.name);
    size_t fileLen = 0;
    if (varid < 0 || !detail::fileArrayLen(t, varid, CT::len, fileLen)) {
      for (size_t i = 0; i < n; i++) {
        Elem *p = CT::data(acc(rows[i]));
        for (size_t j = 0; j < width; j++) {
          p[j] = TR::missing;
        }
      }
      return;
    }
    size_t fileWidth = CT::len > 0 ? fileLen : 1;
    std::vector<typename TR::Buf> buf(n * fileWidth);
    size_t starts[2], counts[2];
    detail::startCount(t, start, n, CT::len > 0 ? fileLen : 0, starts, counts);
    check(TR::get(t.grp, varid, starts, counts, buf.data()),
          "reading " + info.name);
    for (size_t i = 0; i < n; i++) {
      Elem *p = CT::data(acc(rows[i]));
      for (size_t j = 0; j < width; j++) {
        p[j] = j < fileWidth ? (Elem) buf[i * fileWidth + j] : TR::missing;
      }
    }
  });
}

/////////////////////////////////////////////////////////////
// one-off variables (commit scalars, derived and ragged columns)

// define a scalar (dims empty) or 1-D variable of type T
template <class T>
int defSimpleVar(const Table &t, const std::string &name,
                 const std::string &units = "", const std::string &longName = "")
{
  typename Traits<T>::Buf fill = (typename Traits<T>::Buf) Traits<T>::missing;
  return detail::defVar(t, name, Traits<T>::type, -1, 0, &fill, units, longName);
}

// write values[0 .. n) at rows [start, start + n) of a 1-D or scalar
// variable
template <class T>
void putValues(const Table &t, const std::string &name, int64_t start,
               const T *values, size_t n)
{
  if (n == 0) {
    return;
  }
  int varid = findVar(t.grp, name);
  if (varid < 0) {
    throw Error("titan_dp::nc::putValues: no variable " + name);
  }
  std::vector<typename Traits<T>::Buf> buf(values, values + n);
  size_t starts[1], counts[1];
  detail::startCount(t, start, n, 0, starts, counts);
  check(Traits<T>::put(t.grp, varid, starts, counts, buf.data()), "writing " + name);
}

template <class T>
void putScalar(int grp, const std::string &name, T value)
{
  Table t;
  t.grp = grp;
  if (findVar(grp, name) < 0) {
    defSimpleVar<T>(t, name);
  }
  putValues<T>(t, name, 0, &value, 1);
}

// Read rows [start, start + n) of a 1-D variable, or a scalar (n = 1).
// Returns false, leaving values unchanged, if the variable is missing.
template <class T>
bool getValues(const Table &t, const std::string &name, int64_t start,
               T *values, size_t n)
{
  int varid = findVar(t.grp, name);
  if (varid < 0) {
    return false;
  }
  if (n == 0) {
    return true;
  }
  std::vector<typename Traits<T>::Buf> buf(n);
  size_t starts[1], counts[1];
  detail::startCount(t, start, n, 0, starts, counts);
  check(Traits<T>::get(t.grp, varid, starts, counts, buf.data()), "reading " + name);
  for (size_t i = 0; i < n; i++) {
    values[i] = (T) buf[i];
  }
  return true;
}

template <class T>
T getScalar(int grp, const std::string &name, T dflt)
{
  Table t;
  t.grp = grp;
  T value = dflt;
  getValues<T>(t, name, 0, &value, 1);
  return value;
}

/////////////////////////////////////////////////////////////
// extension columns (float, on the table's row dimension)

// Write rows [extStart, extStart + n) of every extension column to
// file rows [fileStart, fileStart + n), defining variables (and the
// dimensions of 2-D columns, in t.extDimGrp) for columns new to the
// file. The first form has extStart = fileStart.
void writeExtColumns(const Table &t, const ExtColumnSet &ext,
                     int64_t start, size_t n);
void writeExtColumns(const Table &t, const ExtColumnSet &ext,
                     int64_t fileStart, size_t extStart, size_t n);

// Load rows [start, start + n) of every numeric 1-D or 2-D variable on
// the row dimension whose name is not in knownNames into ext, as
// extension columns (design doc §3.4), at rows [extStart, extStart +
// n). A 2-D variable becomes a 2-D column named for its second
// dimension. ext must already have that many rows.
void readExtColumns(const Table &t, const std::vector<std::string> &knownNames,
                    int64_t start, size_t n, ExtColumnSet &ext, size_t extStart);

/////////////////////////////////////////////////////////////
// DpParams: one variable per entry in grp, int, double or string,
// scalar or 1-D on a dimension defined in dimGrp (shared with the 2-D
// extension columns), with units and long_name attributes.

void writeDpParams(int grp, int dimGrp, const DpParams &params);

// Read every variable of grp into params (cleared first). Variables
// of other types or shapes are skipped.
void readDpParams(int grp, DpParams &params);

} // namespace nc
} // namespace titan_dp

#endif
