#pragma once

#include <string>
#include <vector>

#include "hwpersonal/fact.hpp"
#include "hwpersonal/topology.hpp"

namespace hwpersonal {

struct TopologyDispatchResult {
  TopologyLayer topology;
  std::string json;
  std::vector<std::string> errors;
};

// Independent dispatch bus for projecting a static FactLayer into an
// hwloc-style nested CPU/cache/NUMA topology tree.
class TopologyDispatchBus {
 public:
  TopologyDispatchResult dispatch(const FactLayer& facts) const;
  TopologyDispatchResult dispatch_from_file(const std::string& facts_path) const;
};

bool save_topology_layer_file(const TopologyLayer& topology,
                              const std::string& path,
                              std::string* error = nullptr);

}  // namespace hwpersonal
