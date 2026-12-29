#pragma once

#include <string>
#include <vector>

#include "hwpersonal/fact.hpp"

namespace hwpersonal {

// hwloc-style topology object projected from static CPU facts. CPU hierarchy
// is represented by children (Machine -> Package -> Die -> Cluster -> Core ->
// PU); cache objects and NUMA memory objects are attached separately to the
// smallest containing ancestor / machine root respectively.
struct TopologyObject {
  std::string type;
  int os_index = -1;
  std::vector<int> cpuset;
  std::vector<int> nodeset;
  JsonValue attributes = JsonValue::object();
  std::vector<TopologyObject> children;
  std::vector<TopologyObject> caches;
  std::vector<TopologyObject> memory_children;
  std::vector<TopologyObject> storage_children;
};

struct TopologyLayer {
  std::string version = "0.1";
  std::string observed_at;
  TopologyObject root;
};

JsonValue topology_object_to_json(const TopologyObject& object);
JsonValue topology_layer_to_json_value(const TopologyLayer& layer);
std::string topology_to_json(const TopologyLayer& layer);

// Builds the CPU topology tree from a static FactLayer. Missing optional
// sections (caches/NUMA/attributes) are tolerated; missing
// cpu_mapping.logical_to_physical returns an empty root type and error text.
TopologyLayer build_topology_layer(const FactLayer& facts, std::vector<std::string>* errors = nullptr);

}  // namespace hwpersonal
