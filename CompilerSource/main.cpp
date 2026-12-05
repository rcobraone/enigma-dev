/** Copyright (C) 2008 Josh Ventura
***
*** This file is a part of the ENIGMA Development Environment.
***
*** ENIGMA is free software: you can redistribute it and/or modify it under the
*** terms of the GNU General Public License as published by the Free Software
*** Foundation, version 3 of the license or any later version.
***
*** This application and its source code is distributed AS-IS, WITHOUT ANY
*** WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS
*** FOR A PARTICULAR PURPOSE. See the GNU General Public License for more
*** details.
***
*** You should have received a copy of the GNU General Public License along
*** with this code. If not, see <http://www.gnu.org/licenses/>
**/

#include <time.h>
#include <cstring>
#include <string>
#include <iostream>
#include <fstream>
#include <vector>
#include <cstdlib>
#include <stdio.h>
#include <map>

using namespace std;
#define flushl '\n' << flush
#define flushs flush

#include "darray.h"
#include "settings.h"

#include "syntax/syncheck.h"
#include "parser/parser.h"
#include "OS_Switchboard.h"

int m_prog_loop_cfp();

#ifdef _WIN32
 #define byte __windows_byte_workaround
 #include <windows.h>
 #define DLLEXPORT extern "C" __declspec(dllexport)
   #define DECLARE_TIME() clock_t cs, ce
   #define START_TIME() cs = clock()
   #define STOP_TIME() ce = clock()
   #define PRINT_TIME() (((ce - cs) * 1000)/CLOCKS_PER_SEC)
  #undef byte
#else
 #define DLLEXPORT extern "C"
 #include <cstdio>
 #include <sys/time.h>
   #define DECLARE_TIME()  timeval ts, tn
   #define START_TIME() gettimeofday(&ts,NULL);
   #define STOP_TIME() gettimeofday(&tn,NULL);
   #define PRINT_TIME() ((double(tn.tv_sec - ts.tv_sec) + double(tn.tv_usec - ts.tv_usec)/1000000.0)*1000)
#endif

extern void print_err_line_at(size_t a);

extern const char* establish_bearings(const char *compiler);

#include "backend/JavaCallbacks.h"

#ifdef NOT_A_DLL
#  undef DLLEXPORT
#  define DLLEXPORT
#endif

#include "general/bettersystem.h"
#include "languages/lang_CPP.h"
#include <System/builtins.h>
#include <API/jdi.h>

#include <cstdlib>

volatile bool build_stopping = false,
              build_enable_stop = false;
DLLEXPORT void libStopBuild() { build_stopping = true; }
DLLEXPORT void libEnableStopAPI() { build_enable_stop = true; } 

DLLEXPORT const char* libInit_path(EnigmaCallbacks* ecs, const char* enigma_path) 
{
  if (enigma_path == nullptr || *enigma_path == '\0')
    enigma_path = ".";
	
  enigma_root = enigma_path;
  
  // Clear callbacks from a previous IDE instance.
  ide_execute = ecs->ide_execute;
  ide_compress_data = ecs->ide_compress_data;  
  ide_dia_open = nullptr;
  ide_dia_add = nullptr;
  ide_dia_clear = nullptr;
  ide_dia_progress = nullptr;
  ide_dia_progress_text = nullptr;
  ide_output_redirect_file = nullptr;
  ide_output_redirect_reset = nullptr;
  
  if (ecs)
  {
    ide_execute = ecs->ide_execute;
    ide_compress_data = ecs->ide_compress_data;	  
    cout << "Linking up to IDE" << endl;
    ide_dia_open     = ecs->dia_open;
    ide_dia_add      = ecs->dia_add;
    ide_dia_clear    = ecs->dia_clear;
    ide_dia_progress = ecs->dia_progress;
    ide_dia_progress_text = ecs->dia_progress_text;

    ide_output_redirect_file = ecs->output_redirect_file;
    ide_output_redirect_reset = ecs->output_redirect_reset;
  }
  else cout << "IDE Not Found. Continuing without graphical output." << endl;

  cout << "Implementing JDI basics" << endl;
  jdi::initialize();
  jdi::builtin->output_types();
  jdi::builtin->add_macro("true","1"); // Temporary, or permanent, fix for true/false in ENIGMA
  jdi::builtin->add_macro("false","0"); // Added because polygone is a bitch
  cout << endl << endl;

  cout << "Choosing language: C++" << endl;
  current_language_name = "CPP";
  current_language = languages[current_language_name] = new lang_CPP();

  cout << "Creating parse context" << endl;
  main_context = new jdi::context;

  return 0;
}

DLLEXPORT const char* libInit(EnigmaCallbacks* ecs)
{
  return libInit_path(ecs, ".");
}

DLLEXPORT void libFree() {
  delete main_context;
  main_context = nullptr;
 
  if (current_language != nullptr) {
    for (auto it = languages.begin(); it != languages.end();) {
      if (it->second == current_language) {
        it = languages.erase(it);
      } else {
        ++it;
      }
    }

    delete current_language;
    current_language = nullptr;
  }

  jdi::clean_up();

  // Do not retain callbacks after compiler shutdown.
  ide_dia_open = nullptr;
  ide_dia_add = nullptr;
  ide_dia_clear = nullptr;
  ide_dia_progress = nullptr;
  ide_dia_progress_text = nullptr;
  ide_output_redirect_file = nullptr;
  ide_output_redirect_reset = nullptr; 
}


#include "OS_Switchboard.h"
#include "settings-parse/crawler.h"
#include "settings-parse/parse_ide_settings.h"
#include "parser/object_storage.h"

extern void print_definition(string n);

#include "languages/language_adapter.h"

DLLEXPORT syntax_error *definitionsModified(const char* wscode, const char* targetYaml)
{
if (current_language == nullptr ||
    wscode == nullptr ||
    targetYaml == nullptr) {
    ide_passback_error.set(
        0, 0, -1,
        "Compiler is not initialized or invalid definitions arguments"
    );
    return &ide_passback_error;
}

  current_language->definitionsModified(wscode, targetYaml);
  return &ide_passback_error;
}

DLLEXPORT syntax_error *syntaxCheck(int script_count, const char* *script_names, const char* code)
{
  if (script_count < 0 ||
      (script_count > 0 && script_names == nullptr) ||
      code == nullptr) {
    ide_passback_error.set(0, 0, -1,
                           "Invalid script list passed to syntaxCheck");
    return &ide_passback_error;
  }
  
  if (main_context == nullptr || current_language == nullptr) {
    ide_passback_error.set(
        0, 0, -1,
        "Compiler is not initialized"
    );
    return &ide_passback_error;
  }
	
  cout << "******** Compiling Initialized ********" << endl;
  if (main_context == nullptr || current_language == nullptr) {
    ide_passback_error.set(
        0, 0, -1,
        "Compiler is not initialized"
    );
    return &ide_passback_error;
  }

  //First, we make a space to put our scripts.
  jdi::using_scope globals_scope("<ENIGMA Resources>", main_context->get_global());

  cout << "Checkpoint." << endl;
   for (int i = 0; i < script_count; ++i) {
    if (script_names[i] == nullptr) {
        ide_passback_error.set(
            0, 0, -1,
            "Script name cannot be null"
        );
        return &ide_passback_error;
    }

    current_language->quickmember_script(
        &globals_scope,
        script_names[i]
    );
}
  cout << "Starting syntax check." << endl;
  std::string newcode;
  const size_t code_length = std::strlen(code);
  ide_passback_error.absolute_index = syncheck::syntaxcheck(code, newcode);
  
  if (ide_passback_error.absolute_index < -1 ||
      (ide_passback_error.absolute_index >= 0 &&
    static_cast<size_t>(ide_passback_error.absolute_index) > code_length)) {
    ide_passback_error.set(
        0, 0, -1,
        "Parser returned an invalid source position"
    );
    return &ide_passback_error;
  }

  cout << "Syntax checking complete." << endl;
  error_sstring = syncheck::syerr;



  cout << "Copying error pointer." << endl;
  ide_passback_error.err_str = error_sstring.c_str();

  cout << "Computing position." << endl;
  if (ide_passback_error.absolute_index != -1)
  {
    int line = 1, lp = 1;
    for (int i=0; i<ide_passback_error.absolute_index; i++,lp++) {
      if (code[i] == '\r') {
        line++;
        lp = 0;
        if (i + 1 < ide_passback_error.absolute_index &&
            code[i + 1] == '\n')
          ++i;
      }
      else if (code[i] == '\n') {
        line++;
        lp = 0;
      }
    }

    ide_passback_error.line = line;
    ide_passback_error.position = lp;
  }
  cout << "In checking code\n" << code << "\n\nat position " << ide_passback_error.absolute_index << "\n\n";
  cout << endl << "Line " << ide_passback_error.line << ", position " << ide_passback_error.position << ": " << ide_passback_error.err_str << endl<< endl;
  cout << "******** Compiling Finished ********" << endl;
  return &ide_passback_error;
}
