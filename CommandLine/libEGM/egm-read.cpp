/** Copyright (C) 2018-2020 Greg Williamson, Robert B. Colton, Josh Ventura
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

#include "egm.h"
#include "egm-rooms.h"
#include "egm-events.h"
#include "filesystem.h"
#include "svg-d.h"
#include "proto_util.h"

#include <yaml-cpp/yaml.h>
#include <google/protobuf/io/zero_copy_stream_impl.h>
#include <google/protobuf/util/message_differencer.h>
#include <algorithm>
#include <iostream>
#include <fstream>
#include <iterator>
#include <functional>
#include <map>
#include <ctype.h>
#include <set>
#include <limits>
#include <stdexcept>
#include <memory>

namespace proto = google::protobuf;
using CppType = proto::FieldDescriptor::CppType;
using std::string;

namespace egm {

using buffers::TreeNode;
using Type = buffers::TreeNode::TypeCase;
using FactoryFunction = std::function<google::protobuf::Message *(TreeNode*)>;
struct ResourceFactory {
  FactoryFunction func;
  Type type;
  std::string ext = "";
};
using FactoryMap = std::unordered_map<std::string, ResourceFactory>;

namespace {

static const FactoryMap factoryMap({
  { "sprite",     { &TreeNode::mutable_sprite,     Type::kSprite,     ".spr"  } },
  { "sound",      { &TreeNode::mutable_sound,      Type::kSound,      ".snd"  } },
  { "background", { &TreeNode::mutable_background, Type::kBackground, ".bkg"  } },
  { "path",       { &TreeNode::mutable_path,       Type::kPath,       ".pth"  } },
  { "script",     { &TreeNode::mutable_script,     Type::kScript,     ".edl"  } },
  { "shader",     { &TreeNode::mutable_shader,     Type::kShader,     ".shdr" } },
  { "font",       { &TreeNode::mutable_font,       Type::kFont,       ".fnt"  } },
  { "timeline",   { &TreeNode::mutable_timeline,   Type::kTimeline,   ".tln", } },
  { "object",     { &TreeNode::mutable_object,     Type::kObject,     ".obj", } },
  { "room",       { &TreeNode::mutable_room,       Type::kRoom,       ".rm",  } }
});

static const FactoryMap extFactoryMap({
  { ".spr",  { &TreeNode::mutable_sprite,     Type::kSprite     } },
  { ".snd",  { &TreeNode::mutable_sound,      Type::kSound      } },
  { ".bkg",  { &TreeNode::mutable_background, Type::kBackground } },
  { ".pth",  { &TreeNode::mutable_path,       Type::kPath,      } },
  { ".edl",  { &TreeNode::mutable_script,     Type::kScript     } },
  { ".shdr", { &TreeNode::mutable_shader,     Type::kShader     } },
  { ".fnt",  { &TreeNode::mutable_font,       Type::kFont       } },
  { ".tln",  { &TreeNode::mutable_timeline,   Type::kTimeline   } },
  { ".obj",  { &TreeNode::mutable_object,     Type::kObject     } },
  { ".rm",   { &TreeNode::mutable_room,       Type::kRoom       } }
});

ResourceIDMap maxID = {
  { Type::kBackground, 0 },
  { Type::kFont,       0 },
  { Type::kObject,     0 },
  { Type::kPath,       0 },
  { Type::kRoom,       0 },
  { Type::kScript,     0 },
  { Type::kShader,     0 },
  { Type::kSound,      0 },
  { Type::kSprite,     0 },
  { Type::kTimeline,   0 }
};

inline void invalidEDLNaming(const fs::path& res, const fs::path& fName) {
  errStream << "Warning: Ignoring improperly named file " << fName << " in " << res.stem() << std::endl;

  if (res.extension() == ".tln")
    errStream << "Supported naming for timelines is step[moment].edl" << std::endl;

  else if (res.extension() == ".obj")
    errStream << "Supported naming for objects is event[subevent].edl" << std::endl;

  else if (res.extension() == ".rm")
    errStream << "Supported naming for rooms is create[instance].edl" << std::endl;
}

inline void yamlErrorPosition(const YAML::Mark errPos) {
  errStream << "YAML position: line: ";
  if (errPos.line >= 0)
    errStream << errPos.line + 1;
  else
    errStream << "unknown";
  errStream << " column: ";
  if (errPos.column >= 0)
    errStream << errPos.column + 1;
  else
    errStream << "unknown";
  errStream << std::endl << std::endl;
}

inline void invalidYAMLType(
    const YAML::Node& yaml,
    const fs::path& fPath,
    const google::protobuf::FieldDescriptor* field) {

  const std::map<int, std::string> yamlTypes {
    { YAML::NodeType::Sequence,  "sequence" },
    { YAML::NodeType::Scalar,    "scalar" },
    { YAML::NodeType::Map,       "map" },
    { YAML::NodeType::Undefined, "undefined" },
    { YAML::NodeType::Null,      "null" }
  };

  std::string actualType = "unknown";
  const auto typeIt =
      yamlTypes.find(static_cast<int>(yaml.Type()));

  if (typeIt != yamlTypes.end())
    actualType = typeIt->second;

  std::string expectedType;

  if (field->is_repeated())
    expectedType = "sequence";
  else if (field->cpp_type() == CppType::CPPTYPE_MESSAGE)
    expectedType = "map";
  else
    expectedType = "scalar";

  errStream << "YAML parsing error" << std::endl;
  errStream << "Expected a " << expectedType
            << " but got " << actualType << std::endl;
  errStream << "File path: " << fPath << std::endl;
  errStream << "Protobuf field: " << field->name() << std::endl;

  yamlErrorPosition(yaml.Mark());
}
bool ResolveResourceFilePath(
    const fs::path& resourcePath,
    const std::string& value,
    fs::path& resolvedPath) {
		
  // Never leave a stale result after a failed resolution.
  resolvedPath.clear();

  if (value.empty())
    return false;

  // Resource paths must use portable forward slashes.
  // Reject Windows separators, drive syntax and embedded NUL.
  if (value.find('\\') != std::string::npos ||
      value.find(':') != std::string::npos ||
      value.find('\0') != std::string::npos)
    return false;

  const fs::path relativePath(value);
  // Reject absolute paths and rooted paths on both platforms.
  if (relativePath.is_absolute() ||
      relativePath.has_root_name() ||
      relativePath.has_root_directory())
    return false;
  // Reject parent traversal and explicit current-directory
  // components to keep resource paths unambiguous.
  for (const auto& component : relativePath) {
    if (component == ".." || component == ".")
      return false;
  }

  // Preserve the existing resource-relative path semantics.
  resolvedPath = resourcePath / relativePath;
  return true;
}

bool RepackLayers(buffers::resources::Room* room, bool tiles,

                  YAML::Node& yaml, const fs::path& fPath) {
  if (room == nullptr || !yaml.IsMap()) {
    errStream << "Error: invalid room layer structure in "
              << fPath << std::endl;
    return false;
  }

  const YAML::Node format = yaml["Format"];
  if (!format || !format.IsScalar()) {
    errStream << "Error: missing or invalid \"Format\" key in "
              << fPath << std::endl;
    yamlErrorPosition(yaml.Mark());
    return false;
  }

  const YAML::Node data = yaml["Data"];
  if (!data || !data.IsScalar()) {
    errStream << "Error: missing or invalid \"Data\" key in "
              << fPath << std::endl;
    yamlErrorPosition(yaml.Mark());
    return false;
  }

  const std::string formatStr = format.as<std::string>();

  if (formatStr != "svg-d") {
    errStream << "Error: unsupported instance layer format \""
              << formatStr << "\" in " << fPath << std::endl;
    return false;
  }

  std::stringstream details;
  details << fPath.string() << ":" << yaml.Mark().line
          << ":" << yaml.Mark().column;
          
  const std::string layerData = data.as<std::string>();
  constexpr std::size_t maxLayerSize = 16U * 1024U * 1024U;

  if (layerData.size() > maxLayerSize) {
    errStream << "Error: SVG-D layer exceeds maximum size of 16 MiB in "
              << fPath << std::endl;
    return false;
  }

  try {
    if (tiles)
      svg_d::ParseTiles(layerData, room, details.str());
    else
      svg_d::ParseInstances(layerData, room, details.str());
  } catch (const std::exception& ex) {
    errStream << "Error: failed to parse "
              << (tiles ? "tile" : "instance")
              << " layer in " << fPath
              << ": " << ex.what() << std::endl;
    return false;
  }

  return true;

}
} // anonymous namespace

// Internal helpers that conflict with the public interface
namespace egm_internal {

bool ReadTextFile(const fs::path& filePath, std::string& contents) {
  constexpr std::streamoff maxFileSize =
      256LL * 1024LL * 1024LL;

  contents.clear();

  // Reject symbolic links and non-regular files.
  std::error_code statusError;
  const fs::file_status status =
      fs::symlink_status(filePath, statusError);

  if (statusError || !fs::is_regular_file(status)) {
    errStream << "Error: invalid text file: "
              << filePath;
    if (statusError)
      errStream << ": " << statusError.message();
    errStream << std::endl;
    return false;
  }
  	
  std::ifstream input(filePath, std::ios::binary);

  if (!input) {
    errStream << "Error: cannot open file for reading: "
              << filePath << std::endl;
    return false;
  }

  input.seekg(0, std::ios::end);
  const std::streampos fileEnd = input.tellg();

  if (fileEnd < std::streampos(0) ||
      fileEnd > std::streampos(maxFileSize)) {
    errStream << "Error: invalid or oversized file: "
              << filePath << std::endl;
    return false;
  }

  const std::streamoff fileSize =
      static_cast<std::streamoff>(fileEnd);

  input.seekg(0, std::ios::beg);
  if (!input) {
    errStream << "Error: cannot seek file: "
              << filePath << std::endl;
    return false;
  }

  try {
    contents.resize(static_cast<std::size_t>(fileSize));
  } catch (const std::exception& ex) {
    errStream << "Error: cannot allocate memory for file "
              << filePath << ": " << ex.what() << std::endl;
    contents.clear();
    return false;
  }

  if (fileSize > 0) {
    input.read(contents.data(),
               static_cast<std::streamsize>(fileSize));
  }

  if (!input || input.gcount() !=
                    static_cast<std::streamsize>(fileSize)) {
    errStream << "Error: failed while reading file: "
              << filePath << std::endl;
    contents.clear();
    return false;
  }

  return true;
}

bool LoadScript(const fs::path& fPath,
                buffers::resources::Script& script) {
  std::string code;
  if (!ReadTextFile(fPath, code))
    return false;

  script.set_code(std::move(code));
  return true;
}

bool LoadShader(const fs::path& fPath,
                buffers::resources::Shader& shader) {
  const fs::path vertexFile =
      fPath.parent_path() / (fPath.stem().string() + ".vert");
  const fs::path fragmentFile =
      fPath.parent_path() / (fPath.stem().string() + ".frag");

  std::string vertexCode;
  std::string fragmentCode;

  if (!ReadTextFile(vertexFile, vertexCode))
    return false;

  if (!ReadTextFile(fragmentFile, fragmentCode))
    return false;

  shader.set_vertex_code(std::move(vertexCode));
  shader.set_fragment_code(std::move(fragmentCode));
  return true;
}

bool LoadTimeLine(
    const fs::path& fPath,
    buffers::resources::Timeline& timeline) {

  const std::string delim = "step[";
  
  // Track existing and newly loaded steps in logarithmic time.
  std::set<int> loadedSteps;

  struct PendingMoment {
    int step;
    std::string code;
  };
  std::vector<PendingMoment> pendingMoments;
  
  for (const auto& moment : timeline.moments()) {
    loadedSteps.insert(moment.step());
  }

  std::error_code ec;
  fs::directory_iterator it(fPath, ec);
  const fs::directory_iterator end;

  if (ec) {
    errStream << "Error: cannot open timeline directory "
              << fPath << ": " << ec.message() << std::endl;
    return false;
  }

  while (it != end) {
    const fs::path file = it->path();
    if (file.extension() == ".edl") {
      const fs::file_status status = fs::symlink_status(file, ec);

      if (ec) {
        errStream << "Error: cannot inspect timeline file "
                  << file << ": " << ec.message() << std::endl;
        return false;
      }

      if (fs::is_symlink(status) ||
          !fs::is_regular_file(status)) {
        errStream << "Error: invalid timeline file "
                  << file << std::endl;
        return false;
      }
		
      const std::string stem = file.stem().string();
      int step = 0;
      bool validName =
          stem.size() > delim.size() + 1 &&
          stem.compare(0, delim.size(), delim) == 0 &&
          stem.back() == ']';

      if (validName) {
        const std::string stepStr =
            stem.substr(delim.size(),
                        stem.size() - delim.size() - 1);
        validName = !stepStr.empty();
        for (const char c : stepStr) {
          if (c < '0' || c > '9') {
            validName = false;
            break;
          }
        }
        if (validName) {
          try {
            std::size_t parsedLength = 0;
            step = std::stoi(stepStr, &parsedLength);

            if (parsedLength != stepStr.size())
              validName = false;
          } catch (const std::exception&) {
            validName = false;
          }
        }
      }

      if (!validName) {
        invalidEDLNaming(fPath, file);
      } else {
        std::string code;

        if (!ReadTextFile(file, code))
          return false;
          
        if (!loadedSteps.insert(step).second) {
          errStream << "Error: duplicate timeline step "
                    << step << " in " << fPath
                    << std::endl;
          return false;
        }

         pendingMoments.push_back({step, std::move(code)});
      }
    }

    it.increment(ec);

    if (ec) {
      errStream << "Error: failed while reading timeline directory "
                << fPath << ": " << ec.message() << std::endl;
      return false;
    }
  }
  // Commit loaded moments only after the directory was read successfully.
  for (auto& pending : pendingMoments) {
    auto* moment = timeline.add_moments();
    moment->set_step(pending.step);
    moment->set_code(std::move(pending.code));
  }

  return true;

}

} // namespace egm_internal

bool EGMFileFormat::RecursivePackBuffer(google::protobuf::Message *m, int id,
                              YAML::Node& yaml, const fs::path& fPath,
                              int depth) const {
	
  try {								  
  constexpr int maxYamlDepth = 64;

  if (depth < 0 || depth >= maxYamlDepth) {
    errStream << "Error: maximum YAML nesting depth exceeded in "
              << fPath << std::endl;
    return false;
  }
								  
  if (m == nullptr || !yaml.IsMap()) {
    errStream << "Error: invalid resource YAML structure in "
              << fPath << std::endl;
    return false;
  }
								  								  
  const google::protobuf::Descriptor *desc = m->GetDescriptor();
  const google::protobuf::Reflection *refl = m->GetReflection();
  const std::string ext = fPath.extension().string();

  for (int i = 0; i < desc->field_count(); i++) {
    const google::protobuf::FieldDescriptor *field = desc->field(i);
    const google::protobuf::OneofDescriptor *oneof =
        field->containing_oneof();
    if (oneof) {
      const google::protobuf::FieldDescriptor *activeField =
          refl->GetOneofFieldDescriptor(*m, oneof);
      if (activeField && activeField != field)
        continue;
    }
    const google::protobuf::FieldOptions opts = field->options();

    std::string key = field->name();

    if (ext == ".rm" && depth == 0) {
      if (key == "instances") key = "instance-layers";
      if (key == "tiles") key = "tile-layers";
      if (key == "code") continue;
      if (key == "creation_code") continue;
    }

    if (ext == ".obj" && depth == 0) {
       // code is loaded from edl files
      if (key == "egm_events") {
    if (!LoadObjectEvents(fPath, m, field, _event_data))
        return false;
        continue;
      }
    }

    if (key == "id" && depth == 0) {
      if (id >= 0)
        SetProtoField(m, field, std::to_string(id));
      continue;
    }

    YAML::Node node = yaml[key];

    // YAML field not in properties.yaml
    if (!node) {
      errStream << "Warning: could not locate YAML field " << field->name()
                << " in " << fPath << std::endl;
      continue;
    }

    const bool isFilePath = opts.GetExtension(buffers::file_path);

    if (field->is_repeated()) {

      if (!node.IsSequence()) {
        invalidYAMLType(node, fPath, field);
        return false;
      }

      switch (field->cpp_type()) {
        case CppType::CPPTYPE_MESSAGE: {
          for (auto n : node) {
            if (key == "instance-layers") {
              if (!RepackLayers(
                      static_cast<buffers::resources::Room*>(m),
                      false, n, fPath))
                return false;
            } else if (key == "tile-layers") {
              if (!RepackLayers(
                      static_cast<buffers::resources::Room*>(m),
                      true, n, fPath))
                return false;
            } else {
              google::protobuf::Message* msg = refl->AddMessage(m, field);
              if (!RecursivePackBuffer(msg, id, n, fPath, depth + 1))
                return false;
            }
          }
          break;
        }

        case CppType::CPPTYPE_STRING: {
          for (const auto& n : node) {			  
            if (!n.IsScalar()) {
              errStream << "Error: expected scalar element in YAML sequence"
                        << " in " << fPath
                        << ", protobuf field: " << field->name()
                        << ", line: " << n.Mark().line + 1
                        << std::endl;
              return false;
            }
			  
            const std::string value = n.as<std::string>();

            if (isFilePath) {
              fs::path resolvedPath;
              if (!ResolveResourceFilePath(fPath, value, resolvedPath)) {
                errStream << "Error: unsafe resource file path \""
                          << value << "\" in " << fPath << std::endl;
                return false;
              }
              refl->AddString(m, field, resolvedPath.string());
            } else {
              refl->AddString(m, field, value);
            }
          }
          break;
        }

        default: {
          errStream << "Error: missing condition for repeated type: " << field->type_name()
                    << ". Instigated by: " << field->type_name() << std::endl;
          return false;
        }
      }

    } else {  // Now we parse individual proto fields
      YAML::Node n = node;

      if ((!n.IsScalar() && field->cpp_type() != CppType::CPPTYPE_MESSAGE) || (!n.IsMap() && field->cpp_type() == CppType::CPPTYPE_MESSAGE)) {
        invalidYAMLType(n, fPath, field);
        return false;
      }

      switch (field->cpp_type()) {
        // If field is a singular message we need to recurse into this method again
        case CppType::CPPTYPE_MESSAGE: {
          google::protobuf::Message *msg = refl->MutableMessage(m, field);
          if (!RecursivePackBuffer(msg, id, n, fPath, depth + 1))
            return false;
          break;
        }
        default: {
          const std::string value = n.as<std::string>();

          if (isFilePath) {
            fs::path resolvedPath;
            if (!ResolveResourceFilePath(fPath, value, resolvedPath)) {
              errStream << "Error: unsafe resource file path \""
                        << value << "\" in " << fPath << std::endl;
              return false;
            }
            SetProtoField(m, field, resolvedPath.string());
          } else {
            SetProtoField(m, field, value);
          }
          break;
        }
      }
    }
  }
  
  return true;
  } catch (const YAML::Exception& ex) {
    errStream << "Error: YAML exception while loading resource "
              << fPath << ": " << ex.what() << std::endl;
    return false;
  }
}

namespace {

bool IsSafeEGMComponent(const std::string& name) {
  if (name.empty() || name == "." || name == "..")
    return false;

  const fs::path component(name);

  if (component.is_absolute() ||
      component.has_root_name() ||
      component.has_root_directory() ||
      component.has_parent_path()) {
    return false;
  }
  if (name.find_first_of("/\\:") != std::string::npos)
    return false;
    
  return true;
}

inline bool LoadInstanceEDL(const fs::path& fPath, buffers::resources::Room* rm) {

  if (rm == nullptr) {
    errStream << "Error: cannot load instance EDL into null room: "
              << fPath << std::endl;
    return false;
  }

  std::error_code ec;
  fs::directory_iterator it(fPath, ec);
  const fs::directory_iterator end;
  if (ec) {

    errStream << "Error: unable to read room directory "
              << fPath << ": " << ec.message() << std::endl;
    return false;
  }

  // Stage all changes to avoid partially modifying the room on failure.
  auto* destination = rm;
  buffers::resources::Room stagedRoom;
  stagedRoom.CopyFrom(*rm);
  rm = &stagedRoom;

  // Use the staged Protobuf collection.
  auto* instances = rm->mutable_instances();
  
  // Prevent multiple EDL files from overwriting one instance.
  std::set<const buffers::resources::Room_Instance*> assignedInstances;

  while (it != end) {
    const fs::directory_entry f = *it;
    it.increment(ec);

    if (ec) {
      errStream << "Error: unable to continue reading room directory "
                << fPath << ": " << ec.message() << std::endl;
      return false;
    }

    if (f.path().extension() == ".edl") {
      // Do not follow symbolic links when importing project files.
      std::error_code statusError;
      const fs::file_status status =
          fs::symlink_status(f.path(), statusError);

      if (statusError || !fs::is_regular_file(status)) {
        errStream << "Error: invalid room EDL file "
                  << f.path();
        if (statusError)
          errStream << ": " << statusError.message();
        errStream << std::endl;
        return false;
      }
		
      const std::string edlFile = f.path().stem().string();

      if (edlFile == "roomcreate") {
        std::string code;
        if (!egm_internal::ReadTextFile(f.path(), code))
          return false;

        rm->set_creation_code(std::move(code));
        continue;
      }

      // Room instance files must use create[instance].edl.
      constexpr char prefix[] = "create[";
      constexpr std::size_t prefixLength = sizeof(prefix) - 1;

      const bool validName =
          edlFile.size() > prefixLength + 1 &&
          edlFile.compare(0, prefixLength, prefix) == 0 &&
          edlFile.back() == ']' &&
          edlFile.find('[', prefixLength) == std::string::npos &&
          edlFile.find(']', prefixLength) == edlFile.size() - 1;

      if (!validName) {
        invalidEDLNaming(fPath, edlFile);
        continue;
      }

      const std::string instName =
          edlFile.substr(prefixLength,
                         edlFile.size() - prefixLength - 1);

      if (instName.empty()) {
        invalidEDLNaming(fPath, edlFile);
        continue;
      }

      // See if we have an instance with matching a name
      auto instItr = std::find_if(instances->begin(), instances->end(),
         [&instName](const buffers::resources::Room_Instance& inst) {
          return (inst.name() == instName);
        });

      if (instItr != instances->end()) {
        std::string code;
        if (!egm_internal::ReadTextFile(f.path(), code))
          return false;
          
        if (!assignedInstances.insert(&(*instItr)).second) {
          errStream << "Error: duplicate EDL assignment for instance "
                    << instItr->name() << " in " << fPath
                    << std::endl;
          return false;
        }

        instItr->set_creation_code(std::move(code));
        continue;
      }

      if (!IsNumber(instName)) {
        errStream << "Error: Failed to set instance code. Could not find instance named: " << instName << " in " << fPath << std::endl;
        return false;
      }

      // If its a number check if we have a matching id
      int id;
      try {
        std::size_t parsedLength = 0;
        id = std::stoi(instName, &parsedLength);
        if (parsedLength != instName.size() || id < 0)
          throw std::invalid_argument("invalid instance ID");      
      } catch (const std::exception&) {
        errStream << "Error: invalid instance ID \"" << instName
                  << "\" in " << fPath << std::endl;
        continue;
      }

       instItr = std::find_if(instances->begin(), instances->end(),
        [&id](const buffers::resources::Room_Instance& inst) {
          return (inst.id() == id);
        });

      if (instItr != instances->end()) {
        std::string code;
        if (!egm_internal::ReadTextFile(f.path(), code))
          return false;

        if (!assignedInstances.insert(&(*instItr)).second) {
          errStream << "Error: duplicate EDL assignment for instance ID "
                    << id << " in " << fPath << std::endl;
          return false;
        }

        instItr->set_creation_code(std::move(code));
      } else {
        errStream << "Error: Failed to set instance code. Could not find instance with the ID: " << id << " in " << fPath << std::endl;
        return false;
      }
    }
  }

  destination->CopyFrom(stagedRoom);
  
  return true;  
}

}  // namespace


bool EGMFileFormat::PackResource(const fs::path& fPath, google::protobuf::Message *m) const {
  return LoadResource(fPath, m, 0);
}

bool EGMFileFormat::LoadResource(const fs::path& fPath, google::protobuf::Message *m,
                       int id) const {
						   
  if (m == nullptr) {
    errStream << "Error: cannot load resource into a null protobuf message: "
              << fPath << std::endl;
    return false;
  }
						   
  fs::path ext = fPath.extension();

  // Scripts and shaders are not folders so we exit here
  if (ext == ".edl") {
	  
buffers::resources::Script expected;
if (m->GetDescriptor() != expected.GetDescriptor()) {
  errStream << "Error: incompatible protobuf type for script: "
            << fPath << std::endl;
  return false;
}
	  
    buffers::resources::Script scr;
    if (!egm_internal::LoadScript(fPath, scr))
      return false;
    scr.set_id(id);
    m->CopyFrom(scr);
    return true;
  }

  if (ext == ".shdr") {
	  
buffers::resources::Shader expected;
if (m->GetDescriptor() != expected.GetDescriptor()) {
  errStream << "Error: incompatible protobuf type for shader: "
            << fPath << std::endl;
  return false;
}
	  
    buffers::resources::Shader shdr;
    if (!egm_internal::LoadShader(fPath, shdr))
      return false;
    shdr.set_id(id);
    m->CopyFrom(shdr);
    return true;
  }

  // Reject symbolic links and non-directory resource paths.
  std::error_code directoryError;
  const fs::file_status directoryStatus =
      fs::symlink_status(fPath, directoryError);

  if (directoryError || !fs::is_directory(directoryStatus)) {
    errStream << "Error: invalid resource folder "
              << fPath;

    if (directoryError) {
      errStream << ": " << directoryError.message();
    }

    errStream << std::endl;
    return false;   
  }

  // Timelines are folders but do not have a properties.yaml so we exit here
  if (ext == ".tln") {
	  
buffers::resources::Timeline expected;
if (m->GetDescriptor() != expected.GetDescriptor()) {
  errStream << "Error: incompatible protobuf type for timeline: "
            << fPath << std::endl;
  return false;
}
	  
    buffers::resources::Timeline tln;
    if (!egm_internal::LoadTimeLine(fPath, tln))
      return false;
    tln.set_id(id);
    m->CopyFrom(tln);
    return true;
  }

  // Stage resource changes until all parsing and EDL loading succeeds.
  std::unique_ptr<google::protobuf::Message> staged(m->New());

  if (!staged) {
    errStream << "Error: unable to allocate temporary resource "
              << fPath << std::endl;
    return false;
  }

  staged->CopyFrom(*m);
  const fs::path yamlFile = fPath.string() + "/properties.yaml";

  // Reject symbolic links and non-regular YAML files.
  std::error_code statusError;
  const fs::file_status yamlStatus =
      fs::symlink_status(yamlFile, statusError);

  if (statusError || !fs::is_regular_file(yamlStatus)) {
    errStream << "Error: invalid resource YAML file "
              << yamlFile;
    if (statusError)
      errStream << ": " << statusError.message();
    errStream << std::endl;
    return false;
  }

  try {
    std::string yamlContents;
    if (!egm_internal::ReadTextFile(yamlFile, yamlContents))
      return false;

    YAML::Node yaml = YAML::Load(yamlContents);

    if (!RecursivePackBuffer(staged.get(), id, yaml, fPath, 0))
      return false;
  } catch (const YAML::Exception& ex) {
    errStream << "Error: failed to load resource YAML "
              << yamlFile << ": " << ex.what() << std::endl;
    return false;
  } catch (const std::exception& ex) {
    errStream << "Error: failed to load resource "
              << fPath << ": " << ex.what() << std::endl;
    return false;
  }

 if (ext == ".rm") {
    buffers::resources::Room expected;

    if (m->GetDescriptor() != expected.GetDescriptor()) {
        errStream << "Error: incompatible protobuf type for room: "
                  << fPath << std::endl;
        return false;
    }
	 
  if (!LoadInstanceEDL(
          fPath,
          static_cast<buffers::resources::Room*>(staged.get()))) {
    return false;
  }
}
  // Commit only after the entire resource has loaded successfully.
  m->CopyFrom(*staged);
  return true;
}

// Load EGM using tree file
bool EGMFileFormat::LoadTree(
    const fs::path& fPath,
    YAML::Node yaml,
    buffers::TreeNode* buffer,
    ResourceIDMap& maxID,
    std::size_t depth) const {

  constexpr std::size_t maxTreeDepth = 256;
  if (depth >= maxTreeDepth) {
    errStream << "Error: maximum resource tree depth exceeded in "
              << fPath << std::endl;
    return false;
  }

  if (buffer == nullptr || !yaml.IsSequence()) {
    errStream << "Error: invalid resource tree structure in "
              << fPath << std::endl;
    return false;
  }
		
  // Do not follow symbolic links when traversing the resource tree.
  std::error_code directoryError;
  const fs::file_status directoryStatus =
      fs::symlink_status(fPath, directoryError);

  if (directoryError ||
      !fs::is_directory(directoryStatus)) {
    errStream << "Error: invalid resource tree directory "
              << fPath;
    if (directoryError)
      errStream << ": " << directoryError.message();
    errStream << std::endl;
    return false;    
  }
  // Stage tree and resource IDs until all entries load successfully.
  buffers::TreeNode stagedBuffer;
  stagedBuffer.CopyFrom(*buffer);
  ResourceIDMap stagedMaxID = maxID;
  // Names must be unique among siblings in the same folder.
  std::set<std::string> childNames;
  for (auto n : yaml) {
    if (!n.IsMap()) {
      errStream << "Error: invalid entry in resource tree"
                << std::endl;
      return false;
    }
	  
    buffers::TreeNode* b = stagedBuffer.mutable_folder()->add_children();
    if (n["folder"]) {
      if (!n["folder"].IsScalar() ||
          !n["contents"] ||
          !n["contents"].IsSequence()) {
        errStream << "Error: invalid folder entry in "
                  << fPath << std::endl;
        return false;
      }
		
      const std::string name = n["folder"].as<std::string>();

      if (!IsSafeEGMComponent(name)) {
        errStream << "Error: unsafe folder name in resource tree: "
                  << name << std::endl;
        return false;
      }
      if (!childNames.insert(name).second) {
        errStream << "Error: duplicate resource tree entry name: "
                 << name << " in " << fPath << std::endl;
        return false;
      }
      if (!n["contents"] || !n["contents"].IsSequence()) {
        errStream << "Error: invalid folder contents: "
                  << name << std::endl;
        return false;
      }
      if (!childNames.insert(name).second) {
        errStream << "Error: duplicate resource tree entry name: "
                  << name << " in " << fPath << std::endl;
        return false;
      }      
      b->set_name(name);
      b->mutable_folder();
      if (!LoadTree(fPath / name, n["contents"], b, stagedMaxID, depth + 1))
        return false;
    } else {
      if (!n["name"] || !n["name"].IsScalar() ||
          !n["type"] || !n["type"].IsScalar()) {
        errStream << "Error: invalid resource entry in "
                  << fPath << std::endl;
        return false;
      }

      if (n["id"] && !n["id"].IsScalar()) {
        errStream << "Error: invalid resource ID in "
                  << fPath << std::endl;
        return false;
      }
		
      const std::string name = n["name"].as<std::string>();
      if (name.empty()) {
        errStream << "Error: empty resource name in "
                  << fPath << std::endl;
        return false;
      }

      if (!IsSafeEGMComponent(name)) {
        errStream << "Error: unsafe resource name in resource tree: "
                  << name << std::endl;
        return false;
      }
     
      b->set_name(name);

      const std::string type = n["type"].as<std::string>();
      if (type.empty()) {
        errStream << "Error: empty resource type in "
                  << fPath << std::endl;
        return false;
      }

      int id = -1;
      if (n["id"]) {
        try {
          id = n["id"].as<int>();
        } catch (const std::exception& ex) {
          errStream << "Error: invalid resource ID in "
                    << fPath << ": " << ex.what() << std::endl;
          return false;
        }

        if (id < 0) {
          errStream << "Error: resource ID cannot be negative in "
                    << fPath << std::endl;
          return false;
        }
      }

      auto factory = factoryMap.find(type);
      if (factory != factoryMap.end()) {

        // Update our max id per res
        if (stagedMaxID[factory->second.type] < id)
          stagedMaxID[factory->second.type] = id;

        const fs::path resourcePath =
            fPath / (name + factory->second.ext);

        if (!LoadResource(resourcePath,
                          factory->second.func(b), id))
          return false;
      } else {
        b->mutable_unknown();
        errStream << "Warning: Unsupported resource type: " << n["type"] << std::endl;
      }
    }
  }
  // Commit only after every entry has been processed successfully.
  buffer->CopyFrom(stagedBuffer);
  maxID = stagedMaxID;

  return true;
}

static bool fsCompare(const fs::directory_entry& a, const fs::directory_entry& b) {
  const std::string aStem = a.path().stem().string();
  const std::string bStem = b.path().stem().string();

  if (aStem != bStem)
    return aStem < bStem;

  return a.path().filename().string() <
         b.path().filename().string();
}

// Load EGM without a tree file
bool EGMFileFormat::LoadDirectory(
    const fs::path& fPath,
    buffers::TreeNode* n,
    int depth,
    ResourceIDMap& maxID) const {
		
  constexpr int maxDirectoryDepth = 256;
  if (depth < 0 || depth > maxDirectoryDepth) {
    errStream << "Error: maximum resource directory depth exceeded in "
              << fPath << std::endl;
    return false;
  }

  if (n == nullptr) {
    errStream << "Error: null resource tree node in "
              << fPath << std::endl;
    return false;
  }
  // Stage resource IDs until this directory is loaded successfully.
  ResourceIDMap stagedMaxID = maxID;

  std::set<fs::directory_entry, decltype(&fsCompare)> files(fsCompare);

  std::error_code ec;
  fs::directory_iterator it(fPath, ec);
  const fs::directory_iterator end;

  if (ec) {
    errStream << "Error: unable to open directory "
              << fPath << ": " << ec.message() << std::endl;
    return false;
  }

  while (it != end) {
    const fs::directory_entry entry = *it;
    const std::string entryName =
        entry.path().filename().string();

    if (!IsSafeEGMComponent(entryName)) {
      errStream << "Error: unsupported resource path component: "
                << entryName << std::endl;
      return false;
    }

    std::error_code statusError;
    const bool isSymlink = entry.is_symlink(statusError);

    if (statusError) {
      errStream << "Error: cannot inspect filesystem entry "
                << entry.path() << ": "
                << statusError.message() << std::endl;
      return false;
    }

    if (isSymlink) {
      errStream << "Error: symbolic links are not supported in EGM import: "
                << entry.path() << std::endl;
      return false;
    }

    files.insert(entry);
    it.increment(ec);

    if (ec) {
      errStream << "Error: unable to read directory "
                << fPath << ": " << ec.message() << std::endl;
      return false;
    }
  }

  for (const auto& p : files) {
    const fs::path path = p.path();
    const std::string ext = path.extension().string();

    std::error_code statusError;
    const bool isDirectory = p.is_directory(statusError);

    if (statusError) {
      errStream << "Error: cannot inspect filesystem entry "
                << path << ": "
                << statusError.message() << std::endl;
      return false;
    }

    if (isDirectory) {
      const auto factory = extFactoryMap.find(ext);

      if (factory != extFactoryMap.end()) {
        int& nextID = stagedMaxID.at(factory->second.type);
        if (nextID == std::numeric_limits<int>::max()) {
          errStream << "Error: resource ID limit reached in "
                    << fPath << std::endl;
          return false;
        }
		  
        buffers::TreeNode stagedChild;
        stagedChild.set_name(path.stem().string());

        if (!LoadResource(
                path,
                factory->second.func(&stagedChild),
                nextID)) {
          return false;
        }
        n->mutable_folder()->add_children()->CopyFrom(stagedChild);
        ++nextID;        
      } else {
        buffers::TreeNode stagedChild;
        stagedChild.set_name(path.filename().string());
        stagedChild.mutable_folder();

        if (!LoadDirectory(path, &stagedChild, depth + 1, stagedMaxID))
          return false;

        n->mutable_folder()->add_children()->CopyFrom(stagedChild);         
      }

      continue;
    }

    if (ext == ".edl") {
      int& nextID = stagedMaxID.at(Type::kScript);
      if (nextID == std::numeric_limits<int>::max()) {
        errStream << "Error: script ID limit reached in "
                  << fPath << std::endl;
        return false;
      }
		
      buffers::TreeNode stagedChild;
      stagedChild.set_name(path.stem().string());

      if (!LoadResource(
              path,
              extFactoryMap.at(".edl").func(&stagedChild),
              nextID)) {
        return false;
      }
      n->mutable_folder()->add_children()->CopyFrom(stagedChild);
      ++nextID;
    } else if (ext == ".vert") {
      // A shader directory with the same stem has already
      // been imported through the .shdr resource handler.
      const fs::path shaderDirectory =
          path.parent_path() / (path.stem().string() + ".shdr");

      std::error_code shaderStatusError;
      const fs::file_status shaderStatus =
          fs::symlink_status(shaderDirectory, shaderStatusError);

      if (shaderStatusError) {
        errStream << "Error: cannot inspect shader resource "
                  << shaderDirectory << ": "
                  << shaderStatusError.message() << std::endl;
        return false;
      }

      if (fs::is_symlink(shaderStatus)) {
        errStream << "Error: symbolic link used as shader resource: "
                  << shaderDirectory << std::endl;
        return false;
      }

      if (fs::is_directory(shaderStatus))
        continue;
		
      int& nextID = stagedMaxID.at(Type::kShader);
      if (nextID == std::numeric_limits<int>::max()) {
        errStream << "Error: shader ID limit reached in "
                  << fPath << std::endl;
        return false;
      }
		
      const fs::path shaderPath =
          path.parent_path() / (path.stem().string() + ".shdr");

      buffers::TreeNode stagedChild;
      stagedChild.set_name(path.stem().string());

      if (!LoadResource(
              shaderPath,
              extFactoryMap.at(".shdr").func(&stagedChild),
              nextID)) {
        return false;
      }
      n->mutable_folder()->add_children()->CopyFrom(stagedChild);
      ++nextID;      
    }
  }
  // Commit IDs only after the directory has loaded successfully.
  maxID = std::move(stagedMaxID);

  return true;
}

bool RecursiveResourceSanityCheck(
    buffers::TreeNode* n,
    std::map<Type, std::map<int, std::string>>& IDmap) {

  if (n == nullptr) {
    errStream << "Error: null node in resource sanity check"
              << std::endl;
    return false;
  }

  if (!n->has_folder())
    return true;

  for (int i = 0; i < n->folder().children_size(); ++i) {
    buffers::TreeNode* c =
        n->mutable_folder()->mutable_children(i);

    if (!RecursiveResourceSanityCheck(c, IDmap))
      return false;

    google::protobuf::Message* m = nullptr;
    std::string type;

    switch (c->type_case()) {
      case Type::kBackground:
        m = c->mutable_background();
        type = "background";
        break;


      case Type::kFont:
        m = c->mutable_font();
        type = "font";
        break;

      case Type::kObject:
        m = c->mutable_object();
        type = "object";
        break;

      case Type::kPath:
        m = c->mutable_path();
        type = "path";
        break;

      case Type::kRoom:
        m = c->mutable_room();
        type = "room";
        break;

      case Type::kScript:
        m = c->mutable_script();
        type = "script";
        break;

      case Type::kShader:
        m = c->mutable_shader();
        type = "shader";
        break;

      case Type::kSound:
        m = c->mutable_sound();
        type = "sound";
        break;

      case Type::kSprite:
        m = c->mutable_sprite();
        type = "sprite";
        break;

      case Type::kTimeline:
        m = c->mutable_timeline();
        type = "timeline";
        break;

      default:
        continue;
    }

    const auto* desc = m->GetDescriptor();
    const auto* refl = m->GetReflection();
    const auto* field = desc->FindFieldByName("id");

    if (field == nullptr ||
        field->cpp_type() !=
            google::protobuf::FieldDescriptor::CPPTYPE_INT32) {
      errStream << "Error: invalid ID field in resource "
                << type << ": " << c->name() << std::endl;
      return false;
    }

    auto& typeIDs = IDmap[c->type_case()];
    int id = -1;

    if (refl->HasField(*m, field))
      id = refl->GetInt32(*m, field);

    // Keep maxID synchronized with existing identifiers.
    if (id >= 0) {
      maxID.at(c->type_case()) =
          std::max(maxID.at(c->type_case()), id);
    }

    const auto existing = typeIDs.find(id);

    if (id < 0 || existing != typeIDs.end()) {
      const std::string previousName =
          existing != typeIDs.end()
              ? existing->second
              : std::string();

      int& nextID = maxID.at(c->type_case());

      if (nextID == std::numeric_limits<int>::max()) {
        errStream << "Error: resource ID limit reached for "
                  << type << ": " << c->name() << std::endl;
        return false;
      }

      id = ++nextID;
      refl->SetInt32(m, field, id);

      if (!previousName.empty()) {
        errStream << "Warning: duplicate ID between "
                  << type << " \"" << previousName
                  << "\" and \"" << c->name() << "\""
                  << "; assigned new ID: " << id << std::endl;
      } else {
        errStream << "Warning: missing or invalid ID for "
                  << type << " \"" << c->name()
                  << "\"; assigned new ID: " << id << std::endl;
      }
    }

    // Every assigned ID must be registered.
    typeIDs.emplace(id, c->name());

  }

  return true;
}

// Every resource needs unique id so the engine don't assplode
bool ResourceSanityCheck(buffers::TreeNode* n) {
  std::map<Type, std::map<int, std::string>> IDmap;
  return RecursiveResourceSanityCheck(n, IDmap);
}

bool EGMFileFormat::LoadEGM(const fs::path& yamlFile, buffers::Game* game) const {

  if (game == nullptr) {
    errStream << "Error: null game buffer" << std::endl;
    return false;
  }
  
  std::error_code fileError;
  const fs::file_status fileStatus =
      fs::symlink_status(yamlFile, fileError);

  if (fileError || !fs::is_regular_file(fileStatus)) {
    errStream << "Error: invalid project YAML file "
              << yamlFile;
    if (fileError)
      errStream << ": " << fileError.message();
    errStream << std::endl;
    return false;
  }
	
  YAML::Node project;
  try {
    std::string projectContents;
    if (!egm_internal::ReadTextFile(yamlFile, projectContents))
      return false;
    project = YAML::Load(projectContents);
  } catch (const YAML::Exception& ex) {
    errStream << "Error: failed to parse project file "
              << yamlFile << ": " << ex.what() << std::endl;
    return false;
  }
  if (!project.IsMap()) {
    errStream << "Error: invalid project YAML structure in "
              << yamlFile << std::endl;
    return false;
  }

  const fs::path egm_root = yamlFile.parent_path();
  buffers::Game temporaryGame;
  buffers::TreeNode* game_root = temporaryGame.mutable_root();
  game_root->set_name("/");

  // Keep resource ID changes local until the import succeeds.
  ResourceIDMap temporaryMaxID = maxID;

  const YAML::Node treeNode = project["tree"];

  bool success = false;

  if (!treeNode ||
      (treeNode.IsScalar() &&
       treeNode.as<std::string>() == "autogen")) {
     success = LoadDirectory(egm_root, game_root, 0, temporaryMaxID);
  } else {
    if (!treeNode.IsScalar()) {
      errStream << "Error: invalid project tree reference in "
                << yamlFile << std::endl;
      return false;
    }
	  
    const fs::path treeFile = egm_root / "tree.yaml";
    try {
      std::string treeContents;
      if (!egm_internal::ReadTextFile(treeFile, treeContents))
        return false;
      YAML::Node tree = YAML::Load(treeContents);
      if (!tree.IsMap() || !tree["contents"] ||
          !tree["contents"].IsSequence()) {
        errStream << "Error: invalid resource tree structure in "
                  << treeFile << std::endl;
        return false;
      }
      success = LoadTree(egm_root, tree["contents"], game_root, temporaryMaxID);
    } catch (const YAML::Exception& ex) {
      errStream << "Error: failed to parse resource tree "
                << treeFile << ": " << ex.what() << std::endl;
      return false;
    } catch (const std::exception& ex) {
      errStream << "Error: failed to load resource tree "
                << treeFile << ": " << ex.what() << std::endl;
      return false;
    }
  }

  if (!success)
    return false;

  game->CopyFrom(temporaryGame);
  maxID = std::move(temporaryMaxID);
  return true; 
}

std::unique_ptr<buffers::Project> EGMFileFormat::LoadProject(const fs::path& fName) const {
  for (auto& entry : maxID)
    entry.second = 0;
	
  auto proj = std::make_unique<buffers::Project>();

  if (!FileExists(fName)) {
    errStream << "Error: " << fName << " does not exist" << std::endl;
    return proj;
  }

  if (!LoadEGM(fName, proj->mutable_game()))
  if (!ResourceSanityCheck(proj->mutable_game()->mutable_root())) {
    return nullptr;
  }  
    return proj;
    
  if (!ResourceSanityCheck(proj->mutable_game()->mutable_root())) {
    proj->mutable_game()->Clear();

    for (auto& entry : maxID)
      entry.second = 0;

    return proj;
  }

  return proj;
}

} //namespace egm
