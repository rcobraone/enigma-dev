/* Copyright (C) 2020 Greg Williamson, Josh Ventura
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
*/

#include "egm-events.h"
#include "strings_util.h"
#include <algorithm>
#include <cctype>


namespace egm {
	
namespace {

bool IsSafeEventName(const std::string& name) {
  if (name.empty() || name == "." || name == "..")
    return false;

  if (name.back() == '.' || name.back() == ' ')
    return false;

  if (name.find_first_of("/\\:*?\"<>|") != std::string::npos)
    return false;

  for (const unsigned char ch : name) {
    if (ch < 0x20 || ch == 0x7F)
      return false;
  }

  // Windows reserved device names.
  std::string base = name.substr(0, name.find('.'));
  std::transform(base.begin(), base.end(), base.begin(),
      [](unsigned char ch) {
        return static_cast<char>(
            ch >= 'a' && ch <= 'z' ? ch - ('a' - 'A') : ch);
      });

  if (base == "CON" || base == "PRN" ||
      base == "AUX" || base == "NUL")
    return false;

  if (base.size() == 4 &&
      (base.compare(0, 3, "COM") == 0 ||
       base.compare(0, 3, "LPT") == 0) &&
      base[3] >= '1' && base[3] <= '9')
    return false;

  return true;
}

} // namespace
	
	
void LoadObjectEvents(const fs::path& fPath, google::protobuf::Message *m, const google::protobuf::FieldDescriptor *field, const EventData* event_data) {

  if (m == nullptr || field == nullptr || event_data == nullptr)
    return;

  const auto* descriptor = m->GetDescriptor();

  if (field->containing_type() != descriptor ||
      !field->is_repeated() ||
      field->message_type() !=
          buffers::resources::Object::EgmEvent::descriptor() ||      
      field->cpp_type() !=
          google::protobuf::FieldDescriptor::CPPTYPE_MESSAGE) {
    return;
  }

  std::error_code ec;
  if (!fs::is_directory(fPath, ec) || ec)
    return;

  fs::directory_iterator it(fPath, ec);
  const fs::directory_iterator end;

    if (ec)
      return;

  while (it != end) {
    const fs::directory_entry f = *it;

    if (f.path().extension() == ".edl") {
      const fs::file_status status = f.symlink_status(ec);
      if (ec) {
        return;
      }
      
      if (fs::is_regular_file(status)) {
        const std::string eventIdString = f.path().stem().string();
        auto event = event_data->DecodeEventString(eventIdString);

        buffers::resources::Object::EgmEvent event_proto;
        event_proto.set_id(event.bare_id());
        event_proto.set_code(FileToString(f));
        for (const auto &arg : event.arguments)
          event_proto.add_arguments(arg.name);

        const google::protobuf::Reflection *refl = m->GetReflection();
        google::protobuf::Message* msg = refl->AddMessage(m, field);
        msg->CopyFrom(event_proto);
      }
    }

    it.increment(ec);
    if (ec) {
      return;
    }
  }
}

bool WriteObjectEvents(const fs::path& fPath, const google::protobuf::RepeatedPtrField<buffers::resources::Object_EgmEvent>& events, const EventData* event_data) {
  if (event_data == nullptr) {
    return false;
  }
  
  std::error_code ec;
  if (!fs::is_directory(fPath, ec) || ec)
    return false;

  for (auto &e : events) {
    auto event = event_data->get_event(e.id(), {e.arguments().begin(), e.arguments().end()});
const std::string eventName = event.IdString();
if (!IsSafeEventName(eventName))
  return false;

const fs::path eventPath(eventName);

if (eventPath.empty() ||
    eventPath.has_root_path() ||
    eventPath.has_root_name() ||
    eventName.back() == '.' ||
    eventName.back() == ' ' ||   
    eventName.find(':') != std::string::npos ||    
    eventPath.filename() != eventPath) {		
  return false;
}

for (const unsigned char ch : eventName) {
  if (ch < 0x20 || ch == 0x7F) {
    return false;
  }
}

auto edlFile = fPath / (eventName + ".edl");
    std::ofstream fout{edlFile};
    if (!fout) {
      return false;
    }
    
    fout << e.code();
    fout.flush();
    if (!fout) {
      return false;
    }

    fout.close();
    if (fout.fail()) {
      return false;
    }    
  }
  return true;
}

}
