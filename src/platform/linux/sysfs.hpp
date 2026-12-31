#pragma once

#include <optional>
#include <string>
#include <vector>

#include "hwpersonal/platform/cpu.hpp"
#include "hwpersonal/platform/system.hpp"

namespace hwpersonal::platform::linux {

std::optional<std::string> read_text_file(const std::string& path);
std::optional<long long> read_integer_file(const std::string& path);
bool path_exists(const std::string& path);
std::vector<std::string> list_directory(const std::string& path);
std::string trim(const std::string& text);
std::vector<int> parse_cpu_list(const std::string& text);
std::optional<long long> parse_size_bytes(const std::string& text);

std::vector<int> read_path_as_cpulist(const std::string& path);
std::vector<int> read_path_as_cpumask(const std::string& path);

std::vector<int> online_cpus();
std::vector<CpuTopologyEntry> read_cpu_topology();
std::vector<CacheInstance> read_cache_instances();
CoreTypeCpuSets read_core_type_cpu_sets();
std::optional<long long> read_cpu_max_frequency_khz(int cpu);
std::optional<long long> read_cpu_base_frequency_mhz(int cpu);

}  // namespace hwpersonal::platform::linux
