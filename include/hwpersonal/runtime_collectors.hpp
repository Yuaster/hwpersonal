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
  int core_to_core_max_cpus = 16;
  std::vector<int> multithread_thread_counts = {1, 2, 4, 8, 16};
  int multithread_duration_ms = 10;
  std::string multithread_placement = "core_first";
  std::string disk_benchmark_directory = "/var/tmp";
  long long disk_benchmark_file_size_bytes = 16LL * 1024LL * 1024LL;
  int disk_benchmark_duration_ms = 200;
  bool disk_benchmark_allow_write = false;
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

class CpuUtilizationRuntimeCollector final : public RuntimeCollectorBase {
 public:
  CpuUtilizationRuntimeCollector();
  FactList run(const CollectionConfig& config,
               const RuntimeCollectionContext& context) const override;
};

class CpuResctrlRuntimeCollector final : public RuntimeCollectorBase {
 public:
  CpuResctrlRuntimeCollector();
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

class DiskIoRuntimeCollector final : public RuntimeCollectorBase {
 public:
  DiskIoRuntimeCollector();
  FactList run(const CollectionConfig& config,
               const RuntimeCollectionContext& context) const override;
};

class DiskSpaceRuntimeCollector final : public RuntimeCollectorBase {
 public:
  DiskSpaceRuntimeCollector();
  FactList run(const CollectionConfig& config,
               const RuntimeCollectionContext& context) const override;
};

class DiskHealthRuntimeCollector final : public RuntimeCollectorBase {
 public:
  DiskHealthRuntimeCollector();
  FactList run(const CollectionConfig& config,
               const RuntimeCollectionContext& context) const override;
};

class DiskPerformanceRuntimeCollector final : public RuntimeCollectorBase {
 public:
  DiskPerformanceRuntimeCollector();
  FactList run(const CollectionConfig& config,
               const RuntimeCollectionContext& context) const override;
};

using RuntimeCollectorPtr = std::shared_ptr<RuntimeCollector>;

const std::vector<RuntimeCollectorPtr>& registered_runtime_collectors();

}  // namespace hwpersonal
