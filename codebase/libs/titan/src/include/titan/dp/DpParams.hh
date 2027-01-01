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
// titan/dp/DpParams.hh
//
// The settings that define the dual-pol and other derived storm
// properties of a day (storm properties plan §4.2): which input
// fields were used, thresholds such as the divergence level
// temperature, and the class tables and bin edges that label the
// second dimension of 2-D extension columns (PID class codes and
// flags, histogram bins). Stored in the dp_params group of the
// storms file, so a file carries the meaning of its columns.
//
// Each entry is a named scalar or 1-D array of int32, double or
// string values. An array names its dimension; arrays and 2-D
// extension columns that share a dimension name share the dimension
// in the file, so their lengths must agree.
//
// The settings fix the layout of the day's file (the class and bin
// dimensions). StormsFileWriter refuses to append to a file whose
// stored settings differ (plan §4.2 item 4), so the app must put
// everything that defines its columns here, including which
// extension columns it computes.
//
// Entries are kept sorted by name, so two sets compare equal whatever
// order they were set in.
//
// Mike Dixon, EOL, NCAR, Boulder, CO, USA
// Dec 2026
//
////////////////////////////////////////////////////////////////

#ifndef TITANDP_DPPARAMS_HH
#define TITANDP_DPPARAMS_HH

#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace titan_dp {

struct DpParam {

  enum class Type { kInt, kDouble, kString };

  std::string name;
  Type type = Type::kInt;
  std::string dimName;   // empty: a scalar
  std::string units;
  std::string longName;

  // the values, in the vector of the entry's type; a scalar has one
  std::vector<int32_t> ints;
  std::vector<double> doubles;
  std::vector<std::string> strings;

  bool isScalar() const { return dimName.empty(); }
  size_t size() const;

  bool operator==(const DpParam &other) const;
  bool operator!=(const DpParam &other) const { return !(*this == other); }

};

class DpParams {

public:

  // Set an entry, replacing any of the same name. Throws
  // std::logic_error for an empty name, an array with no dimension
  // name, or a dimension name already used with another length.

  void setInt(const std::string &name, int32_t value,
              const std::string &units = "", const std::string &longName = "");
  void setDouble(const std::string &name, double value,
                 const std::string &units = "", const std::string &longName = "");
  void setString(const std::string &name, const std::string &value,
                 const std::string &longName = "");

  void setInts(const std::string &name, const std::string &dimName,
               const std::vector<int32_t> &values,
               const std::string &units = "", const std::string &longName = "");
  void setDoubles(const std::string &name, const std::string &dimName,
                  const std::vector<double> &values,
                  const std::string &units = "", const std::string &longName = "");
  void setStrings(const std::string &name, const std::string &dimName,
                  const std::vector<std::string> &values,
                  const std::string &longName = "");

  // Set a whole entry (readers).

  void set(const DpParam &param);

  // the entry of this name, or nullptr

  const DpParam *find(const std::string &name) const;

  // all entries, sorted by name

  const std::map<std::string, DpParam> &entries() const { return _entries; }

  // length of a dimension used by an array, or 0 if none uses it

  size_t dimLen(const std::string &dimName) const;

  bool empty() const { return _entries.empty(); }
  size_t size() const { return _entries.size(); }
  void clear() { _entries.clear(); }

  bool operator==(const DpParams &other) const { return _entries == other._entries; }
  bool operator!=(const DpParams &other) const { return !(*this == other); }

  // Describe the first difference from other, for error messages;
  // empty if equal.

  std::string firstDifference(const DpParams &other) const;

private:

  std::map<std::string, DpParam> _entries;

};

} // namespace titan_dp

#endif
