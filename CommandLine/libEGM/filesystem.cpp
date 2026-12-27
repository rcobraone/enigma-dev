#include "filesystem.h"

#include <iostream>
#include <fstream>
#include <sstream>
#include <string>
#include <stack>
#include <cstdlib>
#include <ctime>
#include <atomic>
#include <chrono>
#include <thread>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>
#endif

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
  
  // Windows paths are case-insensitive for ordinary
  // filesystem path comparisons. Linux paths remain
  // case-sensitive.
  const auto sameComponent = [](const fs::path& lhs,
                                const fs::path& rhs) {
#ifdef _WIN32
    const std::wstring left = lhs.native();
    const std::wstring right = rhs.native();

    return CompareStringOrdinal(
        left.c_str(), static_cast<int>(left.size()),
        right.c_str(), static_cast<int>(right.size()),
        TRUE) == CSTR_EQUAL;
#else
    return lhs == rhs;
#endif
  };

  // Reject different filesystem roots.
  if (!sameComponent(canonicalRoot.root_name(),
                     canonicalFile.root_name()) ||
      canonicalRoot.root_directory() !=
          canonicalFile.root_directory()) {
    return false;
  }

  auto rootIt = canonicalRoot.begin();
  auto fileIt = canonicalFile.begin();

  for (; rootIt != canonicalRoot.end(); ++rootIt, ++fileIt) {
    if (fileIt == canonicalFile.end() ||
        !sameComponent(*rootIt, *fileIt)) {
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
  // Resolve the resource directory before creating anything.
  const fs::path canonical_directory =
      fs::weakly_canonical(directory, ec);

  if (ec || !IsInside(canonical_directory, canonical_root)) {
    std::cerr << "Unsafe EGM resource directory: "
              << directory << std::endl;
    return "";
  }

  if (IsInside(demistified, canonical_root)) {
    const fs::path relative = fs::relative(
       demistified, canonical_directory, ec);

    if (ec) {
      std::cerr << "Failed to create relative path for \""
                << file << "\": " << ec.message() << std::endl;
      return "";
    }

    return relative;
  }
  
  const fs::path data_directory = canonical_directory / data;

  if (!CreateDirectory(data_directory)) {
    std::cerr << "Failed to copy \"" << file
              << "\" into EGM: could not create output directory." << std::endl;
    return "";
  }
  
  const fs::path canonical_data = fs::canonical(data_directory, ec);
  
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
  static std::atomic<std::uint64_t> increment{0};

  const auto timestamp =
      std::chrono::steady_clock::now()
          .time_since_epoch().count();

  const auto threadId =
      std::hash<std::thread::id>{}(
          std::this_thread::get_id());

  const auto sequence =
      increment.fetch_add(1, std::memory_order_relaxed);

  std::string name =
      std::to_string(timestamp) + "_" +
      std::to_string(threadId) + "_" +
      std::to_string(sequence) + pattern;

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

  // Reject parent-directory traversal.
  for (const auto& component : fName) {
    if (component == "..") {
      std::cerr << "Refusing to remove folder containing '..': "
                << fName << std::endl;
      return;
    }
  }

  std::error_code ec;
  const fs::path absolutePath =
      fs::absolute(fName, ec).lexically_normal();

  if (ec) {
   std::cerr << "Failed to resolve folder path \""
              << fName << "\": " << ec.message() << std::endl;
    return;
  }

  if (absolutePath == absolutePath.root_path()) {
 std::cerr << "Refusing to remove filesystem root: "
              << absolutePath << std::endl;
    return;
  }

  const fs::path currentDirectory =
      fs::current_path(ec).lexically_normal();

  if (ec) {
    std::cerr << "Failed to resolve current directory: "
              << ec.message() << std::endl;
    return;
  }

  if (absolutePath == currentDirectory) {
    std::cerr << "Refusing to remove current working directory: "
              << absolutePath << std::endl;
    return;
  }
	
  fs::remove_all(absolutePath, ec);

  if (ec) {
    std::cerr << "Failed to remove folder \""
              << absolutePath << "\": "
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
