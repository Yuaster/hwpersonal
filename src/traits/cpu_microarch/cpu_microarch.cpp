#include "hwpersonal/traits_parts.hpp"

namespace hwpersonal::traits {

void append_cpu_microarch(const FactLayer& facts, JsonValue& out) {
  JsonValue microarch = JsonValue::object();
  for (const char* metric : {"vendor", "brand_string", "microarchitecture", "family", "model",
                             "stepping", "arm_implementer", "arm_part", "arm_variant",
                             "arm_revision", "arm_midr"}) {
    if (const auto* value = trait_fact_value(facts, std::string("cpu_microarch.") + metric)) {
      if (!value->is_null()) {
        microarch[metric] = *value;
      }
    }
  }
  if (!microarch.empty()) {
    out["cpu_microarch"] = std::move(microarch);
  }
}

}  // namespace hwpersonal::traits
