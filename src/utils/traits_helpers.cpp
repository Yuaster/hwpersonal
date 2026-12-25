#include "hwpersonal/utils/traits_helpers.hpp"

namespace hwpersonal::traits_helpers {

void append_cache_trait(const FactLayer& facts,
                        JsonValue& out,
                        const std::string& collector,
                        bool include_l3_totals) {
  JsonValue cache = JsonValue::object();
  const auto copy = [&](const char* key) {
    if (const auto* value =
            trait_fact_value(facts, collector + "." + std::string(key))) {
      cache[key] = *value;
    }
  };

  if (include_l3_totals) {
    copy("total_size_bytes");
    copy("instance_count");
    copy("size_bytes_per_slice");
  } else {
    copy("size_bytes");
    if (const auto* value = trait_fact_value(facts, collector + ".size_bytes");
        value != nullptr && value->is_array()) {
      cache["instance_count"] = static_cast<int>(value->size());
    }
  }
  copy("ways");
  copy("sets");
  copy("shared_cpu_list");
  copy("cache_id");
  copy("inclusive");

  if (!cache.empty()) {
    out[collector] = std::move(cache);
  }
}

}  // namespace hwpersonal::traits_helpers
