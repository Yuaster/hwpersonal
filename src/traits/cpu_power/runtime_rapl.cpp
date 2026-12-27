#include "hwpersonal/traits_parts.hpp"

#include <string>

namespace hwpersonal::traits {

void append_cpu_rapl_runtime(const FactLayer& facts, JsonValue& out) {
  const auto* table =
      trait_fact_value(facts, "cpu_rapl_runtime.rapl_joules_total");
  if (table == nullptr || !table->is_object() || table->empty()) {
    return;
  }
  JsonValue rapl = JsonValue::object();
  JsonValue zones = JsonValue::array();
  double total_joules = 0.0;
  for (auto it = table->begin(); it != table->end(); ++it) {
    if (!it.value().is_object()) continue;
    const auto joules_it = it.value().find("joules_total");
    if (joules_it == it.value().end() || !joules_it->is_number()) continue;
    const double joules = joules_it->get<double>();
    total_joules += joules;
    JsonValue zone = JsonValue::object();
    const auto index_it = it.value().find("index");
    if (index_it != it.value().end()) zone["index"] = *index_it;
    const auto name_it = it.value().find("name");
    if (name_it != it.value().end()) zone["name"] = *name_it;
    zone["joules_total"] = joules;
    zones.push_back(std::move(zone));
  }
  if (zones.empty()) return;
  rapl["zone_count"] = static_cast<int>(zones.size());
  rapl["total_joules"] = total_joules;
  rapl["zones"] = std::move(zones);
  out["cpu_rapl_runtime"] = std::move(rapl);
}

}  // namespace hwpersonal::traits
