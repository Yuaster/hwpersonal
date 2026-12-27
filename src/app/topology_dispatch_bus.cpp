#include "hwpersonal/topology_dispatch.hpp"

#include "hwpersonal/persistence.hpp"
#include "hwpersonal/utils/file_io.hpp"

namespace hwpersonal {

TopologyDispatchResult TopologyDispatchBus::dispatch(const FactLayer& facts) const {
  TopologyDispatchResult result;
  result.topology = build_topology_layer(facts, &result.errors);
  result.json = topology_to_json(result.topology);
  return result;
}

TopologyDispatchResult TopologyDispatchBus::dispatch_from_file(
    const std::string& facts_path) const {
  std::string error;
  const auto facts = load_fact_layer_file(facts_path, &error);
  if (!facts) {
    TopologyDispatchResult result;
    result.topology.version = "0.1";
    result.topology.observed_at = utc_timestamp_now();
    result.errors.push_back(error.empty() ? "failed to load facts file" : error);
    result.json = topology_to_json(result.topology);
    return result;
  }
  return dispatch(*facts);
}

bool save_topology_layer_file(const TopologyLayer& topology,
                              const std::string& path,
                              std::string* error) {
  return utils::write_text_file(path, topology_to_json(topology), "topology file",
                                error);
}

}  // namespace hwpersonal
