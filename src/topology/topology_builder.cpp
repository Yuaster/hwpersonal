#include "hwpersonal/topology.hpp"

#include <algorithm>
#include <cstdint>
#include <functional>
#include <map>
#include <set>
#include <string>
#include <tuple>
#include <vector>

#include "hwpersonal/utils/disk_summary.hpp"
#include "hwpersonal/utils/json_helpers.hpp"

namespace hwpersonal {
namespace {

struct CpuRecord {
  int cpu = -1;
  int package = -1;
  int die = -1;
  int core = -1;
  int cluster = -1;
  long long capacity = -1;
};

const JsonValue* fact_value(const FactLayer& facts, const std::string& path) {
  const Fact* fact = facts.find(path);
  if (fact == nullptr || fact->status != FactStatus::Ok || fact->value.is_null()) {
    return nullptr;
  }
  return &fact->value;
}

int json_int(const JsonValue& value, const char* key, int fallback = -1) {
  if (!value.is_object()) {
    return fallback;
  }
  const auto it = value.find(key);
  if (it == value.end() || !it->is_number_integer()) {
    return fallback;
  }
  return it->get<int>();
}

long long json_long_long(const JsonValue& value, const char* key, long long fallback = -1) {
  if (!value.is_object()) {
    return fallback;
  }
  const auto it = value.find(key);
  if (it == value.end() || !it->is_number_integer()) {
    return fallback;
  }
  return it->get<long long>();
}

std::vector<int> parse_int_array(const JsonValue& value) {
  std::vector<int> result;
  if (!value.is_array()) {
    return result;
  }
  for (const auto& item : value) {
    if (item.is_number_integer()) {
      result.push_back(item.get<int>());
    }
  }
  std::sort(result.begin(), result.end());
  result.erase(std::unique(result.begin(), result.end()), result.end());
  return result;
}

std::vector<int> parse_cpu_set(const JsonValue& value, const char* key) {
  if (!value.is_object()) {
    return {};
  }
  const auto it = value.find(key);
  if (it == value.end()) {
    return {};
  }
  return parse_int_array(*it);
}

bool contains_all(const std::vector<int>& parent, const std::vector<int>& child) {
  if (child.empty()) {
    return false;
  }
  for (int cpu : child) {
    if (std::find(parent.begin(), parent.end(), cpu) == parent.end()) {
      return false;
    }
  }
  return true;
}

std::vector<int> unique_cpus(const std::vector<CpuRecord>& records) {
  std::vector<int> cpus;
  for (const auto& record : records) {
    cpus.push_back(record.cpu);
  }
  std::sort(cpus.begin(), cpus.end());
  cpus.erase(std::unique(cpus.begin(), cpus.end()), cpus.end());
  return cpus;
}

int count_unique_cores(const std::vector<CpuRecord>& records) {
  std::set<std::tuple<int, int, int>> cores;
  for (const auto& record : records) {
    cores.insert({record.package, record.die, record.core});
  }
  return static_cast<int>(cores.size());
}

int count_unique_dies(const std::vector<CpuRecord>& records) {
  std::set<int> dies;
  for (const auto& record : records) {
    if (record.die >= 0) dies.insert(record.die);
  }
  return static_cast<int>(dies.size());
}

int count_unique_clusters(const std::vector<CpuRecord>& records) {
  std::set<int> clusters;
  for (const auto& record : records) {
    if (record.cluster >= 0) clusters.insert(record.cluster);
  }
  return static_cast<int>(clusters.size());
}

bool any_nonnegative(const std::vector<CpuRecord>& records,
                     int CpuRecord::*member) {
  for (const auto& record : records) {
    if (record.*member >= 0) {
      return true;
    }
  }
  return false;
}

void copy_fact_value(const FactLayer& facts,
                     const std::string& path,
                     const std::string& attribute_name,
                     JsonValue& attributes) {
  if (const auto* value = fact_value(facts, path)) {
    attributes[attribute_name] = *value;
  }
}

void copy_core_detail(const FactLayer& facts,
                      const std::tuple<int, int, int>& key,
                      JsonValue& attributes) {
  const auto* details = fact_value(facts, "cpu_mapping.per_core_details");
  if (details == nullptr || !details->is_array()) {
    return;
  }
  for (const auto& row : *details) {
    if (!row.is_object()) continue;
    const auto row_key = std::make_tuple(json_int(row, "package"), json_int(row, "die"),
                                         json_int(row, "core"));
    if (row_key != key) continue;
    for (const char* field : {"threads_per_core", "capacity", "microarchitecture",
                              "core_type", "max_frequency_khz", "base_frequency_mhz"}) {
      const auto it = row.find(field);
      if (it != row.end() && !it->is_null()) {
        attributes[field] = *it;
      }
    }
    break;
  }
}

TopologyObject make_pu(const CpuRecord& record) {
  TopologyObject pu;
  pu.type = "PU";
  pu.os_index = record.cpu;
  pu.cpuset = {record.cpu};
  if (record.capacity >= 0) {
    pu.attributes["capacity"] = record.capacity;
  }
  return pu;
}

std::vector<TopologyObject> build_cpu_level(const std::vector<CpuRecord>& records,
                                            int level,
                                            const FactLayer& facts) {
  // level 0: Die, level 1: Cluster, level 2: Core.
  if (records.empty()) {
    return {};
  }
  if (level == 0) {
    if (!any_nonnegative(records, &CpuRecord::die)) {
      return build_cpu_level(records, 1, facts);
    }
    std::map<int, std::vector<CpuRecord>> groups;
    for (const auto& record : records) groups[record.die].push_back(record);
    std::vector<TopologyObject> nodes;
    for (const auto& [die, group] : groups) {
      TopologyObject node;
      node.type = "Die";
      node.os_index = die;
      node.cpuset = unique_cpus(group);
      node.attributes["logical_cpus"] = static_cast<int>(node.cpuset.size());
      node.attributes["physical_cores"] = count_unique_cores(group);
      node.attributes["cluster_count"] = count_unique_clusters(group);
      node.children = build_cpu_level(group, 1, facts);
      nodes.push_back(std::move(node));
    }
    return nodes;
  }
  if (level == 1) {
    if (!any_nonnegative(records, &CpuRecord::cluster)) {
      return build_cpu_level(records, 2, facts);
    }
    std::map<int, std::vector<CpuRecord>> groups;
    for (const auto& record : records) groups[record.cluster].push_back(record);
    std::vector<TopologyObject> nodes;
    for (const auto& [cluster, group] : groups) {
      TopologyObject node;
      node.type = "Cluster";
      node.os_index = cluster;
      node.cpuset = unique_cpus(group);
      node.attributes["logical_cpus"] = static_cast<int>(node.cpuset.size());
      node.attributes["physical_cores"] = count_unique_cores(group);
      node.children = build_cpu_level(group, 2, facts);
      nodes.push_back(std::move(node));
    }
    return nodes;
  }

  std::map<int, std::vector<CpuRecord>> groups;
  for (const auto& record : records) {
    const int core_key = record.core >= 0 ? record.core : record.cpu;
    groups[core_key].push_back(record);
  }
  std::vector<TopologyObject> nodes;
  for (const auto& [core, group] : groups) {
    TopologyObject node;
    node.type = "Core";
    node.os_index = core;
    node.cpuset = unique_cpus(group);
    const auto key = std::make_tuple(group.front().package, group.front().die, core);
    copy_core_detail(facts, key, node.attributes);
    node.attributes["threads_per_core"] = static_cast<int>(node.cpuset.size());
    for (const auto& record : group) {
      node.children.push_back(make_pu(record));
    }
    nodes.push_back(std::move(node));
  }
  return nodes;
}

bool attach_cache(TopologyObject& node, TopologyObject cache) {
  for (auto& child : node.children) {
    if (contains_all(child.cpuset, cache.cpuset) && attach_cache(child, cache)) {
      return true;
    }
  }
  if (contains_all(node.cpuset, cache.cpuset)) {
    node.caches.push_back(std::move(cache));
    return true;
  }
  return false;
}

void sort_caches(TopologyObject& node) {
  std::sort(node.caches.begin(), node.caches.end(),
            [](const TopologyObject& left, const TopologyObject& right) {
              const auto level = [](const TopologyObject& cache) {
                const auto it = cache.attributes.find("level");
                return it != cache.attributes.end() && it->is_number_integer()
                           ? it->get<int>()
                           : 0;
              };
              if (level(left) != level(right)) return level(left) < level(right);
              const auto type = [](const TopologyObject& cache) {
                const auto it = cache.attributes.find("type");
                return it != cache.attributes.end() && it->is_string()
                           ? it->get<std::string>()
                           : std::string();
              };
              return type(left) < type(right);
            });
  for (auto& child : node.children) sort_caches(child);
}

void attach_caches_from_facts(const FactLayer& facts, TopologyObject& root) {
  const struct CacheSpec {
    const char* collector;
    int level;
    const char* type;
    const char* size_field;
  } specs[] = {
      {"cache_l1", 1, "Data", "size_bytes"},
      {"cache_l2", 2, "Unified", "size_bytes"},
      {"cache_l3", 3, "Unified", "size_bytes_per_slice"},
  };

  for (const auto& spec : specs) {
    const std::string prefix = std::string(spec.collector) + ".";
    const auto* shared = fact_value(facts, prefix + "shared_cpu_list");
    if (shared == nullptr || !shared->is_array() || shared->empty()) {
      continue;
    }
    const auto* sizes = fact_value(facts, prefix + spec.size_field);
    const auto* ways = fact_value(facts, prefix + "ways");
    const auto* sets = fact_value(facts, prefix + "sets");
    const auto* lines = fact_value(facts, prefix + "line_bytes");
    const auto* ids = fact_value(facts, prefix + "cache_id");
    const auto* inclusive = fact_value(facts, prefix + "inclusive");

    const auto at = [](const JsonValue* array, size_t index) -> const JsonValue* {
      if (array == nullptr || !array->is_array() || index >= array->size()) {
        return nullptr;
      }
      const auto& value = (*array)[index];
      return value.is_null() ? nullptr : &value;
    };

    for (size_t i = 0; i < shared->size(); ++i) {
      const auto cpuset = parse_int_array((*shared)[i]);
      if (cpuset.empty()) continue;

      TopologyObject cache;
      cache.type = "Cache";
      cache.cpuset = cpuset;
      cache.attributes["level"] = spec.level;
      cache.attributes["type"] = spec.type;

      if (const auto* value = at(sizes, i); value && value->is_number_integer()) {
        cache.attributes["size_bytes"] = value->get<long long>();
      }
      if (const auto* value = at(ways, i); value && value->is_number_integer()) {
        cache.attributes["ways"] = value->get<long long>();
      }
      if (const auto* value = at(sets, i); value && value->is_number_integer()) {
        cache.attributes["sets"] = value->get<long long>();
      }
      if (const auto* value = at(lines, i); value && value->is_number_integer()) {
        cache.attributes["line_bytes"] = value->get<long long>();
      }
      if (const auto* value = at(ids, i); value && value->is_number_integer()) {
        cache.os_index = value->get<int>();
        cache.attributes["cache_id"] = *value;
      }
      if (const auto* value = at(inclusive, i); value && value->is_boolean()) {
        cache.attributes["inclusive"] = *value;
      }
      attach_cache(root, std::move(cache));
    }
  }
  sort_caches(root);
}

std::vector<TopologyObject> build_storage_children(const FactLayer& facts) {
  const auto* devices = fact_value(facts, "disk_devices.devices");
  if (devices == nullptr || !devices->is_array() || devices->empty()) return {};

  const auto summary = utils::summarize_disk_devices(devices);

  struct ControllerGroup {
    std::string name;
    std::vector<const JsonValue*> disks;
  };
  std::map<std::string, ControllerGroup> controllers;
  std::map<std::string, std::vector<const JsonValue*>> partition_rows;

  for (const auto& row : *devices) {
    if (!row.is_object()) continue;
    const auto name_it = row.find("name");
    const auto type_it = row.find("device_type");
    if (name_it == row.end() || !name_it->is_string() || type_it == row.end() ||
        !type_it->is_string()) {
      continue;
    }
    const std::string name = name_it->get<std::string>();
    const std::string device_type = type_it->get<std::string>();
    if (device_type == "partition") {
      const auto parent_it = row.find("parent");
      if (parent_it != row.end() && parent_it->is_string()) {
        partition_rows[parent_it->get<std::string>()].push_back(&row);
      }
      continue;
    }
    std::string controller = "block";
    const auto controller_it = row.find("controller");
    if (controller_it != row.end() && controller_it->is_string() &&
        !controller_it->get<std::string>().empty()) {
      controller = controller_it->get<std::string>();
    }
    controllers[controller].name = controller;
    controllers[controller].disks.push_back(&row);
  }
  if (controllers.empty()) return {};

  TopologyObject storage;
  storage.type = "Storage";
  storage.os_index = 0;
  storage.attributes["controller_count"] = static_cast<int>(controllers.size());
  storage.attributes["disk_count"] = summary.disk_count;
  storage.attributes["partition_count"] = summary.partition_count;
  storage.attributes["dm_count"] = summary.dm_count;
  storage.attributes["md_count"] = summary.md_count;
  storage.attributes["total_capacity_bytes"] = summary.total_capacity_bytes;
  storage.attributes["dm_capacity_bytes"] = summary.dm_capacity_bytes;
  storage.attributes["md_capacity_bytes"] = summary.md_capacity_bytes;

  int controller_index = 0;
  int device_index = 0;
  int partition_index = 0;
  for (const auto& [controller_name, group] : controllers) {
    (void)controller_name;
    TopologyObject controller;
    controller.type = "Controller";
    controller.os_index = controller_index++;
    controller.attributes["name"] = group.name;
    int group_disk_count = 0;
    int group_dm_count = 0;
    int group_md_count = 0;
    for (const auto* row : group.disks) {
      const auto type_it = row->find("device_type");
      if (type_it == row->end() || !type_it->is_string()) continue;
      const std::string type = type_it->get<std::string>();
      if (type == "disk") {
        ++group_disk_count;
      } else if (type == "dm") {
        ++group_dm_count;
      } else if (type == "md") {
        ++group_md_count;
      }
    }
    controller.attributes["disk_count"] = group_disk_count;
    controller.attributes["dm_count"] = group_dm_count;
    controller.attributes["md_count"] = group_md_count;
    if (!group.disks.empty()) {
      const auto& first = *group.disks.front();
      for (const char* field : {"transport", "pci_address", "numa_node",
                                "pcie_link_speed", "pcie_link_width"}) {
        const auto it = first.find(field);
        if (it != first.end() && !it->is_null()) controller.attributes[field] = *it;
      }
    }
    for (const auto* device_row : group.disks) {
      const auto type_it = device_row->find("device_type");
      const std::string device_type =
          type_it != device_row->end() && type_it->is_string()
              ? type_it->get<std::string>()
              : std::string();
      TopologyObject device;
      device.type = (device_type == "dm" || device_type == "md")
                        ? "LogicalDevice"
                        : "Disk";
      device.os_index = device_index++;
      device.attributes = *device_row;
      const auto name_it = device_row->find("name");
      const std::string device_name =
          name_it != device_row->end() && name_it->is_string()
              ? name_it->get<std::string>()
              : std::string();
      const auto parts_it = partition_rows.find(device_name);
      if (parts_it != partition_rows.end()) {
        for (const auto* part_row : parts_it->second) {
          TopologyObject part;
          part.type = "Partition";
          const auto part_number = part_row->find("partition_number");
          part.os_index =
              (part_number != part_row->end() && part_number->is_number_integer())
                  ? part_number->get<int>()
                  : partition_index;
          ++partition_index;
          part.attributes = *part_row;
          device.children.push_back(std::move(part));
        }
      }
      controller.children.push_back(std::move(device));
    }
    storage.children.push_back(std::move(controller));
  }
  std::vector<TopologyObject> result;
  result.push_back(std::move(storage));
  return result;
}

std::vector<TopologyObject> build_memory_children(const FactLayer& facts,
                                                  const TopologyObject& root) {
  std::vector<TopologyObject> nodes;
  const auto* access_attributes =
      fact_value(facts, "memory_topology.memory_access_attributes");
  const auto* side_caches = fact_value(facts, "memory_topology.memory_side_cache");
  const auto* tiers = fact_value(facts, "memory_topology.memory_tiers");
  auto enrich_memory_node = [&](TopologyObject& node) {
    const std::string key = "node" + std::to_string(node.os_index);
    if (access_attributes != nullptr && access_attributes->is_object()) {
      const auto it = access_attributes->find(key);
      if (it != access_attributes->end() && !it->is_null()) {
        node.attributes["memory_access_attributes"] = *it;
      }
    }
    if (side_caches != nullptr && side_caches->is_object()) {
      const auto it = side_caches->find(key);
      if (it != side_caches->end() && !it->is_null()) {
        node.attributes["memory_side_cache"] = *it;
      }
    }
    if (tiers != nullptr && tiers->is_object()) {
      const auto tier_list = tiers->find("tiers");
      if (tier_list != tiers->end() && tier_list->is_array()) {
        for (const auto& tier : *tier_list) {
          if (!tier.is_object()) continue;
          const auto tier_id = tier.find("tier");
          const auto tier_nodes = tier.find("nodes");
          if (tier_id == tier.end() || tier_nodes == tier.end() ||
              !tier_id->is_number_integer() || !tier_nodes->is_array()) {
            continue;
          }
          bool contains = false;
          for (const auto& item : *tier_nodes) {
            if (item.is_number_integer() && item.get<int>() == node.os_index) {
              contains = true;
              break;
            }
          }
          if (contains) {
            node.attributes["memory_tier"] = *tier_id;
            break;
          }
        }
      }
    }
  };
  const auto* details = fact_value(facts, "numa.numa_node_details");
  if (details != nullptr && details->is_array()) {
    for (const auto& row : *details) {
      if (!row.is_object()) continue;
      TopologyObject node;
      node.type = "NUMANode";
      node.os_index = json_int(row, "node");
      node.cpuset = parse_cpu_set(row, "cpus");
      node.nodeset = {node.os_index};
      for (const char* field : {"cpu_count", "memory_total_kb", "distance"}) {
        const auto it = row.find(field);
        if (it != row.end() && !it->is_null()) {
          node.attributes[field] = *it;
        }
      }
      enrich_memory_node(node);
      nodes.push_back(std::move(node));
    }
  }
  if (nodes.empty()) {
    const auto* membership = fact_value(facts, "numa.numa_cpu_membership");
    if (membership != nullptr && membership->is_object()) {
      for (auto it = membership->begin(); it != membership->end(); ++it) {
        if (it.key().rfind("node", 0) != 0) continue;
        try {
          const int id = std::stoi(it.key().substr(4));
          TopologyObject node;
          node.type = "NUMANode";
          node.os_index = id;
          node.cpuset = parse_int_array(it.value());
          node.nodeset = {id};
          node.attributes["cpu_count"] = static_cast<int>(node.cpuset.size());
          enrich_memory_node(node);
          nodes.push_back(std::move(node));
        } catch (...) {
          continue;
        }
      }
    }
  }
  (void)root;
  std::sort(nodes.begin(), nodes.end(),
            [](const TopologyObject& left, const TopologyObject& right) {
              return left.os_index < right.os_index;
            });
  return nodes;
}

}  // namespace

JsonValue topology_object_to_json(const TopologyObject& object) {
  JsonValue out = JsonValue::object();
  out["type"] = object.type;
  out["os_index"] = object.os_index;
  out["cpuset"] = int_vector_to_json(object.cpuset);
  if (!object.nodeset.empty()) {
    out["nodeset"] = int_vector_to_json(object.nodeset);
  }
  if (!object.attributes.empty()) {
    out["attributes"] = object.attributes;
  }
  if (!object.children.empty()) {
    JsonValue children = JsonValue::array();
    for (const auto& child : object.children) {
      children.push_back(topology_object_to_json(child));
    }
    out["children"] = std::move(children);
  }
  if (!object.caches.empty()) {
    JsonValue caches = JsonValue::array();
    for (const auto& cache : object.caches) {
      caches.push_back(topology_object_to_json(cache));
    }
    out["caches"] = std::move(caches);
  }
  if (!object.memory_children.empty()) {
    JsonValue memory = JsonValue::array();
    for (const auto& child : object.memory_children) {
      memory.push_back(topology_object_to_json(child));
    }
    out["memory_children"] = std::move(memory);
  }
  if (!object.storage_children.empty()) {
    JsonValue storage = JsonValue::array();
    for (const auto& child : object.storage_children) {
      storage.push_back(topology_object_to_json(child));
    }
    out["storage_children"] = std::move(storage);
  }
  return out;
}

JsonValue topology_layer_to_json_value(const TopologyLayer& layer) {
  JsonValue root = JsonValue::object();
  root["version"] = layer.version;
  root["observed_at"] =
      layer.observed_at.empty() ? utc_timestamp_now() : layer.observed_at;
  root["topology"] = topology_object_to_json(layer.root);
  return root;
}

std::string topology_to_json(const TopologyLayer& layer) {
  return topology_layer_to_json_value(layer).dump(2) + "\n";
}

TopologyLayer build_topology_layer(const FactLayer& facts,
                                   std::vector<std::string>* errors) {
  TopologyLayer layer;
  layer.version = facts.version.empty() ? "0.1" : facts.version;
  layer.observed_at =
      facts.observed_at.empty() ? utc_timestamp_now() : facts.observed_at;
  layer.root.type = "Machine";
  layer.root.os_index = 0;

  const auto* mapping = fact_value(facts, "cpu_mapping.logical_to_physical");
  if (mapping == nullptr || !mapping->is_array() || mapping->empty()) {
    if (errors != nullptr) {
      errors->push_back(
          "topology requires cpu_mapping.logical_to_physical facts");
    }
    return layer;
  }

  std::vector<CpuRecord> records;
  for (const auto& row : *mapping) {
    if (!row.is_object()) continue;
    CpuRecord record;
    record.cpu = json_int(row, "cpu");
    if (record.cpu < 0) continue;
    record.package = json_int(row, "package");
    record.die = json_int(row, "die");
    record.core = json_int(row, "core");
    record.cluster = json_int(row, "cluster");
    if (const auto capacity = json_long_long(row, "capacity"); capacity >= 0) {
      record.capacity = capacity;
    }
    records.push_back(record);
  }
  if (records.empty()) {
    if (errors != nullptr) {
      errors->push_back("no valid logical CPU entries in cpu_mapping facts");
    }
    return layer;
  }
  std::sort(records.begin(), records.end(),
            [](const CpuRecord& left, const CpuRecord& right) {
              return left.cpu < right.cpu;
            });
  layer.root.cpuset = unique_cpus(records);

  JsonValue root_attributes = JsonValue::object();
  copy_fact_value(facts, "cpu_arch.isa_architecture", "isa_architecture",
                  root_attributes);
  copy_fact_value(facts, "cpu_arch.bit_width", "bit_width", root_attributes);
  copy_fact_value(facts, "cpu_arch.endianness", "endianness", root_attributes);
  copy_fact_value(facts, "cpu_cores.physical_cores", "physical_cores",
                  root_attributes);
  copy_fact_value(facts, "cpu_cores.logical_cpus", "logical_cpus", root_attributes);
  copy_fact_value(facts, "smt.smt_active", "smt_active", root_attributes);
  copy_fact_value(facts, "smt.threads_per_core", "threads_per_core", root_attributes);
  copy_fact_value(facts, "core_type.core_types", "core_types", root_attributes);
  copy_fact_value(facts, "cpu_microarch.microarchitecture", "microarchitecture",
                  root_attributes);
  copy_fact_value(facts, "cpu_mapping.allowed_cpuset", "allowed_cpuset",
                  root_attributes);
  copy_fact_value(facts, "numa.numa_node_count", "numa_node_count",
                  root_attributes);
  if (const auto* summary = fact_value(facts, "cpu_mapping.topology_summary");
      summary != nullptr && summary->is_object()) {
    for (const char* key : {"package_count", "die_count", "cluster_count"}) {
      const auto it = summary->find(key);
      if (it != summary->end() && !it->is_null()) {
        root_attributes[key] = *it;
      }
    }
  }
  if (!root_attributes.empty()) {
    layer.root.attributes = std::move(root_attributes);
  }

  std::map<int, std::vector<CpuRecord>> packages;
  for (const auto& record : records) packages[record.package].push_back(record);
  for (const auto& [package, group] : packages) {
    TopologyObject node;
    node.type = "Package";
    node.os_index = package;
    node.cpuset = unique_cpus(group);
    node.attributes["logical_cpus"] = static_cast<int>(node.cpuset.size());
    node.attributes["physical_cores"] = count_unique_cores(group);
    node.attributes["die_count"] = count_unique_dies(group);
    node.attributes["cluster_count"] = count_unique_clusters(group);
    node.children = build_cpu_level(group, 0, facts);
    layer.root.children.push_back(std::move(node));
  }

  attach_caches_from_facts(facts, layer.root);
  layer.root.memory_children = build_memory_children(facts, layer.root);
  layer.root.storage_children = build_storage_children(facts);
  return layer;
}

}  // namespace hwpersonal
