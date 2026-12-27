#include "hwpersonal/traits_parts.hpp"

#include <string>

namespace hwpersonal::traits {

void append_cpu_softirqs_runtime(const FactLayer& facts, JsonValue& out) {
  const auto* table =
      trait_fact_value(facts, "cpu_softirqs_runtime.softirqs_functions_total");
  if (table == nullptr || !table->is_object() || table->empty()) {
    return;
  }
  JsonValue traits = JsonValue::object();
  JsonValue per_cpu_total = JsonValue::object();
  JsonValue type_totals = JsonValue::object();
  double total = 0.0;
  int cpu_count = 0;
  for (auto cpu_it = table->begin(); cpu_it != table->end(); ++cpu_it) {
    if (!cpu_it.value().is_object()) continue;
    ++cpu_count;
    double cpu_total = 0.0;
    for (auto type_it = cpu_it.value().begin(); type_it != cpu_it.value().end();
         ++type_it) {
      if (!type_it.value().is_number()) continue;
      const double count = type_it.value().get<double>();
      cpu_total += count;
      total += count;
      const auto existing = type_totals.find(type_it.key());
      if (existing == type_totals.end()) {
        type_totals[type_it.key()] = count;
      } else {
        *existing = existing->get<double>() + count;
      }
    }
    per_cpu_total[cpu_it.key()] = cpu_total;
  }
  traits["cpu_count"] = cpu_count;
  traits["total"] = total;
  if (!per_cpu_total.empty()) traits["per_cpu_total"] = std::move(per_cpu_total);
  if (!type_totals.empty()) traits["type_totals"] = std::move(type_totals);
  out["cpu_softirqs_runtime"] = std::move(traits);
}

}  // namespace hwpersonal::traits
