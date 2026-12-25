#include "hwpersonal/traits_parts.hpp"

namespace hwpersonal::traits {

void append_cache_other(const FactLayer& facts, JsonValue& out) {
  if (const auto* value = trait_fact_value(facts, "cache_other.line_bytes")) {
    out["cache_other"] = JsonValue::object({{"line_bytes", *value}});
  }
}

}  // namespace hwpersonal::traits
