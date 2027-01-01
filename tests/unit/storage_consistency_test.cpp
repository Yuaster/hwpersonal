#include <string>

#include <nlohmann/json.hpp>

#include "hwpersonal/fact.hpp"
#include "hwpersonal/topology.hpp"
#include "hwpersonal/traits.hpp"

int main() {
  hwpersonal::FactLayer facts;
  facts.version = "0.1";
  facts.observed_at = "2026-01-01T00:00:00Z";

  hwpersonal::JsonValue mapping = hwpersonal::JsonValue::array();
  hwpersonal::JsonValue cpu = hwpersonal::JsonValue::object();
  cpu["cpu"] = 0;
  cpu["package"] = 0;
  cpu["die"] = 0;
  cpu["core"] = 0;
  mapping.push_back(cpu);
  hwpersonal::add_fact(facts.facts, "cpu_mapping", "logical_to_physical",
                       mapping, "count", hwpersonal::FactStatus::Ok, "test");

  hwpersonal::JsonValue devices = hwpersonal::JsonValue::array();
  auto add_device = [&](const char* name, const char* type, const char* controller,
                        const char* transport, bool rotational, int numa_node,
                        long long capacity, const char* parent = nullptr) {
    hwpersonal::JsonValue row = hwpersonal::JsonValue::object();
    row["name"] = name;
    row["device_type"] = type;
    row["controller"] = controller;
    if (transport != nullptr) row["transport"] = transport;
    row["rotational"] = rotational;
    row["numa_node"] = numa_node;
    row["capacity_bytes"] = capacity;
    if (parent != nullptr) row["parent"] = parent;
    devices.push_back(std::move(row));
  };
  add_device("sda", "disk", "sata", "sata", true, 0, 1000);
  add_device("nvme0n1", "disk", "nvme0", "nvme", false, 1, 2000);
  add_device("dm-0", "dm", "block", nullptr, false, -1, 5000);
  add_device("md0", "md", "block", nullptr, false, -1, 7000);
  add_device("sda1", "partition", "block", nullptr, false, -1, 900, "sda");
  hwpersonal::add_fact(facts.facts, "disk_devices", "devices", devices,
                       "object", hwpersonal::FactStatus::Ok, "test");

  std::vector<std::string> errors;
  const auto topology = hwpersonal::build_topology_layer(facts, &errors);
  if (!errors.empty() || topology.root.storage_children.empty()) return 1;
  const auto& storage = topology.root.storage_children.front();
  if (storage.attributes.value("disk_count", -1) != 2 ||
      storage.attributes.value("partition_count", -1) != 1 ||
      storage.attributes.value("dm_count", -1) != 1 ||
      storage.attributes.value("md_count", -1) != 1 ||
      storage.attributes.value("total_capacity_bytes", -1LL) != 3000LL ||
      storage.attributes.value("dm_capacity_bytes", -1LL) != 5000LL ||
      storage.attributes.value("md_capacity_bytes", -1LL) != 7000LL) {
    return 2;
  }

  int disk_nodes = 0;
  int logical_nodes = 0;
  long long disk_node_capacity = 0;
  long long dm_node_capacity = 0;
  long long md_node_capacity = 0;
  for (const auto& controller : storage.children) {
    if (controller.type != "Controller") return 5;
    for (const auto& device : controller.children) {
      if (device.type == "Disk") {
        ++disk_nodes;
        disk_node_capacity += device.attributes.value("capacity_bytes", 0LL);
      } else if (device.type == "LogicalDevice") {
        ++logical_nodes;
        const std::string device_type =
            device.attributes.value("device_type", std::string());
        if (device_type == "dm") {
          dm_node_capacity += device.attributes.value("capacity_bytes", 0LL);
        } else if (device_type == "md") {
          md_node_capacity += device.attributes.value("capacity_bytes", 0LL);
        } else {
          return 6;
        }
      } else {
        return 7;
      }
    }
  }
  if (disk_nodes != 2 || logical_nodes != 2 || disk_node_capacity != 3000LL ||
      dm_node_capacity != 5000LL || md_node_capacity != 7000LL) {
    return 8;
  }

  const auto traits = hwpersonal::build_traits_layer(facts);
  const auto it = traits.data.find("disk_devices");
  if (it == traits.data.end()) return 3;
  if (it->value("disk_count", -1) != 2 ||
      it->value("partition_count", -1) != 1 ||
      it->value("dm_count", -1) != 1 ||
      it->value("md_count", -1) != 1 ||
      it->value("total_capacity_bytes", -1LL) != 3000LL ||
      it->value("dm_capacity_bytes", -1LL) != 5000LL ||
      it->value("md_capacity_bytes", -1LL) != 7000LL) {
    return 4;
  }
  return 0;
}
