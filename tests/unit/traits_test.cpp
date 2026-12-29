#include <string>

#include <nlohmann/json.hpp>

#include "hwpersonal/config.hpp"
#include "hwpersonal/dispatch.hpp"
#include "hwpersonal/traits.hpp"

int main() {
  hwpersonal::CollectionConfig config;
  if (!config.load("config/collectors.json")) {
    return 1;
  }
  hwpersonal::FactDispatchBus bus(config);
  const auto result = bus.dispatch();
  if (!result.errors.empty() || !result.validation_errors.empty()) {
    return 2;
  }
  const auto traits = hwpersonal::build_traits_layer(result.facts);
  if (traits.data.empty() || !traits.data.contains("cpu_arch") ||
      !traits.data.contains("cpu_cores") || !traits.data.contains("cache_l3") ||
      !traits.data.contains("cpu_mapping") || !traits.data.contains("disk_devices")) {
    return 3;
  }
  if (traits.source_facts.facts.size() != result.facts.facts.size()) {
    return 7;
  }
  if (!traits.data["cpu_arch"].contains("isa_architecture") ||
      !traits.data["cpu_cores"].contains("physical_cores") ||
      !traits.data["cache_l3"].contains("total_size_bytes")) {
    return 4;
  }
  if (!traits.data.contains("cache_l1") || !traits.data.contains("numa") ||
      !traits.data.contains("cpu_capability") ||
      !traits.data["cpu_capability"].contains("data_types") ||
      !traits.data["cpu_capability"].contains("theoretical_peak") ||
      !traits.data["numa"].contains("numa_distance_matrix") ||
      !traits.data["cache_l3"].contains("cache_id") ||
      !traits.data["cpu_mapping"].contains("topology_summary") ||
      !traits.data["cpu_microarch"].contains("microarchitecture") ||
      !traits.data["cpu_microarch"].contains("vector_registers")) {
    return 8;
  }
  nlohmann::json parsed;
  try {
    parsed = nlohmann::json::parse(hwpersonal::traits_to_json(traits));
  } catch (const nlohmann::json::exception&) {
    return 5;
  }
  if (!parsed.contains("traits") || !parsed.contains("facts") ||
      parsed["observed_at"] != result.facts.observed_at) {
    return 6;
  }
  return 0;
}
