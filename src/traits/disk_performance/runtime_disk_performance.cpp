#include "hwpersonal/traits_parts.hpp"

namespace hwpersonal::traits {

void append_disk_performance_runtime(const FactLayer& facts, JsonValue& out) {
  const auto* value = trait_fact_value(facts, "disk_performance_runtime.disk_performance");
  if (value == nullptr || value->is_null()) return;
  JsonValue performance = JsonValue::object();
  performance["disk_performance"] = *value;
  out["disk_performance_runtime"] = std::move(performance);
}

}  // namespace hwpersonal::traits
