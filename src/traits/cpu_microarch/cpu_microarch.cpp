#include "hwpersonal/traits_parts.hpp"

namespace hwpersonal::traits {

void append_cpu_microarch(const FactLayer& facts, JsonValue& out) {
  JsonValue microarch = JsonValue::object();
  for (const char* metric : {"vendor", "microarchitecture", "family", "model", "stepping"}) {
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
