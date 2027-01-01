#pragma once

#include <memory>
#include <string>
#include <vector>

#include "hwpersonal/config.hpp"
#include "hwpersonal/fact.hpp"
#include "hwpersonal/platform/sample_sources.hpp"

namespace hwpersonal::platform {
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
  long long memory_benchmark_working_set_bytes = 64LL * 1024LL * 1024LL;
  int memory_benchmark_duration_ms = 200;
  std::vector<int> memory_benchmark_thread_counts = {1, 2, 4, 8, 16};
  std::shared_ptr<platform::RuntimeSampleCache> sample_cache;
};

class RuntimeCollector {
 public:
  virtual ~RuntimeCollector() = default;
  virtual std::string name() const = 0;
  virtual FactList run(const CollectionConfig& config,
                       const RuntimeCollectionContext& context) const = 0;
  // Declares which sampled runtime sources this collector may read so the
  // shared RuntimeSampleCache only samples requested sources.
  virtual platform::RuntimeSampleMask sample_sources() const { return 0; }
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
  platform::RuntimeSampleMask sample_sources() const override;
};

class CpuQuotaRuntimeCollector final : public RuntimeCollectorBase {
 public:
  CpuQuotaRuntimeCollector();
  FactList run(const CollectionConfig& config,
               const RuntimeCollectionContext& context) const override;
  platform::RuntimeSampleMask sample_sources() const override;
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
  platform::RuntimeSampleMask sample_sources() const override;
};

class CpuResctrlRuntimeCollector final : public RuntimeCollectorBase {
 public:
  CpuResctrlRuntimeCollector();
  FactList run(const CollectionConfig& config,
               const RuntimeCollectionContext& context) const override;
};

class CpuFrequencyRuntimeCollector final : public RuntimeCollectorBase {
 public:
  CpuFrequencyRuntimeCollector();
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
  platform::RuntimeSampleMask sample_sources() const override;
};

class DiskSpaceRuntimeCollector final : public RuntimeCollectorBase {
 public:
  DiskSpaceRuntimeCollector();
  FactList run(const CollectionConfig& config,
               const RuntimeCollectionContext& context) const override;
};

class DiskPerformanceRuntimeCollector final : public RuntimeCollectorBase {
 public:
  DiskPerformanceRuntimeCollector();
  FactList run(const CollectionConfig& config,
               const RuntimeCollectionContext& context) const override;
};

class MemoryCapacityRuntimeCollector final : public RuntimeCollectorBase {
 public:
  MemoryCapacityRuntimeCollector();
  FactList run(const CollectionConfig& config,
               const RuntimeCollectionContext& context) const override;
};

class MemoryPressureRuntimeCollector final : public RuntimeCollectorBase {
 public:
  MemoryPressureRuntimeCollector();
  FactList run(const CollectionConfig& config,
               const RuntimeCollectionContext& context) const override;
};

class MemoryVmRuntimeCollector final : public RuntimeCollectorBase {
 public:
  MemoryVmRuntimeCollector();
  FactList run(const CollectionConfig& config,
               const RuntimeCollectionContext& context) const override;
};

class MemoryPerformanceRuntimeCollector final : public RuntimeCollectorBase {
 public:
  MemoryPerformanceRuntimeCollector();
  FactList run(const CollectionConfig& config,
               const RuntimeCollectionContext& context) const override;
};

using RuntimeCollectorPtr = std::shared_ptr<RuntimeCollector>;

}  // namespace hwpersonal
