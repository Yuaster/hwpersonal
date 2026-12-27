#pragma once

#include <memory>
#include <string>
#include <vector>

#include "hwpersonal/config.hpp"
#include "hwpersonal/fact.hpp"

namespace hwpersonal::platform::linux {
class RuntimeSampleCache;
}

namespace hwpersonal {

struct RuntimeCollectionContext {
  std::string mode = "request";
  long long sample_window_ms = 100;
  std::shared_ptr<platform::linux::RuntimeSampleCache> sample_cache;
};

class RuntimeCollector {
 public:
  virtual ~RuntimeCollector() = default;
  virtual std::string name() const = 0;
  virtual FactList run(const CollectionConfig& config,
                       const RuntimeCollectionContext& context) const = 0;
};

class RuntimeCollectorBase : public RuntimeCollector {
 public:
  explicit RuntimeCollectorBase(std::string name);
  std::string name() const final;

 private:
  std::string name_;
};

class CpuVirtualizationRuntimeCollector final : public RuntimeCollectorBase {
 public:
  CpuVirtualizationRuntimeCollector();
  FactList run(const CollectionConfig& config,
               const RuntimeCollectionContext& context) const override;
};

class CpuQuotaRuntimeCollector final : public RuntimeCollectorBase {
 public:
  CpuQuotaRuntimeCollector();
  FactList run(const CollectionConfig& config,
               const RuntimeCollectionContext& context) const override;
};

class CpuIsolationRuntimeCollector final : public RuntimeCollectorBase {
 public:
  CpuIsolationRuntimeCollector();
  FactList run(const CollectionConfig& config,
               const RuntimeCollectionContext& context) const override;
};

class CpuFrequencyRuntimeCollector final : public RuntimeCollectorBase {
 public:
  CpuFrequencyRuntimeCollector();
  FactList run(const CollectionConfig& config,
               const RuntimeCollectionContext& context) const override;
};

class CpuUtilizationRuntimeCollector final : public RuntimeCollectorBase {
 public:
  CpuUtilizationRuntimeCollector();
  FactList run(const CollectionConfig& config,
               const RuntimeCollectionContext& context) const override;
};

class CpuSchedstatRuntimeCollector final : public RuntimeCollectorBase {
 public:
  CpuSchedstatRuntimeCollector();
  FactList run(const CollectionConfig& config,
               const RuntimeCollectionContext& context) const override;
};

class CpuStatRuntimeCollector final : public RuntimeCollectorBase {
 public:
  CpuStatRuntimeCollector();
  FactList run(const CollectionConfig& config,
               const RuntimeCollectionContext& context) const override;
};

class CpuInterruptsRuntimeCollector final : public RuntimeCollectorBase {
 public:
  CpuInterruptsRuntimeCollector();
  FactList run(const CollectionConfig& config,
               const RuntimeCollectionContext& context) const override;
};

class CpuSoftirqsRuntimeCollector final : public RuntimeCollectorBase {
 public:
  CpuSoftirqsRuntimeCollector();
  FactList run(const CollectionConfig& config,
               const RuntimeCollectionContext& context) const override;
};

class CpuSoftnetRuntimeCollector final : public RuntimeCollectorBase {
 public:
  CpuSoftnetRuntimeCollector();
  FactList run(const CollectionConfig& config,
               const RuntimeCollectionContext& context) const override;
};

class CpuThermalRuntimeCollector final : public RuntimeCollectorBase {
 public:
  CpuThermalRuntimeCollector();
  FactList run(const CollectionConfig& config,
               const RuntimeCollectionContext& context) const override;
};

class CpuRaplRuntimeCollector final : public RuntimeCollectorBase {
 public:
  CpuRaplRuntimeCollector();
  FactList run(const CollectionConfig& config,
               const RuntimeCollectionContext& context) const override;
};

class CpuResctrlRuntimeCollector final : public RuntimeCollectorBase {
 public:
  CpuResctrlRuntimeCollector();
  FactList run(const CollectionConfig& config,
               const RuntimeCollectionContext& context) const override;
};

class CpuVulnerabilitiesRuntimeCollector final : public RuntimeCollectorBase {
 public:
  CpuVulnerabilitiesRuntimeCollector();
  FactList run(const CollectionConfig& config,
               const RuntimeCollectionContext& context) const override;
};

class CpuInfoRuntimeCollector final : public RuntimeCollectorBase {
 public:
  CpuInfoRuntimeCollector();
  FactList run(const CollectionConfig& config,
               const RuntimeCollectionContext& context) const override;
};

class NumaRuntimeCollector final : public RuntimeCollectorBase {
 public:
  NumaRuntimeCollector();
  FactList run(const CollectionConfig& config,
               const RuntimeCollectionContext& context) const override;
};

class CpuCapabilityRuntimeCollector final : public RuntimeCollectorBase {
 public:
  CpuCapabilityRuntimeCollector();
  FactList run(const CollectionConfig& config,
               const RuntimeCollectionContext& context) const override;
};

class CpuPerformanceRuntimeCollector final : public RuntimeCollectorBase {
 public:
  CpuPerformanceRuntimeCollector();
  FactList run(const CollectionConfig& config,
               const RuntimeCollectionContext& context) const override;
};

using RuntimeCollectorPtr = std::shared_ptr<RuntimeCollector>;

const std::vector<RuntimeCollectorPtr>& registered_runtime_collectors();

}  // namespace hwpersonal
