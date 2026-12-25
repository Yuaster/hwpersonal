#include "hwpersonal/traits_parts.hpp"

namespace hwpersonal::traits {

void append_core_type(const FactLayer& facts, JsonValue& out) {
  JsonValue core_type = JsonValue::object();
  if (const auto* value = trait_fact_value(facts, "core_type.core_types")) {
    core_type["kind"] = *value;
    core_type["hybrid"] = (*value == "hybrid");
  }
  if (const auto* value = trait_fact_value(facts, "core_type.core_type_cpu_lists")) {
    if (value->is_object()) {
      core_type["lists"] = *value;
      for (auto it = value->begin(); it != value->end(); ++it) {
        if (it.value().is_array()) {
          core_type["cpu_count_" + it.key()] = static_cast<int>(it.value().size());
        }
      }
    }
  }
  if (!core_type.empty()) {
    out["core_type"] = std::move(core_type);
  }
}

}  // namespace hwpersonal::traits
