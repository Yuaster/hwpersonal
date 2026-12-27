#include "hwpersonal/collectors.hpp"
#include "hwpersonal/runtime_collectors.hpp"

#include <utility>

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
      std::make_shared<CacheL1iCollector>(),
      std::make_shared<CacheL2Collector>(),
      std::make_shared<CacheL3Collector>(),
      std::make_shared<CacheOtherCollector>(),
      std::make_shared<IsaX86Collector>(),
      std::make_shared<IsaArmCollector>(),
  };
  return collectors;
}

const std::vector<RuntimeCollectorPtr>& registered_runtime_collectors() {
  static const std::vector<RuntimeCollectorPtr> collectors = {
      std::make_shared<CpuVirtualizationRuntimeCollector>(),
      std::make_shared<CpuQuotaRuntimeCollector>(),
      std::make_shared<CpuIsolationRuntimeCollector>(),
      std::make_shared<CpuFrequencyRuntimeCollector>(),
      std::make_shared<CpuUtilizationRuntimeCollector>(),
      std::make_shared<CpuSchedstatRuntimeCollector>(),
      std::make_shared<CpuStatRuntimeCollector>(),
      std::make_shared<CpuInterruptsRuntimeCollector>(),
      std::make_shared<CpuSoftirqsRuntimeCollector>(),
      std::make_shared<CpuSoftnetRuntimeCollector>(),
      std::make_shared<CpuThermalRuntimeCollector>(),
      std::make_shared<CpuRaplRuntimeCollector>(),
      std::make_shared<CpuResctrlRuntimeCollector>(),
      std::make_shared<CpuVulnerabilitiesRuntimeCollector>(),
      std::make_shared<CpuInfoRuntimeCollector>(),
      std::make_shared<CpuCapabilityRuntimeCollector>(),
      std::make_shared<CpuPerformanceRuntimeCollector>(),
      std::make_shared<NumaRuntimeCollector>(),
  };
  return collectors;
}

}  // namespace hwpersonal
