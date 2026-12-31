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
// titan/dp/ExtColumns.hh
//
// Extension columns: per-row float columns created at run time, for
// properties whose number, names or sizes come from the params or the
// grid, so cannot be members of a row struct: PID class and echo type
// fractions, field statistics, histograms, model profiles (design doc
// §3.3). A property with a fixed definition belongs in a row struct
// (Rows.hh). In the file they look exactly like compiled fields. The
// tolerant reader also loads variables it doesn't know as extension
// columns, so they survive a read-modify-write (§3.4). An extension
// column must not take the name of a compiled field of its table;
// the writer refuses one that does.
//
// An ExtColumnSet belongs to one table and has one entry per row of
// that table in every column. An entry is one value, or for a 2-D
// column a fixed number of values (its width), such as one per PID
// class or per histogram bin. A 2-D column names the dimension of its
// second axis (n_pid_classes, n_zdr_bins); columns that share a
// dimension name must have the same width. In the file a 2-D column
// is a variable (row, dim). New rows and new columns are filled with
// kMissingFloat.
//
// A set with columns but no rows serves as a schema: the Dataset
// keeps one for the layers table, whose rows are held per scan.
//
// Mike Dixon, EOL, NCAR, Boulder, CO, USA
// Dec 2026
//
////////////////////////////////////////////////////////////////

#ifndef TITANDP_EXTCOLUMNS_HH
#define TITANDP_EXTCOLUMNS_HH

#include <cstddef>
#include <string>
#include <vector>
#include <titan/dp/Constants.hh>

namespace titan_dp {

struct ExtColumn {
  std::string name;      // NetCDF variable name
  std::string units;     // may hold a units token (Fields.hh)
  std::string longName;
  size_t width = 1;      // values per row; 1 for a 1-D column
  std::string dimName;   // second dimension of a 2-D column; empty if 1-D
  std::vector<float> data;   // nRows * width, row by row
};

class ExtColumnSet {

public:

  // Add a 1-D column, or return the existing one with this name (its
  // units and long name are then left as they are). Returns the
  // column index. Indexes are stable; references to columns are not
  // (adding a column may move them). Throws std::logic_error if a
  // column of this name exists with another width.

  size_t addColumn(const std::string &name,
                   const std::string &units = "",
                   const std::string &longName = "");

  // Add a 2-D column of width values per row, whose second dimension
  // is dimName, or return the existing one. Throws std::logic_error if
  // width is 0, dimName is empty, a column of this name exists with
  // another width or dimension, or another column uses dimName with
  // another width.

  size_t addColumn2D(const std::string &name, size_t width,
                     const std::string &dimName,
                     const std::string &units = "",
                     const std::string &longName = "");

  // Add a column with the shape and attributes of col (data ignored),
  // or return the existing one; for copying a schema.

  size_t addColumnLike(const ExtColumn &col);

  // Index of the named column, or -1.

  int findColumn(const std::string &name) const;

  size_t nColumns() const { return _columns.size(); }
  ExtColumn &column(size_t icol) { return _columns.at(icol); }
  const ExtColumn &column(size_t icol) const { return _columns.at(icol); }

  // value access by column index, row, and for a 2-D column the
  // index along the second dimension

  float &value(size_t icol, size_t irow, size_t k = 0) {
    ExtColumn &col = _columns.at(icol);
    return col.data.at(irow * col.width + _checkK(col, k));
  }
  float value(size_t icol, size_t irow, size_t k = 0) const {
    const ExtColumn &col = _columns.at(icol);
    return col.data.at(irow * col.width + _checkK(col, k));
  }

  // number of rows, the same in every column

  size_t nRows() const { return _nRows; }

  // Set the number of rows. Rows added are missing; rows removed are
  // dropped from the end.

  void resize(size_t nRows);

  // Remove all columns and rows.

  void clear();

private:

  std::vector<ExtColumn> _columns;
  size_t _nRows = 0;

  static size_t _checkK(const ExtColumn &col, size_t k);
  size_t _add(ExtColumn &&col);

};

} // namespace titan_dp

#endif
