#include <string>

#include <nlohmann/json.hpp>

#include "hwpersonal/config.hpp"
#include "hwpersonal/dispatch.hpp"
#include "hwpersonal/topology_dispatch.hpp"

int main() {
  hwpersonal::CollectionConfig config;
  if (!config.load("config/collectors.json")) {
    return 1;
  }
  hwpersonal::FactDispatchBus facts_bus(config);
  const auto facts_result = facts_bus.dispatch();
  if (!facts_result.errors.empty() || !facts_result.validation_errors.empty()) {
    return 2;
  }

  hwpersonal::TopologyDispatchBus topology_bus;
  const auto topology_result = topology_bus.dispatch(facts_result.facts);
  if (!topology_result.errors.empty()) {
    return 3;
  }
  if (topology_result.topology.root.type != "Machine" ||
      topology_result.topology.root.cpuset.empty() ||
      topology_result.topology.root.children.empty()) {
    return 4;
  }
  const auto& package = topology_result.topology.root.children.front();
  if (package.type != "Package" || package.children.empty()) {
    return 5;
  }
  const auto& first_level = package.children.front();
  if (first_level.type != "Die" && first_level.type != "Cluster" &&
      first_level.type != "Core") {
    return 6;
  }
  if (topology_result.topology.root.memory_children.empty()) {
    return 7;
  }
  const auto* disk_devices = facts_result.facts.find("disk_devices.devices");
  if (disk_devices != nullptr && disk_devices->status == hwpersonal::FactStatus::Ok &&
      disk_devices->value.is_array() && !disk_devices->value.empty() &&
      topology_result.topology.root.storage_children.empty()) {
    return 11;
  }

  nlohmann::json parsed;
  try {
    parsed = nlohmann::json::parse(topology_result.json);
  } catch (const nlohmann::json::exception&) {
    return 8;
  }
  if (!parsed.contains("topology") || !parsed.contains("observed_at") ||
      parsed["topology"]["type"] != "Machine") {
    return 9;
  }

  hwpersonal::FactLayer empty;
  const auto missing = topology_bus.dispatch(empty);
  if (missing.errors.empty()) {
    return 10;
  }
  return 0;
}
