#include "hwpersonal/traits_parts.hpp"
#include "hwpersonal/utils/traits_helpers.hpp"

#include <string>

namespace hwpersonal::traits {

void append_cpu_resctrl_runtime(const FactLayer& facts, JsonValue& out) {
  JsonValue resctrl = JsonValue::object();
  if (const auto* occupancy =
          trait_fact_value(facts, "cpu_resctrl_runtime.resctrl_llc_occupancy_bytes");
      occupancy != nullptr && occupancy->is_object()) {
    JsonValue summary = traits_helpers::numeric_map_summary(occupancy, true);
    if (!summary.empty()) {
      resctrl["llc_occupancy_bytes"] = std::move(summary);
    }
  }
  if (const auto* bandwidth = trait_fact_value(
          facts, "cpu_resctrl_runtime.resctrl_memory_bandwidth_bytes_total");
      bandwidth != nullptr && bandwidth->is_object()) {
    int domains = 0;
    double total_bytes = 0.0;
    double local_bytes = 0.0;
    bool have_total = false;
    bool have_local = false;
    for (auto it = bandwidth->begin(); it != bandwidth->end(); ++it) {
      if (!it.value().is_object()) continue;
      ++domains;
      if (const auto total_it = it.value().find("total_bytes");
          total_it != it.value().end() && total_it->is_number()) {
        total_bytes += total_it->get<double>();
        have_total = true;
      }
      if (const auto local_it = it.value().find("local_bytes");
          local_it != it.value().end() && local_it->is_number()) {
        local_bytes += local_it->get<double>();
        have_local = true;
      }
    }
    if (domains > 0) {
      JsonValue memory = JsonValue::object();
      memory["domain_count"] = domains;
      if (have_total) memory["total_bytes"] = total_bytes;
      if (have_local) memory["local_bytes"] = local_bytes;
      resctrl["memory_bandwidth_bytes"] = std::move(memory);
    }
  }
  if (!resctrl.empty()) {
    out["cpu_resctrl_runtime"] = std::move(resctrl);
  }
}

}  // namespace hwpersonal::traits
