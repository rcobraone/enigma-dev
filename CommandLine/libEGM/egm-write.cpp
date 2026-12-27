/** Copyright (C) 2018 Greg Williamson, Robert B. Colton, Josh Ventura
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

#include <yaml-cpp/yaml.h>
#include <event_reader/event_parser.h>
#include <google/protobuf/io/zero_copy_stream_impl.h>
#include <google/protobuf/util/message_differencer.h>
#include <iostream>
#include <fstream>
#include <set>

namespace proto = google::protobuf;
using Type = buffers::TreeNode::TypeCase;
using CppType = proto::FieldDescriptor::CppType;
using std::string;
using egm::errStream;

namespace egm_internal {

string Proto2String(const proto::Message &m, const proto::FieldDescriptor *field) {
  const proto::Reflection *refl = m.GetReflection();
  switch (field->cpp_type()) {
    case CppType::CPPTYPE_INT32:
      return std::to_string(refl->GetInt32(m, field));
    case CppType::CPPTYPE_INT64:
      return std::to_string(refl->GetInt64(m, field));
    case CppType::CPPTYPE_UINT32:
      return std::to_string(refl->GetUInt32(m, field));
    case CppType::CPPTYPE_UINT64:
      return std::to_string(refl->GetUInt64(m, field));
    case CppType::CPPTYPE_DOUBLE:
      return std::to_string(refl->GetDouble(m, field));
    case CppType::CPPTYPE_FLOAT:
      return std::to_string(refl->GetFloat(m, field));
    case CppType::CPPTYPE_BOOL:
      return std::to_string(refl->GetBool(m, field));
    case CppType::CPPTYPE_ENUM:
      return std::to_string(refl->GetEnumValue(m, field));
    case CppType::CPPTYPE_STRING:
      return refl->GetString(m, field);
    case CppType::CPPTYPE_MESSAGE: // Handled by caller.
      break;
  }

  return "";
}

bool FieldIsPresent(proto::Message *m,
    const proto::Reflection *refl, const proto::FieldDescriptor *field) {
  if (field->is_repeated()) return refl->FieldSize(*m, field);
  return refl->HasField(*m, field);
}

bool IsSafeResourceName(const std::string &name) {
  if (name.empty() || name == "." || name == "..")
    return false;

  if (name.find_first_of("<>:\"/\\|?*") != std::string::npos)
    return false;

  for (unsigned char c : name) {
    if (c < 0x20 || c == 0x7f)
      return false;
  }

  if (name.back() == '.' || name.back() == ' ')
    return false;

  // Windows device names are reserved even when an extension is present.
  std::string stem = name.substr(0, name.find('.'));

  for (char &c : stem) {
    if (c >= 'a' && c <= 'z')
      c = static_cast<char>(c - 'a' + 'A');
  }

  if (stem == "CON" || stem == "PRN" ||
      stem == "AUX" || stem == "NUL" ||
      stem == "CONIN$" || stem == "CONOUT$")
    return false;

  if (stem.size() == 4) {
    const std::string prefix = stem.substr(0, 3);
    const char digit = stem[3];

   if ((prefix == "COM" || prefix == "LPT") &&
        digit >= '1' && digit <= '9')
      return false;
  }

  return true;
}

bool WriteYaml(const fs::path &egm_root, const fs::path &dir,
               YAML::Emitter &yaml, proto::Message *m, int depth) {
  if (m == nullptr) {
    errStream << "Cannot serialize null protobuf message."
              << std::endl;
    return false;
  }
				   
  const proto::Descriptor *desc = m->GetDescriptor();
  const proto::Reflection *refl = m->GetReflection();
  for (int i = 0; i < desc->field_count(); i++) {

    const proto::FieldDescriptor *field = desc->field(i);

    if (!FieldIsPresent(m, refl, field)) continue;
    if (depth == 0 && field->name() == "id") continue;
    const proto::FieldOptions opts = field->options();
    const bool isFilePath = opts.GetExtension(buffers::file_path);

    yaml << YAML::Key << field->name();
    if (field->is_repeated()) {
      if (field->cpp_type() == CppType::CPPTYPE_MESSAGE) {
        yaml << YAML::BeginSeq;
        for (int i = 0; i < refl->FieldSize(*m, field); i++) {
          yaml << YAML::BeginMap;
          if (!WriteYaml(egm_root, dir, yaml,
                         refl->MutableRepeatedMessage(m, field, i),
                         depth + 1))
            return false;
          yaml << YAML::EndMap;
        }
        yaml << YAML::EndSeq;
      }
      else if (field->cpp_type() == CppType::CPPTYPE_STRING) {
        yaml << YAML::BeginSeq;
        for (int i = 0; i < refl->FieldSize(*m, field); i++) {
          const string str = refl->GetRepeatedString(*m, field, i);
          if (isFilePath) {
            const fs::path internalized = InternalizeFile(str, dir, egm_root);
            if (internalized.empty()) return false;
            refl->SetRepeatedString(m, field, i, internalized.string());
          }
          yaml << refl->GetRepeatedString(*m, field, i);
        }
        yaml << YAML::EndSeq;
      }
    } else {
      if (field->cpp_type() == CppType::CPPTYPE_MESSAGE) {
        yaml << YAML::BeginMap;
        if (!WriteYaml(egm_root, dir, yaml,
                       refl->MutableMessage(m, field), depth + 1))
          return false;
        yaml << YAML::EndMap;
      } else {
        if (isFilePath) {
          const fs::path src = Proto2String(*m, field);
          const fs::path internalized = InternalizeFile(src, dir, egm_root);
          if (internalized.empty()) return false;
          refl->SetString(m, field, internalized.string());
        }
        yaml << YAML::Value << Proto2String(*m, field);
      }
    }
  }

  return true;
}

bool WriteYaml(const fs::path &egm_root, const fs::path &dir, proto::Message *m) {

  if (m == nullptr) {
    errStream << "Cannot write null protobuf message."
               << std::endl;
    return false;
  }
  // Validate the resource directory before creating it.
  if (!IsInside(dir, egm_root)) {
    errStream << "Unsafe YAML output directory: "
              << dir << std::endl;
    return false;
  }
	
  if (!CreateDirectory(dir))
    return false;
    
  const fs::path propertiesFile = dir / "properties.yaml";

  // Validate the final output path before opening the file.
  if (!IsInside(propertiesFile, egm_root)) {
    errStream << "Unsafe YAML output file: "
              << propertiesFile << std::endl;
    return false;
  }

  YAML::Emitter yaml;
  yaml << YAML::BeginMap;

  if (!WriteYaml(egm_root, dir, yaml, m, 0))
    return false;

  yaml << YAML::EndMap;
  if (!yaml.good()) {
    errStream << "Failed to generate YAML for " << dir << std::endl;
    return false;
  }  

  std::ofstream out{propertiesFile};
  if (!out) {
    errStream << "Failed to open resource properties file "
              << dir/"properties.yaml" << " for write!" << std::endl;
    return false;
  }

  out << yaml.c_str();
  out.flush();
  if (!out) {
    errStream << "Failed to write properties file "
              << dir/"properties.yaml" << std::endl;
    return false;
  }

  out.close();
  if (out.fail()) {
    errStream << "Failed to close properties file "
              << dir/"properties.yaml" << std::endl;
    return false;
  }
  
  return true;
}

bool WriteScript(const fs::path &fName,
                 const fs::path &egm_root,
                 const buffers::resources::Script &scr) {

  // Validate script output path before opening the file.
  if (!IsInside(fName, egm_root)) {
    errStream << "Unsafe script output path: "
              << fName << std::endl;
    return false;
  }

  std::ofstream fout{fName};
  if (!fout) {
    errStream << "Failed to open script "
              << fName << " for write." << std::endl;
    return false;
  }

  fout << scr.code();
  fout.flush();
  if (!fout) {
    errStream << "Failed to write script "
              << fName << std::endl;
    return false;
  }
  fout.close();
  if (fout.fail()) {
    errStream << "Failed to close script "
              << fName << std::endl;
    return false;
  }

  return true;
}

bool WriteShader(const fs::path &fName,
                 const fs::path &egm_root,
                 const buffers::resources::Shader &shdr) {

  fs::path vertexFile = fName;
  fs::path fragmentFile = fName;
  vertexFile += ".vert";
  fragmentFile += ".frag";

  // Validate both output paths before opening either file.
  if (!IsInside(vertexFile, egm_root) ||
      !IsInside(fragmentFile, egm_root)) {
    errStream << "Unsafe shader output path: "
              << fName << std::endl;
    return false;
  }

  std::ofstream vout{vertexFile};
  if (!vout) {
    errStream << "Failed to open vertex shader "
              << vertexFile << " for writing."
              << std::endl;
    return false;
  }
  
  vout << shdr.vertex_code();
  vout.flush();
  if (!vout) {
    errStream << "Failed to write vertex shader "
              << vertexFile << std::endl;
    return false;
  }
  
  vout.close();
  if (vout.fail()) {
    errStream << "Failed to close vertex shader "
              << vertexFile << std::endl;
    return false;
  }

  std::ofstream fout{fragmentFile};
  if (!fout) {
    errStream << "Failed to open fragment shader "
              << fragmentFile << " for writing."
              << std::endl;
    return false;
  }

  fout << shdr.fragment_code();
  fout.flush();
  if (!fout) {
    errStream << "Failed to write fragment shader "
              << fragmentFile << std::endl;
    return false;
  }
  
  fout.close();
  if (fout.fail()) {
    errStream << "Failed to close fragment shader "
              << fragmentFile << std::endl;
    return false;
  }
  
  return true;
}

template<typename T>
bool WriteRoomSnowflakes(const fs::path &egm_root, const fs::path &dir,
                         YAML::Emitter &yaml, T *layer) {
							 
  if (layer == nullptr) {
    errStream << "Cannot write null room layer."
              << std::endl;
    return false;
  }
							 
  if (layer->snowflakes.size()) {
    yaml << YAML::BeginMap;
    yaml << YAML::Key << "Format" << "yaml-proto";
    yaml << YAML::Key << "Data";
    yaml << YAML::BeginSeq;
    for (auto &inst : layer->snowflakes) {
      if (!WriteYaml(egm_root, dir, yaml, &inst, 0)) return false;
    }
    yaml << YAML::EndSeq;
    yaml << YAML::EndMap;
  }
  return true;
}

bool WriteRoom(const fs::path &egm_root, const fs::path &dir,
               buffers::resources::Room *room) {

  if (room == nullptr) {
    errStream << "Cannot write null room."
              << std::endl;
    return false;
  }
  // Prevent writing room data outside the EGM project.
  if (!IsInside(dir, egm_root)) {
    errStream << "Unsafe room output directory: "
              << dir << std::endl;
    return false;
  }
				   
  if (!CreateDirectory(dir))
    return false;

  buffers::resources::Room cleaned = *room;
  cleaned.clear_instances();
  cleaned.clear_tiles();
  cleaned.clear_creation_code();

  // Build tile and instance layers.
  auto tile_layers = egm::util::BuildTileLayers(*room);

  YAML::Emitter yaml;
  yaml << YAML::BeginMap;

  if (!WriteYaml(egm_root, dir, yaml, &cleaned, 0))
    return false;

  *cleaned.mutable_instances() = room->instances();
  *cleaned.mutable_tiles() = room->tiles();
  cleaned.set_creation_code(room->creation_code());

  if (!proto::util::MessageDifferencer::Equivalent(*room, cleaned)) {
    errStream << "WARNING: Room " << dir << " contained external file "
                 "references or has otherwise been modified for no reason. "
                 "Neither possibility is expected. Diff:" << std::endl;
    /* Destruct reporters before modifying protos. */ {
      proto::io::OstreamOutputStream  gcout(&std::cout);
      proto::util::MessageDifferencer::StreamReporter reporter(&gcout);
      proto::util::MessageDifferencer differ;
      differ.ReportDifferencesTo(&reporter);
      differ.Compare(*room, cleaned);
    }
    *room = cleaned;  // Propagate the subroutine's changes...
  }

  // Write the code to edl
  const fs::path roomCodeFile = dir / "roomcreate.edl";

  if (!IsInside(roomCodeFile, egm_root)) {
    errStream << "Unsafe room creation code path: "
              << roomCodeFile << std::endl;
    return false;
  }

  if (std::ofstream fout{roomCodeFile.string()}) {
    fout << room->creation_code();
    fout.flush();
    if (!fout) {
      errStream << "Failed to write room creation code: "
                << dir/"roomcreate.edl" << std::endl;
      return false;
    }

    fout.close();
    if (fout.fail()) {
      errStream << "Failed to close room creation code file: "
                << dir/"roomcreate.edl" << std::endl;
      return false;
    }
  } else {
    errStream << "Failed to open room creation code file: "
              << dir/"roomcreate.edl" << std::endl;
    return false;
  }


  std::set<std::string> instanceFiles;

  for (auto &inst : room->instances()) {
  if (!inst.creation_code().empty()) {
    string name = inst.name();
    if (name.empty()) name = std::to_string(inst.id());
      if (!IsSafeFilenameComponent(name)) {
        errStream << "Invalid instance filename component: "
                  << name << std::endl;
        return false;
      }

      const std::string filename = "create[" + name + "].edl";

      if (!instanceFiles.insert(filename).second) {
        errStream << "Duplicate instance creation filename: "
                  << filename << std::endl;
        return false;
      }

      const fs::path edlFile = dir / filename;

      if (!IsInside(edlFile, egm_root)) {
        errStream << "Unsafe instance creation code path: "
                  << edlFile << std::endl;
        return false;
      }
      
      std::ofstream fout{edlFile};

      if (!fout) {
        errStream << "Failed to open instance creation code: "
                  << edlFile << std::endl;
        return false;
      }

      fout << inst.creation_code();
      fout.flush();
      if (!fout) {
        errStream << "Failed to write instance creation code: "
                  << edlFile << std::endl;
        return false;
      }

      fout.close();
      if (fout.fail()) {
        errStream << "Failed to close instance creation code: "
                  << edlFile << std::endl;
        return false;
      }
    }
  }

  // Build and append instance layers.
  auto inst_layers = egm::util::BuildInstanceLayers(*room);
  yaml << YAML::Key << "instance-layers";
  yaml << YAML::BeginSeq;
  for (auto &layer : inst_layers) {
    yaml << YAML::BeginMap;
    yaml << YAML::Key << "Format" << layer.format;
    yaml << YAML::Key << "Data" << YAML::Literal << layer.data;
    yaml << YAML::EndMap;
    if (!WriteRoomSnowflakes(egm_root, dir, yaml, &layer))
      return false;
  }
  yaml << YAML::EndSeq;

  // Append tile layers.
  yaml << YAML::Key << "tile-layers" << YAML::BeginSeq;
  for (auto &layer : tile_layers) {
    yaml << YAML::BeginMap;
    yaml << YAML::Key << "Format" << layer.format;
    yaml << YAML::Key << "Data" << YAML::Literal << layer.data;
    yaml << YAML::EndMap;
    if (!WriteRoomSnowflakes(egm_root, dir, yaml, &layer))
      return false;
  }
  yaml << YAML::EndSeq;
  yaml << YAML::EndMap;

  if (!yaml.good()) {
    errStream << "Failed to generate room YAML for "
              << dir << std::endl;
    return false;
  }
 
  const fs::path propertiesFile = dir / "properties.yaml";

  if (!IsInside(propertiesFile, egm_root)) {
    errStream << "Unsafe room properties path: "
              << propertiesFile << std::endl;
    return false;
  }

  std::ofstream out{propertiesFile.string()};
  if (!out) {
    errStream << "Failed to open resource properties file "
              << dir/"properties.yaml" << " for write!" << std::endl;
    return false;
  }

  out << yaml.c_str();
  out.flush();
  if (!out) {
    errStream << "Failed to write room properties file "
              << dir/"properties.yaml" << std::endl;
    return false;
  }

  out.close();
  if (out.fail()) {
    errStream << "Failed to close room properties file "
              << dir/"properties.yaml" << std::endl;
    return false;
  }

  return true;
}

bool WriteTimeline(const fs::path &egm_root, const fs::path &dir,
                   const buffers::resources::Timeline& timeline) {					   

  // Validate timeline directory before creating it.
  if (!IsInside(dir, egm_root)) {
    errStream << "Unsafe timeline output directory: "
              << dir << std::endl;
    return false;
  }
					   
  if (!CreateDirectory(dir))
    return false;

  // Check again after directory creation.
  if (!IsInside(dir, egm_root)) {
    errStream << "Timeline directory escaped EGM root: "
              << dir << std::endl;
    return false;
  }

  std::set<int> writtenSteps;
  for (auto &m : timeline.moments()) {
    if (!writtenSteps.insert(m.step()).second) {
      errStream << "Duplicate timeline moment step: "
                << m.step() << " in " << dir << std::endl;
      return false;
    }
	  
    const fs::path edlFile =
        dir / ("step[" + std::to_string(m.step()) + "].edl");

    // Validate each output file before opening it.
    if (!IsInside(edlFile, egm_root)) {
      errStream << "Unsafe timeline moment output path: "
                << edlFile << std::endl;
      return false;
    }
        
    std::ofstream fout{edlFile};
    if (!fout) {
      errStream << "Failed to open timeline moment "
                << edlFile << " for write" << std::endl;
      return false;
    }
        
    fout << m.code();
    fout.flush();
    if (!fout) {
      errStream << "Failed to write timeline moment "
                << edlFile << std::endl;
      return false;
    }

    fout.close();
    if (fout.fail()) {
      errStream << "Failed to close timeline moment "
                << edlFile << std::endl;
      return false;
    }
  }

  return true;
}

}  // namespace
namespace egm {


bool EGMFileFormat::WriteObject(const fs::path &egm_root, const fs::path &dir,
                      const buffers::resources::Object& object) const {

  if (!IsInside(dir, egm_root)) {
    errStream << "Unsafe object output directory: "
              << dir << std::endl;
    return false;
  }
						  
  buffers::resources::Object cleaned = object;
  auto events = object.egm_events();
  cleaned.clear_egm_events();

  if (!egm_internal::WriteYaml(egm_root, dir, &cleaned))
    return false;

  if (!WriteObjectEvents(dir, events, _event_data))
    return false;

  return true;
}

bool EGMFileFormat::WriteRes(buffers::TreeNode* res, const fs::path &dir,
                   const fs::path &egm_root) const {
  if (res == nullptr) {
    errStream << "Cannot write a null resource." << std::endl;
    return false;
  }
					   				   
  if (!egm_internal::IsSafeResourceName(res->name())) {
    errStream << "Error: invalid resource name: "
              << res->name() << std::endl;
    return false;
  }

  fs::path newDir = dir / res->name();

  fs::path checkedPath = newDir;
  switch (res->type_case()) {
    case Type::kBackground: checkedPath += ".bkg"; break;
    case Type::kFont:       checkedPath += ".fnt"; break;
    case Type::kObject:     checkedPath += ".obj"; break;
    case Type::kPath:       checkedPath += ".pth"; break;
    case Type::kRoom:       checkedPath += ".rm"; break;
    case Type::kScript:     checkedPath += ".edl"; break;
    case Type::kSound:      checkedPath += ".snd"; break;
    case Type::kSprite:     checkedPath += ".spr"; break;
    case Type::kTimeline:   checkedPath += ".tln"; break;
    case Type::kShader:
  {
    fs::path vertexPath = newDir;
    fs::path fragmentPath = newDir;
    vertexPath += ".vert";
    fragmentPath += ".frag";

      if (!IsInside(vertexPath, egm_root)) {
        errStream << "Unsafe vertex shader path: "
                  << vertexPath << std::endl;
        return false;
      }

      if (!IsInside(fragmentPath, egm_root)) {
        errStream << "Unsafe fragment shader path: "
                  << fragmentPath << std::endl;
        return false;
	}
      }
      break;
    default:
      errStream << "Error: unsupported resource type: "
                << static_cast<int>(res->type_case())
                << std::endl;    
      return false;
  }

  if (!IsInside(checkedPath, egm_root)) {
    errStream << "Resource output path escapes EGM root: "
              << checkedPath << std::endl;
    return false;
  }

  if (!IsInside(newDir, egm_root)) {
    errStream << "Error: resource path escapes EGM root: "
              << newDir << std::endl;
    return false;
  }

  switch (res->type_case()) {
   case Type::kBackground:
    newDir += ".bkg";
    if (!IsInside(newDir, egm_root))
      return false;    
    return egm_internal::WriteYaml(egm_root, newDir, res->mutable_background());
   case Type::kFont:
    newDir += ".fnt";
    return egm_internal::WriteYaml(egm_root, newDir, res->mutable_font());
   case Type::kObject:
    newDir += ".obj";
    return WriteObject(egm_root, newDir, res->object());
   case Type::kPath:
    newDir += ".pth";
    return egm_internal::WriteYaml(egm_root, newDir, res->mutable_path());
   case Type::kRoom:
    newDir += ".rm";
    return egm_internal::WriteRoom(egm_root, newDir, res->mutable_room());
   case Type::kScript:
    newDir += ".edl";
      return egm_internal::WriteScript(
          newDir, egm_root, res->script());
   case Type::kShader:
      return egm_internal::WriteShader(
          newDir, egm_root, res->shader());
   case Type::kSound:
    newDir += ".snd";
    return egm_internal::WriteYaml(egm_root, newDir, res->mutable_sound());
   case Type::kSprite:
    newDir += ".spr";
    return egm_internal::WriteYaml(egm_root, newDir, res->mutable_sprite());
   case Type::kTimeline:
    newDir += ".tln";
    return egm_internal::WriteTimeline(egm_root, newDir, res->timeline());
   default:
    errStream << "Error: Unsupported Resource Type: " << dir << std::endl;
    return false;
  }

  return false;
}

namespace {

inline const std::string type2name(int type) {
  switch (type) {
   case Type::kFolder:
     return "folder";
   case Type::kBackground:
    return "background";
   case Type::kFont:
    return "font";
   case Type::kObject:
    return "object";
   case Type::kPath:
    return "path";
   case Type::kRoom:
    return "room";
   case Type::kScript:
    return "script";
   case Type::kShader:
    return "shader";
   case Type::kSound:
    return "sound";
   case Type::kSprite:
    return "sprite";
   case Type::kTimeline:
    return "timeline";
   default:
    return "unknown";
  }
}

inline int getResID(buffers::TreeNode* res) {
  if (res == nullptr)
    return -1;
	
  switch (res->type_case()) {
   case Type::kBackground:
    return res->background().id();
   case Type::kFont:
    return res->font().id();
   case Type::kObject:
    return res->object().id();
   case Type::kPath:
    return res->path().id();
   case Type::kRoom:
    return res->room().id();
   case Type::kScript:
    return res->script().id();
   case Type::kShader:
    return res->shader().id();
   case Type::kSound:
    return res->sound().id();
   case Type::kSprite:
    return res->sprite().id();
   case Type::kTimeline:
    return res->timeline().id();
   default:
    return -1;
  }
}

}  // namespace

bool EGMFileFormat::WriteNode(buffers::TreeNode* folder, string dir,
                    const fs::path &egm_root, YAML::Emitter& tree) const {
						
  if (folder == nullptr) {
    errStream << "Cannot write a null resource folder." << std::endl;
    return false;
  }
						
  tree << YAML::BeginMap << YAML::Key << "folder" << YAML::Value << folder->name();

  if (folder->folder().children_size() > 0) {
    tree << YAML::Key << "contents" << YAML::Value << YAML::BeginSeq;
    for (int i = 0; i < folder->mutable_folder()->children_size(); i++) {
      auto child = folder->mutable_folder()->mutable_children(i);

      if (!egm_internal::IsSafeResourceName(child->name())) {
        errStream << "Error: invalid or platform-reserved resource name: "
                  << child->name() << std::endl;
        return false;
      }

      std::string type = type2name(child->type_case());

      if (type != "folder") {
        const int resourceId = getResID(child);
        if (resourceId < 0) {
          errStream << "Invalid resource ID for "
                    << child->name() << std::endl;
          return false;
        }
		  
        tree << YAML::BeginMap;
        tree << YAML::Key << "name" << child->name();
        tree << YAML::Key << "type" << type;
        tree << YAML::Key << "id" << resourceId;
        tree << YAML::EndMap;
      }

      if (child->has_folder()) {
        const fs::path childDir = fs::path(dir) / child->name();
        if (!IsInside(childDir, egm_root)) {
          errStream << "Error: resource folder escapes EGM root: "
                    << child->name() << std::endl;
          return false;
        }

        if (!CreateDirectory(childDir))
          return false;

        if (!WriteNode(child, childDir.string(), egm_root, tree))
          return false;
      }
      else {
        const fs::path resourcePath = fs::path(dir) / child->name();
        if (!IsInside(resourcePath, egm_root)) {
          errStream << "Error: resource path escapes EGM root: "
                    << child->name() << std::endl;
          return false;
        }
        if (!WriteRes(child, dir, egm_root))
          return false;
      }
    }

    tree << YAML::EndSeq;
  }

  tree << YAML::EndMap;
  
  if (!tree.good()) {
    errStream << "Failed to serialize resource folder: "
              << folder->name() << std::endl;
    return false;
  }

  return true;
}

static const std::string EGM_VERSION = "2.0.0";

bool EGMFileFormat::WriteProject(Project* project, const fs::path& fPath) const {

   if (project == nullptr || fPath.empty()) {
     errStream << "Cannot write EGM project: invalid argument."
               << std::endl;
      return false;
   }

  const fs::path projectRoot = fPath;
  if (!CreateDirectory(projectRoot))
    return false;

  const fs::path projectFile =
      projectRoot / projectRoot.filename();

  if (std::ofstream out{projectFile.string()}) { // egm settings
    YAML::Emitter projYAML;
    projYAML << YAML::BeginMap;
    projYAML << YAML::Key << "version" << EGM_VERSION;
    projYAML << YAML::Key << "tree" << "tree.yaml";
    projYAML << YAML::Key << "backup" << "protobuf.bin";
    projYAML << YAML::EndMap;

    if (!projYAML.good()) {
      errStream << "Failed to generate project YAML."
                << std::endl;
      return false;
    }
    
    out << projYAML.c_str();
    out.flush();
    if (!out) {
      errStream << "Failed to write project file "
                << projectFile << std::endl;
      return false;
    }

    out.close();
    if (out.fail()) {
      errStream << "Failed to close project file "
                << projectFile << std::endl;
      return false;
    }
  } else {
    errStream << "Failed to open project file "
              << projectFile << " for write!" << std::endl;
    return false;
  }

  std::string serializedBackup;
  if (!project->SerializeToString(&serializedBackup)) {
    errStream << "Failed to serialize protobuf backup."
              << std::endl;
    return false;
  }

  std::ofstream bin(projectRoot / "protobuf.bin",
                    std::ios::out | std::ios::trunc | std::ios::binary);
  if (!bin) {
    errStream << "Failed to open protobuf backup file "
              << projectRoot / "protobuf.bin"
              << " for write!" << std::endl;
    return false;
  }

  bin.write(serializedBackup.data(),
            static_cast<std::streamsize>(serializedBackup.size()));
  if (!bin) {
    errStream << "Failed to write protobuf backup file "
              << projectRoot / "protobuf.bin"
              << "!" << std::endl;
    return false;
  }

  bin.flush();
  if (!bin) {
    errStream << "Failed to flush protobuf backup file "
              << projectRoot / "protobuf.bin"
              << "!" << std::endl;
    return false;
  }

  bin.close();
  if (bin.fail()) {
    errStream << "Failed to close protobuf backup file "
              << projectRoot / "protobuf.bin"
              << "!" << std::endl;
    return false;
  }

  YAML::Emitter tree;
  std::error_code ec;
  fs::path abs_root = fs::canonical(fs::absolute(projectRoot), ec);
  if (ec) {
    errStream << "Failed to resolve EGM root "
               << projectRoot << ": " << ec.message() << std::endl;
    return false;
  }

  // Export a copy because WriteYaml and WriteRoom may normalize
  // resource paths while preparing the EGM files.
  Project exportProject = *project;

  bool success = WriteNode(
      exportProject.mutable_game()->mutable_root(),
      abs_root.string(), abs_root, tree);

  if (!success) return false;

  if (std::ofstream out{(abs_root/"tree.yaml").string()}) {
    if (!tree.good()) {
      errStream << "Failed to generate resource tree YAML."
                << std::endl;
      return false;
    }
	  
    out << tree.c_str();
    out.flush();
   if (!out) {
      errStream << "Failed to write resource tree file."
                << std::endl;
      return false;
    }

    out.close();
    if (out.fail()) {
      errStream << "Failed to close resource tree file."
                << std::endl;
      return false;
    }
  } else {
    errStream << "Failed to open resource tree file "
              << abs_root/"tree.yaml" << " for write!" << std::endl;
    return false;
  }

  return true;
}

bool EGMFileFormat::DumpResource(TreeNode* res, const fs::path& fName) const {
  if (res == nullptr) {
    errStream << "Cannot dump a null resource." << std::endl;
    return false;
  }
  
  if (fName.empty()) {
    errStream << "Cannot dump resource: empty destination path."
              << std::endl;
    return false;
  }

  if (!CreateDirectory(fName)) {
    errStream << "Cannot create resource dump directory: "
              << fName << std::endl;
    return false;
  }

  TreeNode exportResource = *res;
  return WriteRes(&exportResource, fName, fName);
}

} //namespace egm
