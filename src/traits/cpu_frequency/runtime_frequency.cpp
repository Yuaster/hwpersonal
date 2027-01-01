#include "hwpersonal/traits_parts.hpp"
#include "hwpersonal/utils/traits_helpers.hpp"

#include <map>
#include <set>
#include <string>

namespace hwpersonal::traits {

void append_cpu_frequency_runtime(const FactLayer& facts, JsonValue& out) {
  JsonValue frequency = JsonValue::object();
  const auto add_summary = [&](const char* metric) {
    const auto* value =
        trait_fact_value(facts, "cpu_frequency_runtime." + std::string(metric));
    JsonValue summary = traits_helpers::numeric_map_summary(value, false);
    if (!summary.empty()) frequency[metric] = std::move(summary);
  };
  add_summary("cpuinfo_current_frequency_khz");
  add_summary("cpuinfo_average_frequency_khz");
  add_summary("cpuinfo_min_frequency_khz");
  add_summary("cpuinfo_max_frequency_khz");
  add_summary("scaling_current_frequency_khz");
  add_summary("scaling_min_frequency_khz");
  add_summary("scaling_max_frequency_khz");

  std::map<std::string, int> governor_counts;
  if (const auto* governors =
          trait_fact_value(facts, "cpu_frequency_runtime.scaling_governor");
      governors != nullptr && governors->is_object()) {
    for (auto it = governors->begin(); it != governors->end(); ++it) {
      if (it.value().is_string()) ++governor_counts[it.value().get<std::string>()];
    }
  }
  if (!governor_counts.empty()) {
    JsonValue counts = JsonValue::object();
    for (const auto& [name, count] : governor_counts) counts[name] = count;
    frequency["governor_counts"] = std::move(counts);
  }

  std::set<std::string> available;
  if (const auto* governors = trait_fact_value(
          facts, "cpu_frequency_runtime.scaling_available_governors");
      governors != nullptr && governors->is_object()) {
    for (auto it = governors->begin(); it != governors->end(); ++it) {
      if (!it.value().is_array()) continue;
      for (const auto& item : it.value()) {
        if (item.is_string()) available.insert(item.get<std::string>());
      }
    }
  }
  if (!available.empty()) {
    frequency["available_governors"] =
        traits_helpers::sorted_string_array(available);
  }
  out["cpu_frequency_runtime"] = std::move(frequency);
}

}  // namespace hwpersonal::traits
