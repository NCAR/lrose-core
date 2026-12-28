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
// titan/dp/Span.hh
//
// A minimal non-owning view of a contiguous array, standing in for
// C++20 std::span (the build is C++17).
//
// A Span does not own its data. It is valid only as long as the
// vector it points into is not resized or destroyed: callers must not
// hold a Span across a call that adds rows to the table it views
// (Dataset::addStorm(), TrackSet::addSimple(), ...).
//
// Mike Dixon, EOL, NCAR, Boulder, CO, USA
// Dec 2026
//
////////////////////////////////////////////////////////////////

#ifndef TITANDP_SPAN_HH
#define TITANDP_SPAN_HH

#include <cassert>
#include <cstddef>

namespace titan_dp {

template <class T>
class Span {

public:

  Span() = default;
  Span(T *data, size_t size) : _data(data), _size(size) {}

  T *data() const { return _data; }
  size_t size() const { return _size; }
  bool empty() const { return _size == 0; }

  T &operator[](size_t i) const {
    assert(i < _size);
    return _data[i];
  }

  T *begin() const { return _data; }
  T *end() const { return _data + _size; }

  // a Span<T> converts to a Span<const T>

  operator Span<const T>() const { return Span<const T>(_data, _size); }

private:

  T *_data = nullptr;
  size_t _size = 0;

};

} // namespace titan_dp

#endif
