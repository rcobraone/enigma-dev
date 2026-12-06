/**
 * @file value.cpp
 * @brief Source implementing constructors and destructors for \c jdi::value.
 * 
 * @section License
 * 
 * Copyright (C) 2011-2012 Josh Ventura
 * This file is part of JustDefineIt.
 * 
 * JustDefineIt is free software: you can redistribute it and/or modify it under
 * the terms of the GNU General Public License as published by the Free Software
 * Foundation, version 3 of the License, or (at your option) any later version.
 * 
 * JustDefineIt is distributed in the hope that it will be useful, but WITHOUT ANY 
 * WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A
 * PARTICULAR PURPOSE. See the GNU General Public License for more details.
 * 
 * You should have received a copy of the GNU General Public License along with
 * JustDefineIt. If not, see <http://www.gnu.org/licenses/>.
**/

#include "value.h"
#include <cstdio>
#include <cstring>
#include <cfloat>
#include <cmath>

namespace jdi {
  value::value(): type(VT_NONE) { val.d = 0; }
  value::value(const VT& t): type(t) {
    switch (type) {
      case VT_STRING:
        val.s = nullptr;
        break;
      case VT_INTEGER:
        val.i = 0;
        break;
      case VT_DOUBLE:
      case VT_DEPENDENT:
      case VT_NONE:
      default:
        val.d = 0.0;
        break;
    }
  }
  value::value(double v): type(VT_DOUBLE)  { val.d = v; }
  value::value(long v):   type(VT_INTEGER) { val.i = v; }
  value::value(const char* v): type(VT_STRING) { val.s = v; }
  value::value(std::string v): type(VT_STRING) {
    char* s = new char[v.length() + 1];
    for (size_t i = 0; i < v.length(); i++)
      s[i] = v[i];
    s[v.length()] = 0;
    val.s = s;
  }
  value::value(const value& v): val(v.val), type(v.type) {
    if (type == VT_STRING) {
      if (v.val.s) {
        size_t l = strlen(v.val.s) + 1;
        char* copy = new char[l];
        memcpy(copy, v.val.s, l);
        val.s = copy;
      } else {
        val.s = nullptr;
      }
    }
  }

  value& value::operator=(const value& v) {
    if (this == &v)
      return *this;

    value copy(v);

    if (type == VT_STRING)
      delete[] val.s;

    val = copy.val;
    type = copy.type;
    copy.type = VT_NONE;
    return *this;
  }
 
  value::~value() { if (type == VT_STRING) delete[] val.s; }
  
  std::string value::toString() const {
    char buf[128];
    switch (type) {
      case VT_DOUBLE:    sprintf(buf, "%.32g", val.d); return buf;
      case VT_INTEGER:   sprintf(buf, "%ld", val.i);   return buf;
      case VT_STRING:    return val.s ? val.s : "";
      case VT_DEPENDENT: return "(<dependent value>)";
      case VT_NONE:      return "<nothing>";
      default:           return "<ERROR!>";
    }
  }
  
  bool value::operator==(const value& other) const { if (type != other.type) return false;
    switch (type) { case VT_DOUBLE: return fabs(val.d - other.val.d) <= DBL_EPSILON; case VT_INTEGER: return val.i == other.val.i; case VT_STRING: return val.s == other.val.s || (val.s && other.val.s && strcmp(val.s, other.val.s) == 0); case VT_DEPENDENT: case VT_NONE: default: return true; }
  }
  bool value::operator!=(const value& other) const { if (type != other.type) return true;
    switch (type) { case VT_DOUBLE: return fabs(val.d - other.val.d) > DBL_EPSILON; case VT_INTEGER: return val.i != other.val.i; case VT_STRING: return strcmp(val.s, other.val.s); case VT_DEPENDENT: case VT_NONE: default: return false; }
  }
  bool value::operator>(const value& other) const { if (type > other.type) return true; if (type < other.type) return false;
    switch (type) { case VT_DOUBLE: return val.d > other.val.d; case VT_INTEGER: return val.i > other.val.i; case VT_STRING: return strcmp(val.s, other.val.s) > 0; case VT_DEPENDENT: case VT_NONE: default: return false; }
  }
  bool value::operator<(const value& other) const { if (type > other.type) return false; if (type < other.type) return true;
    switch (type) { case VT_DOUBLE: return val.d < other.val.d; case VT_INTEGER: return val.i < other.val.i; case VT_STRING: return strcmp(val.s, other.val.s) < 0; case VT_DEPENDENT: case VT_NONE: default: return false; }
  }
  bool value::operator>=(const value& other) const { if (type > other.type) return true; if (type < other.type) return false;
    switch (type) { case VT_DOUBLE: return val.d >= other.val.d; case VT_INTEGER: return val.i >= other.val.i; case VT_STRING: return strcmp(val.s, other.val.s) >= 0; case VT_DEPENDENT: case VT_NONE: default: return true; }
  }
  bool value::operator<=(const value& other) const { if (type > other.type) return false; if (type < other.type) return true;
    switch (type) { case VT_DOUBLE: return val.d <= other.val.d; case VT_INTEGER: return val.i <= other.val.i; case VT_STRING: return strcmp(val.s, other.val.s) <= 0; case VT_DEPENDENT: case VT_NONE: default: return true; }
  }
  
  value::operator int()    const { if (type == VT_INTEGER) return val.i; if (type == VT_DOUBLE) return (int)val.d; return 0; }
  value::operator long()   const { if (type == VT_INTEGER) return val.i; if (type == VT_DOUBLE) return (long)val.d; return 0; }
  value::operator double() const { if (type == VT_DOUBLE) return val.d; if (type == VT_INTEGER) return val.i; return 0; }
  value::operator bool()   const { if (type == VT_INTEGER) return val.i != 0; if (type == VT_DOUBLE) return val.d != 0.0; if (type == VT_STRING) return val.s && val.s[0] != '\0'; return 0; 
  value::operator const char*() const { if (type == VT_STRING) return val.s; return NULL; }
}
