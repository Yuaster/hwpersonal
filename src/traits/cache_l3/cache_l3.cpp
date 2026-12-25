#include "hwpersonal/traits_parts.hpp"

namespace hwpersonal::traits {

void append_cache_l3(const FactLayer& facts, JsonValue& out) {
  JsonValue cache = JsonValue::object();
  if (const auto* value = trait_fact_value(facts, "cache_l3.total_size_bytes")) {
    cache["total_size_bytes"] = *value;
  }
  if (const auto* value = trait_fact_value(facts, "cache_l3.instance_count")) {
    cache["instance_count"] = *value;
  }
  if (const auto* value = trait_fact_value(facts, "cache_l3.size_bytes_per_slice")) {
    cache["size_bytes_per_slice"] = *value;
  }
  if (const auto* value = trait_fact_value(facts, "cache_l3.ways")) {
    cache["ways"] = *value;
  }
  if (const auto* value = trait_fact_value(facts, "cache_l3.sets")) {
    cache["sets"] = *value;
  }
  for (const char* key : {"shared_cpu_list", "cache_id", "inclusive"}) {
    if (const auto* value = trait_fact_value(facts, std::string("cache_l3.") + key)) {
      cache[key] = *value;
    }
  }
  if (!cache.empty()) {
    out["cache_l3"] = std::move(cache);
  }
}

}  // namespace hwpersonal::traits
