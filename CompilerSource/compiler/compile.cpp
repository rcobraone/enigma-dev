/** Copyright (C) 2011 Josh Ventura
*** Copyright (C) 2014 Seth N. Hetu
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

#include "strings_util.h"
#include "OS_Switchboard.h" //Tell us where the hell we are
#include "backend/GameData.h"
#include "settings.h"
#include "darray.h"
#include "treenode.pb.h"

#include <cstdio>

#if CURRENT_PLATFORM_ID == OS_WINDOWS
 #define DLLEXPORT extern "C" __declspec(dllexport)
 #include <windows.h>
 #define sleep Sleep
#else
 #define DLLEXPORT extern "C"
 #include <unistd.h>
 #define sleep(x) usleep(x * 1000)
#endif

#define idpr(x,y) \
  ide_dia_progress_text(x); \
  ide_dia_progress(y);

#include <map>
#include <set>
#include <string>
#include <vector>
#include <iostream>
#include <sstream>
#include <fstream>
//#include <dirent.h>
#include <sys/stat.h>
#include "backend/ideprint.h"

using namespace std;

#include "backend/JavaCallbacks.h"
#include "syntax/syncheck.h"
#include "parser/parser.h"
#include "compile_includes.h"
#include "compile_common.h"
#include "System/builtins.h"

#include "settings-parse/crawler.h"

#include "components/components.h"

#include "general/bettersystem.h"
#include "event_reader/event_parser.h"

#include "languages/lang_CPP.h"

#ifdef WRITE_UNIMPLEMENTED_TXT
std::map <string, char> unimplemented_function_list;
#endif

static std::string cpp_string_literal(const std::string& value)
{
  std::string result;
  result.reserve(value.size() + 2);
  result.push_back('"');

  for (const unsigned char c : value)
  {
    switch (c)
    {
      case '\\': result += "\\\\"; break;
      case '"':  result += "\\\""; break;
      case '\n': result += "\\n";  break;
      case '\r': result += "\\r";  break;
      case '\t': result += "\\t";  break;
      case '\0': result += "\\0";  break;
      default:   result.push_back(static_cast<char>(c)); break;
    }
  }

  result.push_back('"');
  return result;
}
static std::string desktop_entry_string(const std::string& value)
{
  std::string result;
  result.reserve(value.size());

  for (const unsigned char c : value)
  {
    switch (c)
    {
      case '\\': result += "\\\\"; break;
      case '\n': result += "\\n"; break;
      case '\r': result += "\\r"; break;
      case '\t': result += "\\t"; break;
      default:
        if (c >= 0x20 && c != 0x7f)
          result.push_back(static_cast<char>(c));
        break;
    }
  }

  return result;
}

static std::string desktop_exec_argument(const std::string& value)
{
  std::string result;
  result.reserve(value.size() + 2);
  result.push_back('"');

  for (const char c : value)
  {
    switch (c)
    {
      case '\\': result += "\\\\"; break;
      case '"':  result += "\\\""; break;
      case '`':  result += "\\`"; break;
      case '$':  result += "\\$"; break;
      case '%':  result += "%%"; break;
      default:   result.push_back(c); break;
    }
  }

  result.push_back('"');
  return result;
}

static std::string rc_string_literal(const std::string& value)
{
  static const char octal[] = "01234567";
  std::string result;
  result.reserve(value.size() + 2);
  result.push_back('"');

  for (const unsigned char c : value)
  {
    switch (c)
    {
      case '\\': result += "\\\\"; break;
      case '"':  result += "\\\""; break;
      case '\n': result += "\\n"; break;
      case '\r': result += "\\r"; break;
      case '\t': result += "\\t"; break;
      default:
        if (c < 0x20 || c == 0x7f)
        {
          result.push_back('\\');
          result.push_back(octal[(c >> 6) & 7]);
          result.push_back(octal[(c >> 3) & 7]);
          result.push_back(octal[c & 7]);
        }
        else
          result.push_back(static_cast<char>(c));
        break;
    }
  }

  result.push_back('"');
  return result;
}
inline bool writei(int x, FILE *f) {
  static_assert(sizeof(int) == 4,
                "ENIGMA resource format requires 32-bit int");
  return f != nullptr && fwrite(&x, 4, 1, f) == 1;
}
inline bool writef(float x, FILE *f) {
  static_assert(sizeof(float) == 4,
                "ENIGMA resource format requires 32-bit float");
  return f != nullptr && fwrite(&x, 4, 1, f) == 1;
}

inline bool write_desktop_entry(const std::filesystem::path& fname, const GameData& game) {
  std::ofstream wto;
  const buffers::resources::General &gameSet = game.settings.general();

  const std::filesystem::path desktop_file = fname / ".desktop";
  wto.open(desktop_file, std::ios::out | std::ios::trunc);
  if (!wto.is_open()) return false;

  wto << "[Desktop Entry]\n";
  wto << "Type=Application\n";
  wto << "Version="
        << gameSet.version_major()   << "."
        << gameSet.version_minor()   << "."
        << gameSet.version_release() << "."
        << gameSet.version_build()   << "\n";
  wto << "Name=" << desktop_entry_string(fname.u8string()) << "\n";
  wto << "Comment=" << desktop_entry_string(gameSet.description()) << "\n";
  wto << "Path=.\n";
  wto << "Exec="
      << desktop_exec_argument("./" + fname.u8string()) << "\n";
  //NOTE: Due to security concerns linux doesn't allow releative paths for icons
  // hardcoding icon because relative paths search /usr/share/icons and full paths aren't portable
  wto << "Icon=applications-games-symbolic.svg\n";
  wto << "Terminal=false\n"; //TODO: Add setting for this in ide
  wto << "Categories=Game;\n";
  wto << "MimeType=application/octet-stream;\n";
  wto.flush();
  if (!wto) {
    wto.close();
    return false;
  }
  wto.close();
  if (!wto) return false;
  #if CURRENT_PLATFORM_ID != OS_WINDOWS
  if (chmod(desktop_file.c_str(),
             S_IRWXU|S_IRGRP|S_IXGRP|S_IROTH) != 0) {
    return false;
  }
  #endif
  return true;
}

inline bool write_exe_info(const std::filesystem::path& codegen_directory, const GameData &game) {
  std::ofstream wto;
  const buffers::resources::General &gameSet = game.settings.general();
  const string &gloss_version = game.settings.info().version();

  wto.open(codegen_directory / "Preprocessor_Environment_Editable/Resources.rc",
           ios_base::out | ios_base::trunc);
  if (!wto.is_open()) return false;
  
  wto << license;
  wto << "#include <windows.h>\n";
    wto << "IDI_MAIN_ICON ICON "
        << rc_string_literal(
            string_replace_all(gameSet.game_icon(), "\\", "/"))
        << "\n";
  
  wto << "VS_VERSION_INFO VERSIONINFO\n";
  for (const char *v : vector<const char*>{"FILEVERSION ", "PRODUCTVERSION "}) {
    wto << v
        << gameSet.version_major() << ","
        << gameSet.version_minor() << ","
        << gameSet.version_release() << ","
        << gameSet.version_build() << "\n";
  }
  wto << "BEGIN\n" << "BLOCK \"StringFileInfo\"\n"
      << "BEGIN\n" << "BLOCK \"040904E4\"\n" << "BEGIN\n"
      << "VALUE \"CompanyName\", "
      << rc_string_literal(gameSet.company()) << "\n"
      << "VALUE \"FileDescription\", "
      << rc_string_literal(gameSet.description()) << "\n"
      << "VALUE \"FileVersion\", "
      << rc_string_literal(gloss_version + std::string(1, '\0')) << "\n"
      << "VALUE \"ProductName\", "
      << rc_string_literal(gameSet.product()) << "\n"
      << "VALUE \"ProductVersion\", "
      << rc_string_literal(gloss_version + std::string(1, '\0')) << "\n"
      << "VALUE \"LegalCopyright\", "
      << rc_string_literal(gameSet.copyright()) << "\n"
      << "VALUE \"OriginalFilename\", "
      << rc_string_literal(string_replace_all(game.filename, "\\", "/")) << "\n"
      << "END\nEND\nBLOCK \"VarFileInfo\"\nBEGIN\n"
      << "VALUE \"Translation\", 0x409, 1252\n"
      << "END\nEND";
  wto.flush();
  if (!wto) {
    return false;
  }      
  wto.close();
  return static_cast<bool>(wto);
}

#define irrr() if (res) { idpr("Error occurred; see scrollback for details.",-1); return res; }

static int write_res_helper(FILE* gameModule, int& resourceblock_start, const GameData &game) {
  // Start by setting off our location with a DWord of NULLs
  if (fwrite("\0\0\0", 1, 4, gameModule) != 4) {
    fclose(gameModule);
   return 1;
  }

  idpr("Adding Sprites",90);

  int res = current_language->module_write_sprites(game, gameModule);
  if (res) { 
    idpr("Error occurred; see scrollback for details.",-1);
    fclose(gameModule); 
    return res;
  }

  edbg << "Finalized sprites." << flushl;
  idpr("Adding Sounds",93);

  res = current_language->module_write_sounds(game, gameModule);
  if (res) {
    fclose(gameModule);
    return res;
  }

  res = current_language->module_write_backgrounds(game, gameModule);
  if (res) {
    fclose(gameModule);
    return res;
  }

  res = current_language->module_write_fonts(game, gameModule);
  if (res) {
    fclose(gameModule);
    return res;
  }

  res = current_language->module_write_paths(game, gameModule);
  if (res) {
    fclose(gameModule);
    return res;
  }

  // Tell where the resources start
  if (fwrite("\0\0\0\0res0", 8, 1, gameModule) != 1 ||
      fwrite(&resourceblock_start, 4, 1, gameModule) != 1) {
    fclose(gameModule);
    return 1;
  }

  // Close the game module; we're done adding resources
  idpr("Closing game module and running if requested.",99);
  edbg << "Closing game module and running if requested." << flushl;
  if (fclose(gameModule) != 0) {
    edbg << "Failed to close game module after writing resources."
         << flushl;
    idpr("Failed to finalize game module.", -1);
    return 1;
  }

  return res;
}

static FILE* open_resource_file(
    const std::filesystem::path& path,
    bool append
) {
#if CURRENT_PLATFORM_ID == OS_WINDOWS
  return _wfopen(path.c_str(), append ? L"ab" : L"wb");
#else
  return fopen(path.c_str(), append ? "ab" : "wb");
#endif
}

DLLEXPORT int compileEGMf(deprecated::JavaStruct::EnigmaStruct *es, const char* exe_filename, int mode) {
  return current_language->compile(GameData(es, &current_language->event_data()),
                                   exe_filename, mode);
}

DLLEXPORT int compileProto(const buffers::Project *proj, const char* exe_filename, int mode) {
  GameData gameData(*proj, &current_language->event_data());
  return current_language->compile(gameData, exe_filename, mode);
}

static bool run_game = true;
DLLEXPORT void ide_handles_game_launch() { run_game = false; }

static bool redirect_make = true;
DLLEXPORT void log_make_to_console() { redirect_make = false; }

template<typename T> void write_resource_meta(ofstream &wto, const char *kind, vector<T> resources, bool gen_names = true) {
  int max = 0;
  stringstream swb;  // switch body
  wto << "namespace enigma_user {\n"
         "  enum {  // " << kind << " names\n\n";
  for (const T &res : resources) {
    if (res.id() >= max) max = res.id() + 1;
    wto << "    " << res.name << " = " << res.id() << ",\n";
    swb << "      case " << res.id()
        << ": return " << cpp_string_literal(res.name) << ";\n";
  }
  wto << "  };\n\n";
  if (gen_names) {
    wto << "  string " << kind << "_get_name(int i) {\n"
           "    switch (i) {\n";
    wto << swb.str() << "      default: return \"<undefined>\";\n";
    wto << "    }\n"
           "  }\n";
  }
  wto << "}\n";
  wto << "namespace enigma { size_t " << kind << "_idmax = " << max << "; }\n\n";
}   
 
bool wite_asset_enum(const std::filesystem::path& fName) {

  std::ofstream wto;
  wto.open(fName, std::ios::out | std::ios::trunc);

  if (!wto.is_open()) {
    return false;
  }

  wto << "#ifndef ASSET_ENUM_H\n#define ASSET_ENUM_H\n\n";

  wto << "namespace enigma_user {\n\nenum AssetType : int {\n";

  // "any" needs to be added manually.
  wto << "  asset_any = -2,\n";

  buffers::TreeNode tn;
  google::protobuf::Message *m = &tn;
  const google::protobuf::Descriptor *desc = m->GetDescriptor();

  for (int i = 0; i < desc->field_count(); i++) {
    const google::protobuf::FieldDescriptor *field = desc->field(i);

    if (field->containing_oneof() &&
        field->cpp_type() ==
        google::protobuf::FieldDescriptor::CppType::CPPTYPE_MESSAGE) {
      wto << "  asset_" << field->name()
          << " = " << field->number() - 1 << ",\n";
    }
  }

  wto << "  asset_tileset = asset_background\n";
  wto << "};\n\n}\n\n";

  wto << "namespace enigma {\n\nstatic const enigma_user::AssetType assetTypes[] = {\n";

  for (int i = 0; i < desc->field_count(); i++) {
    const google::protobuf::FieldDescriptor *field = desc->field(i);

    if (field->containing_oneof() &&
        field->cpp_type() ==
        google::protobuf::FieldDescriptor::CppType::CPPTYPE_MESSAGE) {
      wto << "  enigma_user::asset_" << field->name() << ",\n";

    }
  }

  wto << "};\n\n}\n\n#endif\n";

  wto.close();

  return !wto.fail();
}
    
template<typename T> void write_asset_map(std::string& str, const vector<T>& resources, const std::string& type) {
  str += "\n{ enigma_user::" + type + ",\n  {\n";
  for (const T &res : resources) {
str += "    { " + cpp_string_literal(res.name) + ", "
    + std::to_string(res.id()) + " },\n";
  }
  
  if (resources.size() > 0) { str.pop_back(); str.back() = '\n'; }
  
  str += "  }\n},\n";
}

// TODO: this doesn't belong here. It doesn't obviously belong anywhere else,
// though, either, because the rest of the codebase suggests it belongs in
// lang_CPP, but this isn't language specific! Wherever this ends up living,
// move generate_robertvecs (from write_object_data.cpp) there, too.
std::set<EventGroupKey> ListUsedEvents(
    const std::vector<parsed_object*> &parsed_objects,
    const EventData &event_data) {
  /* Generate a new list of events used by the objects in
  ** this game. Only events on this list will be exported.
  ***********************************************************/
  std::set<EventGroupKey> used_events;

  // Defragged events must be written before object data, or object data cannot
  // determine which events were used.
  for (const parsed_object *object : parsed_objects) {
    for (const ParsedEvent &event : object->all_events) {
      if (event.ev_id.RegistersIterator())
        used_events.insert({event.ev_id});
    }
  }

  /* Some events are included in all objects, even if the user
  ** hasn't specified code for them. Account for those here.
  ***********************************************************/
  for (const EventDescriptor &event_desc : event_data.events()) {
    // We may not be using this event, but it may have default code.
    if (event_desc.HasDefaultCode()) {  // (defaulted includes "constant")
      // Defaulted events may NOT be parameterized.
      if (event_desc.IsParameterized()) {
        std::cerr << "INTERNAL ERROR: Event " << event_desc.internal_id
                  << " (" << event_desc.HumanName()
                  << ") is parameterized, but has default code.";
        continue;
      }
      // This is a valid construction because we just checked that the event
      // has no parameters. It's neither stacked nor specialized.
      Event event{event_desc};
      if (event.RegistersIterator()) used_events.insert({event});

      for (parsed_object *obj : parsed_objects) { // Then shell it out into the other objects.
        obj->InheritDefaultedEvent(event);
      }
    }
  }

  /* Lastly, add any events that have Instead code to our used_event map for
  ** consideration. These will simply have their instead blocks thrown in.
  *****************************************************************************/
  for (const EventDescriptor &event_desc : event_data.events()) {
    if (!event_desc.HasInsteadCode()) continue;
    // Inlined events may NOT be parameterized.
    if (event_desc.IsParameterized()) {
      std::cerr << "INTERNAL ERROR: Event " << event_desc.internal_id
                << " (" << event_desc.HumanName()
                << ") is parameterized, but has inlined event loop code.";
      continue;
    }
    used_events.insert({Event{event_desc}});
  }

  return used_events;
}

int lang_CPP::compile(const GameData &game, const char* exe_filename, int mode) {
  std::string exe_filename_storage;
  
  if (exe_filename && *exe_filename != '\0') {
    std::filesystem::path exename = std::filesystem::u8path(exe_filename);
    const std::filesystem::path buildext = compilerInfo.exe_vars["BUILD-EXTENSION"];
    if (!string_ends_with(exename.u8string(), buildext.u8string())) {
      exename += buildext;
      exe_filename_storage = exename.u8string();
      exe_filename = exe_filename_storage.c_str();
    }
  }

  cout << "Initializing dialog boxes" << endl;
  // reset this as IDE will soon enable stop button
  build_stopping = false;
  ide_dia_clear(); // <- stop button usually enabled IDE side
  ide_dia_open();
  cout << "Initialized." << endl;

  CompileState state;

  // replace any spaces in ey name because make is trash
  string name = string_replace_all(compilerInfo.name, " ", "_");
  std::filesystem::path compilepath = std::filesystem::path(CURRENT_PLATFORM_NAME)/compilerInfo.target_platform/name;

  if (mode == emode_rebuild)
  {
    edbg << "Cleaning..." << flushl;

  	string make = compilerInfo.make_vars["MAKEFLAGS"];
    make += " -C \"" + unixfy_path(enigma_root) + "\"";
    make += " clean-game ";
  	make += "COMPILEPATH=\"" + unixfy_path(compilepath) + "\" ";
  	make += "WORKDIR=\"" + unixfy_path(eobjs_directory) + "\" ";
    make += "CODEGEN=\"" + unixfy_path(codegen_directory) + "\" ";
    make += "-j" + num_make_jobs + " ";

  	edbg << "Full command line: " << compilerInfo.MAKE_location << " " << make << flushl;
    const int rebuild_result =
        e_execs(compilerInfo.MAKE_location, make);

    if (rebuild_result != 0) {
      edbg << "Clean operation failed with code "
           << rebuild_result << flushl;
      idpr("Cleaning failed.", -1);
      return E_ERROR_BUILD;
    }

    edbg << "Done.\n" << flushl;
  	idpr("Done.", 100);
  	return 0;
  }
  edbg << "Building for mode (" << mode << ")" << flushl;

  // Re-establish ourself
  // Read the global locals: locals that will be included with each instance
  {
    set<string> exts_new_parse, exts_last_parse;
    for (const auto &ext : game.extensions) {
      exts_new_parse.insert(ext.path + "/" + ext.name);
    }
    for (const string &ext : requested_extensions_last_parse) {
      exts_last_parse.insert(ext);
    }
    edbg << "Loading shared locals from extensions list" << flushl;
    if (exts_new_parse != exts_last_parse) {
      user << "The IDE didn't tell ENIGMA what extensions "
              "were selected before requesting a build.";

      cout << "Extensions I have loaded:" << endl;
      for (const string &e : exts_last_parse) cout << "- " << e << endl;
      cout << "Extensions I should have loaded:" << endl;
      for (const string &e : exts_new_parse) cout << "- " << e << endl;

      //idpr("ENIGMA Misconfiguration",-1); return E_ERROR_LOAD_LOCALS;
      user << "...Continuing anyway..." << flushl;
    }
  }

  /**** Segment One: This segment of the compile process is responsible for
  * @ * translating the code into C++. Basically, anything essential to the
  *//// compilation of said code is dealt with during this segment.

  // The segment begins by adding resource names to the collection of variables
  // that should not be automatically re-scoped.


  // First, we make a space to put our globals.
  jdi::using_scope globals_scope("<ENIGMA Resources>", namespace_enigma_user);

  idpr("Copying resources",1);

  //Next, add the resource names to that list
  edbg << "Copying resources:" << flushl;

  edbg << "Copying sprite names [" << game.sprites.size() << "]" << flushl;
  for (size_t i = 0; i < game.sprites.size(); i++)
    current_language->quickmember_integer(&globals_scope, game.sprites[i].name);

  edbg << "Copying sound names [" << game.sounds.size() << "]" << flushl;
  for (size_t i = 0; i < game.sounds.size(); i++)
    current_language->quickmember_integer(&globals_scope, game.sounds[i].name);

  edbg << "Copying background names [" << game.backgrounds.size() << "]" << flushl;
  for (size_t i = 0; i < game.backgrounds.size(); i++)
    current_language->quickmember_integer(&globals_scope, game.backgrounds[i].name);

  edbg << "Copying path names [" << game.paths.size() << "]" << flushl;
  for (size_t i = 0; i < game.paths.size(); i++)
    current_language->quickmember_integer(&globals_scope, game.paths[i].name);

  edbg << "Copying script names [" << game.scripts.size() << "]" << flushl;
  for (size_t i = 0; i < game.scripts.size(); i++)
    current_language->quickmember_script(&globals_scope,game.scripts[i].name);

  edbg << "Copying shader names [" << game.shaders.size() << "]" << flushl;
  for (size_t i = 0; i < game.shaders.size(); i++)
    current_language->quickmember_integer(&globals_scope, game.shaders[i].name);

  edbg << "Copying font names [" << game.fonts.size() << "]" << flushl;
  for (size_t i = 0; i < game.fonts.size(); i++)
    current_language->quickmember_integer(&globals_scope, game.fonts[i].name);

  edbg << "Copying timeline names [" << game.timelines.size() << "]" << flushl;
  for (size_t i = 0; i < game.timelines.size(); i++)
    current_language->quickmember_integer(&globals_scope, game.timelines[i].name);

  edbg << "Copying object names [" << game.objects.size() << "]" << flushl;
  for (size_t i = 0; i < game.objects.size(); i++)
    current_language->quickmember_integer(&globals_scope, game.objects[i].name);

  edbg << "Copying room names [" << game.rooms.size() << "]" << flushl;
  for (size_t i = 0; i < game.rooms.size(); i++)
    current_language->quickmember_integer(&globals_scope, game.rooms[i].name);

  edbg << "Copying constant names [" << game.constants.size() << "]" << flushl;
  for (size_t i = 0; i < game.constants.size(); i++)
    current_language->quickmember_integer(&globals_scope, game.constants[i].name);


  /// Next we do a simple parse of the code, scouting for some variable names and adding semicolons.

  idpr("Checking Syntax and performing Preliminary Parsing",2);

  edbg << "SYNTAX CHECKING AND PRIMARY PARSING:" << flushl;

  edbg << game.scripts.size() << " Scripts:" << flushl;

  used_funcs::zero();

  //The parser (and, to some extent, the compiler) needs knowledge of script names for various optimizations.
  std::set<std::string> script_names;
  for (size_t i = 0; i < game.scripts.size(); i++)
    script_names.insert(game.scripts[i].name);

  int res = current_language->compile_parseAndLink(game, state);
  irrr();


  //Export resources to each file.

  ofstream wto;
  idpr("Outputting Resources in Various Places...",10);

  // FIRST FILE
  // Modes, settings and executable information.

  idpr("Adding resources...",90);
  std::filesystem::path desstr = "./ENIGMAsystem/SHELL/design_game" + compilerInfo.exe_vars["BUILD-EXTENSION"];

  if (mode != emode_design &&
      (exe_filename == nullptr || *exe_filename == '\0')) {
    user << "Invalid executable output path." << flushl;
    idpr("Executable output path is missing.", -1);
    return E_ERROR_BUILD;
  }
  
  std::filesystem::path gameFname =
      mode == emode_design
          ? desstr
          : std::filesystem::u8path(exe_filename); // We will be using this first to write, then to run

  edbg << "Writing executable information and resources." << flushl;
  if (compilerInfo.target_platform == "Windows") {
    if (!write_exe_info(codegen_directory, game)) {
      user << "Failed to write Windows resource file (Resources.rc)." << flushl;
      idpr("Failed to write Windows resources.", -1);
      return E_ERROR_BUILD;
    }
  }
  else if (compilerInfo.target_platform == "Linux" && mode == emode_compile) {
    if (!write_desktop_entry(gameFname, game)) {
      user << "Failed to write Linux desktop entry." << flushl;
      idpr("Failed to write desktop entry.", -1);
      return E_ERROR_BUILD;
    }
  }

  edbg << "Writing modes and settings" << flushl;
  wto.open((codegen_directory/"Preprocessor_Environment_Editable/GAME_SETTINGS.h").u8string().c_str(),ios_base::out);
  if (!wto.is_open()) {
    user << "Failed to open GAME_SETTINGS.h." << flushl;
    idpr("Failed to generate game settings.", -1);
    return E_ERROR_BUILD;
  }
  wto << license;
  wto << "#define ASSUMEZERO 0\n";
  wto << "#define PRIMBUFFER 0\n";
  wto << "#define PRIMDEPTH2 6\n";
  wto << "#define AUTOLOCALS 0\n";
  wto << "#define MODE3DVARS 0\n";
  wto << "#define GM_COMPATIBILITY_VERSION " << setting::compliance_mode << "\n";
  wto << "void ABORT_ON_ALL_ERRORS() { " << (false?"game_end();":"") << " }\n";
  wto << '\n';
  wto.close();
  if (!wto) {
    idpr("Failed to write GAME_SETTINGS.h.", -1);
    return E_ERROR_BUILD;
  }
  wto.open((codegen_directory/"Preprocessor_Environment_Editable/IDE_EDIT_modesenabled.h").u8string().c_str(),ios_base::out);
  if (!wto.is_open()) {
    idpr("Failed to open IDE_EDIT_modesenabled.h.", -1);
    return E_ERROR_BUILD;
  } 
  wto << license;
  wto << "#define BUILDMODE " << 0 << "\n";
  wto << "#define DEBUGMODE " << 0 << "\n";
  wto << '\n';
  wto.close();
  if (!wto) {
    idpr("Failed to write IDE_EDIT_modesenabled.h.", -1);
    return E_ERROR_BUILD;
  }
  wto.open((codegen_directory/"Preprocessor_Environment_Editable/IDE_EDIT_inherited_locals.h").u8string().c_str(),ios_base::out);
  if (!wto.is_open()) {
    idpr("Failed to open IDE_EDIT_inherited_locals.h.", -1);
    return E_ERROR_BUILD;
  }
  wto.close();

  //NEXT FILE ----------------------------------------
  //Object switch: A listing of all object IDs and the code to allocate them.
  edbg << "Writing object switch" << flushl;
  wto.open((codegen_directory/"Preprocessor_Environment_Editable/IDE_EDIT_object_switch.h").u8string().c_str(),ios_base::out);
  if (!wto.is_open()) {
    idpr("Failed to open IDE_EDIT_object_switch.h.", -1);
    return E_ERROR_BUILD;
  }  
    wto << license;
    wto << "#ifndef NEW_OBJ_PREFIX\n#  define NEW_OBJ_PREFIX\n#endif\n\n";
    for (auto *obj : state.parsed_objects) {
      wto << "case " << obj->id << ":\n";
      wto << "    NEW_OBJ_PREFIX new enigma::OBJ_" << obj->name <<"(x,y,idn);\n";
      wto << "  break;\n";
    }
    wto << "\n\n#undef NEW_OBJ_PREFIX\n";
  wto.close();
  if (!wto) {
    idpr("Failed to write IDE_EDIT_object_switch.h.", -1);
    return E_ERROR_BUILD;
  }

  //NEXT FILE ----------------------------------------
  //Resource names: Defines integer constants for all resources.
  edbg << "Writing resource names and maxima" << flushl;
  wto.open((codegen_directory/"Preprocessor_Environment_Editable/IDE_EDIT_resourcenames.h").u8string().c_str(),ios_base::out);
  if (!wto.is_open()) {
    idpr("Failed to open IDE_EDIT_resourcenames.h.", -1);
    return E_ERROR_BUILD;
  }
  wto << license;

  wto << "namespace enigma {\n";
  std::string res_in = (compilerInfo.exe_vars["RESOURCES_IN"] != "") ? "RESOURCES_IN" : "RESOURCES";
  wto << "const char *resource_file_path="
      << cpp_string_literal(compilerInfo.exe_vars[res_in])
      << ";\n";

  write_resource_meta(wto,     "object", game.objects);
  write_resource_meta(wto,     "sprite", game.sprites);
  write_resource_meta(wto, "background", game.backgrounds);
  write_resource_meta(wto,       "font", game.fonts);
  write_resource_meta(wto,   "timeline", game.timelines);
  write_resource_meta(wto,       "path", game.paths);
  write_resource_meta(wto,      "sound", game.sounds);
  write_resource_meta(wto,     "script", game.scripts);
  write_resource_meta(wto,     "shader", game.shaders);
  write_resource_meta(wto,       "room", game.rooms, false);
  
  // asset_get_index/type map
if (!wite_asset_enum(codegen_directory/"AssetEnum.h")) {
  user << "Failed to write AssetEnum.h." << flushl;
  idpr("Failed to generate asset enumeration.", -1);
  return E_ERROR_BUILD;
}
  
  wto << "#include \"AssetEnum.h\"\n";
  wto << "namespace enigma {\n\n";
  wto << "std::map<enigma_user::AssetType, std::map<std::string, int>> assetMap = {\n";
  
  std::string assets;
  write_asset_map(assets, game.objects,     "asset_object");
  write_asset_map(assets, game.sprites,     "asset_sprite");
  write_asset_map(assets, game.backgrounds, "asset_background");
  write_asset_map(assets, game.fonts,       "asset_font");
  write_asset_map(assets, game.timelines,   "asset_timeline");
  write_asset_map(assets, game.paths,       "asset_path");
  write_asset_map(assets, game.sounds,      "asset_sound");
  write_asset_map(assets, game.scripts,     "asset_script");
  write_asset_map(assets, game.shaders,     "asset_shader");
  write_asset_map(assets, game.rooms,       "asset_room");
  while (!assets.empty() && (assets.back() == ',' || assets.back() == '\n')) {
    assets.pop_back();
  }
  
  wto << assets;
  
  wto << "\n};\n";
  wto << "\n\n}\n";
  wto.close();

  if (!wto) {
    user << "Failed to write IDE_EDIT_resourcenames.h." << flushl;
    idpr("Failed to generate resource names.", -1);
    return E_ERROR_BUILD;
  }

  //NEXT FILE ----------------------------------------
  //Timelines: Defines "moment" lookup structures for timelines.
  edbg << "Writing timeline control information" << flushl;
  wto.open((codegen_directory/"Preprocessor_Environment_Editable/IDE_EDIT_timelines.h").u8string().c_str(),ios_base::out);
  {
    wto << license;
    wto <<"namespace enigma {\n\n";

    //Each timeline has a lookup structure (in this case, a map) which allows easy forward/backward lookup.
    //This is currently constructed rather manually; there are probably more efficient
    // construction techniques, but none come to mind.
    wto <<"void timeline_system_initialize() {\n";
    wto <<"  std::vector< std::map<int, int> >& res = object_timelines::timeline_moments_maps;\n";
    wto <<"  res.reserve(" <<game.timelines.size() <<");\n";
    wto <<"  std::map<int, int> curr;\n\n";
    for (size_t i=0; i<game.timelines.size(); i++) {
      wto <<"  curr.clear();\n";
      for (int j = 0; j < game.timelines[i]->moments().size(); j++) {
        wto << "  curr[" << game.timelines[i]->moments()[j].step()
                         << "] = " << j <<";\n";
      }
      wto <<"  res.push_back(curr);\n\n";
    }
    wto <<"}\n\n";

    wto <<"}\n"; //namespace
  }
  wto.close();
  
  if (!wto) {
    user << "Failed to write IDE_EDIT_timelines.h." << flushl;
    idpr("Failed to generate timeline information.", -1);
    return E_ERROR_BUILD;
  }


  idpr("Performing Secondary Parsing and Writing Globals",25);

  edbg << "Linking globals and ambiguous variables" << flushl;
  res = current_language->link_globals(game, state);
  irrr();

  res = current_language->link_ambiguous(game, state);
  irrr();

  edbg << "Running Secondary Parse Passes" << flushl;
  res = current_language->compile_parseSecondary(state);
  irrr();

  state.used_events = ListUsedEvents(state.parsed_objects, event_data());

  edbg << "Writing events" << flushl;
  res = current_language->compile_writeDefraggedEvents(game, state.used_events, state.parsed_objects);
  irrr();

  edbg << "Writing object data" << flushl;
  res = current_language->compile_writeObjectData(game, state, mode);
  irrr();

  edbg << "Writing local accessors" << flushl;
  res = current_language->compile_writeObjAccess(
            state.parsed_objects, state.dot_accessed_locals, &state.global_object,
            game.settings.compiler().treat_uninitialized_vars_as_zero());
  irrr();

  edbg << "Writing font data" << flushl;
  res = current_language->compile_writeFontInfo(game);
  irrr();

  edbg << "Writing room data" << flushl;
  res = current_language->compile_writeRoomData(game, state.parsed_rooms, &state.global_object, mode);
  irrr();

  edbg << "Writing shader data" << flushl;
  res = current_language->compile_writeShaderData(game, &state.global_object);
  irrr();


  // Write the global variables to their own file to be included before any of the objects
  res = current_language->compile_writeGlobals(game, &state.global_object, state.dot_accessed_locals);
  irrr();

#ifdef WRITE_UNIMPLEMENTED_TXT
    printf("write unimplemented functions %d",0);
    ofstream outputFile;
    outputFile.open("unimplementedfunctionnames.txt");

    for ( std::map< string, char, std::less< char > >::const_iterator iter = unimplemented_function_list.begin();
         iter != unimplemented_function_list.end(); ++iter )
    {
        outputFile << iter->first << '\t' << iter->second << '\n';
    }

    outputFile << endl;
    outputFile.close();
#endif

  if (codegen_only) {
    edbg << "The \"codegen-only\" flag was passed. Skipping compile and exiting," << flushl;
    return 0;
  }

  FILE *gameModule;
  int resourceblock_start = 0;
  std::filesystem::path resfile = compilerInfo.exe_vars["RESOURCES"];
  cout << "`" << resfile.u8string() << "` == '$exe': " << (resfile == "$exe"?"true":"FALSE") << endl;

  // need to write res file before compile for android
  if (resfile != "$exe")
  {
 const std::string game_filename = gameFname.u8string();	  
 std::string resname = resfile.u8string();

  std::string expanded;
  expanded.reserve(resname.size() + game_filename.size());

  for (std::size_t i = 0; i < resname.size();) {
    if (resname.compare(i, 4, "$exe") == 0) {
      expanded += game_filename;
      i += 4;
    } else if (resname.compare(i, 5, "$game") == 0) {
      expanded += game_filename;
      i += 5;
    } else {
      expanded.push_back(resname[i]);
      ++i;
    }
  }

  resname = std::move(expanded);

 const std::filesystem::path resource_path =
     std::filesystem::u8path(resname);

 const std::filesystem::path resource_directory =
     resource_path.parent_path();

 if (!resource_directory.empty()) {
   std::error_code ec;
   std::filesystem::create_directories(resource_directory, ec);

   if (ec) {
     user << "Failed to create resource directory, `"
          << resource_directory.u8string()
          << "`: " << ec.message() << flushl;
     idpr("Failed to create resource directory.", -1);
     return 12;
   }
 }

 gameModule = open_resource_file(resource_path, false);
    if (!gameModule) {
      user << "Failed to write resources to compiler-specified file, `" << resname << "`. Write permissions to valid path?" << flushl;
      idpr("Failed to write resources.",-1); return 12;
    }

    res = write_res_helper(gameModule, resourceblock_start, game);
    if (res) {
      idpr("Failed to write resources.", -1);
      return 12;
    }
  }

  /**  * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * *
    Segment two: Now that the game has been exported as C++ and raw
    resources, our task is to compile the game itself via GNU Make.
  * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * **/

  idpr("Starting compile (This may take a while...)", 30);

  string make = compilerInfo.make_vars["MAKEFLAGS"];

  make += "-C \"" + unixfy_path(enigma_root) + "\" ";
  make += "Game ";
  make += "WORKDIR=\"" + unixfy_path(eobjs_directory) + "\" ";
  make += "CODEGEN=\"" + unixfy_path(codegen_directory) + "\" ";
  make += mode == emode_debug? "GMODE=\"Debug\"" : mode == emode_design? "GMODE=\"Design\"" : mode == emode_compile?"GMODE=\"Compile\"" : "GMODE=\"Run\"";
  make += " ";
  make += "GRAPHICS=\"" + extensions::targetAPI.graphicsSys + "\" ";
  make += "AUDIO=\"" + extensions::targetAPI.audioSys + "\" ";
  make += "COLLISION=\"" + extensions::targetAPI.collisionSys + "\" ";
  make += "WIDGETS=\""  + extensions::targetAPI.widgetSys + "\" ";
  make += "NETWORKING=\""  + extensions::targetAPI.networkSys + "\" ";
  make += "PLATFORM=\"" + extensions::targetAPI.windowSys + "\" ";
  make += "TARGET-PLATFORM=\"" + compilerInfo.target_platform + "\" ";
  make += "-j" + num_make_jobs + " ";

  for (const auto& key : compilerInfo.make_vars) {
    if (key.second != "")
      make += key.first + "=\"" + key.second + "\" ";
  }

  make += "COMPILEPATH=\"" + unixfy_path(compilepath) + "\" ";

  string extstr = "EXTENSIONS=\"";
  for (unsigned i = 0; i < parsed_extensions.size(); i++)
  	extstr += " " + parsed_extensions[i].pathname;
  make += extstr + "\"";

  string mfgfn = gameFname.u8string();
  for (size_t i = 0; i < mfgfn.length(); i++)
    if (mfgfn[i] == '\\') mfgfn[i] = '/';
  make += string(" OUTPUTNAME=\"") + mfgfn + "\" ";

  edbg << "Running make from `" << compilerInfo.MAKE_location << "'" << flushl;
  edbg << "Full command line: " << compilerInfo.MAKE_location << " " << make << flushl;

  string flags = "";

  if (redirect_make) {

    std::string dirs =
        "CODEGEN=\"" + codegen_directory.u8string() + "\" ";
    dirs += "WORKDIR=\"" + eobjs_directory.u8string() + "\" ";

    const int dirs_result =
        e_execs("make", dirs, "required-directories");

    if (dirs_result != 0) {
      user << "Failed to create compiler directories. Exit code: "
           << dirs_result << flushl;
      ide_output_redirect_reset();
      idpr("Failed to prepare compiler directories.", -1);
      return E_ERROR_BUILD;
    }

    // Pick a file and flush it
    const std::filesystem::path redirfile = (eobjs_directory/"enigma_compile.log");
    FILE *redir = open_resource_file(redirfile, false);
    if (!redir) {
      user << "Failed to create compiler log file, `"
           << redirfile.u8string() << "`." << flushl;
      ide_output_redirect_reset();
      idpr("Failed to create compiler log.", -1);
      return E_ERROR_BUILD;
    }
    if (fclose(redir) != 0) {
      user << "Failed to close compiler log file, `"
           << redirfile.u8string() << "`." << flushl;
      ide_output_redirect_reset();
      idpr("Failed to close compiler log.", -1);
      return E_ERROR_BUILD;
    }


    // Redirect it
    ide_output_redirect_file(redirfile.u8string().c_str()); //TODO: If you pass this function the address it will screw up the value; most likely a JNA/Plugin bug.

    flags += "&> \"" + redirfile.u8string() + "\"";
  }

  int makeres = e_execs(compilerInfo.MAKE_location, make, flags);
  if (build_stopping) { build_stopping = false; return 0; }

  // Stop redirecting GCC output
  if (redirect_make)
    ide_output_redirect_reset();

  if (makeres) {
    idpr("Compile failed at C++ level.",-1);
    return E_ERROR_BUILD;
  }
  user << "******** Make Completed Successfully ******** \n";

  /**  * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * *
    Segment three: Add resources into the game executable. They are
    literally tacked on to the end of the file for now. They should
    have an option in the config file to pass them to some resource
    linker sometime in the future.
  * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * **/

  if (resfile == "$exe")
  {
    gameModule = open_resource_file(gameFname, true);
    if (!gameModule) {
      user << "Failed to append resources to the game. Did compile actually succeed?" << flushl;
      idpr("Failed to add resources.",-1); return 12;
    }

    if (fseek(gameModule, 0, SEEK_END) != 0) {
      fclose(gameModule);
      idpr("Failed to seek in game module.", -1);
      return 13;
    }

    const long resource_offset = ftell(gameModule);
    if (resource_offset < 0 || resource_offset > INT_MAX) {
      fclose(gameModule);
      idpr("Failed to determine game module size.", -1);
      return 13;
    }

    resourceblock_start = static_cast<int>(resource_offset);

    if (resourceblock_start < 128) {
      user << "Compiled game is clearly not a working module; cannot continue" << flushl;
      fclose(gameModule);
      idpr("Failed to add resources.",-1); return 13;
    }

    res = write_res_helper(gameModule, resourceblock_start, game);
    if (res) {
      idpr("Failed to add resources.", -1);
      return 12;
    }
  }


  // Run the game if requested
  if (run_game && (mode == emode_run or mode == emode_debug or mode == emode_design))
  {
    // The games working directory, in run/debug it is the GMK/GMX location where the IDE is working with the project,
    // in compile mode it is the same as program_directory, or where the (*.exe executable) is located.
    // The working_directory global is set in the main() of each platform using the platform specific function.
    // This the exact behaviour of GM8.1
    string newdir = game.filename;
    if (newdir.empty() && exe_filename != nullptr) {
      newdir = exe_filename;
    }

    if (newdir.empty()) {
      user << "Cannot determine game working directory." << flushl;
      idpr("Invalid game executable path.", -1);
      return E_ERROR_BUILD;
    }

    std::error_code path_error;
    const std::filesystem::path game_path =
        std::filesystem::absolute(
            std::filesystem::u8path(newdir), path_error);
    if (path_error) {
      user << "Failed to resolve game working directory: "
           << path_error.message() << flushl;
      idpr("Invalid game working directory.", -1);
      return E_ERROR_BUILD;
    }

    std::filesystem::path game_working_directory =
        game_path.parent_path();

    if (game_working_directory.empty()) {
      game_working_directory = ".";
    }

    const std::filesystem::path previous_directory =
        std::filesystem::current_path(path_error);
    if (path_error) {
      user << "Failed to determine current working directory: "
           << path_error.message() << flushl;
      idpr("Failed to determine working directory.", -1);
      return E_ERROR_BUILD;
    }

    const std::filesystem::path absolute_game_file =
        std::filesystem::absolute(gameFname, path_error);
    if (path_error) {
      user << "Failed to resolve executable path: "
           << path_error.message() << flushl;
      idpr("Invalid executable path.", -1);
      return E_ERROR_BUILD;
    }
    
    std::filesystem::current_path(game_working_directory, path_error);
    if (path_error) {
      user << "Failed to change working directory to `"
           << game_working_directory.u8string()
           << "`: " << path_error.message() << flushl;
      idpr("Failed to change working directory.", -1);
      return E_ERROR_BUILD;
    }

    string rprog = compilerInfo.exe_vars["RUN-PROGRAM"], rparam = compilerInfo.exe_vars["RUN-PARAMS"];
    if (rprog.empty()) {
      std::filesystem::current_path(previous_directory, path_error);
      if (path_error) {
        user << "Failed to restore original working directory: "
             << path_error.message() << flushl;
      }
      user << "RUN-PROGRAM is empty." << flushl;
      idpr("No program configured to launch.", -1);
      return E_ERROR_BUILD;
    }

    const std::string executable_path = absolute_game_file.u8string();
    rprog = string_replace_all(rprog, "$game", executable_path);
    rparam = string_replace_all(rparam, "$game", executable_path);
    user << "Running \"" << rprog << "\" " << rparam << flushl;
    int gameres = e_execs(rprog, rparam);
    user << "\n\nGame returned " << gameres << "\n";

    // Restore the compiler's original working directory.
    std::filesystem::current_path(previous_directory, path_error);
    if (path_error) {
      user << "WARNING: Failed to restore original working directory: "
           << path_error.message() << flushl;
      idpr("Failed to restore working directory.", -1);
      return E_ERROR_BUILD;
    }
  }

  idpr("Done.", 100);
  return 0;
}
