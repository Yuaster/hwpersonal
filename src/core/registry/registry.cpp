#include "hwpersonal/registry.hpp"

#include <map>
#include <set>
#include <string>
#include <utility>

#include "hwpersonal/collectors.hpp"
#include "hwpersonal/runtime_collectors.hpp"
#include "hwpersonal/traits_parts.hpp"

namespace hwpersonal {

CollectorBase::CollectorBase(std::string name) : name_(std::move(name)) {}

std::string CollectorBase::name() const {
  return name_;
}

RuntimeCollectorBase::RuntimeCollectorBase(std::string name) : name_(std::move(name)) {}

std::string RuntimeCollectorBase::name() const {
  return name_;
}

const std::vector<CollectorPtr>& registered_collectors() {
  static const std::vector<CollectorPtr> collectors = {
      std::make_shared<CpuArchCollector>(),
      std::make_shared<CpuMicroarchCollector>(),
      std::make_shared<CpuCoresCollector>(),
      std::make_shared<CpuMappingCollector>(),
      std::make_shared<SmtCollector>(),
      std::make_shared<CoreTypeCollector>(),
      std::make_shared<CpuFrequencyCollector>(),
      std::make_shared<NumaCollector>(),
      std::make_shared<CacheL1Collector>(),
      std::make_shared<CacheL2Collector>(),
      std::make_shared<CacheL3Collector>(),
      std::make_shared<CacheOtherCollector>(),
      std::make_shared<TlbCollector>(),
      std::make_shared<IsaX86Collector>(),
      std::make_shared<IsaArmCollector>(),
      std::make_shared<DiskDevicesCollector>(),
      std::make_shared<MemoryTopologyCollector>(),
      std::make_shared<MemoryDevicesCollector>(),
  };
  return collectors;
}

const std::vector<RuntimeCollectorPtr>& registered_runtime_collectors() {
  static const std::vector<RuntimeCollectorPtr> collectors = {
      std::make_shared<CpuVirtualizationRuntimeCollector>(),
      std::make_shared<CpuQuotaRuntimeCollector>(),
      std::make_shared<CpuIsolationRuntimeCollector>(),
      std::make_shared<CpuUtilizationRuntimeCollector>(),
      std::make_shared<CpuFrequencyRuntimeCollector>(),
      std::make_shared<CpuResctrlRuntimeCollector>(),
      std::make_shared<CpuCapabilityRuntimeCollector>(),
      std::make_shared<CpuPerformanceRuntimeCollector>(),
      std::make_shared<NumaRuntimeCollector>(),
      std::make_shared<DiskIoRuntimeCollector>(),
      std::make_shared<DiskSpaceRuntimeCollector>(),
      std::make_shared<DiskPerformanceRuntimeCollector>(),
      std::make_shared<MemoryCapacityRuntimeCollector>(),
      std::make_shared<MemoryPressureRuntimeCollector>(),
      std::make_shared<MemoryVmRuntimeCollector>(),
      std::make_shared<MemoryPerformanceRuntimeCollector>(),
  };
  return collectors;
}

const std::vector<TraitsFeatureEntry>& registered_traits_features() {
  static const std::vector<TraitsFeatureEntry> features = {
      {"cpu_arch", traits::append_cpu_arch},
      {"cpu_microarch", traits::append_cpu_microarch},
      {"cpu_cores", traits::append_cpu_cores},
      {"cpu_mapping", traits::append_cpu_mapping},
      {"smt", traits::append_smt},
      {"core_type", traits::append_core_type},
      {"cpu_frequency", traits::append_cpu_frequency},
      {"numa", traits::append_numa},
      {"cache_l1", traits::append_cache_l1},
      {"cache_l2", traits::append_cache_l2},
      {"cache_l3", traits::append_cache_l3},
      {"cache_other", traits::append_cache_other},
      {"tlb", traits::append_tlb},
      {"isa_x86", traits::append_isa_x86},
      {"isa_arm", traits::append_isa_arm},
      {"cpu_capability", traits::append_cpu_capability},
      {"disk_devices", traits::append_disk_devices},
      {"memory_topology", traits::append_memory_topology},
      {"memory_devices", traits::append_memory_devices},
  };
  return features;
}

const std::vector<RuntimeTraitsFeatureEntry>& registered_runtime_traits_features() {
  static const std::vector<RuntimeTraitsFeatureEntry> features = {
      {"cpu_virtualization_runtime", traits::append_cpu_virtualization_runtime},
      {"cpu_quota_runtime", traits::append_cpu_quota_runtime},
      {"cpu_isolation_runtime", traits::append_cpu_isolation_runtime},
      {"cpu_utilization_runtime", traits::append_cpu_utilization_runtime},
      {"cpu_frequency_runtime", traits::append_cpu_frequency_runtime},
      {"cpu_resctrl_runtime", traits::append_cpu_resctrl_runtime},
      {"cpu_capability_runtime", traits::append_cpu_capability_runtime},
      {"cpu_performance_runtime", traits::append_cpu_performance_runtime},
      {"numa_runtime", traits::append_numa_runtime},
      {"disk_io_runtime", traits::append_disk_io_runtime},
      {"disk_space_runtime", traits::append_disk_space_runtime},
      {"disk_performance_runtime", traits::append_disk_performance_runtime},
      {"memory_capacity_runtime", traits::append_memory_capacity_runtime},
      {"memory_pressure_runtime", traits::append_memory_pressure_runtime},
      {"memory_vm_runtime", traits::append_memory_vm_runtime},
      {"memory_performance_runtime", traits::append_memory_performance_runtime},
  };
  return features;
}

namespace {

bool check_unique_names(const std::vector<std::string>& names,
                        const char* category,
                        std::string* error) {
  std::set<std::string> seen;
  for (const auto& name : names) {
    if (name.empty()) {
      if (error != nullptr) {
        *error = std::string("empty ") + category + " name in registry";
      }
      return false;
    }
    if (!seen.insert(name).second) {
      if (error != nullptr) {
        *error = std::string("duplicate ") + category + " name in registry: " + name;
      }
      return false;
    }
  }
  return true;
}

bool check_metric_specs(const std::vector<CollectorMetricSpec>& specs,
                        const std::vector<std::string>& collector_names,
                        const char* category,
                        std::string* error) {
  const std::set<std::string> registered(collector_names.begin(), collector_names.end());
  std::set<std::string> specified;
  for (const auto& spec : specs) {
    if (spec.collector.empty()) {
      if (error != nullptr) {
        *error = std::string("empty ") + category + " collector in metric catalog";
      }
      return false;
    }
    if (registered.find(spec.collector) == registered.end()) {
      if (error != nullptr) {
        *error = std::string("metric catalog contains unknown ") + category +
                 " collector: " + spec.collector;
      }
      return false;
    }
    if (!specified.insert(spec.collector).second) {
      if (error != nullptr) {
        *error = std::string("duplicate ") + category + " metric spec: " +
                 spec.collector;
      }
      return false;
    }
    if (spec.metrics.empty()) {
      if (error != nullptr) {
        *error = std::string("empty metric catalog for ") + category +
                 " collector: " + spec.collector;
      }
      return false;
    }
    if (!check_unique_names(spec.metrics, "metric", error)) return false;
  }
  for (const auto& collector : collector_names) {
    if (specified.find(collector) == specified.end()) {
      if (error != nullptr) {
        *error = std::string("missing metric catalog for ") + category +
                 " collector: " + collector;
      }
      return false;
    }
  }
  return true;
}

}  // namespace

bool validate_registered_names(std::string* error) {
  std::vector<std::string> names;
  names.reserve(registered_collectors().size());
  for (const auto& collector : registered_collectors()) {
    names.push_back(collector ? collector->name() : std::string());
  }
  if (!check_unique_names(names, "static collector", error)) return false;
  if (!check_metric_specs(registered_static_metric_specs(), names, "static", error)) {
    return false;
  }

  names.clear();
  names.reserve(registered_runtime_collectors().size());
  for (const auto& collector : registered_runtime_collectors()) {
    names.push_back(collector ? collector->name() : std::string());
  }
  if (!check_unique_names(names, "runtime collector", error)) return false;
  if (!check_metric_specs(registered_runtime_metric_specs(), names, "runtime", error)) {
    return false;
  }

  names.clear();
  names.reserve(registered_traits_features().size());
  for (const auto& feature : registered_traits_features()) {
    names.push_back(feature.name);
  }
  if (!check_unique_names(names, "static traits", error)) return false;

  names.clear();
  names.reserve(registered_runtime_traits_features().size());
  for (const auto& feature : registered_runtime_traits_features()) {
    names.push_back(feature.name);
  }
  return check_unique_names(names, "runtime traits", error);
}

bool validate_collection_config(const CollectionConfig& config,
                                bool runtime,
                                std::string* error) {
  std::map<std::string, std::set<std::string>> known;
  const auto& specs = runtime ? registered_runtime_metric_specs()
                              : registered_static_metric_specs();
  for (const auto& spec : specs) {
    known.emplace(spec.collector, std::set<std::string>(spec.metrics.begin(),
                                                        spec.metrics.end()));
  }

  for (const auto& [name, metrics] : config.collectors()) {
    const auto collector_it = known.find(name);
    if (collector_it == known.end()) {
      if (error != nullptr) {
        *error = std::string("unknown ") + (runtime ? "runtime" : "static") +
                 " collector in config: " + name;
      }
      return false;
    }
    for (const auto& [metric, enabled] : metrics) {
      (void)enabled;
      if (collector_it->second.find(metric) == collector_it->second.end()) {
        if (error != nullptr) {
          *error = std::string("unknown ") + (runtime ? "runtime" : "static") +
                   " metric in config: " + name + "." + metric;
        }
        return false;
      }
    }
  }
  return true;
}

}  // namespace hwpersonal
