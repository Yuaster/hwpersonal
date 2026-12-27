#include "hwpersonal/traits_parts.hpp"
#include "hwpersonal/utils/traits_helpers.hpp"

#include <set>
#include <string>

namespace hwpersonal::traits {

void append_cpu_frequency_runtime(const FactLayer& facts, JsonValue& out) {
  JsonValue frequency = JsonValue::object();
  traits_helpers::copy_trait_fields(facts, frequency, "cpu_frequency_runtime",
                                    {"cpufreq_pstate_driver"});

  const auto add_summary = [&](const char* fact, const char* key) {
    const auto* value =
        trait_fact_value(facts, "cpu_frequency_runtime." + std::string(fact));
    JsonValue summary = traits_helpers::numeric_map_summary(value, false);
    if (!summary.empty()) {
      frequency[key] = std::move(summary);
    }
  };
  add_summary("per_cpu_current_frequency_khz", "current_frequency_khz");
  add_summary("frequency_hertz", "frequency_hz");
  add_summary("frequency_avg_hertz", "frequency_avg_hz");
  add_summary("frequency_min_hertz", "frequency_min_hz");
  add_summary("frequency_max_hertz", "frequency_max_hz");
  add_summary("scaling_frequency_hertz", "scaling_frequency_hz");
  add_summary("scaling_frequency_min_hertz", "scaling_frequency_min_hz");
  add_summary("scaling_frequency_max_hertz", "scaling_frequency_max_hz");
  add_summary("current_to_max_frequency_ratio", "current_to_max_ratio");
  add_summary("cpuinfo_frequency_hertz", "procfs_frequency_hz");

  if (const auto* governors =
          trait_fact_value(facts, "cpu_frequency_runtime.cpufreq_governor");
      governors != nullptr && governors->is_object()) {
    std::set<std::string> values;
    for (auto it = governors->begin(); it != governors->end(); ++it) {
      if (it.value().is_string()) values.insert(it.value().get<std::string>());
    }
    if (!values.empty()) frequency["governors"] = traits_helpers::sorted_string_array(values);
  }
  if (const auto* epp = trait_fact_value(facts, "cpu_frequency_runtime.cpufreq_epp");
      epp != nullptr && epp->is_object()) {
    std::set<std::string> values;
    for (auto it = epp->begin(); it != epp->end(); ++it) {
      if (it.value().is_string()) values.insert(it.value().get<std::string>());
    }
    if (!values.empty()) {
      frequency["epp_preferences"] = traits_helpers::sorted_string_array(values);
    }
  }
  if (const auto* scaling_governors =
          trait_fact_value(facts, "cpu_frequency_runtime.scaling_governor");
      scaling_governors != nullptr && scaling_governors->is_object()) {
    std::set<std::string> available;
    std::set<std::string> enabled;
    for (auto cpu_it = scaling_governors->begin(); cpu_it != scaling_governors->end();
         ++cpu_it) {
      if (!cpu_it.value().is_object()) continue;
      for (auto gov_it = cpu_it.value().begin(); gov_it != cpu_it.value().end(); ++gov_it) {
        available.insert(gov_it.key());
        if (gov_it.value().is_boolean() && gov_it.value().get<bool>()) {
          enabled.insert(gov_it.key());
        }
      }
    }
    if (!available.empty()) {
      frequency["available_governors"] = traits_helpers::sorted_string_array(available);
    }
    if (!enabled.empty()) {
      frequency["enabled_governors"] = traits_helpers::sorted_string_array(enabled);
    }
  }
  if (!frequency.empty()) {
    out["cpu_frequency_runtime"] = std::move(frequency);
  }
}

}  // namespace hwpersonal::traits
