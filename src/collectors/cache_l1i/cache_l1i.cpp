#include "hwpersonal/collectors.hpp"

#include "hwpersonal/platform/linux/sysfs.hpp"

namespace hwpersonal {
namespace {

std::vector<platform::linux::CacheInstance> l1i_instances() {
  std::vector<platform::linux::CacheInstance> result;
  for (auto& instance : platform::linux::read_cache_instances()) {
    if (instance.level == 1 && instance.type == "Instruction") {
      result.push_back(std::move(instance));
    }
  }
  return result;
}

JsonValue values_for(const std::vector<platform::linux::CacheInstance>& instances,
                     int field) {
  JsonValue values = JsonValue::array();
  for (const auto& instance : instances) {
    long long value = -1;
    if (field == 0) value = instance.size_bytes;
    if (field == 1) value = instance.ways;
    if (field == 2) value = instance.sets;
    values.push_back(value);
  }
  return values;
}

JsonValue shared_for(const std::vector<platform::linux::CacheInstance>& instances) {
  JsonValue values = JsonValue::array();
  for (const auto& instance : instances) {
    JsonValue shared = JsonValue::array();
    for (int cpu : instance.shared_cpus) {
      shared.push_back(cpu);
    }
    values.push_back(std::move(shared));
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

FactList collect_cache_l1i(const CollectionConfig& config) {
  FactList facts;
  const auto instances = l1i_instances();
  const std::string source = "sysfs:/sys/devices/system/cpu/cpu*/cache/index*";
  const bool ok = !instances.empty();
  const FactStatus status = ok ? FactStatus::Ok : FactStatus::NotAvailable;

  if (config.enabled("cache_l1i", "size_bytes")) {
    add_fact(facts, "cache_l1i", "size_bytes",
             ok ? JsonValue(values_for(instances, 0)) : JsonValue(nullptr), "bytes", status, source);
  }
  if (config.enabled("cache_l1i", "ways")) {
    add_fact(facts, "cache_l1i", "ways",
             ok ? JsonValue(values_for(instances, 1)) : JsonValue(nullptr), "count", status, source);
  }
  if (config.enabled("cache_l1i", "sets")) {
    add_fact(facts, "cache_l1i", "sets",
             ok ? JsonValue(values_for(instances, 2)) : JsonValue(nullptr), "count", status, source);
  }
  if (config.enabled("cache_l1i", "shared_cpu_list")) {
    add_fact(facts, "cache_l1i", "shared_cpu_list",
             ok ? JsonValue(shared_for(instances)) : JsonValue(nullptr), "table", status, source);
  }
  if (config.enabled("cache_l1i", "cache_id")) {
    add_fact(facts, "cache_l1i", "cache_id",
             ok ? JsonValue(ids_for(instances)) : JsonValue(nullptr), "id", status, source);
  }
  if (config.enabled("cache_l1i", "inclusive")) {
    add_fact(facts, "cache_l1i", "inclusive",
             ok ? JsonValue(inclusive_for(instances)) : JsonValue(nullptr), "bool", status,
             source);
  }
  return facts;
}

}  // namespace hwpersonal
