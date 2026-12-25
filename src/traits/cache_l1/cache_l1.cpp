#include "hwpersonal/traits_parts.hpp"

namespace hwpersonal::traits {

void append_cache_l1(const FactLayer& facts, JsonValue& out) {
  JsonValue cache = JsonValue::object();
  if (const auto* value = trait_fact_value(facts, "cache_l1.size_bytes")) {
    cache["size_bytes"] = *value;
    if (value->is_array()) {
      cache["instance_count"] = static_cast<int>(value->size());
    }
  }
  if (const auto* value = trait_fact_value(facts, "cache_l1.ways")) {
    cache["ways"] = *value;
  }
  if (const auto* value = trait_fact_value(facts, "cache_l1.sets")) {
    cache["sets"] = *value;
  }
  for (const char* key : {"shared_cpu_list", "cache_id", "inclusive"}) {
    if (const auto* value = trait_fact_value(facts, std::string("cache_l1.") + key)) {
      cache[key] = *value;
    }
  }
  if (!cache.empty()) {
    out["cache_l1"] = std::move(cache);
  }
}

}  // namespace hwpersonal::traits
