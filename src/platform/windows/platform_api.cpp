/*
 * Windows implementation of the public platform interface.
 * Uses documented Win32 APIs (GetLogicalProcessorInformationEx,
 * GlobalMemoryStatusEx, GetSystemFirmwareTable, drive/file APIs) and keeps
 * Linux-only facilities (cgroup v2, PSI, resctrl, sysfs HMAT, perf_event_open)
 * as unavailable n/a facts.
 */

#include "hwpersonal/platform/api.hpp"
#include "hwpersonal/platform/linux_capabilities.hpp"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <winreg.h>
#include <powrprof.h>

#include <algorithm>
#include <cerrno>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <map>
#include <optional>
#include <sstream>
#include <string>
#include <tuple>
#include <vector>

#include "platform/x86/cpuid_tlb.hpp"
#include "platform/x86/cpuid_topology.hpp"

namespace hwpersonal::platform {
namespace {

namespace fs = std::filesystem;

std::vector<int> cpus_from_affinity(const GROUP_AFFINITY& affinity) {
  std::vector<int> cpus;
  for (int bit = 0; bit < 64; ++bit) {
    if ((affinity.Mask & (static_cast<KAFFINITY>(1) << bit)) != 0) {
      cpus.push_back(static_cast<int>(affinity.Group) * 64 + bit);
    }
  }
  return cpus;
}

bool query_lpi(LOGICAL_PROCESSOR_RELATIONSHIP relationship,
               std::vector<unsigned char>& buffer) {
  DWORD bytes = 0;
  ::GetLogicalProcessorInformationEx(relationship, nullptr, &bytes);
  if (bytes == 0) return false;
  buffer.resize(bytes);
  if (!::GetLogicalProcessorInformationEx(
          relationship,
          reinterpret_cast<PSYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX>(buffer.data()),
          &bytes)) {
    return false;
  }
  buffer.resize(bytes);
  return true;
}

std::vector<int> online_cpus_windows() {
  std::vector<int> cpus;
  std::vector<unsigned char> buffer;
  if (query_lpi(RelationProcessorCore, buffer)) {
    size_t offset = 0;
    while (offset + 8 <= buffer.size()) {
      const auto* entry =
          reinterpret_cast<const SYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX*>(
              buffer.data() + offset);
      if (entry->Size == 0 || offset + entry->Size > buffer.size()) break;
      if (entry->Relationship == RelationProcessorCore) {
        const auto& processor = entry->Processor;
        for (WORD i = 0; i < processor.GroupCount; ++i) {
          const auto group_cpus = cpus_from_affinity(processor.GroupMask[i]);
          cpus.insert(cpus.end(), group_cpus.begin(), group_cpus.end());
        }
      }
      offset += entry->Size;
    }
  }
  std::sort(cpus.begin(), cpus.end());
  cpus.erase(std::unique(cpus.begin(), cpus.end()), cpus.end());
  if (cpus.empty()) {
    const DWORD count = ::GetActiveProcessorCount(ALL_PROCESSOR_GROUPS);
    for (DWORD i = 0; i < count; ++i) cpus.push_back(static_cast<int>(i));
  }
  return cpus;
}

std::string lowercase(std::string value) {
  for (char& c : value) {
    if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
  }
  return value;
}

std::string drive_root(char letter) {
  std::string root;
  root.push_back(letter);
  root += ":\\";
  return root;
}

std::vector<std::string> logical_drive_roots() {
  std::vector<std::string> roots;
  const DWORD mask = ::GetLogicalDrives();
  for (int i = 0; i < 26; ++i) {
    if ((mask & (1U << i)) == 0) continue;
    const std::string root = drive_root(static_cast<char>('A' + i));
    const UINT type = ::GetDriveTypeA(root.c_str());
    if (type == DRIVE_UNKNOWN || type == DRIVE_NO_ROOT_DIR) continue;
    roots.push_back(root);
  }
  return roots;
}

std::optional<std::vector<unsigned char>> read_windows_smbios_table() {
  constexpr DWORD kProviderRsmb = 0x52534D42U;  // 'RSMB'
  const DWORD size = ::GetSystemFirmwareTable(kProviderRsmb, 0, nullptr, 0);
  if (size == 0) return std::nullopt;
  std::vector<unsigned char> buffer(size);
  const DWORD got =
      ::GetSystemFirmwareTable(kProviderRsmb, 0, buffer.data(), size);
  if (got == 0 || got > size) return std::nullopt;
  buffer.resize(got);
  if (buffer.size() >= 8) {
    const uint32_t table_length = static_cast<uint32_t>(buffer[4]) |
                                  (static_cast<uint32_t>(buffer[5]) << 8) |
                                  (static_cast<uint32_t>(buffer[6]) << 16) |
                                  (static_cast<uint32_t>(buffer[7]) << 24);
    if (table_length > 0 && 8ULL + table_length <= buffer.size()) {
      return std::vector<unsigned char>(buffer.begin() + 8,
                                        buffer.begin() + 8 + table_length);
    }
  }
  return buffer;
}

std::optional<long long> read_registry_cpu_mhz(int cpu) {
  const std::string subkey =
      "HARDWARE\\DESCRIPTION\\System\\CentralProcessor\\" + std::to_string(cpu);
  DWORD mhz = 0;
  DWORD size = sizeof(mhz);
  if (::RegGetValueA(HKEY_LOCAL_MACHINE, subkey.c_str(), "~MHz",
                     RRF_RT_REG_DWORD, nullptr, &mhz, &size) != ERROR_SUCCESS) {
    return std::nullopt;
  }
  return static_cast<long long>(mhz);
}

// Layout documented for CallNtPowerInformation(ProcessorInformation).
// Some recent SDK header sets no longer define this structure.
struct ProcessorPowerInformation {
  ULONG Number;
  ULONG MaxMhz;
  ULONG CurrentMhz;
  ULONG MhzLimit;
  ULONG MaxIdleState;
  ULONG CurrentIdleState;
};

}  // namespace

// ---------------------------------------------------------------------------
// system / filesystem helpers
// ---------------------------------------------------------------------------

std::optional<std::string> read_text_file(const std::string& path) {
  std::ifstream in(path, std::ios::binary);
  if (!in) return std::nullopt;
  std::ostringstream buffer;
  buffer << in.rdbuf();
  return buffer.str();
}

std::optional<long long> read_integer_file(const std::string& path) {
  const auto text = read_text_file(path);
  if (!text) return std::nullopt;
  const std::string value = trim(*text);
  if (value.empty()) return std::nullopt;
  char* end = nullptr;
  errno = 0;
  const long long number = std::strtoll(value.c_str(), &end, 10);
  if (errno != 0 || end == value.c_str()) return std::nullopt;
  return number;
}

bool path_exists(const std::string& path) {
  std::error_code ec;
  return fs::exists(path, ec);
}

std::vector<std::string> list_directory(const std::string& path) {
  std::vector<std::string> entries;
  std::error_code ec;
  if (!fs::exists(path, ec) || !fs::is_directory(path, ec)) return entries;
  for (const auto& entry : fs::directory_iterator(path, ec)) {
    if (ec) break;
    entries.push_back(entry.path().filename().string());
  }
  std::sort(entries.begin(), entries.end());
  return entries;
}

std::string trim(const std::string& text) {
  const auto begin = text.find_first_not_of(" \t\r\n");
  if (begin == std::string::npos) return {};
  const auto end = text.find_last_not_of(" \t\r\n");
  return text.substr(begin, end - begin + 1);
}

std::vector<int> parse_cpu_list(const std::string& text) {
  std::vector<int> cpus;
  std::istringstream stream(text);
  std::string token;
  while (std::getline(stream, token, ',')) {
    token = trim(token);
    if (token.empty()) continue;
    const auto dash = token.find('-');
    if (dash == std::string::npos) {
      char* end = nullptr;
      const long value = std::strtol(token.c_str(), &end, 10);
      if (end == token.c_str() || *end != '\0' || value < 0) return {};
      cpus.push_back(static_cast<int>(value));
    } else {
      const std::string first = token.substr(0, dash);
      const std::string last = token.substr(dash + 1);
      char* end_first = nullptr;
      char* end_last = nullptr;
      const long from = std::strtol(first.c_str(), &end_first, 10);
      const long to = std::strtol(last.c_str(), &end_last, 10);
      if (end_first == first.c_str() || *end_first != '\0' ||
          end_last == last.c_str() || *end_last != '\0' || from < 0 ||
          to < from || to - from > 65536) {
        return {};
      }
      for (long value = from; value <= to; ++value) {
        cpus.push_back(static_cast<int>(value));
      }
    }
  }
  return cpus;
}

std::optional<long long> parse_size_bytes(const std::string& text) {
  const std::string value = trim(text);
  if (value.empty()) return std::nullopt;
  char* end = nullptr;
  errno = 0;
  const long long base = std::strtoll(value.c_str(), &end, 10);
  if (errno != 0 || end == value.c_str() || base < 0) return std::nullopt;
  std::string suffix(end);
  suffix = lowercase(trim(suffix));
  long long multiplier = 1;
  if (suffix.empty() || suffix == "b") {
    multiplier = 1;
  } else if (suffix == "k" || suffix == "kb") {
    multiplier = 1024LL;
  } else if (suffix == "m" || suffix == "mb") {
    multiplier = 1024LL * 1024LL;
  } else if (suffix == "g" || suffix == "gb") {
    multiplier = 1024LL * 1024LL * 1024LL;
  } else if (suffix == "t" || suffix == "tb") {
    multiplier = 1024LL * 1024LL * 1024LL * 1024LL;
  } else {
    return std::nullopt;
  }
  return base * multiplier;
}

std::vector<int> read_path_as_cpumask(const std::string& path) {
  const auto text = read_text_file(path);
  if (!text) return {};
  std::vector<std::string> groups;
  std::istringstream stream(trim(*text));
  std::string group;
  while (std::getline(stream, group, ',')) {
    groups.push_back(trim(group));
  }
  std::vector<int> cpus;
  int bit_offset = 0;
  for (auto it = groups.rbegin(); it != groups.rend(); ++it) {
    const std::string& token = *it;
    if (token.empty()) continue;
    char* end = nullptr;
    const unsigned long long mask = std::strtoull(token.c_str(), &end, 16);
    if (end == token.c_str() || *end != '\0') return {};
    for (int bit = 0; bit < 64; ++bit) {
      if ((mask & (1ULL << bit)) != 0) cpus.push_back(bit_offset + bit);
    }
    bit_offset += 64;
  }
  std::sort(cpus.begin(), cpus.end());
  return cpus;
}

ArchitectureInfo read_os_architecture() {
  ArchitectureInfo info;
  SYSTEM_INFO system_info{};
  ::GetNativeSystemInfo(&system_info);
  switch (system_info.wProcessorArchitecture) {
    case PROCESSOR_ARCHITECTURE_AMD64:
      info.name = "x86_64";
      break;
    case PROCESSOR_ARCHITECTURE_ARM64:
      info.name = "aarch64";
      break;
    case PROCESSOR_ARCHITECTURE_INTEL:
      info.name = "i686";
      break;
    case PROCESSOR_ARCHITECTURE_ARM:
      info.name = "arm";
      break;
    default:
      info.name = "unknown";
      break;
  }
  info.source = "GetNativeSystemInfo";
  return info;
}

long long page_size_bytes() {
  SYSTEM_INFO system_info{};
  ::GetSystemInfo(&system_info);
  return static_cast<long long>(system_info.dwPageSize);
}

int logical_processor_count() {
  const DWORD count = ::GetActiveProcessorCount(ALL_PROCESSOR_GROUPS);
  return count > 0 ? static_cast<int>(count) : 0;
}

long long clock_ticks_per_second() {
  return 100;
}

// ---------------------------------------------------------------------------
// CPU topology / cache / affinity
// ---------------------------------------------------------------------------

std::vector<int> online_cpus() {
  return online_cpus_windows();
}

std::vector<CpuTopologyEntry> read_cpu_topology() {
  const auto online = online_cpus_windows();

  struct CoreMask {
    std::vector<int> cpus;
  };
  std::vector<CoreMask> cores;
  std::vector<unsigned char> core_buffer;
  if (query_lpi(RelationProcessorCore, core_buffer)) {
    size_t offset = 0;
    while (offset + 8 <= core_buffer.size()) {
      const auto* entry =
          reinterpret_cast<const SYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX*>(
              core_buffer.data() + offset);
      if (entry->Size == 0 || offset + entry->Size > core_buffer.size()) break;
      if (entry->Relationship == RelationProcessorCore) {
        CoreMask core;
        for (WORD i = 0; i < entry->Processor.GroupCount; ++i) {
          const auto group_cpus = cpus_from_affinity(entry->Processor.GroupMask[i]);
          core.cpus.insert(core.cpus.end(), group_cpus.begin(), group_cpus.end());
        }
        std::sort(core.cpus.begin(), core.cpus.end());
        core.cpus.erase(std::unique(core.cpus.begin(), core.cpus.end()), core.cpus.end());
        if (!core.cpus.empty()) cores.push_back(std::move(core));
      }
      offset += entry->Size;
    }
  }
  if (cores.empty()) {
    for (int cpu : online) cores.push_back({{cpu}});
  }
  std::sort(cores.begin(), cores.end(), [](const CoreMask& a, const CoreMask& b) {
    return a.cpus.front() < b.cpus.front();
  });

  std::vector<std::vector<int>> package_cpus;
  std::vector<unsigned char> package_buffer;
  if (query_lpi(RelationProcessorPackage, package_buffer)) {
    size_t offset = 0;
    while (offset + 8 <= package_buffer.size()) {
      const auto* entry =
          reinterpret_cast<const SYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX*>(
              package_buffer.data() + offset);
      if (entry->Size == 0 || offset + entry->Size > package_buffer.size()) break;
      if (entry->Relationship == RelationProcessorPackage) {
        std::vector<int> cpus;
        for (WORD i = 0; i < entry->Processor.GroupCount; ++i) {
          const auto group_cpus = cpus_from_affinity(entry->Processor.GroupMask[i]);
          cpus.insert(cpus.end(), group_cpus.begin(), group_cpus.end());
        }
        std::sort(cpus.begin(), cpus.end());
        cpus.erase(std::unique(cpus.begin(), cpus.end()), cpus.end());
        if (!cpus.empty()) package_cpus.push_back(std::move(cpus));
      }
      offset += entry->Size;
    }
  }
  if (package_cpus.empty()) package_cpus.push_back(online);

  std::map<int, int> cpu_to_package;
  for (size_t p = 0; p < package_cpus.size(); ++p) {
    for (int cpu : package_cpus[p]) cpu_to_package[cpu] = static_cast<int>(p);
  }

  std::vector<CpuTopologyEntry> entries;
  for (size_t core_index = 0; core_index < cores.size(); ++core_index) {
    const auto& core_cpus = cores[core_index].cpus;
    int package = core_cpus.empty() ? 0 : 0;
    if (!core_cpus.empty()) {
      const auto it = cpu_to_package.find(core_cpus.front());
      if (it != cpu_to_package.end()) package = it->second;
    }
    const auto& package_cpu_list = package_cpus[static_cast<size_t>(package)];
    for (int cpu : core_cpus) {
      CpuTopologyEntry entry;
      entry.cpu = cpu;
      entry.package = package;
      entry.die = -1;
      entry.core = static_cast<int>(core_index);
      entry.cluster = -1;
      entry.siblings = core_cpus;
      entry.package_cpus = package_cpu_list;
      entry.capacity = -1;
      entries.push_back(std::move(entry));
    }
  }
  std::sort(entries.begin(), entries.end(),
            [](const CpuTopologyEntry& a, const CpuTopologyEntry& b) {
              return a.cpu < b.cpu;
            });
  return entries;
}

std::vector<CacheInstance> read_cache_instances() {
  std::vector<CacheInstance> result;
  std::vector<unsigned char> buffer;
  if (!query_lpi(RelationCache, buffer)) return result;
  size_t offset = 0;
  while (offset + 8 <= buffer.size()) {
    const auto* entry =
        reinterpret_cast<const SYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX*>(
            buffer.data() + offset);
    if (entry->Size == 0 || offset + entry->Size > buffer.size()) break;
    if (entry->Relationship == RelationCache) {
      const auto& cache = entry->Cache;
      CacheInstance instance;
      instance.level = cache.Level;
      switch (cache.Type) {
        case CacheUnified:
          instance.type = "Unified";
          break;
        case CacheInstruction:
          instance.type = "Instruction";
          break;
        case CacheData:
          instance.type = "Data";
          break;
        case CacheTrace:
          instance.type = "Trace";
          break;
        default:
          instance.type = "Unknown";
          break;
      }
      instance.size_bytes = static_cast<long long>(cache.CacheSize);
      instance.ways = cache.Associativity == 0 ? -1 : static_cast<long long>(cache.Associativity);
      instance.line_bytes = static_cast<long long>(cache.LineSize);
      if (instance.ways > 0 && instance.line_bytes > 0) {
        instance.sets = instance.size_bytes / (instance.ways * instance.line_bytes);
      }
      for (WORD i = 0; i < cache.GroupCount; ++i) {
        const auto cpus = cpus_from_affinity(cache.GroupMasks[i]);
        instance.shared_cpus.insert(instance.shared_cpus.end(), cpus.begin(), cpus.end());
      }
      std::sort(instance.shared_cpus.begin(), instance.shared_cpus.end());
      instance.shared_cpus.erase(
          std::unique(instance.shared_cpus.begin(), instance.shared_cpus.end()),
          instance.shared_cpus.end());
      instance.source = "windows:GetLogicalProcessorInformationEx(RelationCache)";
      result.push_back(std::move(instance));
    }
    offset += entry->Size;
  }
  return result;
}

CoreTypeCpuSets read_core_type_cpu_sets() {
  CoreTypeCpuSets sets;
#if defined(_M_X64) || defined(_M_IX86) || defined(__x86_64__) || defined(__i386__)
  const auto entries = x86::read_cpuid_hybrid_core_types(online_cpus_windows());
  for (const auto& entry : entries) {
    if (entry.core_type == 1) sets.performance.push_back(entry.cpu);
    else if (entry.core_type == 2) sets.efficiency.push_back(entry.cpu);
  }
  sets.hybrid = !sets.performance.empty() && !sets.efficiency.empty();
  if (!sets.hybrid) {
    sets.performance.clear();
    sets.efficiency.clear();
  } else {
    sets.source = "cpuid:leaf_1ah,cpuid:leaf_80000026h";
  }
#endif
  return sets;
}

std::vector<TlbEntryInfo> read_tlb_entries() {
#if defined(_M_X64) || defined(_M_IX86)
  return x86::read_x86_tlb_entries();
#else
  return {};
#endif
}

std::map<int, CpuFrequencyRuntimeInfo> read_cpu_frequency_runtime() {
  std::map<int, CpuFrequencyRuntimeInfo> result;
  const DWORD processor_count = ::GetActiveProcessorCount(ALL_PROCESSOR_GROUPS);
  if (processor_count > 0) {
    std::vector<ProcessorPowerInformation> entries(processor_count);
    const ULONG output_size =
        static_cast<ULONG>(entries.size() * sizeof(ProcessorPowerInformation));
    const LONG status = ::CallNtPowerInformation(
        ProcessorInformation, nullptr, 0, entries.data(), output_size);
    if (status == 0) {
      for (const auto& entry : entries) {
        const int cpu = static_cast<int>(entry.Number);
        if (cpu < 0) continue;
        CpuFrequencyRuntimeInfo info;
        if (entry.CurrentMhz > 0) {
          const long long khz = static_cast<long long>(entry.CurrentMhz) * 1000LL;
          info.cpuinfo_current_frequency_khz = khz;
          info.scaling_current_frequency_khz = khz;
        }
        if (entry.MaxMhz > 0) {
          const long long khz = static_cast<long long>(entry.MaxMhz) * 1000LL;
          info.cpuinfo_max_frequency_khz = khz;
          info.scaling_max_frequency_khz = khz;
        }
        if (!info.cpuinfo_current_frequency_khz &&
            !info.cpuinfo_max_frequency_khz) {
          continue;
        }
        info.source = "windows:CallNtPowerInformation(ProcessorInformation)";
        result[cpu] = std::move(info);
      }
    }
  }

  // Fill missing CPUs and maximum-frequency fields from the registry value
  // used by the static Windows frequency collector.
  for (int cpu : online_cpus_windows()) {
    const auto mhz = read_registry_cpu_mhz(cpu);
    if (!mhz || *mhz <= 0) continue;
    auto& info = result[cpu];
    if (!info.cpuinfo_max_frequency_khz) {
      info.cpuinfo_max_frequency_khz = *mhz * 1000LL;
    }
    if (!info.scaling_max_frequency_khz) {
      info.scaling_max_frequency_khz = *mhz * 1000LL;
    }
    if (info.source.empty()) {
      info.source = "windows:registry:HARDWARE\\DESCRIPTION\\System\\CentralProcessor\\<cpu>\\~MHz";
    }
  }
  return result;
}

std::optional<long long> read_cpu_max_frequency_khz(int cpu) {
  const auto mhz = read_registry_cpu_mhz(cpu);
  if (!mhz) return std::nullopt;
  return *mhz * 1000LL;
}

std::optional<long long> read_cpu_base_frequency_mhz(int cpu) {
  return read_registry_cpu_mhz(cpu);
}

std::vector<int> read_allowed_cpus() {
  DWORD_PTR process_mask = 0;
  DWORD_PTR system_mask = 0;
  if (::GetProcessAffinityMask(::GetCurrentProcess(), &process_mask, &system_mask)) {
    std::vector<int> cpus;
    for (int bit = 0; bit < 64; ++bit) {
      if ((process_mask & (static_cast<DWORD_PTR>(1) << bit)) != 0) {
        cpus.push_back(bit);
      }
    }
    if (!cpus.empty()) return cpus;
  }
  return online_cpus_windows();
}

bool bind_current_thread_to_cpu(int cpu) {
  if (cpu < 0 || cpu >= 64) return false;
  return ::SetThreadAffinityMask(::GetCurrentThread(),
                                 static_cast<DWORD_PTR>(1) << cpu) != 0;
}

std::optional<std::map<std::string, bool>> read_cpu_online_map() {
  const auto cpus = online_cpus_windows();
  if (cpus.empty()) return std::nullopt;
  std::map<std::string, bool> online;
  for (int cpu : cpus) online["cpu" + std::to_string(cpu)] = true;
  return online;
}

std::optional<bool> read_smt_active() {
  const auto entries = read_cpu_topology();
  if (entries.empty()) return std::nullopt;
  for (const auto& entry : entries) {
    if (entry.siblings.size() > 1) return true;
  }
  return false;
}

// ---------------------------------------------------------------------------
// NUMA
// ---------------------------------------------------------------------------

std::vector<int> read_numa_online_nodes() {
  std::vector<int> nodes;
  std::vector<unsigned char> buffer;
  if (query_lpi(RelationNumaNode, buffer)) {
    size_t offset = 0;
    while (offset + 8 <= buffer.size()) {
      const auto* entry =
          reinterpret_cast<const SYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX*>(
              buffer.data() + offset);
      if (entry->Size == 0 || offset + entry->Size > buffer.size()) break;
      if (entry->Relationship == RelationNumaNode) {
        nodes.push_back(static_cast<int>(entry->NumaNode.NodeNumber));
      }
      offset += entry->Size;
    }
  }
  std::sort(nodes.begin(), nodes.end());
  nodes.erase(std::unique(nodes.begin(), nodes.end()), nodes.end());
  if (nodes.empty()) nodes.push_back(0);
  return nodes;
}

std::vector<int> read_numa_possible_nodes() {
  return read_numa_online_nodes();
}

std::vector<NumaNodeInfo> read_numa_nodes() {
  std::vector<NumaNodeInfo> result;
  std::vector<unsigned char> buffer;
  if (query_lpi(RelationNumaNode, buffer)) {
    size_t offset = 0;
    while (offset + 8 <= buffer.size()) {
      const auto* entry =
          reinterpret_cast<const SYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX*>(
              buffer.data() + offset);
      if (entry->Size == 0 || offset + entry->Size > buffer.size()) break;
      if (entry->Relationship == RelationNumaNode) {
        NumaNodeInfo info;
        info.node = static_cast<int>(entry->NumaNode.NodeNumber);
        for (WORD i = 0; i < entry->NumaNode.GroupCount; ++i) {
          const auto cpus = cpus_from_affinity(entry->NumaNode.GroupMasks[i]);
          info.cpus.insert(info.cpus.end(), cpus.begin(), cpus.end());
        }
        std::sort(info.cpus.begin(), info.cpus.end());
        info.cpus.erase(std::unique(info.cpus.begin(), info.cpus.end()), info.cpus.end());
        result.push_back(std::move(info));
      }
      offset += entry->Size;
    }
  }
  if (result.empty()) {
    NumaNodeInfo info;
    info.node = 0;
    info.cpus = online_cpus_windows();
    result.push_back(std::move(info));
  }
  MEMORYSTATUSEX status{};
  status.dwLength = sizeof(status);
  if (::GlobalMemoryStatusEx(&status)) {
    const long long total = static_cast<long long>(status.ullTotalPhys);
    const long long available = static_cast<long long>(status.ullAvailPhys);
    for (auto& node : result) {
      node.memory.total_bytes = total;
      node.memory.free_bytes = available;
      node.memory.used_bytes = total - available;
    }
  }
  std::sort(result.begin(), result.end(),
            [](const NumaNodeInfo& a, const NumaNodeInfo& b) { return a.node < b.node; });
  return result;
}

NumaPolicyInfo read_numa_policy() {
  NumaPolicyInfo info;
  info.available = false;
  info.mode = "unavailable";
  return info;
}

std::optional<std::vector<int>> read_numa_mems_allowed() {
  return read_numa_online_nodes();
}

std::optional<std::vector<int>> read_numa_run_node_mask() {
  return read_numa_online_nodes();
}

std::optional<std::vector<int>> read_numa_cpuset_mems_effective() {
  return read_numa_online_nodes();
}

std::optional<bool> read_numa_balancing() {
  return std::nullopt;
}

std::vector<NumaHugepagePool> read_numa_hugepage_pools() {
  return {};
}

std::optional<std::map<int, long long>> read_numa_weighted_interleave_weights() {
  return std::nullopt;
}

// ---------------------------------------------------------------------------
// Runtime CPU / cgroup / PSI
// ---------------------------------------------------------------------------

std::optional<ProcStatSample> read_proc_stat() {
  return std::nullopt;
}
std::optional<CpuPressureSample> read_cpu_pressure() {
  return std::nullopt;
}
std::optional<LoadAverageSample> read_loadavg() {
  return std::nullopt;
}
std::optional<std::string> cgroup_v2_dir() {
  return std::nullopt;
}
std::optional<std::string> read_cgroup_text(const std::string& filename) {
  (void)filename;
  return std::nullopt;
}
std::optional<CgroupCpuStat> read_cgroup_cpu_stat() {
  return std::nullopt;
}
std::optional<CgroupCpuMax> read_cgroup_cpu_max() {
  return std::nullopt;
}
std::optional<long long> read_cgroup_cpu_weight() {
  return std::nullopt;
}
std::optional<std::vector<int>> read_cgroup_cpuset_effective() {
  return std::nullopt;
}
std::vector<int> read_isolated_cpus() {
  return {};
}
std::vector<int> read_nohz_full_cpus() {
  return {};
}
std::optional<std::vector<ResctrlDomainInfo>> read_resctrl_l3_domains() {
  return std::nullopt;
}
std::optional<std::vector<ProcCpuInfoEntry>> read_proc_cpuinfo() {
  return std::nullopt;
}

// ---------------------------------------------------------------------------
// Storage
// ---------------------------------------------------------------------------

std::vector<BlockDeviceInfo> read_block_devices() {
  std::vector<BlockDeviceInfo> devices;
  for (const auto& root : logical_drive_roots()) {
    BlockDeviceInfo device;
    device.name = root.substr(0, 2);
    device.path = root;
    device.device_type = "disk";
    device.transport = "windows_logical_drive";
    ULARGE_INTEGER available{};
    ULARGE_INTEGER total{};
    ULARGE_INTEGER free_bytes{};
    if (::GetDiskFreeSpaceExA(root.c_str(), &available, &total, &free_bytes)) {
      device.capacity_bytes = static_cast<long long>(total.QuadPart);
    }
    DWORD sectors_per_cluster = 0;
    DWORD bytes_per_sector = 0;
    DWORD free_clusters = 0;
    DWORD total_clusters = 0;
    if (::GetDiskFreeSpaceA(root.c_str(), &sectors_per_cluster, &bytes_per_sector,
                            &free_clusters, &total_clusters)) {
      device.logical_block_size = static_cast<long long>(bytes_per_sector);
      device.physical_block_size = static_cast<long long>(bytes_per_sector);
      device.minimum_io_size =
          static_cast<long long>(sectors_per_cluster) * bytes_per_sector;
    }
    devices.push_back(std::move(device));
  }
  return devices;
}

std::map<std::string, DiskIoStats> read_diskstats() {
  return {};
}

std::optional<std::map<std::string, CgroupIoStat>> read_cgroup_io_stat() {
  return std::nullopt;
}
std::optional<std::string> read_cgroup_io_max() {
  return std::nullopt;
}
std::optional<std::string> read_cgroup_io_weight() {
  return std::nullopt;
}
std::optional<DiskPressureSample> read_io_pressure() {
  return std::nullopt;
}

std::vector<MountInfo> read_mount_info() {
  std::vector<MountInfo> mounts;
  for (const auto& root : logical_drive_roots()) {
    MountInfo info;
    info.mount_point = root;
    info.source = root.substr(0, 2);
    char fs_name[MAX_PATH] = {};
    DWORD flags = 0;
    if (::GetVolumeInformationA(root.c_str(), nullptr, 0, nullptr, nullptr, &flags,
                                fs_name, MAX_PATH)) {
      info.fs_type = lowercase(fs_name);
    }
    if (info.fs_type.empty()) info.fs_type = "unknown";
    info.options = (flags & FILE_READ_ONLY_VOLUME) != 0 ? "ro" : "rw";
    mounts.push_back(std::move(info));
  }
  return mounts;
}

std::optional<FilesystemSpaceInfo> read_filesystem_space(
    const std::string& mount_point,
    const std::string& options,
    const std::string& super_options) {
  ULARGE_INTEGER available{};
  ULARGE_INTEGER total{};
  ULARGE_INTEGER free_bytes{};
  if (!::GetDiskFreeSpaceExA(mount_point.c_str(), &available, &total, &free_bytes)) {
    return std::nullopt;
  }
  DWORD sectors_per_cluster = 0;
  DWORD bytes_per_sector = 0;
  DWORD free_clusters = 0;
  DWORD total_clusters = 0;
  if (!::GetDiskFreeSpaceA(mount_point.c_str(), &sectors_per_cluster,
                           &bytes_per_sector, &free_clusters, &total_clusters)) {
    return std::nullopt;
  }
  const long long fragment =
      static_cast<long long>(sectors_per_cluster) * bytes_per_sector;
  if (fragment <= 0) return std::nullopt;
  FilesystemSpaceInfo info;
  info.block_size_bytes = static_cast<long long>(bytes_per_sector);
  info.fragment_size_bytes = fragment;
  info.total_bytes = static_cast<long long>(total.QuadPart);
  info.free_bytes = static_cast<long long>(free_bytes.QuadPart);
  info.available_bytes = static_cast<long long>(available.QuadPart);
  DWORD flags = 0;
  ::GetVolumeInformationA(mount_point.c_str(), nullptr, 0, nullptr, nullptr, &flags,
                          nullptr, 0);
  info.read_only = (flags & FILE_READ_ONLY_VOLUME) != 0;
  if (options == "ro" || super_options == "ro") info.read_only = true;
  return info;
}

// ---------------------------------------------------------------------------
// Memory
// ---------------------------------------------------------------------------

std::map<std::string, long long> read_proc_meminfo() {
  std::map<std::string, long long> values;
  MEMORYSTATUSEX status{};
  status.dwLength = sizeof(status);
  if (!::GlobalMemoryStatusEx(&status)) return values;
  const long long total_phys = static_cast<long long>(status.ullTotalPhys / 1024ULL);
  const long long avail_phys = static_cast<long long>(status.ullAvailPhys / 1024ULL);
  const long long total_page = static_cast<long long>(status.ullTotalPageFile / 1024ULL);
  const long long avail_page = static_cast<long long>(status.ullAvailPageFile / 1024ULL);
  const long long swap_total = std::max(0LL, total_page - total_phys);
  const long long swap_free = std::max(0LL, avail_page - avail_phys);
  values["MemTotal"] = total_phys;
  values["MemFree"] = avail_phys;
  values["MemAvailable"] = avail_phys;
  values["Buffers"] = 0;
  values["Cached"] = 0;
  values["SwapCached"] = 0;
  values["Active"] = total_phys - avail_phys;
  values["Inactive"] = 0;
  values["Active(anon)"] = total_phys - avail_phys;
  values["Inactive(anon)"] = 0;
  values["Active(file)"] = 0;
  values["Inactive(file)"] = 0;
  values["Unevictable"] = 0;
  values["Mlocked"] = 0;
  values["SwapTotal"] = swap_total;
  values["SwapFree"] = swap_free;
  values["Dirty"] = 0;
  values["Writeback"] = 0;
  values["AnonPages"] = total_phys - avail_phys;
  values["Mapped"] = 0;
  values["Shmem"] = 0;
  values["Slab"] = 0;
  values["SReclaimable"] = 0;
  values["SUnreclaim"] = 0;
  values["KernelStack"] = 0;
  values["PageTables"] = 0;
  values["CommitLimit"] = total_page;
  values["Committed_AS"] = std::max(0LL, total_page - avail_page);
  values["AnonHugePages"] = 0;
  values["ShmemHugePages"] = 0;
  values["ShmemPmdMapped"] = 0;
  values["FilePmdMapped"] = 0;
  values["Zswap"] = 0;
  values["Zswapped"] = 0;
  values["PerCpu"] = 0;
  return values;
}

std::optional<CgroupMemoryInfo> read_cgroup_memory() {
  return std::nullopt;
}
std::map<std::string, long long> read_cgroup_memory_stat() {
  return {};
}
std::map<std::string, long long> read_cgroup_memory_events() {
  return {};
}
std::map<std::string, long long> read_cgroup_memory_events_local() {
  return {};
}
std::optional<MemoryPressureSample> read_memory_pressure() {
  // Windows has no Linux PSI interface; expose explicit absent entries so
  // traits still report the measured field as unavailable.
  return MemoryPressureSample{};
}
std::optional<MemoryPressureSample> read_cgroup_memory_pressure() {
  return std::nullopt;
}
std::vector<MemoryAccessAttributes> read_memory_access_attributes() {
  return {};
}
std::map<int, std::vector<MemorySideCacheLevel>> read_memory_side_caches() {
  return {};
}
std::optional<ThpInfo> read_thp_info() {
  return std::nullopt;
}
std::vector<ZoneWatermarkInfo> read_zone_watermarks(long long page_bytes) {
  (void)page_bytes;
  return {};
}
std::vector<HugepagePoolInfo> read_global_hugepage_pools() {
  return {};
}
std::optional<MemoryOomPolicyInfo> read_memory_oom_policy() {
  return std::nullopt;
}
std::vector<CxlMemoryEntry> read_cxl_memory_entries() {
  return {};
}

std::optional<std::vector<DimmInfo>> read_smbios_memory_devices() {
  const auto table = read_windows_smbios_table();
  if (!table) return std::nullopt;
  return parse_smbios_memory_devices(*table);
}

std::optional<int> read_smbios_memory_channel_count() {
  const auto table = read_windows_smbios_table();
  if (!table) return std::nullopt;
  return parse_smbios_memory_channel_count(*table);
}

std::map<int, std::map<std::string, long long>> read_numa_node_stats() {
  return {};
}
std::optional<std::map<int, long long>> read_process_numa_maps_pages() {
  return std::nullopt;
}
std::map<std::string, std::map<std::string, long long>> read_cgroup_memory_numa_stat() {
  return {};
}
bool bind_current_thread_memory_node(int node) {
  (void)node;
  return false;
}

// ---------------------------------------------------------------------------
// PMU
// ---------------------------------------------------------------------------

std::vector<PmuEventSpec> default_memory_pmu_events() {
  return {};
}
std::optional<PmuMeasurement> measure_perf_events(
    const std::vector<PmuEventSpec>& events,
    const std::function<void()>& workload) {
  (void)events;
  (void)workload;
  return std::nullopt;
}

}  // namespace hwpersonal::platform
