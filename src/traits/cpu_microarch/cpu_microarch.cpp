#include "hwpersonal/traits_parts.hpp"

namespace hwpersonal::traits {

void append_cpu_microarch(const FactLayer& facts, JsonValue& out) {
  if (const auto* value = trait_fact_value(facts, "cpu_microarch.microarchitecture")) {
    if (!value->is_null()) {
      out["cpu_microarch"] = JsonValue::object();
      out["cpu_microarch"]["microarchitecture"] = *value;
    }
  }
}

}  // namespace hwpersonal::traits
