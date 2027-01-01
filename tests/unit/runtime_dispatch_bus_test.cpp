#include <string>

#include <nlohmann/json.hpp>

#include "hwpersonal/config.hpp"
#include "hwpersonal/runtime_dispatch.hpp"

int main() {
  hwpersonal::CollectionConfig config;
  if (!config.load("config/metrics.json")) {
    return 1;
  }
  hwpersonal::RuntimeFactDispatchBus bus(config);
  hwpersonal::RuntimeDispatchOptions options;
  options.mode = "request";
  options.sample_window_ms = 10;

  const auto result = bus.dispatch(options);
  if (!result.errors.empty() || !result.validation_errors.empty()) {
    return 2;
  }
  if (result.scheduled_collectors.size() != 15) {
    return 3;
  }
  const char* required[] = {
      "cpu_virtualization_runtime.allowed_cpu_mask",
      "cpu_quota_runtime.cpu_max",
      "cpu_isolation_runtime.cpuset_cpus_effective",
      "cpu_utilization_runtime.sample_window_ms",
      "cpu_frequency_runtime.scaling_governor",
      "cpu_resctrl_runtime.resctrl_llc_occupancy_bytes",
      "cpu_capability_runtime.xcr0_mask",
      "cpu_performance_runtime.sustained_gflops_fp64",
      "cpu_performance_runtime.multithread_measurement_context",
      "cpu_performance_runtime.multithread_placement",
      "cpu_performance_runtime.multithread_smt_scaling",
      "numa_runtime.numa_policy_mode",
      "disk_io_runtime.disk_io_counters",
      "disk_io_runtime.io_pressure",
      "disk_space_runtime.filesystems",
      "memory_capacity_runtime.meminfo",
      "memory_pressure_runtime.memory_pressure",
      "memory_vm_runtime.base_page_bytes",
      "memory_performance_runtime.memory_performance",
      "memory_performance_runtime.memory_pmu",
  };
  for (const char* path : required) {
    if (result.snapshot.facts.find(path) == nullptr) {
      return 4;
    }
  }

  nlohmann::json parsed;
  try {
    parsed = nlohmann::json::parse(result.snapshot.json);
  } catch (const nlohmann::json::exception&) {
    return 5;
  }
  if (!parsed.contains("facts") || !parsed.contains("observed_at") ||
      parsed["observed_at"] != result.snapshot.facts.observed_at) {
    return 6;
  }
  if (parsed["mode"] != "request" || parsed["sample_window_ms"] != 10 ||
      !parsed["facts"].contains("cpu_virtualization_runtime")) {
    return 9;
  }

  const auto selected = bus.dispatch(options, {"cpu_virtualization_runtime"});
  if (!selected.errors.empty() || !selected.validation_errors.empty() ||
      selected.scheduled_collectors.size() != 1 ||
      selected.scheduled_collectors.front() != "cpu_virtualization_runtime") {
    return 7;
  }
  const auto unknown = bus.dispatch(options, {"does_not_exist"});
  if (unknown.errors.empty()) {
    return 8;
  }
  return 0;
}
