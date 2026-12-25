#include "hwpersonal/traits_parts.hpp"

#include <algorithm>
#include <limits>

namespace hwpersonal::traits {
namespace {

void aggregate_number_map(const JsonValue* value, JsonValue& out, const std::string& min_key,
                          const std::string& max_key, const std::string& count_key) {
  if (value == nullptr || !value->is_object() || value->empty()) {
    return;
  }
  bool have_value = false;
  long long minimum = std::numeric_limits<long long>::max();
  long long maximum = std::numeric_limits<long long>::min();
  for (auto it = value->begin(); it != value->end(); ++it) {
    if (!it.value().is_number_integer()) {
      continue;
    }
    const long long item = it.value().get<long long>();
    minimum = std::min(minimum, item);
    maximum = std::max(maximum, item);
    have_value = true;
  }
  if (have_value) {
    out[min_key] = minimum;
    out[max_key] = maximum;
    out[count_key] = static_cast<int>(value->size());
  }
}

}  // namespace

void append_cpu_frequency(const FactLayer& facts, JsonValue& out) {
  JsonValue frequency = JsonValue::object();
  aggregate_number_map(trait_fact_value(facts, "cpu_frequency.per_cpu_max_frequency_khz"),
                       frequency, "max_frequency_khz_min", "max_frequency_khz_max",
                       "max_frequency_cpu_count");
  aggregate_number_map(trait_fact_value(facts, "cpu_frequency.base_frequency_mhz"), frequency,
                       "base_frequency_mhz_min", "base_frequency_mhz_max",
                       "base_frequency_cpu_count");
  if (!frequency.empty()) {
    out["cpu_frequency"] = std::move(frequency);
  }
}

}  // namespace hwpersonal::traits
