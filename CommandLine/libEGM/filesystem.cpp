#include "filesystem.h"

#include <iostream>
#include <fstream>
#include <sstream>
#include <string>
#include <stack>
#include <cstdlib>
#include <ctime>

bool IsInside(const fs::path& file, const fs::path& root) {
  if (file.empty() || root.empty()) {
    return false;
  }

  if (!file.is_absolute() || !root.is_absolute()) {
    return false;
  }

  std::error_code ec;

  const fs::path canonicalRoot =
      fs::weakly_canonical(root, ec);

  if (ec) {
    return false;
  }

  const fs::path canonicalFile =
      fs::weakly_canonical(file, ec);

  if (ec) {
    return false;
  }

  auto rootIt = canonicalRoot.begin();
  auto fileIt = canonicalFile.begin();

  for (; rootIt != canonicalRoot.end(); ++rootIt, ++fileIt) {
    if (fileIt == canonicalFile.end() || *rootIt != *fileIt) {
      return false;
    }
  }

  return true;
}

bool StartsWith(const string &str, const string &prefix) {
  if (prefix.length() > str.length()) return false;
  return str.substr(0, prefix.length()) == prefix;
}

string StripPath(string fName) {
  return fs::path(fName).filename().string();
}

bool CreateDirectory(const fs::path &directory) {
  std::error_code ec;

  if (fs::create_directory(directory, ec))
    return true;

  if (!ec && fs::is_directory(directory, ec) && !ec)
    return true;

  std::cerr << "Failed to create directory "
            << directory;

  if (ec)
    std::cerr << ": " << ec.message();
  std::cerr << std::endl;
  return false;
}

bool CreateDirectoryRecursive(const fs::path &directory) {
  std::error_code ec;
  fs::create_directories(directory, ec);

  if (ec) {
    std::cerr << "Failed to create directory "
              << directory << ": " << ec.message() << std::endl;
    return false;
  }

  if (!fs::is_directory(directory, ec) || ec) {
    std::cerr << "Directory does not exist or is invalid: "
              << directory << std::endl;
    return false;
  }

  return true;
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
  
  if (!fs::is_regular_file(demistified, ec) || ec) {

    std::cerr << "Invalid source file \""
              << file << "\"";

    if (ec) {
      std::cerr << ": " << ec.message();
    }

    std::cerr << std::endl;
    return "";

  }

  const fs::path canonical_root = fs::canonical(egm_root, ec);
  if (ec) {
    std::cerr << "Failed to resolve EGM root \""
              << egm_root << "\": " << ec.message() << std::endl;
    return "";
  }

  if (IsInside(demistified, canonical_root)) {
    const fs::path relative = fs::relative(
        demistified, directory, ec);

    if (ec) {
      std::cerr << "Failed to create relative path for \""
                << file << "\": " << ec.message() << std::endl;
      return "";
    }

    return relative;
  }
  
  if (!CreateDirectory(directory/data)) {
    std::cerr << "Failed to copy \"" << file
              << "\" into EGM: could not create output directory." << std::endl;
    return "";
  }
  const fs::path canonical_data = fs::canonical(directory/data, ec);
  if (ec || !IsInside(canonical_data, canonical_root)) {
    std::cerr << "Unsafe EGM data directory: "
              << directory/data << std::endl;
    return "";
  }

  const fs::path relative = data/demistified.filename();
  const fs::path destination = canonical_data/demistified.filename();

  if (!IsInside(destination, canonical_root)) {
    std::cerr << "Destination escapes EGM root: "
              << destination << std::endl;
    return "";
  }

  if (!fs::copy_file(demistified, destination, ec)) {
    std::cerr << "Failed to copy \"" << file
              << "\" into EGM at \"" << destination
              << "\": " << ec.message() << std::endl;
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

  if (fName.empty()) {
    std::cerr << "Refusing to remove file: empty path."
              << std::endl;
    return;
  }
	
  std::error_code ec;

  const bool removed = fs::remove(fName, ec);

  if (ec) {
    std::cerr << "Failed to remove file \""
              << fName << "\": "
              << ec.message() << std::endl;
  }
  if (!removed) {
    std::cerr << "File does not exist or was not removed: "
              << fName << std::endl;
  }
  
}

void DeleteFolder(const fs::path &fName) {
	
  if (fName.empty()) {
    std::cerr << "Refusing to remove folder: empty path."
              << std::endl;
    return;
  }

  if (fName == fName.root_path()) {
    std::cerr << "Refusing to remove filesystem root: "
              << fName << std::endl;
    return;
  }
	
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
