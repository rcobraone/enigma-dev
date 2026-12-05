/**
  @file  lang_CPP.cpp
  @brief Implements much of the C++ languages adapter class.
  
  @section License
    Copyright (C) 2008-2012 Josh Ventura
    This file is a part of the ENIGMA Development Environment.

    ENIGMA is free software: you can redistribute it and/or modify it under the
    terms of the GNU General Public License as published by the Free Software
    Foundation, version 3 of the license or any later version.

    This application and its source code is distributed AS-IS, WITHOUT ANY WARRANTY; 
    without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR
    PURPOSE. See the GNU General Public License for more details.

    You should have recieved a copy of the GNU General Public License along
    with this code. If not, see <http://www.gnu.org/licenses/>
**/

#include "settings.h"
#include <ctime>
#include <cstdio>
#include <set>
#include "languages/lang_CPP.h"

string lang_CPP::get_name() { return "C++"; }

void lang_CPP::load_extension_locals() {
  if (!namespace_enigma) {
    cerr << "ERROR! ENIGMA namespace not found." << endl;
    return;
  }

  for (size_t i = 0; i < parsed_extensions.size(); ++i) {
    if (parsed_extensions[i].implements.empty())
      continue;

    jdi::definition* implements =
        namespace_enigma->look_up(parsed_extensions[i].implements);

    if (!implements || !(implements->flags & jdi::DEF_SCOPE)) {
      cerr << "ERROR! Extension implements "
           << parsed_extensions[i].implements
           << " without defining a valid scope!" << endl;
      continue;
    }

    if (!(implements->flags & jdi::DEF_CLASS)) {
      cerr << "WARNING! Extension implements non-class "
           << parsed_extensions[i].implements << "!" << endl;
    }

   auto* iscope = static_cast<jdi::definition_scope*>(implements);

    for (jdi::definition_scope::defiter it = iscope->members.begin();
         it != iscope->members.end(); ++it) {

      if (!it->second) {
        cerr << "WARNING! Null extension definition: "
             << it->first << endl;
        continue;
      }

      if (!(it->second->flags & jdi::DEF_TYPED)) {
        cout << "WARNING: Non-scalar `" << it->first
             << "' ignored." << endl;
        continue;
      }

      shared_object_locals.insert(it->first);
    }
  }
}

#ifdef _WIN32
 #define byte __windows_byte_workaround
 #include <windows.h>
 #undef byte
 #define DLLEXPORT extern "C" __declspec(dllexport)
   #define DECLARE_TIME_TYPE clock_t
   #define CURRENT_TIME(t) t = clock()
   #define PRINT_TIME(ts, te) (((te - ts) * 1000)/CLOCKS_PER_SEC)
#else
 #define DLLEXPORT extern "C"
 #include <cstdio>
 #include <sys/time.h>
   #define DECLARE_TIME_TYPE timeval
   #define CURRENT_TIME(t) gettimeofday(&t,NULL)
   #define PRINT_TIME(ts,te) ((double(te.tv_sec - ts.tv_sec) + double(te.tv_usec - ts.tv_usec)/1000000.0)*1000)
#endif


#include "settings-parse/parse_ide_settings.h"
#include "settings-parse/crawler.h"

#include <System/builtins.h>

void parser_init();

syntax_error *lang_CPP::definitionsModified(const char* wscode, const char* targetYaml)
{
  cout << "Parsing settings..." << endl;
    parse_ide_settings(targetYaml);
  
  cout << targetYaml << endl;
  
  cout << "Creating swap." << endl;

  // Invalidate pointers into the previous JDI context.
  namespace_enigma = nullptr;
  namespace_enigma_user = nullptr;
  enigma_type__var = nullptr;
  enigma_type__variant = nullptr;
  enigma_type__varargs = nullptr;
  
  delete main_context;
  main_context = nullptr;  
  main_context = new jdi::context();
  
  cout << "Dumping whiteSpace definitions..." << endl;
  FILE *of = wscode ? fopen((codegen_directory/"Preprocessor_Environment_Editable/IDE_EDIT_whitespace.h").u8string().c_str(),"wb") : NULL;
  if (of) fputs(wscode,of), fclose(of);
  
  cout << "Opening ENIGMA for parse..." << endl;
  
  llreader f(
      (enigma_root / "ENIGMAsystem/SHELL/SHELLmain.cpp")
          .u8string().c_str()
  );

  DECLARE_TIME_TYPE ts, te;

  if (!f.is_open()) {
    cerr << "ERROR: Cannot open ENIGMAsystem/SHELL/SHELLmain.cpp."
         << endl;

    ide_passback_error.set(
        0, 0, 0,
        "Cannot open ENIGMAsystem/SHELL/SHELLmain.cpp."
    );

    return &ide_passback_error;
  }

  CURRENT_TIME(ts);
  const int res = main_context->parse_C_stream(f, "SHELLmain.cpp");
  CURRENT_TIME(te);

  if (res != 0) {
    cerr << "ERROR: Failed to parse SHELLmain.cpp." << endl;

    ide_passback_error.set(
        0, 0, 0,
        "Failed to parse SHELLmain.cpp."
    );

    return &ide_passback_error;
  } else {
    cerr << "ERROR: Cannot open SHELLmain.cpp for parsing."
         << endl;    
  }
  
  jdi::definition *d;
  if ((d = main_context->get_global()->look_up("variant"))) {
    enigma_type__variant = d;   
    if (!(d->flags & jdi::DEF_TYPENAME))
      cerr << "ERROR! ENIGMA's variant is not a type!" << endl;
    else
      cout << "Successfully loaded builtin variant type" << endl;
  } else cerr << "ERROR! No variant type found!" << endl;
  if ((d = main_context->get_global()->look_up("var"))) {
    enigma_type__var = d;
    if (!(d->flags & jdi::DEF_TYPENAME))
      cerr << "ERROR! ENIGMA's var is not a type!" << endl;
    else
      cout << "Successfully loaded builtin var type" << endl;
  } else cerr << "ERROR! No var type found!" << endl;
  if ((d = main_context->get_global()->look_up("enigma"))) {
    if (d->flags & jdi::DEF_NAMESPACE) {
      namespace_enigma = (jdi::definition_scope*) d;
      if ((d = namespace_enigma->look_up("varargs"))) {
        enigma_type__varargs = d;
        if (!(d->flags & jdi::DEF_TYPENAME))
          cerr << "ERROR! ENIGMA's varargs is not a type!" << endl;
        else
          cout << "Successfully loaded builtin varargs type" << endl;
      } else cerr << "ERROR! No varargs type found!" << endl;
    } else cerr << "ERROR! Namespace enigma is... not a namespace!" << endl;
  } else cerr << "ERROR! Namespace enigma not found!" << endl;
  namespace_enigma_user = main_context->get_global();
  if ((d = main_context->get_global()->look_up("enigma_user"))) {
    if (d->flags & jdi::DEF_NAMESPACE) {
      namespace_enigma_user = (jdi::definition_scope*) d;
    } else cerr << "ERROR! Namespace enigma_user is... not a namespace!" << endl;
  } else cerr << "ERROR! Namespace enigma_user not found!" << endl;
  


if (res != 0) {
    cerr << "ERROR: Failed to parse ENIGMA engine file."
         << endl;

    ide_passback_error.set(
        0,
        0,
        0,
        "Failed to parse ENIGMA engine file. See compiler output."
    );

    return &ide_passback_error;
  } 
  else {    
    cout << "Successfully parsed ENIGMA's engine (" << PRINT_TIME(ts,te) << "ms)\n"
    << "++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++\n";
    //cout << "Namespace std contains " << global_scope.members["std"]->members.size() << " items.\n";
  }
  
  cout << "Creating dummy primitives for old ENIGMA" << endl;
  for (jdip::tf_iter it = jdip::builtin_declarators.begin(); it != jdip::builtin_declarators.end(); ++it) {
    main_context->get_global()->members[it->first] = new jdi::definition(it->first, main_context->get_global(), jdi::DEF_TYPENAME);
  }
  
  cout << "Initializing EDL Parser...\n";
  
  parser_init();
  
  cout << "Grabbing locals...\n";
  
  load_shared_locals();  // Extensions were separated above
  
  cout << "Determining build target...\n";
  
  extensions::determine_target();
  
  cout << " Done.\n";
  
  return &ide_passback_error;
}

#include "compiler/compile_common.h"

int lang_CPP::load_shared_locals() {
  cout << "Finding parent..."; fflush(stdout);

  shared_object_locals.clear();

  if (!main_context) {
    cerr << "ERROR! JDI context is not initialized." << endl;
    return 1;
  }

  jdi::definition* pscope =
      main_context->get_global()->look_up("enigma");

  if (!pscope || !(pscope->flags & jdi::DEF_SCOPE)) {
    cerr << "ERROR! Can't find namespace enigma!" << endl;
    return 1;
  }

  auto* ns_enigma =
      static_cast<jdi::definition_scope*>(pscope);

  const string parent_name = system_get_uppermost_tier();
  jdi::definition* parent = ns_enigma->look_up(parent_name);

  if (!parent) {
    cerr << "ERROR! Failed to find parent scope `"
         << parent_name << "'." << endl;
    return 2;
  }

  if (!(parent->flags & jdi::DEF_CLASS) ||
      !(parent->flags & jdi::DEF_SCOPE)) {
    cerr << "PARSE ERROR! Parent class is not a class?" << endl;

    if (parent->parent)
      cerr << parent->parent->name << "::";

    cerr << parent->name << ": " << parent->toString() << endl;
    return 3;
  }

  auto* pclass =
      static_cast<jdi::definition_class*>(parent);

  cout << "Found parent scope" << endl;

  std::set<jdi::definition_class*> visited;
  jdi::definition_class* current = pclass;

  while (current) {
    if (!visited.insert(current).second) {
      cerr << "ERROR! Circular inheritance detected at `"
           << current->name << "'." << endl;
      shared_object_locals.clear();
      return 4;
    }

    cout << " >> Checking ancestor " << current->name << endl;

    for (jdi::definition_scope::defiter mem =
             current->members.begin();
         mem != current->members.end(); ++mem) {

      if (!mem->second) {
        cerr << "WARNING! Null definition in class `"
             << current->name << "'." << endl;
        continue;
      }

      shared_object_locals.insert(mem->first);
    }

    if (current->ancestors.empty())
      break;

    jdi::definition* ancestor = current->ancestors[0].def;

    if (!ancestor) {
      cerr << "WARNING! Null ancestor in class `"
           << current->name << "'." << endl;
      break;
    }

    if (!(ancestor->flags & jdi::DEF_CLASS) ||
        !(ancestor->flags & jdi::DEF_SCOPE)) {
      cerr << "ERROR! Invalid ancestor of class `"
           << current->name << "'." << endl;
      shared_object_locals.clear();
      return 5;
    }

    current =
        static_cast<jdi::definition_class*>(ancestor);
  }

  load_extension_locals();
  return 0;
}

jdi::definition* lang_CPP::look_up(const string &name) {
    auto builtin = jdip::builtin_declarators.find(name);

    if (builtin != jdip::builtin_declarators.end()) {
        return builtin->second->def;
    }

    if (!namespace_enigma_user) {
        return nullptr;
    }

    return namespace_enigma_user->find_local(name);
}

// TODO: This could use better plumbing.
lang_CPP::lang_CPP(): evdata_(ParseEventFile((enigma_root/"events.ey").u8string())) {}

