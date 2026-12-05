#include "filesystem.h"

#include <iostream>
#include <fstream>
#include <sstream>
#include <string>
#include <stack>
#include <cstdlib>
#include <ctime>

bool IsInside(const fs::path& file, const fs::path& root) {
  std::error_code ec;
  const fs::path relative = fs::relative(file, root, ec);

  if (ec)
    return false;

  if (relative.empty())
    return true;

  auto it = relative.begin();
  return it == relative.end() || *it != "..";
}


bool StartsWith(const string &str, const string &prefix) {
  if (prefix.length() > str.length()) return false;
  return str.substr(0, prefix.length()) == prefix;
}

string StripPath(string fName) {
  return fs::path(fName).filename().string();
}

bool CreateDirectory(const fs::path &directory) {
  errc ec;
  if (fs::create_directory(directory, ec) || !ec) return true;
  std::cerr << "Failed to create directory " << directory << std::endl;
  return false;
}

bool CreateDirectoryRecursive(const fs::path &directory) {
  std::stack<fs::path> dirs;
  fs::path dir = directory;
  while (directory.has_parent_path() && !FolderExists(dir.parent_path())) {
    dir = dir.parent_path();
    dirs.push(dir);
  }
  
  while(!dirs.empty() && CreateDirectory(dirs.top())) {
    dirs.pop();
  }
    
  return dirs.empty();
}

fs::path InternalizeFile(const fs::path &file,
                         const fs::path &directory, const fs::path &egm_root) {
  const fs::path data = "data";
  std::error_code ec;
  fs::path demistified = fs::canonical(fs::absolute(file), ec);
  if (ec) {
    std::cerr << "Failed to resolve \"" << file
              << "\": " << ec.message() << std::endl;
    return "";
  }

  if (IsInside(demistified.string(), egm_root.string())) {
    return fs::relative(demistified, directory);
  }
  if (!CreateDirectory(directory/data)) {
    std::cerr << "Failed to copy \"" << file
              << "\" into EGM: could not create output directory." << std::endl;
    return "";
  }
  fs::path relative = data/file.filename();

  std::error_code ec;
  if (!fs::copy_file(file, directory/relative, ec)) {
    std::cerr << "Failed to copy \"" << file
              << "\" into EGM: " << ec.message() << std::endl;
    return "";
  }

  return relative;
}

fs::path TempFileName(const string &pattern) {
  static int increment = 0;
  static std::string prefix = "";
  if (prefix.empty()) {
    // init random seed
    srand(time(NULL));
    // prefix 5 random digits
    for (size_t i = 0; i < 5; ++i)
      prefix += std::to_string(rand() % 10);
  }
  std::string name = prefix + pattern + std::to_string(increment++);
  return fs::temp_directory_path() / name;
}

void DeleteFile(const fs::path &fName) {
  std::remove(fName.u8string().c_str());
}

void DeleteFolder(const fs::path &fName) {
  std::error_code ec;
  fs::remove_all(fName, ec);

  if (ec) {
    std::cerr << "Failed to remove folder \""
              << fName << "\": "
              << ec.message() << std::endl;
  }
}

bool FolderExists(const string &folder) {
  const fs::path f = folder;
  std::error_code ec;
  return fs::is_directory(f, ec) && !ec;
}

bool FileExists(const string &fName) {
  const fs::path f = fName;
  std::error_code ec;
  return fs::is_regular_file(f, ec) && !ec;
}
