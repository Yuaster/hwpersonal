#include "hwpersonal/traits_parts.hpp"

namespace hwpersonal::traits {

void append_isa_x86(const FactLayer& facts, JsonValue& out) {
  JsonValue enabled = JsonValue::array();
  const std::string prefix = "isa_x86.";
  for (const Fact& fact : facts.facts) {
    if (fact.path.compare(0, prefix.size(), prefix) == 0 && fact.status == FactStatus::Ok &&
        fact.value.is_boolean() && fact.value.get<bool>()) {
      enabled.push_back(fact.path.substr(prefix.size()));
    }
  }
  if (!enabled.empty()) {
    out["isa_x86"] = JsonValue::object({{"enabled", std::move(enabled)}});
  }
}

}  // namespace hwpersonal::traits
