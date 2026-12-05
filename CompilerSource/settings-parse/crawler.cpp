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

#include <iostream>
#include <string>
#include <list>

using namespace std;

#include "crawler.h"
#include "utility.h"

#include "eyaml/eyaml.h"

#include "parser/object_storage.h"
#include "OS_Switchboard.h"
#include "languages/language_adapter.h"

namespace extensions
{
  static inline string unmangled_type_pre(string str) { 
    size_t pm = str.find_first_of(")[");
    return pm == string::npos ? str : str.substr(0,pm);
  }
  static inline string unmangled_type_suf(string str) {
    size_t pm = str.find_first_of(")[");
    return pm == string::npos ? "" : str.substr(pm);
  }
  void parse_extensions(vector<string> exts) {
    parsed_extensions.clear();
    
    for (const auto& extension : exts)
    {
      // Normalize separators before validating the path.
      string normalized = extension;
      for (char& c : normalized)
        if (c == '\\') c = '/';

      const std::filesystem::path extension_path(normalized);

      // Extensions must be relative to the ENIGMA extension directory.
      if (normalized.empty() ||
          extension_path.is_absolute() ||
          extension_path.has_root_name() ||
          extension_path.has_root_directory() ||
          normalized.find(':') != string::npos ||
          normalized.find('"') != string::npos ||
          normalized.find('\n') != string::npos ||
          normalized.find('\r') != string::npos)
      {
        cerr << "ERROR! Invalid extension path: "
             << extension << endl;
        continue;
      }

      bool invalid_path = false;
      for (const auto& component : extension_path)
      {
        if (component == "..")
        {
          invalid_path = true;
          break;
        }
      }

      if (invalid_path) {
        cerr << "ERROR! Extension path traversal rejected: "
             << extension << endl;

        continue;
      }
		
     parsed_extension pe;
      pe.pathname = extension_path.lexically_normal().generic_string();
      size_t pos = pe.pathname.find_last_of('/');
      pe.name = pos == string::npos ? pe.pathname : pe.pathname.substr(pos + 1);
      pe.path = pos == string::npos ? "" : pe.pathname.substr(0, pos + 1);
      for (pos = 0; pos < pe.path.length(); pos++)
        if (pe.path[pos] == '\\')
          pe.path[pos] = '/';
      
      const auto descriptor_path =
          enigma_root / "ENIGMAsystem/SHELL" /
          extension_path.lexically_normal() / "About.ey";

      ifstream iey(descriptor_path.u8string().c_str());
     if (!iey.is_open()) {
        cerr << "ERROR! Failed to open extension descriptor for "
             << pe.pathname << endl;
        continue;
      }

      ey_data about = parse_eyaml(iey, pe.pathname);
      pe.implements = about.get("implement");
      pe.init = about.get("init");

      parsed_extensions.push_back(pe);
    }
  }
  
  map<string, sdk_descriptor> all_platforms;
  typedef map<string, sdk_descriptor>::iterator platIter;
  
  string uname_s = CURRENT_PLATFORM_NAME;
  
  void determine_target()
  {
    all_platforms.clear();
    cout << "\n\n\n\nStarting platform inspection\n";
   std::error_code ec;
    const std::filesystem::path platforms_path =
        enigma_root / "ENIGMAsystem/SHELL/Platforms";	
    std::filesystem::directory_iterator it(platforms_path, ec);
    const std::filesystem::directory_iterator end;

    if (ec) {
      cerr << "ERROR! Cannot inspect platform directory `"
           << platforms_path << "': " << ec.message() << endl;
    }

    for (; !ec && it != end; it.increment(ec))
    {
      const auto& ef = *it;
      const bool is_directory = ef.is_directory(ec);
      if (ec) {
        cerr << "WARNING! Cannot inspect `"
             << ef.path() << "': " << ec.message() << endl;
        ec.clear();
       continue;
      }

      if (!is_directory) continue;

      const std::filesystem::path ef_path =
          ef.path() / "Info/About.ey";
      ifstream ext(ef_path.c_str(), ios_base::in);
      if (!ext.is_open()) continue;

      cout << " - " << ef_path << ": Opened.\n";
      ey_data dat = parse_eyaml(ext,ef.path().u8string());
      eyit hasname = dat.values.find("represents");
      if (hasname == dat.values.end()) {
        cout << "Skipping invalid platform API under `" << ef.path().u8string() << "': File does not specify an OS it represents.";
        continue;
      }
    }

  if (ec)
    cerr << "ERROR! Failed to inspect platform directory `"
         << platforms_path << "': " << ec.message() << endl; 
              
      sdk_descriptor& sdk = all_platforms[toUpper(ef.path().u8string())];
      sdk.name   = dat.get("name");
      sdk.author = dat.get("author");
      sdk.build_platforms = dat.get("build-platforms");
      sdk.description = dat.get("description");
      sdk.identifier  = dat.get("identifier");
      sdk.represents  = dat.get("represents");
    }
    
    if (targetAPI.windowSys != "")
      targetSDK = all_platforms[toUpper(targetAPI.windowSys)];
    else
    {
      string iun = toUpper(uname_s);
      for (platIter i = all_platforms.begin(); i != all_platforms.end(); i++)
        if (toUpper(i->second.represents) == iun)
      {
        targetSDK = i->second;
        break;
      }
    }
  }
}
