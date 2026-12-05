#include "Main.hpp"
#include "OptionsParser.hpp"
#include "EnigmaPlugin.hpp"
#include "Server.hpp"

#include "egm.h"
#include "gmk.h"
#include "gmx.h"
#include "yyp.h"
#include "sog.h"

#include "strings_util.h"

#include <filesystem>
namespace fs = std::filesystem;

#include <fstream>
#include <iostream>
#include <streambuf>
#include <cstdlib>

std::ostream outputStream(nullptr);
std::ostream errorStream(nullptr);

int main(int argc, char* argv[])
{
  std::error_code temp_ec;
  const fs::path temp_dir = fs::temp_directory_path(temp_ec);

  if (temp_ec) {
    std::cerr << "Unable to determine temporary directory: "
              << temp_ec.message() << std::endl;
    return OPTIONS_ERROR;
  }		
  const fs::path egmlog_path = temp_dir / "enigma_libegm.log";
  const fs::path elog_path = temp_dir / "enigma_compiler.log";

  std::ofstream egmlog(egmlog_path, std::ofstream::out);
  std::ofstream elog(elog_path, std::ofstream::out);

  if (!egmlog || !elog) {
    std::cerr << "Warning: unable to open ENIGMA log files in \""
              << temp_dir << "\"" << std::endl;
  }

  const char* debug_env = std::getenv("ENIGMA_DEBUG");
  const std::string ENIGMA_DEBUG = debug_env ? debug_env : "";
  if (ENIGMA_DEBUG == "TRUE") {
    outputStream.rdbuf(std::cout.rdbuf());
    errorStream.rdbuf(std::cerr.rdbuf());
  } else {
    if (egmlog.is_open()) {
      outputStream.rdbuf(egmlog.rdbuf());
      errorStream.rdbuf(egmlog.rdbuf());
    } else {
      outputStream.rdbuf(std::cout.rdbuf());
      errorStream.rdbuf(std::cerr.rdbuf());
    }
    std::cout << "LibEGM parsing log at: " << fs::temp_directory_path().string() << "/enigma_libegm.log" << std::endl;
    std::cout << "ENIGMA compiler log at: " << fs::temp_directory_path().string() << "/enigma_compiler.log" << std::endl;
  }
   
  OptionsParser options;
  int result = options.ReadArgs(argc, argv);
  if (result == OPTIONS_ERROR)
    return result;

  result = options.HandleArgs();
  if (result == OPTIONS_ERROR || result == OPTIONS_HELP)
    return result;

  std::string input_file = options.GetOption("input").as<std::string>();
  if (!input_file.empty()) {
    std::error_code ec;
    if (!fs::exists(input_file, ec)) {
      std::cerr << "Unable to access input file \""
                << input_file << "\": "
                << (ec ? ec.message() : "file does not exist")
                << std::endl;
      return OPTIONS_ERROR;
    }
  }
  EnigmaPlugin plugin;
  plugin.Load();
  CallBack ecb;
  plugin.Init(&ecb, options.EnigmaRoot());
  
  bool quiet = options.GetOption("quiet").as<bool>();
  if (!quiet) {
    plugin.LogMakeToConsole();
  } else {
    outputStream.rdbuf(nullptr);
    errorStream.rdbuf(nullptr);
  }

  egm::BindOutputStreams(outputStream, errorStream);

  std::streambuf* cout_rdbuf = std::cout.rdbuf();
  std::streambuf* cerr_rdbuf = std::cerr.rdbuf();
    
  if (ENIGMA_DEBUG != "TRUE") {
    // Hijack cout/cerr from plugin to hide jdi startup crap that scares people
    std::cout.rdbuf(elog.rdbuf());
    std::cerr.rdbuf(elog.rdbuf());
  }
  
  const std::string api_yaml = options.APIyaml();
  syntax_error* definitions_error =
      plugin.SetDefinitions(api_yaml.c_str());

  if (definitions_error != nullptr) {
    std::cerr << "ENIGMA_ERROR: "
              << definitions_error->err_str << std::endl;
    return OPTIONS_ERROR;
  }

  std::string output_file;

  if (ENIGMA_DEBUG != "TRUE") {
    //Restore cout/cerr
    std::cout.rdbuf(cout_rdbuf);
    std::cerr.rdbuf(cerr_rdbuf);
  }

  if (!options.GetOption("output").empty())
    output_file = options.GetOption("output").as<std::string>();

  if (options.HasOption("list")) {
    plugin.PrintBuiltins(output_file);
    return result;
  }

  bool run = options.GetOption("run").as<bool>();
  if (!run) plugin.HandleGameLaunch();

  bool server = options.GetOption("server").as<bool>();
  if (server) {
    int port = options.GetOption("port").as<int>();
    std::string ip = options.GetOption("ip").as<std::string>();

    if (ip != "localhost" && ip != "127.0.0.1" && ip != "::1")
    {
      std::cerr
          << "Server error: refusing non-loopback bind without authentication."
          << std::endl;
      return OPTIONS_ERROR;
    }

    return RunServer(ip + ":" + std::to_string(port), plugin, options, ecb);
  }

  GameMode mode;
  std::string _mode = options.GetOption("mode").as<std::string>();

  if (_mode == "Compile")
    mode = emode_compile;
  else if (_mode == "Run")
    mode = emode_run;
  else if (_mode == "Debug")
    mode = emode_debug;
  else if (_mode == "Design")
    mode = emode_design;
  else if (_mode == "Rebuild")
    mode = emode_rebuild;
  else
    mode = emode_invalid;

  if (mode == emode_invalid) {
    std::cerr << "Invalid game mode: " << _mode << " aborting!" << std::endl;
    return OPTIONS_ERROR;
  }
  std::unique_ptr<buffers::Project> project;
  
  if (input_file.empty()) {
    project = std::make_unique<buffers::Project>();
    std::cerr << "Warning: No game file specified. "
                "Building an empty game." << std::endl;
    return plugin.BuildGame(project->game(), mode, output_file.c_str());
  }

  // Load event data
  EventData event_data(ParseEventFile((fs::path(options.EnigmaRoot())/"events.ey").u8string()));

  // FIXME: move SOG to libEGM as a format and remove this dup logic

  egm::LibEGMInit(&event_data);
  if (!(project = egm::LoadProject(input_file)))
   return OPTIONS_ERROR;
    return plugin.BuildGame(project->game(), mode, output_file.c_str());
    
  return 1;
}
