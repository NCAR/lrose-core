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
// DpParams.cc
//
// Settings that define the derived storm properties of a day. See
// titan/dp/DpParams.hh.
//
// Mike Dixon, EOL, NCAR, Boulder, CO, USA
// Dec 2026
//
////////////////////////////////////////////////////////////////

#include <stdexcept>
#include <titan/dp/DpParams.hh>

namespace titan_dp {

size_t DpParam::size() const
{
  switch (type) {
    case Type::kInt: return ints.size();
    case Type::kDouble: return doubles.size();
    case Type::kString: return strings.size();
  }
  return 0;
}

bool DpParam::operator==(const DpParam &other) const
{
  return name == other.name && type == other.type && dimName == other.dimName &&
    units == other.units && longName == other.longName &&
    ints == other.ints && doubles == other.doubles && strings == other.strings;
}

/////////////////////////////////////////////////////////////
// DpParams

namespace {

DpParam makeParam(const std::string &name, DpParam::Type type,
                  const std::string &dimName, const std::string &units,
                  const std::string &longName)
{
  DpParam p;
  p.name = name;
  p.type = type;
  p.dimName = dimName;
  p.units = units;
  p.longName = longName;
  return p;
}

std::string typeName(DpParam::Type type)
{
  switch (type) {
    case DpParam::Type::kInt: return "int";
    case DpParam::Type::kDouble: return "double";
    case DpParam::Type::kString: return "string";
  }
  return "?";
}

} // namespace

void DpParams::setInt(const std::string &name, int32_t value,
                      const std::string &units, const std::string &longName)
{
  DpParam p = makeParam(name, DpParam::Type::kInt, "", units, longName);
  p.ints.push_back(value);
  set(p);
}

void DpParams::setDouble(const std::string &name, double value,
                         const std::string &units, const std::string &longName)
{
  DpParam p = makeParam(name, DpParam::Type::kDouble, "", units, longName);
  p.doubles.push_back(value);
  set(p);
}

void DpParams::setString(const std::string &name, const std::string &value,
                         const std::string &longName)
{
  DpParam p = makeParam(name, DpParam::Type::kString, "", "", longName);
  p.strings.push_back(value);
  set(p);
}

void DpParams::setInts(const std::string &name, const std::string &dimName,
                       const std::vector<int32_t> &values,
                       const std::string &units, const std::string &longName)
{
  DpParam p = makeParam(name, DpParam::Type::kInt, dimName, units, longName);
  p.ints = values;
  set(p);
}

void DpParams::setDoubles(const std::string &name, const std::string &dimName,
                          const std::vector<double> &values,
                          const std::string &units, const std::string &longName)
{
  DpParam p = makeParam(name, DpParam::Type::kDouble, dimName, units, longName);
  p.doubles = values;
  set(p);
}

void DpParams::setStrings(const std::string &name, const std::string &dimName,
                          const std::vector<std::string> &values,
                          const std::string &longName)
{
  DpParam p = makeParam(name, DpParam::Type::kString, dimName, "", longName);
  p.strings = values;
  set(p);
}

void DpParams::set(const DpParam &param)
{
  if (param.name.empty()) {
    throw std::logic_error("titan_dp::DpParams: entry with no name");
  }
  if (param.isScalar() && param.size() != 1) {
    throw std::logic_error("titan_dp::DpParams: " + param.name +
                           ": an array needs a dimension name");
  }
  if (!param.isScalar() && param.size() == 0) {
    // a netCDF dimension of length 0 would be unlimited
    throw std::logic_error("titan_dp::DpParams: " + param.name + ": empty array");
  }
  if (!param.isScalar()) {
    for (const auto &e : _entries) {
      const DpParam &other = e.second;
      if (other.name != param.name && other.dimName == param.dimName &&
          other.size() != param.size()) {
        throw std::logic_error("titan_dp::DpParams: dimension " + param.dimName +
                               " used with lengths " + std::to_string(other.size()) +
                               " and " + std::to_string(param.size()));
      }
    }
  }
  _entries[param.name] = param;
}

const DpParam *DpParams::find(const std::string &name) const
{
  auto it = _entries.find(name);
  return it == _entries.end() ? nullptr : &it->second;
}

size_t DpParams::dimLen(const std::string &dimName) const
{
  for (const auto &e : _entries) {
    if (!dimName.empty() && e.second.dimName == dimName) {
      return e.second.size();
    }
  }
  return 0;
}

std::string DpParams::firstDifference(const DpParams &other) const
{
  for (const auto &e : _entries) {
    const DpParam *o = other.find(e.first);
    if (o == nullptr) {
      return e.first + " is set in one only";
    }
    const DpParam &p = e.second;
    if (p.type != o->type) {
      return e.first + ": type " + typeName(p.type) + " vs " + typeName(o->type);
    }
    if (p.dimName != o->dimName || p.size() != o->size()) {
      return e.first + ": shape differs";
    }
    if (p.units != o->units || p.longName != o->longName) {
      return e.first + ": units or long name differ";
    }
    if (p != *o) {
      return e.first + ": values differ";
    }
  }
  for (const auto &e : other._entries) {
    if (find(e.first) == nullptr) {
      return e.first + " is set in one only";
    }
  }
  return "";
}

} // namespace titan_dp
