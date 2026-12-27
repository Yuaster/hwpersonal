#include "hwpersonal/traits_parts.hpp"

#include <optional>
#include <string>

namespace hwpersonal::traits {
namespace {

const JsonValue* find_object(const JsonValue* object, const char* key) {
  if (object == nullptr || !object->is_object()) {
    return nullptr;
  }
  const auto it = object->find(key);
  if (it == object->end() || !it->is_object()) {
    return nullptr;
  }
  return &*it;
}

std::optional<double> number_field(const JsonValue* object, const char* key) {
  if (object == nullptr || !object->is_object()) {
    return std::nullopt;
  }
  const auto it = object->find(key);
  if (it == object->end() || !it->is_number()) {
    return std::nullopt;
  }
  return it->get<double>();
}

std::optional<bool> bool_field(const JsonValue* object, const char* key) {
  if (object == nullptr || !object->is_object()) {
    return std::nullopt;
  }
  const auto it = object->find(key);
  if (it == object->end() || !it->is_boolean()) {
    return std::nullopt;
  }
  return it->get<bool>();
}

void copy_number(const JsonValue* source, const char* source_key, JsonValue& out,
                 const char* out_key) {
  if (const auto value = number_field(source, source_key)) {
    out[out_key] = *value;
  }
}

}  // namespace

void append_combined_cpu(const JsonValue& static_traits,
                         const JsonValue& runtime_traits,
                         JsonValue& out) {
  JsonValue combined = JsonValue::object();

  const auto* static_cores = find_object(&static_traits, "cpu_cores");
  copy_number(static_cores, "physical_cores", combined, "static_physical_cores");
  copy_number(static_cores, "logical_cpus", combined, "static_logical_cpus");

  const auto* static_smt = find_object(&static_traits, "smt");
  const auto static_smt_active = bool_field(static_smt, "smt_active");
  if (static_smt_active) {
    combined["static_smt_active"] = *static_smt_active;
  }

  const auto* static_frequency = find_object(&static_traits, "cpu_frequency");
  copy_number(static_frequency, "max_frequency_khz_min", combined,
              "static_max_frequency_khz_min");
  copy_number(static_frequency, "max_frequency_khz_max", combined,
              "static_max_frequency_khz_max");
  copy_number(static_frequency, "base_frequency_mhz_max", combined,
              "static_base_frequency_mhz_max");

  const auto* static_l3 = find_object(&static_traits, "cache_l3");
  copy_number(static_l3, "total_size_bytes", combined, "static_l3_total_bytes");

  const auto* virtualization =
      find_object(&runtime_traits, "cpu_virtualization_runtime");
  copy_number(virtualization, "allowed_cpu_count", combined, "runtime_allowed_cpus");
  copy_number(virtualization, "vcpu_count", combined, "runtime_vcpu_count");
  copy_number(virtualization, "overcommit_ratio", combined,
              "runtime_overcommit_ratio");
  copy_number(virtualization, "steal_percent", combined, "runtime_steal_percent");

  const auto* utilization =
      find_object(&runtime_traits, "cpu_utilization_runtime");
  copy_number(utilization, "observed_cpu_count", combined, "runtime_observed_cpus");
  copy_number(utilization, "online_cpu_count", combined, "runtime_online_cpus");
  copy_number(utilization, "cpu_utilization_percent", combined,
              "runtime_cpu_utilization_percent");
  copy_number(utilization, "loadavg_1m", combined, "runtime_loadavg_1m");

  const auto* isolation = find_object(&runtime_traits, "cpu_isolation_runtime");
  copy_number(isolation, "cpuset_cpu_count", combined, "runtime_cpuset_cpus");
  copy_number(isolation, "isolated_cpu_count", combined,
              "runtime_isolated_cpus");
  copy_number(isolation, "runtime_isolated_cpu_count", combined,
              "runtime_isolated_flag_count");
  copy_number(isolation, "nohz_full_cpu_count", combined,
              "runtime_nohz_full_cpus");
  const auto runtime_smt_active = bool_field(isolation, "smt_active");
  if (runtime_smt_active) {
    combined["runtime_smt_active"] = *runtime_smt_active;
  }
  if (static_smt_active && runtime_smt_active) {
    combined["smt_consistent"] = (*static_smt_active == *runtime_smt_active);
  }

  const auto* runtime_frequency =
      find_object(&runtime_traits, "cpu_frequency_runtime");
  const auto* current_frequency =
      find_object(runtime_frequency, "current_frequency_khz");
  copy_number(current_frequency, "avg", combined,
              "runtime_current_frequency_khz_avg");
  copy_number(current_frequency, "min", combined,
              "runtime_current_frequency_khz_min");
  copy_number(current_frequency, "max", combined,
              "runtime_current_frequency_khz_max");
  const auto* frequency_hz = find_object(runtime_frequency, "frequency_hz");
  copy_number(frequency_hz, "avg", combined, "runtime_frequency_hz_avg");
  const auto* scaling_frequency_hz =
      find_object(runtime_frequency, "scaling_frequency_hz");
  copy_number(scaling_frequency_hz, "avg", combined,
              "runtime_scaling_frequency_hz_avg");

  const auto* quota = find_object(&runtime_traits, "cpu_quota_runtime");
  copy_number(quota, "cpu_quota_cores", combined, "runtime_cpu_quota_cores");
  copy_number(quota, "throttle_ratio", combined, "runtime_throttle_ratio");
  copy_number(quota, "psi_some_avg10", combined, "runtime_psi_some_avg10");

  const auto* resctrl = find_object(&runtime_traits, "cpu_resctrl_runtime");
  const auto* llc_occupancy = find_object(resctrl, "llc_occupancy_bytes");
  copy_number(llc_occupancy, "sum", combined, "runtime_l3_occupancy_bytes");

  const auto static_logical_cpus = number_field(static_cores, "logical_cpus");
  const auto runtime_observed_cpus = number_field(utilization, "observed_cpu_count");
  if (static_logical_cpus && runtime_observed_cpus) {
    combined["cpu_count_consistent"] =
        (*static_logical_cpus == *runtime_observed_cpus);
  }

  const auto static_max_frequency =
      number_field(static_frequency, "max_frequency_khz_max");
  const auto current_frequency_avg = number_field(current_frequency, "avg");
  if (static_max_frequency && *static_max_frequency > 0.0 && current_frequency_avg) {
    combined["current_to_static_max_frequency_ratio"] =
        *current_frequency_avg / *static_max_frequency;
  }
  const auto static_base_frequency_mhz =
      number_field(static_frequency, "base_frequency_mhz_max");
  if (static_base_frequency_mhz && *static_base_frequency_mhz > 0.0 &&
      current_frequency_avg) {
    combined["current_to_static_base_frequency_ratio"] =
        *current_frequency_avg / (*static_base_frequency_mhz * 1000.0);
  }

  const auto static_l3_bytes = number_field(static_l3, "total_size_bytes");
  const auto runtime_l3_bytes = number_field(llc_occupancy, "sum");
  if (static_l3_bytes && *static_l3_bytes > 0.0 && runtime_l3_bytes) {
    combined["l3_occupancy_ratio"] = *runtime_l3_bytes / *static_l3_bytes;
  }

  if (!combined.empty()) {
    out["combined_cpu"] = std::move(combined);
  }
}

}  // namespace hwpersonal::traits
