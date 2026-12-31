#include "hwpersonal/traits_parts.hpp"

#include <string>

namespace hwpersonal::traits {

void append_memory_pressure_runtime(const FactLayer& facts, JsonValue& out) {
  JsonValue pressure = JsonValue::object();
  const auto* system = trait_fact_value(facts, "memory_pressure_runtime.memory_pressure");
  if (system != nullptr && system->is_object()) {
    pressure["memory_pressure"] = *system;
    for (const char* kind : {"some", "full"}) {
      const auto it = system->find(kind);
      if (it == system->end() || !it->is_object()) continue;
      if (const auto avg = it->find("avg10"); avg != it->end() && avg->is_number()) {
        pressure[std::string(kind) + "_avg10"] = avg->get<double>();
      }
    }
  }
  if (const auto* cgroup =
          trait_fact_value(facts, "memory_pressure_runtime.cgroup_memory_pressure");
      cgroup != nullptr && cgroup->is_object()) {
    pressure["cgroup_memory_pressure"] = *cgroup;
  }
  if (!pressure.empty()) out["memory_pressure_runtime"] = std::move(pressure);
}

}  // namespace hwpersonal::traits
