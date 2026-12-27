#include "hwpersonal/utils/traits_helpers.hpp"

#include <algorithm>
#include <exception>
#include <limits>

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
  copy("line_bytes");
  copy("shared_cpu_list");
  copy("cache_id");
  copy("inclusive");

  if (!cache.empty()) {
    out[collector] = std::move(cache);
  }
}

void copy_trait_fields(const FactLayer& facts,
                       JsonValue& out,
                       const std::string& collector,
                       std::initializer_list<const char*> metrics,
                       const std::string& output_prefix) {
  for (const char* metric : metrics) {
    const auto* value =
        trait_fact_value(facts, collector + "." + std::string(metric));
    if (value == nullptr || value->is_null()) {
      continue;
    }
    out[output_prefix + metric] = *value;
  }
}

JsonValue numeric_map_summary(const JsonValue* value, bool include_sum) {
  JsonValue summary = JsonValue::object();
  if (value == nullptr || !value->is_object()) {
    return summary;
  }
  int count = 0;
  double minimum = std::numeric_limits<double>::max();
  double maximum = -std::numeric_limits<double>::max();
  double sum = 0.0;
  for (auto it = value->begin(); it != value->end(); ++it) {
    if (!it.value().is_number()) {
      continue;
    }
    const double number = it.value().get<double>();
    minimum = std::min(minimum, number);
    maximum = std::max(maximum, number);
    sum += number;
    ++count;
  }
  if (count == 0) {
    return summary;
  }
  summary["count"] = count;
  summary["min"] = minimum;
  summary["max"] = maximum;
  summary["avg"] = sum / static_cast<double>(count);
  if (include_sum) {
    summary["sum"] = sum;
  }
  return summary;
}

JsonValue sorted_string_array(const std::set<std::string>& values) {
  JsonValue array = JsonValue::array();
  for (const auto& value : values) {
    array.push_back(value);
  }
  return array;
}

void run_trait_features(const std::vector<TraitsFeatureEntry>& features,
                        const FactLayer& facts,
                        JsonValue& out,
                        std::vector<std::string>& scheduled,
                        std::vector<std::string>& errors) {
  for (const auto& feature : features) {
    scheduled.push_back(feature.name);
    if (feature.run == nullptr) {
      errors.push_back(feature.name + ": null feature function");
      continue;
    }
    try {
      feature.run(facts, out);
    } catch (const std::exception& ex) {
      errors.push_back(feature.name + ": " + ex.what());
    } catch (...) {
      errors.push_back(feature.name + ": unknown feature error");
    }
  }
}

}  // namespace hwpersonal::traits_helpers
