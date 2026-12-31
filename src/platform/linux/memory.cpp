/*
 * Linux memory hardware readers.
 *
 * HMAT/numa access-attribute and memory-side-cache sysfs layouts follow
 * open-mpi/hwloc 2.16.0 hwloc/topology-linux.c read_node_initiators() /
 * memory_side_cache handling (BSD-3-Clause; see docs/licenses/hwloc-COPYING).
 *
 * /proc/meminfo and /proc/pressure/memory field conventions follow
 * prometheus/node_exporter collector/meminfo_linux.go and
 * collector/pressure_linux.go (Apache-2.0; see docs/licenses/node-exporter-LICENSE).
 * SMBIOS memory-device parsing follows the DMTF SMBIOS Type 17 layout and was
 * written in-project (field names also aligned with MIT-licensed smbios-lib).
 */

#include "hwpersonal/platform/linux/memory.hpp"

#include <unistd.h>

#ifdef __linux__
#include <sys/syscall.h>
#endif

#include <algorithm>
#include <cerrno>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <set>
#include <sstream>
#include <utility>

#include "hwpersonal/platform/linux/numa.hpp"
#include "hwpersonal/platform/linux/runtime.hpp"
#include "hwpersonal/platform/linux/sysfs.hpp"

namespace hwpersonal::platform::linux {
namespace {

namespace fs = std::filesystem;

std::optional<long long> parse_ll(const std::string& text) {
  if (text.empty()) return std::nullopt;
  char* end = nullptr;
  errno = 0;
  const long long value = std::strtoll(text.c_str(), &end, 10);
  if (errno != 0 || end == text.c_str()) return std::nullopt;
  return value;
}

std::optional<MemoryPressureSample> parse_pressure_file(const std::string& path) {
  std::ifstream in(path);
  if (!in) return std::nullopt;
  MemoryPressureSample sample;
  std::string line;
  while (std::getline(in, line)) {
    std::istringstream row(line);
    std::string kind;
    if (!(row >> kind)) continue;
    MemoryPressureStats* target = nullptr;
    if (kind == "some") target = &sample.some;
    else if (kind == "full") target = &sample.full;
    else continue;
    target->present = true;
    std::string token;
    while (row >> token) {
      const auto eq = token.find('=');
      if (eq == std::string::npos) continue;
      const std::string key = token.substr(0, eq);
      const std::string value = token.substr(eq + 1);
      if (key == "avg10") target->avg10 = std::strtod(value.c_str(), nullptr);
      else if (key == "avg60") target->avg60 = std::strtod(value.c_str(), nullptr);
      else if (key == "avg300") target->avg300 = std::strtod(value.c_str(), nullptr);
      else if (key == "total") {
        if (const auto total = parse_ll(value)) target->total_us = *total;
      }
    }
  }
  if (!sample.some.present && !sample.full.present) return std::nullopt;
  return sample;
}

std::string selected_bracket_value(const std::string& path) {
  const auto text = read_text_file(path);
  if (!text || text->empty()) return {};
  const auto left = text->find('[');
  const auto right = text->find(']', left == std::string::npos ? 0 : left);
  if (left != std::string::npos && right != std::string::npos && right > left + 1) {
    return text->substr(left + 1, right - left - 1);
  }
  return *text;
}

std::optional<long long> read_optional_integer(const std::string& path) {
  return read_integer_file(path);
}

std::vector<int> parse_initiator_nodes(const std::string& path) {
  std::vector<int> nodes;
  for (const auto& entry : list_directory(path)) {
    if (entry.rfind("node", 0) != 0) continue;
    if (const auto node = parse_ll(entry.substr(4))) {
      nodes.push_back(static_cast<int>(*node));
    }
  }
  std::sort(nodes.begin(), nodes.end());
  nodes.erase(std::unique(nodes.begin(), nodes.end()), nodes.end());
  return nodes;
}

MemoryAccessAttributes read_node_access_attributes(int node) {
  MemoryAccessAttributes attrs;
  attrs.node = node;
  const std::string base = "/sys/devices/system/node/node" + std::to_string(node);
  for (int access_class : {1, 0}) {
    const std::string dir = base + "/access" + std::to_string(access_class) +
                            "/initiators";
    if (!path_exists(dir)) continue;
    attrs.access_class = access_class;
    attrs.initiators = parse_initiator_nodes(dir);
    attrs.read_bandwidth_mib_per_second = read_optional_integer(dir + "/read_bandwidth");
    attrs.read_latency_ns = read_optional_integer(dir + "/read_latency");
    attrs.write_bandwidth_mib_per_second = read_optional_integer(dir + "/write_bandwidth");
    attrs.write_latency_ns = read_optional_integer(dir + "/write_latency");
    if (attrs.read_bandwidth_mib_per_second || attrs.read_latency_ns ||
        attrs.write_bandwidth_mib_per_second || attrs.write_latency_ns ||
        !attrs.initiators.empty()) {
      break;
    }
  }
  return attrs;
}

uint16_t le16(const std::vector<unsigned char>& data, size_t offset) {
  if (offset + 2 > data.size()) return 0;
  return static_cast<uint16_t>(data[offset] | (data[offset + 1] << 8));
}

uint32_t le32(const std::vector<unsigned char>& data, size_t offset) {
  if (offset + 4 > data.size()) return 0;
  return static_cast<uint32_t>(data[offset] | (data[offset + 1] << 8) |
                               (data[offset + 2] << 16) | (data[offset + 3] << 24));
}

uint64_t le64(const std::vector<unsigned char>& data, size_t offset) {
  if (offset + 8 > data.size()) return 0;
  uint64_t value = 0;
  for (int i = 7; i >= 0; --i) value = (value << 8) | data[offset + static_cast<size_t>(i)];
  return value;
}

std::string memory_type_name(int type) {
  switch (type) {
    case 0x12: return "DDR";
    case 0x13: return "DDR2";
    case 0x14: return "DDR2_FB_DIMM";
    case 0x18: return "DDR3";
    case 0x19: return "FBD2";
    case 0x1A: return "DDR4";
    case 0x1B: return "LPDDR";
    case 0x1C: return "LPDDR2";
    case 0x1D: return "LPDDR3";
    case 0x1E: return "LPDDR4";
    case 0x1F: return "LPDDR4X";
    case 0x20: return "HBM";
    case 0x21: return "HBM2";
    case 0x22: return "DDR5";
    case 0x23: return "LPDDR5";
    case 0x24: return "LPDDR5X";
    default: return "unknown";
  }
}

}  // namespace

std::map<std::string, long long> read_proc_meminfo() {
  std::map<std::string, long long> values;
  std::ifstream in("/proc/meminfo");
  if (!in) return values;
  std::string line;
  while (std::getline(in, line)) {
    const auto colon = line.find(':');
    if (colon == std::string::npos) continue;
    const std::string key = trim(line.substr(0, colon));
    std::istringstream value_stream(line.substr(colon + 1));
    long long value = 0;
    if (!(value_stream >> value)) continue;
    values[key] = value;
  }
  return values;
}

namespace {

std::optional<long long> read_cgroup_value(const std::string& filename) {
  const auto dir = cgroup_v2_dir();
  if (!dir) return std::nullopt;
  const auto text = read_text_file(*dir + "/" + filename);
  if (!text || text->empty()) return std::nullopt;
  return parse_ll(trim(*text));
}

}  // namespace

std::optional<CgroupMemoryInfo> read_cgroup_memory() {
  const auto dir = cgroup_v2_dir();
  if (!dir) return std::nullopt;
  CgroupMemoryInfo info;
  if (const auto text = read_text_file(*dir + "/memory.max")) {
    info.max_raw = *text;
    if (!text->empty() && *text == "max") {
      info.max_unlimited = true;
    } else if (const auto value = parse_ll(trim(*text))) {
      info.max_bytes = *value;
    }
  }
  info.high_bytes = read_cgroup_value("memory.high");
  info.low_bytes = read_cgroup_value("memory.low");
  info.min_bytes = read_cgroup_value("memory.min");
  info.current_bytes = read_cgroup_value("memory.current");
  info.swap_high_bytes = read_cgroup_value("memory.swap.high");
  if (const auto text = read_text_file(*dir + "/memory.swap.max")) {
    info.swap_max_raw = *text;
    if (!text->empty() && *text == "max") {
      info.swap_max_unlimited = true;
    } else if (const auto value = parse_ll(trim(*text))) {
      info.swap_max_bytes = *value;
    }
  }
  info.swap_current_bytes = read_cgroup_value("memory.swap.current");
  if (!info.max_raw && !info.high_bytes && !info.current_bytes &&
      !info.swap_max_bytes) {
    return std::nullopt;
  }
  return info;
}

std::map<std::string, long long> read_cgroup_memory_stat() {
  std::map<std::string, long long> values;
  const auto dir = cgroup_v2_dir();
  if (!dir) return values;
  const auto text = read_text_file(*dir + "/memory.stat");
  if (!text) return values;
  std::istringstream lines(*text);
  std::string line;
  while (std::getline(lines, line)) {
    std::istringstream row(line);
    std::string key;
    long long value = 0;
    if (!(row >> key >> value)) continue;
    values[key] = value;
  }
  return values;
}

namespace {

std::map<std::string, long long> read_cgroup_key_value_file(
    const std::string& filename) {
  std::map<std::string, long long> values;
  const auto dir = cgroup_v2_dir();
  if (!dir) return values;
  const auto text = read_text_file(*dir + "/" + filename);
  if (!text) return values;
  std::istringstream lines(*text);
  std::string line;
  while (std::getline(lines, line)) {
    std::istringstream row(line);
    std::string key;
    long long value = 0;
    if (!(row >> key >> value)) continue;
    values[key] = value;
  }
  return values;
}

}  // namespace

std::map<std::string, long long> read_cgroup_memory_events() {
  return read_cgroup_key_value_file("memory.events");
}

std::map<std::string, long long> read_cgroup_memory_events_local() {
  return read_cgroup_key_value_file("memory.events.local");
}

std::optional<MemoryPressureSample> read_memory_pressure() {
  return parse_pressure_file("/proc/pressure/memory");
}

std::optional<MemoryPressureSample> read_cgroup_memory_pressure() {
  const auto dir = cgroup_v2_dir();
  if (!dir) return std::nullopt;
  return parse_pressure_file(*dir + "/memory.pressure");
}

std::vector<MemoryAccessAttributes> read_memory_access_attributes() {
  std::vector<MemoryAccessAttributes> result;
  for (int node : read_numa_online_nodes()) {
    auto attrs = read_node_access_attributes(node);
    if (attrs.read_bandwidth_mib_per_second || attrs.read_latency_ns ||
        attrs.write_bandwidth_mib_per_second || attrs.write_latency_ns ||
        !attrs.initiators.empty()) {
      result.push_back(std::move(attrs));
    }
  }
  return result;
}

std::map<int, std::vector<MemorySideCacheLevel>> read_memory_side_caches() {
  std::map<int, std::vector<MemorySideCacheLevel>> result;
  for (int node : read_numa_online_nodes()) {
    const std::string base = "/sys/devices/system/node/node" + std::to_string(node) +
                             "/memory_side_cache";
    if (!path_exists(base)) continue;
    std::vector<MemorySideCacheLevel> levels;
    for (const auto& entry : list_directory(base)) {
      if (entry.rfind("index", 0) != 0) continue;
      MemorySideCacheLevel level;
      level.index = entry;
      const std::string level_base = base + "/" + entry;
      level.size_bytes = read_optional_integer(level_base + "/size");
      level.line_size_bytes = read_optional_integer(level_base + "/line_size");
      level.indexing = read_optional_integer(level_base + "/indexing");
      level.write_policy = read_optional_integer(level_base + "/write_policy");
      levels.push_back(std::move(level));
    }
    if (!levels.empty()) result[node] = std::move(levels);
  }
  return result;
}

std::optional<ThpInfo> read_thp_info() {
  ThpInfo info;
  info.enabled = selected_bracket_value(
      "/sys/kernel/mm/transparent_hugepage/enabled");
  info.defrag = selected_bracket_value(
      "/sys/kernel/mm/transparent_hugepage/defrag");
  info.shmem_enabled = selected_bracket_value(
      "/sys/kernel/mm/transparent_hugepage/shmem_enabled");
  if (info.enabled.empty() && info.defrag.empty() && info.shmem_enabled.empty()) {
    return std::nullopt;
  }
  return info;
}

std::vector<ZoneWatermarkInfo> read_zone_watermarks(long long page_bytes) {
  std::vector<ZoneWatermarkInfo> result;
  std::ifstream in("/proc/zoneinfo");
  if (!in) return result;
  std::string line;
  ZoneWatermarkInfo* current = nullptr;
  while (std::getline(in, line)) {
    if (line.rfind("Node ", 0) == 0 && line.find("zone") != std::string::npos) {
      std::istringstream row(line);
      std::string node_word;
      int node_id = -1;
      std::string comma;
      std::string zone_word;
      std::string zone_name;
      if (!(row >> node_word >> node_id >> comma >> zone_word >> zone_name)) {
        current = nullptr;
        continue;
      }
      (void)comma;
      result.push_back({});
      current = &result.back();
      current->node = "node" + std::to_string(node_id);
      current->zone = zone_name;
      continue;
    }
    if (current == nullptr) continue;
    std::istringstream row(line);
    std::string key;
    long long pages = 0;
    if (!(row >> key >> pages)) continue;
    if (key != "min" && key != "low" && key != "high") continue;
    if (pages < 0 || page_bytes <= 0) continue;
    const long long bytes = pages * page_bytes;
    if (key == "min") current->min_bytes = bytes;
    else if (key == "low") current->low_bytes = bytes;
    else current->high_bytes = bytes;
  }
  result.erase(std::remove_if(result.begin(), result.end(),
                              [](const ZoneWatermarkInfo& info) {
                                return !info.min_bytes && !info.low_bytes &&
                                       !info.high_bytes;
                              }),
               result.end());
  return result;
}

std::vector<HugepagePoolInfo> read_global_hugepage_pools() {
  std::vector<HugepagePoolInfo> result;
  const std::string base = "/sys/kernel/mm/hugepages";
  if (path_exists(base)) {
    for (const auto& entry : list_directory(base)) {
      constexpr const char* kPrefix = "hugepages-";
      if (entry.rfind(kPrefix, 0) != 0 || entry.size() <= 11) continue;
      if (entry.substr(entry.size() - 2) != "kB") continue;
      const auto size = parse_ll(entry.substr(10, entry.size() - 12));
      if (!size || *size <= 0) continue;
      HugepagePoolInfo pool;
      pool.page_size_kb = *size;
      const std::string pool_base = base + "/" + entry;
      pool.total_pages = read_optional_integer(pool_base + "/nr_hugepages");
      pool.free_pages = read_optional_integer(pool_base + "/free_hugepages");
      pool.reserved_pages = read_optional_integer(pool_base + "/resv_hugepages");
      pool.surplus_pages = read_optional_integer(pool_base + "/surplus_hugepages");
      if (pool.total_pages || pool.free_pages || pool.reserved_pages ||
          pool.surplus_pages) {
        result.push_back(std::move(pool));
      }
    }
  }
  if (!result.empty()) {
    std::sort(result.begin(), result.end(),
              [](const HugepagePoolInfo& a, const HugepagePoolInfo& b) {
                return a.page_size_kb < b.page_size_kb;
              });
    return result;
  }
  const auto meminfo = read_proc_meminfo();
  const auto size_kb = meminfo.find("Hugepagesize");
  if (size_kb == meminfo.end() || size_kb->second <= 0) return result;
  HugepagePoolInfo pool;
  pool.page_size_kb = size_kb->second;
  if (const auto it = meminfo.find("HugePages_Total"); it != meminfo.end()) {
    pool.total_pages = it->second;
  }
  if (const auto it = meminfo.find("HugePages_Free"); it != meminfo.end()) {
    pool.free_pages = it->second;
  }
  if (const auto it = meminfo.find("HugePages_Rsvd"); it != meminfo.end()) {
    pool.reserved_pages = it->second;
  }
  if (const auto it = meminfo.find("HugePages_Surp"); it != meminfo.end()) {
    pool.surplus_pages = it->second;
  }
  result.push_back(std::move(pool));
  return result;
}

std::optional<MemoryOomPolicyInfo> read_memory_oom_policy() {
  MemoryOomPolicyInfo info;
  if (const auto dir = cgroup_v2_dir()) {
    if (const auto text = read_text_file(*dir + "/memory.oom.group")) {
      info.cgroup_oom_group_raw = *text;
      if (const auto value = parse_ll(trim(*text))) info.cgroup_oom_group = *value;
    }
  }
  info.overcommit_memory = read_optional_integer("/proc/sys/vm/overcommit_memory");
  info.panic_on_oom = read_optional_integer("/proc/sys/vm/panic_on_oom");
  info.oom_kill_allocating_task =
      read_optional_integer("/proc/sys/vm/oom_kill_allocating_task");
  if (!info.cgroup_oom_group_raw && !info.overcommit_memory && !info.panic_on_oom &&
      !info.oom_kill_allocating_task) {
    return std::nullopt;
  }
  return info;
}

std::vector<CxlMemoryEntry> read_cxl_memory_entries() {
  std::vector<CxlMemoryEntry> result;
  const std::string base = "/sys/bus/cxl/devices";
  if (!path_exists(base)) return result;
  for (const auto& entry : list_directory(base)) {
    std::string kind;
    if (entry.rfind("region", 0) == 0) kind = "region";
    else if (entry.rfind("mem", 0) == 0) kind = "memdev";
    else continue;
    const std::string entry_base = base + "/" + entry;
    CxlMemoryEntry row;
    row.kind = kind;
    row.name = entry;
    row.size_bytes = read_optional_integer(entry_base + "/size");
    row.ram_size_bytes = read_optional_integer(entry_base + "/ram_size");
    row.pmem_size_bytes = read_optional_integer(entry_base + "/pmem_size");
    if (const auto value = read_optional_integer(entry_base + "/numa_node")) {
      row.numa_node = static_cast<int>(*value);
    }
    if (const auto value = read_optional_integer(entry_base + "/interleave_ways")) {
      row.interleave_ways = static_cast<int>(*value);
    }
    if (const auto value =
            read_optional_integer(entry_base + "/interleave_granularity")) {
      row.interleave_granularity = static_cast<int>(*value);
    }
    int targets = 0;
    for (const auto& child : list_directory(entry_base)) {
      if (child.rfind("target", 0) == 0) ++targets;
    }
    if (targets > 0) row.target_count = targets;
    if (row.size_bytes || row.ram_size_bytes || row.pmem_size_bytes || row.numa_node ||
        row.interleave_ways || row.interleave_granularity || row.target_count) {
      result.push_back(std::move(row));
    }
  }
  std::sort(result.begin(), result.end(),
            [](const CxlMemoryEntry& a, const CxlMemoryEntry& b) {
              if (a.kind != b.kind) return a.kind < b.kind;
              return a.name < b.name;
            });
  return result;
}

std::optional<std::vector<DimmInfo>> parse_smbios_memory_devices(
    const std::vector<unsigned char>& data) {
  if (data.size() < 4) return std::nullopt;

  std::vector<DimmInfo> devices;
  size_t offset = 0;
  while (offset + 4 <= data.size()) {
    const unsigned char type = data[offset];
    const unsigned char length = data[offset + 1];
    if (type == 127) break;
    if (length < 4 || offset + length > data.size()) break;

    // Skip the string set at the end of the formatted structure.
    size_t strings_start = offset + length;
    if (strings_start + 1 < data.size() && data[strings_start] == 0 &&
        data[strings_start + 1] == 0) {
      strings_start += 2;
    } else {
      size_t p = strings_start;
      while (p < data.size() && data[p] != 0) {
        while (p < data.size() && data[p] != 0) ++p;
        if (p < data.size()) ++p;
      }
      if (p < data.size() && data[p] == 0) ++p;
      strings_start = p;
    }
    const size_t next_offset = strings_start;

    if (type == 17 && length >= 0x15) {
      DimmInfo dimm;
      const uint16_t data_width = le16(data, offset + 0x0A);
      const uint16_t size_raw = le16(data, offset + 0x0C);
      if (data_width != 0xFFFF) dimm.data_width_bits = data_width;
      if (length > 0x12) {
        dimm.device_type_id = data[offset + 0x12];
        dimm.device_type_name = memory_type_name(dimm.device_type_id);
      }
      if (length >= 0x17) {
        const uint16_t speed = le16(data, offset + 0x15);
        if (speed != 0 && speed != 0xFFFF) dimm.speed_mtps = speed;
      }
      if (size_raw == 0) {
        // Empty slot.
      } else if (size_raw == 0xFFFF) {
        // Unknown size; keep row without size_bytes.
      } else if (size_raw == 0x7FFF && length >= 0x20) {
        const uint32_t extended = le32(data, offset + 0x1C);
        if (extended != 0 && extended != 0xFFFFFFFFU) {
          dimm.size_bytes = static_cast<long long>(extended) * 1024LL * 1024LL;
        }
      } else if ((size_raw & 0x8000U) != 0) {
        dimm.size_bytes = static_cast<long long>(size_raw & 0x7FFFU) * 1024LL;
      } else {
        dimm.size_bytes = static_cast<long long>(size_raw) * 1024LL * 1024LL;
      }
      if (length >= 0x22) {
        const uint16_t configured_speed = le16(data, offset + 0x20);
        if (configured_speed != 0 && configured_speed != 0xFFFF) {
          dimm.configured_speed_mtps = configured_speed;
        }
      }
      if (length >= 0x29) dimm.memory_technology = data[offset + 0x28];
      if (length >= 0x44) {
        const uint64_t non_volatile = le64(data, offset + 0x34);
        const uint64_t volatile_size = le64(data, offset + 0x3C);
        if (non_volatile != 0 && non_volatile != UINT64_MAX) {
          dimm.non_volatile_size_bytes = static_cast<long long>(non_volatile);
        }
        if (volatile_size != 0 && volatile_size != UINT64_MAX) {
          dimm.volatile_size_bytes = static_cast<long long>(volatile_size);
        }
      }
      if (size_raw != 0) devices.push_back(std::move(dimm));
    }
    if (next_offset <= offset) break;
    offset = next_offset;
  }
  if (devices.empty()) return std::nullopt;
  return devices;
}

std::optional<std::vector<DimmInfo>> read_smbios_memory_devices() {
  std::ifstream in("/sys/firmware/dmi/tables/DMI", std::ios::binary);
  if (!in) return std::nullopt;
  std::vector<unsigned char> data((std::istreambuf_iterator<char>(in)),
                                  std::istreambuf_iterator<char>());
  return parse_smbios_memory_devices(data);
}

std::optional<int> parse_smbios_memory_channel_count(
    const std::vector<unsigned char>& data) {
  if (data.size() < 4) return std::nullopt;
  int total_channels = 0;
  int populated_channels = 0;
  size_t offset = 0;
  while (offset + 4 <= data.size()) {
    const unsigned char type = data[offset];
    const unsigned char length = data[offset + 1];
    if (type == 127) break;
    if (length < 4 || offset + length > data.size()) break;
    if (type == 37) {
      ++total_channels;
      if (length >= 0x07 && data[offset + 0x06] > 0) ++populated_channels;
    }
    size_t p = offset + length;
    if (p + 1 < data.size() && data[p] == 0 && data[p + 1] == 0) {
      p += 2;
    } else {
      while (p < data.size() && data[p] != 0) {
        while (p < data.size() && data[p] != 0) ++p;
        if (p < data.size()) ++p;
      }
      if (p < data.size() && data[p] == 0) ++p;
    }
    if (p <= offset) break;
    offset = p;
  }
  const int channels = populated_channels > 0 ? populated_channels : total_channels;
  if (channels <= 0) return std::nullopt;
  return channels;
}

std::optional<int> read_smbios_memory_channel_count() {
  std::ifstream in("/sys/firmware/dmi/tables/DMI", std::ios::binary);
  if (!in) return std::nullopt;
  std::vector<unsigned char> data((std::istreambuf_iterator<char>(in)),
                                  std::istreambuf_iterator<char>());
  return parse_smbios_memory_channel_count(data);
}

std::map<int, std::map<std::string, long long>> read_numa_node_stats() {
  std::map<int, std::map<std::string, long long>> result;
  for (int node : read_numa_online_nodes()) {
    std::ifstream in("/sys/devices/system/node/node" + std::to_string(node) +
                     "/numastat");
    if (!in) continue;
    std::map<std::string, long long> stats;
    std::string line;
    while (std::getline(in, line)) {
      std::istringstream row(line);
      std::string key;
      long long value = 0;
      if (!(row >> key >> value)) continue;
      stats[key] = value;
    }
    if (!stats.empty()) result[node] = std::move(stats);
  }
  return result;
}

std::optional<std::map<int, long long>> read_process_numa_maps_pages() {
  std::ifstream in("/proc/self/numa_maps");
  if (!in) return std::nullopt;
  std::map<int, long long> pages;
  std::string line;
  while (std::getline(in, line)) {
    std::istringstream row(line);
    std::string token;
    while (row >> token) {
      if (token.size() < 4 || token[0] != 'N') continue;
      const auto eq = token.find('=');
      if (eq == std::string::npos || eq <= 1) continue;
      const auto node = parse_ll(token.substr(1, eq - 1));
      const auto value = parse_ll(token.substr(eq + 1));
      if (!node || !value || *value <= 0) continue;
      pages[static_cast<int>(*node)] += *value;
    }
  }
  if (pages.empty()) return std::nullopt;
  return pages;
}

std::map<std::string, std::map<std::string, long long>>
read_cgroup_memory_numa_stat() {
  std::map<std::string, std::map<std::string, long long>> result;
  const auto dir = cgroup_v2_dir();
  if (!dir) return result;
  const auto text = read_text_file(*dir + "/memory.numa_stat");
  if (!text) return result;
  std::istringstream lines(*text);
  std::string line;
  while (std::getline(lines, line)) {
    std::istringstream row(line);
    std::string key;
    if (!(row >> key)) continue;
    std::map<std::string, long long> nodes;
    std::string token;
    while (row >> token) {
      const auto eq = token.find('=');
      if (eq == std::string::npos) continue;
      const auto value = parse_ll(token.substr(eq + 1));
      if (!value) continue;
      nodes[token.substr(0, eq)] = *value;
    }
    if (!nodes.empty()) result[key] = std::move(nodes);
  }
  return result;
}

bool bind_current_thread_memory_node(int node) {
#if defined(__linux__) && defined(SYS_set_mempolicy)
  constexpr int kMpolBind = 2;
  constexpr int kMaxNodeBits = 1024;
  if (node < 0 || node >= kMaxNodeBits) return false;
  unsigned long mask[kMaxNodeBits / (8 * sizeof(unsigned long))] = {0};
  mask[static_cast<size_t>(node) / (8 * sizeof(unsigned long))] |=
      1UL << (static_cast<size_t>(node) % (8 * sizeof(unsigned long)));
  return syscall(SYS_set_mempolicy, kMpolBind, mask, kMaxNodeBits) == 0;
#else
  (void)node;
  return false;
#endif
}

}  // namespace hwpersonal::platform::linux
