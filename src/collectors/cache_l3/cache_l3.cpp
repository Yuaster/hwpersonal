#include "hwpersonal/collectors.hpp"

#include "hwpersonal/platform/linux/sysfs.hpp"

namespace hwpersonal {
namespace {

std::vector<platform::linux::CacheInstance> l3_instances() {
  std::vector<platform::linux::CacheInstance> result;
  for (auto& instance : platform::linux::read_cache_instances()) {
    if (instance.level == 3) {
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

FactList collect_cache_l3(const CollectionConfig& config) {
  FactList facts;
  const auto instances = l3_instances();
  const std::string source = "sysfs:/sys/devices/system/cpu/cpu*/cache/index*";
  const bool ok = !instances.empty();
  const FactStatus status = ok ? FactStatus::Ok : FactStatus::NotAvailable;
  long long total = 0;
  for (const auto& instance : instances) {
    if (instance.size_bytes > 0) {
      total += instance.size_bytes;
    }
  }

  if (config.enabled("cache_l3", "total_size_bytes")) {
    add_fact(facts, "cache_l3", "total_size_bytes",
             ok ? JsonValue(total) : JsonValue(nullptr), "bytes", status, source);
  }
  if (config.enabled("cache_l3", "instance_count")) {
    add_fact(facts, "cache_l3", "instance_count",
             ok ? JsonValue(static_cast<int>(instances.size())) : JsonValue(nullptr), "count",
             status, source);
  }
  if (config.enabled("cache_l3", "size_bytes_per_slice")) {
    add_fact(facts, "cache_l3", "size_bytes_per_slice",
             ok ? JsonValue(values_for(instances, 0)) : JsonValue(nullptr), "bytes", status,
             source);
  }
  if (config.enabled("cache_l3", "ways")) {
    add_fact(facts, "cache_l3", "ways",
             ok ? JsonValue(values_for(instances, 1)) : JsonValue(nullptr), "count", status,
             source);
  }
  if (config.enabled("cache_l3", "sets")) {
    add_fact(facts, "cache_l3", "sets",
             ok ? JsonValue(values_for(instances, 2)) : JsonValue(nullptr), "count", status,
             source);
  }
  if (config.enabled("cache_l3", "shared_cpu_list")) {
    add_fact(facts, "cache_l3", "shared_cpu_list",
             ok ? JsonValue(shared_for(instances)) : JsonValue(nullptr), "table", status, source);
  }
  if (config.enabled("cache_l3", "cache_id")) {
    add_fact(facts, "cache_l3", "cache_id",
             ok ? JsonValue(ids_for(instances)) : JsonValue(nullptr), "id", status, source);
  }
  if (config.enabled("cache_l3", "inclusive")) {
    add_fact(facts, "cache_l3", "inclusive",
             ok ? JsonValue(inclusive_for(instances)) : JsonValue(nullptr), "bool", status,
             source);
  }
  return facts;
}

}  // namespace hwpersonal
