#include "hwpersonal/traits_parts.hpp"

namespace hwpersonal::traits {

void append_isa_arm(const FactLayer& facts, JsonValue& out) {
  JsonValue enabled = JsonValue::array();
  const std::string prefix = "isa_arm.";
  for (const Fact& fact : facts.facts) {
    if (fact.path.compare(0, prefix.size(), prefix) == 0 && fact.status == FactStatus::Ok) {
      if (fact.value.is_boolean() && fact.value.get<bool>()) {
        enabled.push_back(fact.path.substr(prefix.size()));
      }
    }
  }
  JsonValue arm = JsonValue::object();
  if (!enabled.empty()) {
    arm["enabled"] = std::move(enabled);
  }
  if (const auto* value = trait_fact_value(facts, "isa_arm.sve_vl_bytes")) {
    if (!value->is_null()) {
      arm["sve_vl_bytes"] = *value;
    }
  }
  if (const auto* value = trait_fact_value(facts, "isa_arm.sme_vl_bytes")) {
    if (!value->is_null()) {
      arm["sme_vl_bytes"] = *value;
    }
  }
  if (!arm.empty()) {
    out["isa_arm"] = std::move(arm);
  }
}

}  // namespace hwpersonal::traits
