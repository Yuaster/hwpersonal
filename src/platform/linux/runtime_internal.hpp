#pragma once

#include <cerrno>
#include <cstdlib>
#include <optional>
#include <string>

namespace hwpersonal::platform::linux::detail {

inline std::optional<long long> parse_ll(const std::string& text) {
  if (text.empty()) {
    return std::nullopt;
  }
  char* end = nullptr;
  errno = 0;
  const long long value = std::strtoll(text.c_str(), &end, 10);
  if (errno != 0 || end == text.c_str()) {
    return std::nullopt;
  }
  return value;
}

}  // namespace hwpersonal::platform::linux::detail
