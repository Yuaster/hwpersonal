#pragma once

#include <filesystem>
#include <string>

inline std::string temp_test_path(const std::string& name) {
  return (std::filesystem::temp_directory_path() / name).string();
}
