#include "hwpersonal/traits_parts.hpp"

namespace hwpersonal::traits {

void append_smt(const FactLayer& facts, JsonValue& out) {
  JsonValue smt = JsonValue::object();
  if (const auto* value = trait_fact_value(facts, "smt.smt_active")) {
    smt["smt_active"] = *value;
  }
  if (const auto* value = trait_fact_value(facts, "smt.threads_per_core")) {
    smt["threads_per_core"] = *value;
  }
  if (!smt.empty()) {
    out["smt"] = std::move(smt);
  }
}

}  // namespace hwpersonal::traits
