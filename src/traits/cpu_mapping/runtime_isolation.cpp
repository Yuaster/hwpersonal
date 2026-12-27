#include "hwpersonal/traits_parts.hpp"
#include "hwpersonal/utils/traits_helpers.hpp"

namespace hwpersonal::traits {

void append_cpu_isolation_runtime(const FactLayer& facts, JsonValue& out) {
  JsonValue isolation = JsonValue::object();
  traits_helpers::copy_trait_fields(facts, isolation, "cpu_isolation_runtime",
                                    {"smt_active"});
  const auto add_array_count = [&](const char* fact, const char* key) {
    if (const auto* value =
            trait_fact_value(facts, "cpu_isolation_runtime." + std::string(fact));
        value != nullptr && value->is_array()) {
      isolation[key] = static_cast<int>(value->size());
    }
  };
  add_array_count("cpuset_cpus_effective", "cpuset_cpu_count");
  add_array_count("isolated_cpus", "isolated_cpu_count");
  add_array_count("nohz_full_cpus", "nohz_full_cpu_count");
  if (!isolation.empty()) {
    out["cpu_isolation_runtime"] = std::move(isolation);
  }
}

}  // namespace hwpersonal::traits
