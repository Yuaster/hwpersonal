#include "hwpersonal/utils/cache_helpers.hpp"

#include <utility>

#include "hwpersonal/utils/json_helpers.hpp"

namespace hwpersonal::cache_helpers {
namespace {

JsonValue shared_cpu_lists(const std::vector<platform::linux::CacheInstance>& instances) {
  JsonValue values = JsonValue::array();
  for (const auto& instance : instances) {
    values.push_back(int_vector_to_json(instance.shared_cpus));
  }
  return values;
}

JsonValue ids_for(const std::vector<platform::linux::CacheInstance>& instances) {
  JsonValue values = JsonValue::array();
  for (const auto& instance : instances) {
    values.push_back(instance.id >= 0 ? JsonValue(instance.id) : JsonValue(nullptr));
  }
  return values;
}

JsonValue inclusive_for(const std::vector<platform::linux::CacheInstance>& instances) {
  JsonValue values = JsonValue::array();
  for (const auto& instance : instances) {
    values.push_back(instance.inclusive >= 0 ? JsonValue(instance.inclusive == 1)
                                             : JsonValue(nullptr));
  }
  return values;
}

}  // namespace

std::vector<platform::linux::CacheInstance> cache_instances_by_level(
    int level, const std::string& type) {
  std::vector<platform::linux::CacheInstance> result;
  for (auto& instance : platform::linux::read_cache_instances()) {
    if (instance.level == level && (type.empty() || instance.type == type)) {
      result.push_back(std::move(instance));
    }
  }
  return result;
}

JsonValue cache_field_values(const std::vector<platform::linux::CacheInstance>& instances,
                             long long platform::linux::CacheInstance::* member) {
  JsonValue values = JsonValue::array();
  for (const auto& instance : instances) {
    values.push_back(instance.*member);
  }
  return values;
}

void append_cache_facts(FactList& facts,
                        const CollectionConfig& config,
                        const std::string& collector,
                        const std::vector<platform::linux::CacheInstance>& instances,
                        const std::string& source,
                        bool include_l3_totals) {
  const bool ok = !instances.empty();
  const FactStatus status = ok ? FactStatus::Ok : FactStatus::NotAvailable;

  const auto add = [&](const std::string& metric, JsonValue value, const std::string& unit) {
    if (config.enabled(collector, metric)) {
      add_fact(facts, collector, metric, std::move(value), unit, status, source);
    }
  };

  if (include_l3_totals) {
    long long total = 0;
    for (const auto& instance : instances) {
      if (instance.size_bytes > 0) {
        total += instance.size_bytes;
      }
    }
    add("total_size_bytes", ok ? JsonValue(total) : JsonValue(nullptr), "bytes");
    add("instance_count", ok ? JsonValue(static_cast<int>(instances.size())) : JsonValue(nullptr),
        "count");
    add("size_bytes_per_slice",
        ok ? cache_field_values(instances, &platform::linux::CacheInstance::size_bytes)
           : JsonValue(nullptr),
        "bytes");
  } else {
    add("size_bytes",
        ok ? cache_field_values(instances, &platform::linux::CacheInstance::size_bytes)
           : JsonValue(nullptr),
        "bytes");
  }

  add("ways",
      ok ? cache_field_values(instances, &platform::linux::CacheInstance::ways)
         : JsonValue(nullptr),
      "count");
  add("sets",
      ok ? cache_field_values(instances, &platform::linux::CacheInstance::sets)
         : JsonValue(nullptr),
      "count");
  add("line_bytes",
      ok ? cache_field_values(instances, &platform::linux::CacheInstance::line_bytes)
         : JsonValue(nullptr),
      "bytes");
  add("shared_cpu_list", ok ? shared_cpu_lists(instances) : JsonValue(nullptr), "table");
  add("cache_id", ok ? ids_for(instances) : JsonValue(nullptr), "id");
  add("inclusive", ok ? inclusive_for(instances) : JsonValue(nullptr), "bool");
}

}  // namespace hwpersonal::cache_helpers
