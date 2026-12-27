#include "hwpersonal/utils/file_io.hpp"

#include <fstream>

namespace hwpersonal::utils {

bool write_text_file(const std::string& path,
                     const std::string& content,
                     const std::string& description,
                     std::string* error) {
  std::ofstream out(path);
  if (!out) {
    if (error != nullptr) {
      *error = "cannot open " + description + " for writing: " + path;
    }
    return false;
  }
  out << content;
  if (!out.good()) {
    if (error != nullptr) {
      *error = "failed to write " + description + ": " + path;
    }
    return false;
  }
  return true;
}

std::optional<nlohmann::json> read_json_file(const std::string& path,
                                             const std::string& description,
                                             std::string* error) {
  std::ifstream in(path);
  if (!in) {
    if (error != nullptr) {
      *error = "cannot open " + description + ": " + path;
    }
    return std::nullopt;
  }
  nlohmann::json root;
  try {
    in >> root;
  } catch (const nlohmann::json::exception& ex) {
    if (error != nullptr) {
      *error = "invalid JSON in " + path + ": " + ex.what();
    }
    return std::nullopt;
  }
  return root;
}

}  // namespace hwpersonal::utils
