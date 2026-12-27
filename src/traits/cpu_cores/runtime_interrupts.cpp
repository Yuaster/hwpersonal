#include "hwpersonal/traits_parts.hpp"

#include <string>

namespace hwpersonal::traits {

void append_cpu_interrupts_runtime(const FactLayer& facts, JsonValue& out) {
  const auto* table =
      trait_fact_value(facts, "cpu_interrupts_runtime.interrupts_total");
  if (table == nullptr || !table->is_object() || table->empty()) {
    return;
  }
  JsonValue traits = JsonValue::object();
  JsonValue per_cpu = JsonValue::object();
  double total = 0.0;
  for (auto line_it = table->begin(); line_it != table->end(); ++line_it) {
    if (!line_it.value().is_object()) continue;
    const auto per_cpu_it = line_it.value().find("per_cpu");
    if (per_cpu_it == line_it.value().end() || !per_cpu_it->is_object()) continue;
    for (auto cpu_it = per_cpu_it->begin(); cpu_it != per_cpu_it->end(); ++cpu_it) {
      if (!cpu_it.value().is_number()) continue;
      const double count = cpu_it.value().get<double>();
      total += count;
      const auto existing = per_cpu.find(cpu_it.key());
      if (existing == per_cpu.end()) {
        per_cpu[cpu_it.key()] = count;
      } else {
        *existing = existing->get<double>() + count;
      }
    }
  }
  traits["interrupt_line_count"] = static_cast<int>(table->size());
  traits["total_interrupt_count"] = total;
  if (!per_cpu.empty()) traits["per_cpu_interrupt_count"] = std::move(per_cpu);
  out["cpu_interrupts_runtime"] = std::move(traits);
}

}  // namespace hwpersonal::traits
