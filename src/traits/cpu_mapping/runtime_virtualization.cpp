#include "hwpersonal/traits_parts.hpp"
#include "hwpersonal/utils/traits_helpers.hpp"

namespace hwpersonal::traits {

void append_cpu_virtualization_runtime(const FactLayer& facts, JsonValue& out) {
  JsonValue virtualization = JsonValue::object();
  traits_helpers::copy_trait_fields(
      facts, virtualization, "cpu_virtualization_runtime",
      {"vcpu_count", "visible_online_cpu_count", "overcommit_ratio", "steal_percent",
       "sample_window_ms"});
  if (const auto* mask =
          trait_fact_value(facts, "cpu_virtualization_runtime.allowed_cpu_mask");
      mask != nullptr && mask->is_array()) {
    virtualization["allowed_cpu_count"] = static_cast<int>(mask->size());
  }
  if (!virtualization.empty()) {
    out["cpu_virtualization_runtime"] = std::move(virtualization);
  }
}

}  // namespace hwpersonal::traits
