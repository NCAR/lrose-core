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
// exploratory properties (for example dual-pol statistics driven by
// params) that are not yet compiled into a row struct (design doc
// §3.3). In the file they look exactly like compiled fields. The
// tolerant reader also loads variables it doesn't know as extension
// columns, so they survive a read-modify-write (§3.4).
//
// An ExtColumnSet belongs to one table and has one value per row of
// that table in every column. New rows and new columns are filled
// with kMissingFloat.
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
  std::vector<float> data;
};

class ExtColumnSet {

public:

  // Add a column, or return the existing one with this name (its
  // units and long name are then left as they are). Returns the
  // column index. Indexes are stable; references to columns are not
  // (adding a column may move them).

  size_t addColumn(const std::string &name,
                   const std::string &units = "",
                   const std::string &longName = "");

  // Index of the named column, or -1.

  int findColumn(const std::string &name) const;

  size_t nColumns() const { return _columns.size(); }
  ExtColumn &column(size_t icol) { return _columns.at(icol); }
  const ExtColumn &column(size_t icol) const { return _columns.at(icol); }

  // value access by column index and row

  float &value(size_t icol, size_t irow) { return _columns.at(icol).data.at(irow); }
  float value(size_t icol, size_t irow) const { return _columns.at(icol).data.at(irow); }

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

};

} // namespace titan_dp

#endif
