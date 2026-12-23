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
// ExtColumns.cc
//
// Run-time extension columns. See titan/dp/ExtColumns.hh.
//
// Mike Dixon, EOL, NCAR, Boulder, CO, USA
// Dec 2026
//
////////////////////////////////////////////////////////////////

#include <stdexcept>
#include <titan/dp/ExtColumns.hh>

namespace titan_dp {

size_t ExtColumnSet::addColumn(const std::string &name,
                               const std::string &units,
                               const std::string &longName)
{
  ExtColumn col;
  col.name = name;
  col.units = units;
  col.longName = longName;
  return _add(std::move(col));
}

size_t ExtColumnSet::addColumn2D(const std::string &name, size_t width,
                                 const std::string &dimName,
                                 const std::string &units,
                                 const std::string &longName)
{
  if (width == 0 || dimName.empty()) {
    throw std::logic_error("titan_dp::ExtColumnSet: 2-D column " + name +
                           " needs a width and a dimension name");
  }
  ExtColumn col;
  col.name = name;
  col.units = units;
  col.longName = longName;
  col.width = width;
  col.dimName = dimName;
  return _add(std::move(col));
}

size_t ExtColumnSet::addColumnLike(const ExtColumn &like)
{
  ExtColumn col;
  col.name = like.name;
  col.units = like.units;
  col.longName = like.longName;
  col.width = like.width;
  col.dimName = like.dimName;
  return _add(std::move(col));
}

// Add col (its data is replaced), or return the existing column of
// the same name, after checking that the shapes agree.

size_t ExtColumnSet::_add(ExtColumn &&col)
{
  int existing = findColumn(col.name);
  if (existing >= 0) {
    const ExtColumn &old = _columns[existing];
    if (old.width != col.width || old.dimName != col.dimName) {
      throw std::logic_error("titan_dp::ExtColumnSet: column " + col.name +
                             " exists with another shape");
    }
    return (size_t) existing;
  }
  if (!col.dimName.empty()) {
    for (const ExtColumn &other : _columns) {
      if (other.dimName == col.dimName && other.width != col.width) {
        throw std::logic_error("titan_dp::ExtColumnSet: dimension " + col.dimName +
                               " used with widths " + std::to_string(other.width) +
                               " and " + std::to_string(col.width));
      }
    }
  }
  col.data.assign(_nRows * col.width, kMissingFloat);
  _columns.push_back(std::move(col));
  return _columns.size() - 1;
}

int ExtColumnSet::findColumn(const std::string &name) const
{
  for (size_t ii = 0; ii < _columns.size(); ii++) {
    if (_columns[ii].name == name) {
      return (int) ii;
    }
  }
  return -1;
}

void ExtColumnSet::resize(size_t nRows)
{
  for (ExtColumn &col : _columns) {
    col.data.resize(nRows * col.width, kMissingFloat);
  }
  _nRows = nRows;
}

void ExtColumnSet::clear()
{
  _columns.clear();
  _nRows = 0;
}

size_t ExtColumnSet::_checkK(const ExtColumn &col, size_t k)
{
  if (k >= col.width) {
    throw std::out_of_range("titan_dp::ExtColumnSet: index " + std::to_string(k) +
                            " past the width of column " + col.name);
  }
  return k;
}

} // namespace titan_dp
