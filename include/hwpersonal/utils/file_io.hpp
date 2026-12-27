#pragma once

#include <optional>
#include <string>

#include <nlohmann/json.hpp>

namespace hwpersonal::utils {

// Writes text to path, reporting a description-aware error if opening or
// writing fails. description is used in messages such as
// "cannot open <description> for writing: <path>".
bool write_text_file(const std::string& path,
                     const std::string& content,
                     const std::string& description,
                     std::string* error = nullptr);

// Reads and parses a JSON file, reporting description-aware open/parse errors.
std::optional<nlohmann::json> read_json_file(const std::string& path,
                                             const std::string& description,
                                             std::string* error = nullptr);

}  // namespace hwpersonal::utils
