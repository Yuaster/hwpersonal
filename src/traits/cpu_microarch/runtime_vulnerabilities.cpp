#include "hwpersonal/traits_parts.hpp"
#include "hwpersonal/utils/traits_helpers.hpp"

#include <set>
#include <string>

namespace hwpersonal::traits {

void append_cpu_vulnerabilities_runtime(const FactLayer& facts, JsonValue& out) {
  const auto* table =
      trait_fact_value(facts, "cpu_vulnerabilities_runtime.cpu_vulnerabilities_info");
  if (table == nullptr || !table->is_object() || table->empty()) {
    return;
  }
  int count = 0;
  int not_affected = 0;
  int vulnerable = 0;
  int mitigation = 0;
  int unknown = 0;
  std::set<std::string> vulnerable_names;
  for (auto it = table->begin(); it != table->end(); ++it) {
    if (!it.value().is_object()) continue;
    ++count;
    const auto state_it = it.value().find("state");
    const std::string state =
        state_it != it.value().end() && state_it->is_string()
            ? state_it->get<std::string>()
            : "unknown";
    if (state == "not affected") {
      ++not_affected;
    } else if (state == "vulnerable") {
      ++vulnerable;
      vulnerable_names.insert(it.key());
    } else if (state == "mitigation") {
      ++mitigation;
    } else {
      ++unknown;
    }
  }
  JsonValue vulnerabilities = JsonValue::object();
  vulnerabilities["vulnerability_count"] = count;
  vulnerabilities["not_affected_count"] = not_affected;
  vulnerabilities["vulnerable_count"] = vulnerable;
  vulnerabilities["mitigation_count"] = mitigation;
  vulnerabilities["unknown_count"] = unknown;
  if (!vulnerable_names.empty()) {
    vulnerabilities["vulnerable_codenames"] =
        traits_helpers::sorted_string_array(vulnerable_names);
  }
  out["cpu_vulnerabilities_runtime"] = std::move(vulnerabilities);
}

}  // namespace hwpersonal::traits
