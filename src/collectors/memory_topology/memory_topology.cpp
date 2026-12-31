/*
 * Static heterogeneous-memory topology facts. Sysfs access-coordinate and
 * memory-side-cache readers follow open-mpi/hwloc 2.16.0
 * hwloc/topology-linux.c (BSD-3-Clause; see docs/licenses/hwloc-COPYING).
 * Optional CXL region/memdev facts read /sys/bus/cxl/devices directly without
 * linking libcxl.
 */

#include "hwpersonal/collectors.hpp"

#include <algorithm>
#include <limits>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "hwpersonal/platform/linux/memory.hpp"
#include "hwpersonal/platform/linux/numa.hpp"

namespace hwpersonal {
namespace {

JsonValue optional_number(const std::optional<long long>& value) {
  return value ? JsonValue(*value) : JsonValue(nullptr);
}

JsonValue int_list_json(const std::vector<int>& values) {
  JsonValue array = JsonValue::array();
  for (int value : values) array.push_back(value);
  return array;
}

JsonValue build_cxl_entries() {
  const auto entries = platform::linux::read_cxl_memory_entries();
  if (entries.empty()) return JsonValue();
  JsonValue rows = JsonValue::array();
  for (const auto& entry : entries) {
    JsonValue row = JsonValue::object();
    row["kind"] = entry.kind;
    row["name"] = entry.name;
    if (entry.size_bytes) row["size_bytes"] = *entry.size_bytes;
    if (entry.ram_size_bytes) row["ram_size_bytes"] = *entry.ram_size_bytes;
    if (entry.pmem_size_bytes) row["pmem_size_bytes"] = *entry.pmem_size_bytes;
    if (entry.numa_node) row["numa_node"] = *entry.numa_node;
    if (entry.interleave_ways) row["interleave_ways"] = *entry.interleave_ways;
    if (entry.interleave_granularity) {
      row["interleave_granularity"] = *entry.interleave_granularity;
    }
    if (entry.target_count) row["target_count"] = *entry.target_count;
    rows.push_back(std::move(row));
  }
  return rows;
}

JsonValue build_memory_tiers(
    const std::vector<platform::linux::MemoryAccessAttributes>& attrs,
    const std::map<int, long long>& node_capacity_bytes,
    const std::map<int, std::vector<platform::linux::MemorySideCacheLevel>>& side_caches) {
  struct Entry {
    int node = -1;
    std::optional<long long> read_bandwidth;
    std::optional<long long> write_bandwidth;
    std::optional<long long> read_latency;
    std::optional<long long> write_latency;
    std::vector<int> initiators;
  };
  std::vector<Entry> entries;
  for (const auto& item : attrs) {
    if (!item.read_bandwidth_mib_per_second && !item.write_bandwidth_mib_per_second &&
        !item.read_latency_ns && !item.write_latency_ns) {
      continue;
    }
    entries.push_back({item.node, item.read_bandwidth_mib_per_second,
                       item.write_bandwidth_mib_per_second, item.read_latency_ns,
                       item.write_latency_ns, item.initiators});
  }
  if (entries.empty()) return JsonValue::object();
  const auto bandwidth_key = [](const Entry& entry) {
    return entry.read_bandwidth.value_or(entry.write_bandwidth.value_or(-1));
  };
  const auto latency_key = [](const Entry& entry) {
    return entry.read_latency.value_or(entry.write_latency.value_or(
        std::numeric_limits<long long>::max()));
  };
  std::sort(entries.begin(), entries.end(), [&](const Entry& a, const Entry& b) {
    const long long abw = bandwidth_key(a);
    const long long bbw = bandwidth_key(b);
    if (abw != bbw) return abw > bbw;
    const long long alat = latency_key(a);
    const long long blat = latency_key(b);
    if (alat != blat) return alat < blat;
    return a.node < b.node;
  });

  JsonValue tiers = JsonValue::array();
  int tier_index = 0;
  for (size_t i = 0; i < entries.size();) {
    size_t j = i + 1;
    while (j < entries.size() &&
           entries[j].read_bandwidth == entries[i].read_bandwidth &&
           entries[j].write_bandwidth == entries[i].write_bandwidth &&
           entries[j].read_latency == entries[i].read_latency &&
           entries[j].write_latency == entries[i].write_latency) {
      ++j;
    }
    JsonValue tier = JsonValue::object();
    tier["tier"] = tier_index++;
    JsonValue nodes = JsonValue::array();
    long long capacity_bytes = 0;
    bool has_capacity = false;
    long long cache_bytes = 0;
    bool has_cache = false;
    std::set<int> initiators;
    double bandwidth_sum = 0.0;
    int bandwidth_count = 0;
    double latency_sum = 0.0;
    int latency_count = 0;
    std::optional<long long> read_bw;
    std::optional<long long> write_bw;
    std::optional<long long> read_lat;
    std::optional<long long> write_lat;
    for (size_t k = i; k < j; ++k) {
      const auto& entry = entries[k];
      nodes.push_back(entry.node);
      if (const auto cap = node_capacity_bytes.find(entry.node);
          cap != node_capacity_bytes.end() && cap->second > 0) {
        capacity_bytes += cap->second;
        has_capacity = true;
      }
      if (const auto cache = side_caches.find(entry.node); cache != side_caches.end()) {
        for (const auto& level : cache->second) {
          if (level.size_bytes) {
            cache_bytes += *level.size_bytes;
            has_cache = true;
          }
        }
      }
      initiators.insert(entry.initiators.begin(), entry.initiators.end());
      if (entry.read_bandwidth) {
        read_bw = entry.read_bandwidth;
        bandwidth_sum += static_cast<double>(*entry.read_bandwidth);
        ++bandwidth_count;
      }
      if (entry.write_bandwidth) {
        write_bw = entry.write_bandwidth;
        bandwidth_sum += static_cast<double>(*entry.write_bandwidth);
        ++bandwidth_count;
      }
      if (entry.read_latency) {
        read_lat = entry.read_latency;
        latency_sum += static_cast<double>(*entry.read_latency);
        ++latency_count;
      }
      if (entry.write_latency) {
        write_lat = entry.write_latency;
        latency_sum += static_cast<double>(*entry.write_latency);
        ++latency_count;
      }
    }
    tier["nodes"] = std::move(nodes);
    tier["node_count"] = static_cast<int>(j - i);
    if (has_capacity) tier["capacity_bytes"] = capacity_bytes;
    if (has_cache) tier["memory_side_cache_bytes"] = cache_bytes;
    tier["initiators"] = int_list_json(std::vector<int>(initiators.begin(), initiators.end()));
    tier["read_bandwidth_mib_per_second"] = optional_number(read_bw);
    tier["write_bandwidth_mib_per_second"] = optional_number(write_bw);
    tier["read_latency_ns"] = optional_number(read_lat);
    tier["write_latency_ns"] = optional_number(write_lat);
    if (bandwidth_count > 0) {
      const double mib_per_second = bandwidth_sum / bandwidth_count;
      tier["bandwidth_gbps"] = mib_per_second * 1.048576 / 1000.0;
    }
    if (latency_count > 0) tier["latency_ns"] = latency_sum / latency_count;
    tiers.push_back(std::move(tier));
    i = j;
  }
  JsonValue result = JsonValue::object();
  result["method"] = "derived:sysfs_access_attributes";
  result["source"] = "declared:sysfs_access_attributes";
  result["tiers"] = std::move(tiers);
  return result;
}

}  // namespace

MemoryTopologyCollector::MemoryTopologyCollector()
    : CollectorBase("memory_topology") {}

FactList MemoryTopologyCollector::run(const CollectionConfig& config) const {
  FactList facts;
  const bool need_access =
      config.enabled("memory_topology", "memory_access_attributes");
  const bool need_cache = config.enabled("memory_topology", "memory_side_cache");
  const bool need_tiers = config.enabled("memory_topology", "memory_tiers");
  const bool need_cxl = config.enabled("memory_topology", "cxl_devices");
  if (!need_access && !need_cache && !need_tiers && !need_cxl) return facts;

  const auto attrs = platform::linux::read_memory_access_attributes();
  const char* access_source =
      "sysfs:/sys/devices/system/node/node*/access*/initiators";

  if (need_access) {
    if (attrs.empty()) {
      add_fact(facts, "memory_topology", "memory_access_attributes", nullptr, "table",
               FactStatus::NotAvailable, access_source);
    } else {
      JsonValue table = JsonValue::object();
      for (const auto& item : attrs) {
        JsonValue row = JsonValue::object();
        row["node"] = item.node;
        if (item.access_class >= 0) row["access_class"] = item.access_class;
        row["initiators"] = int_list_json(item.initiators);
        row["read_bandwidth_mib_per_second"] =
            optional_number(item.read_bandwidth_mib_per_second);
        row["read_latency_ns"] = optional_number(item.read_latency_ns);
        row["write_bandwidth_mib_per_second"] =
            optional_number(item.write_bandwidth_mib_per_second);
        row["write_latency_ns"] = optional_number(item.write_latency_ns);
        table["node" + std::to_string(item.node)] = std::move(row);
      }
      add_fact(facts, "memory_topology", "memory_access_attributes", std::move(table),
               "table", FactStatus::Ok, access_source);
    }
  }

  const auto caches = platform::linux::read_memory_side_caches();
  if (need_cache) {
    const char* cache_source =
        "sysfs:/sys/devices/system/node/node*/memory_side_cache";
    if (caches.empty()) {
      add_fact(facts, "memory_topology", "memory_side_cache", nullptr, "table",
               FactStatus::NotAvailable, cache_source);
    } else {
      JsonValue table = JsonValue::object();
      for (const auto& [node, levels] : caches) {
        JsonValue node_row = JsonValue::object();
        for (const auto& level : levels) {
          JsonValue row = JsonValue::object();
          if (level.size_bytes) row["size_bytes"] = *level.size_bytes;
          if (level.line_size_bytes) row["line_size_bytes"] = *level.line_size_bytes;
          if (level.indexing) row["indexing"] = *level.indexing;
          if (level.write_policy) row["write_policy"] = *level.write_policy;
          node_row[level.index] = std::move(row);
        }
        table["node" + std::to_string(node)] = std::move(node_row);
      }
      add_fact(facts, "memory_topology", "memory_side_cache", std::move(table),
               "table", FactStatus::Ok, cache_source);
    }
  }

  if (need_tiers) {
    std::map<int, long long> node_capacity_bytes;
    for (const auto& node : platform::linux::read_numa_nodes()) {
      if (node.memory.total_bytes > 0) {
        node_capacity_bytes[node.node] = node.memory.total_bytes;
      }
    }
    JsonValue tiers = build_memory_tiers(attrs, node_capacity_bytes, caches);
    if (!tiers.empty()) {
      add_fact(facts, "memory_topology", "memory_tiers", std::move(tiers), "table",
               FactStatus::Ok, "derived:sysfs_access_attributes");
    } else {
      add_fact(facts, "memory_topology", "memory_tiers", nullptr, "table",
               FactStatus::NotAvailable, "derived:sysfs_access_attributes");
    }
  }

  if (need_cxl) {
    JsonValue cxl = build_cxl_entries();
    if (!cxl.is_null()) {
      add_fact(facts, "memory_topology", "cxl_devices", std::move(cxl), "table",
               FactStatus::Ok, "sysfs:/sys/bus/cxl/devices");
    } else {
      add_fact(facts, "memory_topology", "cxl_devices", nullptr, "table",
               FactStatus::NotAvailable, "sysfs:/sys/bus/cxl/devices");
    }
  }
  return facts;
}

}  // namespace hwpersonal
