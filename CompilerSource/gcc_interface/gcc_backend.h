/********************************************************************************\
**                                                                              **
**  Copyright (C) 2008 Josh Ventura                                             **
**                                                                              **
**  This file is a part of the ENIGMA Development Environment.                  **
**                                                                              **
**                                                                              **
**  ENIGMA is free software: you can redistribute it and/or modify it under the **
**  terms of the GNU General Public License as published by the Free Software   **
**  Foundation, version 3 of the license or any later version.                  **
**                                                                              **
**  This application and its source code is distributed AS-IS, WITHOUT ANY      **
**  WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS   **
**  FOR A PARTICULAR PURPOSE. See the GNU General Public License for more       **
**  details.                                                                    **
**                                                                              **
**  You should have recieved a copy of the GNU General Public License along     **
**  with this code. If not, see <http://www.gnu.org/licenses/>                  **
**                                                                              **
**  ENIGMA is an environment designed to create games and other programs with a **
**  high-level, fully compilable language. Developers of ENIGMA or anything     **
**  associated with ENIGMA are in no way responsible for its users or           **
**  applications created by its users, or damages caused by the environment     **
**  or programs made in the environment.                                        **
**                                                                              **
\********************************************************************************/

//Sometimes I wonder if licenses waste space. *Whistles*
#ifndef GCC_BACKEND_H
#define GCC_BACKEND_H

#include "general/parse_basics_old.h"


#include <string>
#include <vector>
#include <map>
#include <sstream> // std::stringstream
#include <fstream> // std::ifstream
#include <iostream> // std::cerr
#include <cstdlib>
#include <cstddef>

// TODO: delete me once this has a permenant home in shared
inline std::string fc(const char* fn) {
  if (fn == nullptr) 
    return ""; 
 	
  std::ifstream t(fn);
  
  if (!t.is_open()) {
    std::cerr << "Failed to open " << fn << std::endl;
    return "";
  }
  
  std::stringstream buffer;
  buffer << t.rdbuf();
 
  if (t.bad()) { 
    std::cerr << "Failed to read " << fn << std::endl; 
    return ""; 
  } 
   
  return buffer.str();
}

inline int rdir_system(std::string x, std::string y) { return system((x + " " + y).c_str()); }

static inline std::vector<std::string> explode(const std::string& n) {
  std::vector<std::string> ret;
  size_t pos = 0;
  const size_t length = n.length();

  while (pos < length) {
    while (pos < length && is_useless(n[pos]))
      ++pos;

    if (pos >= length)
      break;

    const size_t epos = n.find(',', pos);
    const size_t end = epos == std::string::npos ? length : epos;

    size_t trimmed_end = end;
    while (trimmed_end > pos && is_useless(n[trimmed_end - 1]))
      --trimmed_end;

    if (trimmed_end > pos)
      ret.push_back(n.substr(pos, trimmed_end - pos));

    if (epos == std::string::npos)
      break;

    pos = epos + 1;
  }

  return ret;
}

#endif
