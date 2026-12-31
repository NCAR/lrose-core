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
// titan/dp/Fields.hh
//
// Field tables: the schema of the TitanDP data model (design doc
// §3.2).
//
// Every row type in Rows.hh has a table listing each member once,
// with its NetCDF variable name, units and long name, through a C++
// member pointer. The serializer, the printer and the tests are
// generic code driven by these tables, so adding a property means
// adding the struct member and one table row.
//
// Two kinds of table:
//
//  - LeafField<S>: members of scalar or fixed-array type. Used for
//    the structs embedded in rows (Grid, FcastProps, Contingency,
//    DpProps).
//  - Field<Row>: as LeafField, plus Embed<Row, Sub> entries, which
//    include a whole embedded struct through its own leaf table, with
//    a name prefix. Embedding is one level deep only: leaf tables
//    cannot embed, which keeps the templates finite.
//
// Use forEachField<Row>(f) to walk a table without a row (to define
// variables, or to read or write a whole column), and
// visitFields(row, f) to walk the values of one row (to print it).
//
// Units are given as strings. Two tokens stand for units that depend
// on the grid (km or deg): "@horiz" and "@speed". resolveUnits()
// replaces them, given the Grid.
//
// Mike Dixon, EOL, NCAR, Boulder, CO, USA
// Dec 2026
//
////////////////////////////////////////////////////////////////

#ifndef TITANDP_FIELDS_HH
#define TITANDP_FIELDS_HH

#include <cstdint>
#include <string>
#include <type_traits>
#include <variant>
#include <vector>
#include <titan/dp/Grid.hh>
#include <titan/dp/Rows.hh>

namespace titan_dp {

/////////////////////////////////////////////////////////////
// units tokens, resolved at run time from the grid

inline constexpr const char *kUnitsHoriz = "@horiz";   // km or deg
inline constexpr const char *kUnitsSpeed = "@speed";   // km/hr or deg/hr

// Replace the units tokens in units, for the given grid.

std::string resolveUnits(const std::string &units, const Grid &grid);

// Units of the rate of change, per hour, of a quantity in the given
// units: "km" -> "km/hr", "m3/s" -> "(m3/s)/hr". Tokens are kept, so
// the result is resolved later with resolveUnits().

std::string unitsPerHour(const std::string &units);

/////////////////////////////////////////////////////////////
// table entry types

// a member of struct S, of one of the types the model uses

template <class S>
using LeafMember = std::variant<float S::*,
                                double S::*,
                                int32_t S::*,
                                int64_t S::*,
                                PolyArray S::*,
                                WeightsArray S::*>;

template <class S>
struct LeafField {
  const char *name;      // NetCDF variable name
  LeafMember<S> member;
  const char *units;     // may hold a units token
  const char *longName;  // NetCDF long_name
  // Keep units and long name as they are in a per-hour Embed: for a
  // member that holds a value rather than a rate even there, such as
  // the storm speed and direction the tracker stores in dval_dt.
  bool keepUnits = false;
};

// an embedded struct, included through its leaf table

template <class Row, class Sub>
struct Embed {
  Sub Row::*member;
  const std::vector<LeafField<Sub>> &(*fields)();  // the Sub's table
  bool perHour;  // units of the embedded fields are per hour
};

template <class Row>
using RowMember = std::variant<float Row::*,
                               double Row::*,
                               int32_t Row::*,
                               int64_t Row::*,
                               PolyArray Row::*,
                               WeightsArray Row::*,
                               Embed<Row, Grid>,
                               Embed<Row, FcastProps>,
                               Embed<Row, Contingency>,
                               Embed<Row, DpProps>,
                               Embed<Row, LayerDpProps>>;

// For an Embed entry, name is the prefix put in front of the names of
// the embedded fields, and longName the prefix of their long names;
// units is unused.

template <class Row>
struct Field {
  const char *name;
  RowMember<Row> member;
  const char *units;
  const char *longName;
};

/////////////////////////////////////////////////////////////
// the tables (defined in Fields.cc)

const std::vector<LeafField<Grid>> &gridFields();
const std::vector<LeafField<FcastProps>> &fcastPropsFields();
const std::vector<LeafField<Contingency>> &contingencyFields();
const std::vector<LeafField<DpProps>> &dpPropsFields();
const std::vector<LeafField<LayerDpProps>> &layerDpPropsFields();

const std::vector<Field<StormParams>> &stormParamsFields();
const std::vector<Field<ScanRow>> &scanFields();
const std::vector<Field<GpropsRow>> &gpropsFields();
const std::vector<Field<LayerRow>> &layerFields();
const std::vector<Field<HistRow>> &histFields();
const std::vector<Field<RunRow>> &runFields();
const std::vector<Field<TrackingParams>> &trackingParamsFields();
const std::vector<Field<EntryRow>> &entryFields();
const std::vector<Field<SimpleTrackRow>> &simpleTrackFields();
const std::vector<Field<ComplexTrackRow>> &complexTrackFields();

// fieldsOf<Row>() selects the table for a row type, for generic code

template <class Row> const std::vector<Field<Row>> &fieldsOf();
template <> inline const std::vector<Field<StormParams>> &fieldsOf() { return stormParamsFields(); }
template <> inline const std::vector<Field<ScanRow>> &fieldsOf() { return scanFields(); }
template <> inline const std::vector<Field<GpropsRow>> &fieldsOf() { return gpropsFields(); }
template <> inline const std::vector<Field<LayerRow>> &fieldsOf() { return layerFields(); }
template <> inline const std::vector<Field<HistRow>> &fieldsOf() { return histFields(); }
template <> inline const std::vector<Field<RunRow>> &fieldsOf() { return runFields(); }
template <> inline const std::vector<Field<TrackingParams>> &fieldsOf() { return trackingParamsFields(); }
template <> inline const std::vector<Field<EntryRow>> &fieldsOf() { return entryFields(); }
template <> inline const std::vector<Field<SimpleTrackRow>> &fieldsOf() { return simpleTrackFields(); }
template <> inline const std::vector<Field<ComplexTrackRow>> &fieldsOf() { return complexTrackFields(); }

/////////////////////////////////////////////////////////////
// generic walking

// What a visitor gets for each leaf field. Names and long names of
// embedded fields have their prefixes applied; units may still hold
// tokens (see resolveUnits()).

struct FieldInfo {
  std::string name;
  std::string units;
  std::string longName;
};

// Accessors: callables that return a reference to one field of a
// row, for a whole column at a time.

template <class Row, class T>
struct DirectAccess {
  using value_type = T;
  T Row::*member;
  T &operator()(Row &row) const { return row.*member; }
  const T &operator()(const Row &row) const { return row.*member; }
};

template <class Row, class Sub, class T>
struct NestedAccess {
  using value_type = T;
  Sub Row::*outer;
  T Sub::*inner;
  T &operator()(Row &row) const { return (row.*outer).*inner; }
  const T &operator()(const Row &row) const { return (row.*outer).*inner; }
};

namespace detail {
template <class T> struct IsEmbed : std::false_type {};
template <class R, class S> struct IsEmbed<Embed<R, S>> : std::true_type {};
template <class T> struct EmbedSub {};
template <class R, class S> struct EmbedSub<Embed<R, S>> { using type = S; };
}

// Call f(const FieldInfo &info, Accessor acc) for every leaf field of
// Row, in table order, where acc(row) returns a reference to the
// field's value in row. The value type is Accessor::value_type: one
// of float, double, int32_t, int64_t, PolyArray, WeightsArray.

template <class Row, class F>
void forEachField(F &&f)
{
  for (const Field<Row> &fld : fieldsOf<Row>()) {
    std::visit([&](auto mem) {
      using M = decltype(mem);
      if constexpr (detail::IsEmbed<M>::value) {
        for (const auto &leaf : mem.fields()) {
          FieldInfo info;
          info.name = std::string(fld.name) + leaf.name;
          if (mem.perHour && leaf.keepUnits) {
            info.units = leaf.units;
            info.longName = leaf.longName;
          } else {
            info.units = mem.perHour ? unitsPerHour(leaf.units) : leaf.units;
            info.longName = std::string(fld.longName) + leaf.longName;
          }
          std::visit([&](auto inner) {
            using Sub = typename detail::EmbedSub<M>::type;
            using V = std::remove_reference_t<
              decltype(std::declval<Sub &>().*inner)>;
            f(info, NestedAccess<Row, Sub, V>{mem.member, inner});
          }, leaf.member);
        }
      } else {
        using V = std::remove_reference_t<decltype(std::declval<Row &>().*mem)>;
        FieldInfo info{fld.name, fld.units, fld.longName};
        f(info, DirectAccess<Row, V>{mem});
      }
    }, fld.member);
  }
}

// Call f(const FieldInfo &info, V &value) for every leaf field of one
// row. Row may be const, and value is then const too.

template <class Row, class F>
void visitFields(Row &row, F &&f)
{
  using R = std::remove_const_t<Row>;
  forEachField<R>([&](const FieldInfo &info, auto acc) {
    f(info, acc(row));
  });
}

} // namespace titan_dp

#endif
