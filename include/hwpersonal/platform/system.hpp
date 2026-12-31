#pragma once

#include <optional>
#include <string>
#include <vector>

namespace hwpersonal::platform {

// Generic system/file and process helpers implemented by the platform backend.
std::optional<std::string> read_text_file(const std::string& path);
std::optional<long long> read_integer_file(const std::string& path);
bool path_exists(const std::string& path);
std::vector<std::string> list_directory(const std::string& path);
std::string trim(const std::string& text);
std::vector<int> parse_cpu_list(const std::string& text);
std::optional<long long> parse_size_bytes(const std::string& text);
std::vector<int> read_path_as_cpumask(const std::string& path);

std::optional<std::string> find_executable(const std::string& name);
std::optional<std::string> run_command_capture(const std::vector<std::string>& args);

struct ArchitectureInfo {
  std::string name = "unknown";
  std::string source = "platform";
};

ArchitectureInfo read_os_architecture();
long long page_size_bytes();
int logical_processor_count();
long long clock_ticks_per_second();

}  // namespace hwpersonal::platform
