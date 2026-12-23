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
/////////////////////////////////////////////////////////////
// FieldsPrint.hh
//
// Mike Dixon, EOL, NCAR, P.O.Box 3000, Boulder, CO, 80307-3000, USA
//
// Dec 2026
//
/////////////////////////////////////////////////////////////
//
// Generic printing of TitanDP rows, driven by the field tables
// (titan/dp/Fields.hh), for the fields output format of
// PrintTitanDP. Nothing here names a field, so new columns are
// printed without code changes.
//
//  - printBlock(): one row as 'name = value units' lines
//  - printTable(): many rows of one type, one line per row, under a
//    header line of field names (for the detail tables)
//
// Units tokens (km or deg) are resolved for the grid passed in.
// Times (units "seconds since ...") are printed as unix seconds and
// as a UTC date-time. Floats are printed with 7 significant digits
// and doubles with 15, enough to tell any two stored values apart.
//
/////////////////////////////////////////////////////////////

#ifndef FieldsPrint_HH
#define FieldsPrint_HH

#include <algorithm>
#include <array>
#include <cstdio>
#include <ctime>
#include <string>
#include <type_traits>
#include <vector>
#include <titan/dp/DpParams.hh>
#include <titan/dp/ExtColumns.hh>
#include <titan/dp/Fields.hh>
#include <titan/dp/Grid.hh>
#include <titan/dp/Span.hh>

namespace fields_print {

// UTC date-time of a unix time, as yyyy/mm/dd hh:mm:ss

inline std::string timeStr(int64_t utime)
{
  time_t t = (time_t) utime;
  struct tm tms;
  gmtime_r(&t, &tms);
  char text[64];
  snprintf(text, sizeof(text), "%.4d/%.2d/%.2d %.2d:%.2d:%.2d",
           tms.tm_year + 1900, tms.tm_mon + 1, tms.tm_mday,
           tms.tm_hour, tms.tm_min, tms.tm_sec);
  return text;
}

inline bool isTimeUnits(const std::string &units)
{
  return units.rfind("seconds since", 0) == 0;
}

// one value as text

inline std::string valueStr(float val)
{
  char text[64];
  snprintf(text, sizeof(text), "%.7g", val);
  return text;
}

inline std::string valueStr(double val)
{
  char text[64];
  snprintf(text, sizeof(text), "%.15g", val);
  return text;
}

inline std::string valueStr(int32_t val)
{
  return std::to_string(val);
}

inline std::string valueStr(int64_t val)
{
  return std::to_string(val);
}

template <size_t N>
std::string valueStr(const std::array<float, N> &vals)
{
  std::string text;
  for (size_t i = 0; i < N; i++) {
    if (i > 0) {
      text += " ";
    }
    text += valueStr(vals[i]);
  }
  return text;
}

// One row as 'name = value units' lines, in table order.

template <class Row>
void printBlock(FILE *out, const char *indent, const Row &row,
                const titan_dp::Grid &grid)
{
  titan_dp::visitFields(row, [&](const titan_dp::FieldInfo &info,
                                 const auto &value) {
    std::string units = titan_dp::resolveUnits(info.units, grid);
    std::string text = valueStr(value);
    using V = std::decay_t<decltype(value)>;
    if constexpr (std::is_same_v<V, int64_t>) {
      if (isTimeUnits(units)) {
        text += " (" + timeStr(value) + ")";
        units.clear();
      }
    }
    if (units.empty()) {
      fprintf(out, "%s%s = %s\n", indent, info.name.c_str(), text.c_str());
    } else {
      fprintf(out, "%s%s = %s %s\n", indent, info.name.c_str(),
              text.c_str(), units.c_str());
    }
  });
}

// Rows of one type, one line per row, with a leading row-number
// column. Columns are as wide as their name, and at least 10.
// Intended for the detail tables, whose fields are scalars.

template <class Row>
void printTable(FILE *out, const char *indent, const char *title,
                titan_dp::Span<const Row> rows, const titan_dp::Grid &grid)
{

  std::vector<std::string> names;
  std::vector<std::string> units;
  titan_dp::forEachField<Row>([&](const titan_dp::FieldInfo &info, auto) {
    names.push_back(info.name);
    units.push_back(titan_dp::resolveUnits(info.units, grid));
  });
  std::vector<int> widths;
  for (const std::string &name : names) {
    widths.push_back(std::max<int>(10, (int) name.size()));
  }

  fprintf(out, "%s%s: %zu rows\n", indent, title, rows.size());
  if (rows.empty()) {
    return;
  }
  fprintf(out, "%s%6s", indent, "row");
  for (size_t i = 0; i < names.size(); i++) {
    fprintf(out, " %*s", widths[i], names[i].c_str());
  }
  fprintf(out, "\n%s%6s", indent, "");
  for (size_t i = 0; i < units.size(); i++) {
    fprintf(out, " %*s", widths[i], units[i].empty() ? "-" : units[i].c_str());
  }
  fprintf(out, "\n");

  for (size_t irow = 0; irow < rows.size(); irow++) {
    fprintf(out, "%s%6zu", indent, irow);
    size_t icol = 0;
    titan_dp::visitFields(rows[irow], [&](const titan_dp::FieldInfo &,
                                          const auto &value) {
      fprintf(out, " %*s", widths[icol], valueStr(value).c_str());
      icol++;
    });
    fprintf(out, "\n");
  }

}

// An extension column value of row irow: one value, or for a 2-D
// column its values, space separated, in brackets.

inline std::string extValueStr(const titan_dp::ExtColumnSet &ext,
                               size_t icol, size_t irow)
{
  const titan_dp::ExtColumn &col = ext.column(icol);
  if (col.dimName.empty()) {
    return valueStr(ext.value(icol, irow));
  }
  std::string text = "[";
  for (size_t k = 0; k < col.width; k++) {
    if (k > 0) {
      text += " ";
    }
    text += valueStr(ext.value(icol, irow, k));
  }
  return text + "]";
}

// The DP settings as 'name = value(s) units' lines; arrays are
// listed with their dimension.

inline void printDpParams(FILE *out, const char *indent,
                          const titan_dp::DpParams &params)
{
  using titan_dp::DpParam;
  for (const auto &e : params.entries()) {
    const DpParam &p = e.second;
    std::string text;
    for (size_t i = 0; i < p.size(); i++) {
      if (i > 0) {
        text += ", ";
      }
      switch (p.type) {
        case DpParam::Type::kInt: text += std::to_string(p.ints[i]); break;
        case DpParam::Type::kDouble: text += valueStr(p.doubles[i]); break;
        case DpParam::Type::kString: text += "\"" + p.strings[i] + "\""; break;
      }
    }
    if (!p.isScalar()) {
      text = "{" + text + "} (" + p.dimName + ")";
    }
    fprintf(out, "%s%s = %s%s%s\n", indent, p.name.c_str(), text.c_str(),
            p.units.empty() ? "" : " ", p.units.c_str());
  }
}

// a list of integers, space separated

template <class T>
std::string listStr(titan_dp::Span<const T> vals)
{
  std::string text;
  for (size_t i = 0; i < vals.size(); i++) {
    if (i > 0) {
      text += " ";
    }
    text += std::to_string(vals[i]);
  }
  return text;
}

} // namespace fields_print

#endif
