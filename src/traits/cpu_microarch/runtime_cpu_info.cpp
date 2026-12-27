#include "hwpersonal/traits_parts.hpp"
#include "hwpersonal/utils/traits_helpers.hpp"

#include <set>
#include <string>

namespace hwpersonal::traits {

void append_cpu_info_runtime(const FactLayer& facts, JsonValue& out) {
  JsonValue info = JsonValue::object();
  if (const auto* table = trait_fact_value(facts, "cpu_info_runtime.cpu_info");
      table != nullptr && table->is_object() && !table->empty()) {
    std::set<std::string> vendors;
    std::set<std::string> families;
    std::set<std::string> models;
    std::set<std::string> model_names;
    std::set<std::string> microcodes;
    std::set<std::string> steppings;
    std::set<std::string> cache_sizes;
    int cpu_count = 0;
    for (auto it = table->begin(); it != table->end(); ++it) {
      if (!it.value().is_object()) continue;
      ++cpu_count;
      const auto add_string = [&](const char* field, std::set<std::string>& target) {
        const auto field_it = it.value().find(field);
        if (field_it != it.value().end() && field_it->is_string() &&
            !field_it->get<std::string>().empty()) {
          target.insert(field_it->get<std::string>());
        }
      };
      add_string("vendor", vendors);
      add_string("family", families);
      add_string("model", models);
      add_string("model_name", model_names);
      add_string("microcode", microcodes);
      add_string("stepping", steppings);
      add_string("cachesize", cache_sizes);
    }
    info["cpu_count"] = cpu_count;
    if (!vendors.empty()) info["vendors"] = traits_helpers::sorted_string_array(vendors);
    if (!families.empty()) info["families"] = traits_helpers::sorted_string_array(families);
    if (!models.empty()) info["models"] = traits_helpers::sorted_string_array(models);
    if (!model_names.empty()) {
      info["model_names"] = traits_helpers::sorted_string_array(model_names);
    }
    if (!microcodes.empty()) {
      info["microcodes"] = traits_helpers::sorted_string_array(microcodes);
    }
    if (!steppings.empty()) {
      info["steppings"] = traits_helpers::sorted_string_array(steppings);
    }
    if (!cache_sizes.empty()) {
      info["cache_sizes"] = traits_helpers::sorted_string_array(cache_sizes);
    }
  }
  if (const auto* flags = trait_fact_value(facts, "cpu_info_runtime.cpu_flags");
      flags != nullptr && flags->is_array()) {
    info["flags_count"] = static_cast<int>(flags->size());
  }
  if (const auto* bugs = trait_fact_value(facts, "cpu_info_runtime.cpu_bugs");
      bugs != nullptr && bugs->is_array()) {
    info["bugs_count"] = static_cast<int>(bugs->size());
    if (!bugs->empty()) info["bugs"] = *bugs;
  }
  if (!info.empty()) {
    out["cpu_info_runtime"] = std::move(info);
  }
}

}  // namespace hwpersonal::traits
