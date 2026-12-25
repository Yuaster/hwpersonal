#include "hwpersonal/traits_parts.hpp"

namespace hwpersonal::traits {

void append_cpu_cores(const FactLayer& facts, JsonValue& out) {
  JsonValue cores = JsonValue::object();
  if (const auto* value = trait_fact_value(facts, "cpu_cores.physical_cores")) {
    cores["physical_cores"] = *value;
  }
  if (const auto* value = trait_fact_value(facts, "cpu_cores.logical_cpus")) {
    cores["logical_cpus"] = *value;
  }
  for (const char* key : {"online_cpu_list", "possible_cpu_list", "present_cpu_list",
                          "offline_cpu_list"}) {
    if (const auto* value = trait_fact_value(facts, std::string("cpu_cores.") + key)) {
      cores[key] = *value;
    }
  }
  if (!cores.empty()) {
    out["cpu_cores"] = std::move(cores);
  }
}

}  // namespace hwpersonal::traits
