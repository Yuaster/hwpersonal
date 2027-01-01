#pragma once

#include <memory>
#include <string>
#include <vector>

#include "hwpersonal/config.hpp"
#include "hwpersonal/fact.hpp"

namespace hwpersonal {

class Collector {
 public:
  virtual ~Collector() = default;
  virtual std::string name() const = 0;
  virtual FactList run(const CollectionConfig& config) const = 0;
};

class CollectorBase : public Collector {
 public:
  explicit CollectorBase(std::string name);
  std::string name() const final;

 private:
  std::string name_;
};

class CpuArchCollector final : public CollectorBase {
 public:
  CpuArchCollector();
  FactList run(const CollectionConfig& config) const override;
};

class CpuMicroarchCollector final : public CollectorBase {
 public:
  CpuMicroarchCollector();
  FactList run(const CollectionConfig& config) const override;
};

class CpuCoresCollector final : public CollectorBase {
 public:
  CpuCoresCollector();
  FactList run(const CollectionConfig& config) const override;
};

class CpuMappingCollector final : public CollectorBase {
 public:
  CpuMappingCollector();
  FactList run(const CollectionConfig& config) const override;
};

class SmtCollector final : public CollectorBase {
 public:
  SmtCollector();
  FactList run(const CollectionConfig& config) const override;
};

class CoreTypeCollector final : public CollectorBase {
 public:
  CoreTypeCollector();
  FactList run(const CollectionConfig& config) const override;
};

class CpuFrequencyCollector final : public CollectorBase {
 public:
  CpuFrequencyCollector();
  FactList run(const CollectionConfig& config) const override;
};

class NumaCollector final : public CollectorBase {
 public:
  NumaCollector();
  FactList run(const CollectionConfig& config) const override;
};

class CacheL1Collector final : public CollectorBase {
 public:
  CacheL1Collector();
  FactList run(const CollectionConfig& config) const override;
};

class CacheL2Collector final : public CollectorBase {
 public:
  CacheL2Collector();
  FactList run(const CollectionConfig& config) const override;
};

class CacheL3Collector final : public CollectorBase {
 public:
  CacheL3Collector();
  FactList run(const CollectionConfig& config) const override;
};

class CacheOtherCollector final : public CollectorBase {
 public:
  CacheOtherCollector();
  FactList run(const CollectionConfig& config) const override;
};

class TlbCollector final : public CollectorBase {
 public:
  TlbCollector();
  FactList run(const CollectionConfig& config) const override;
};

class IsaX86Collector final : public CollectorBase {
 public:
  IsaX86Collector();
  FactList run(const CollectionConfig& config) const override;
};

class IsaArmCollector final : public CollectorBase {
 public:
  IsaArmCollector();
  FactList run(const CollectionConfig& config) const override;
};

class DiskDevicesCollector final : public CollectorBase {
 public:
  DiskDevicesCollector();
  FactList run(const CollectionConfig& config) const override;
};

class MemoryTopologyCollector final : public CollectorBase {
 public:
  MemoryTopologyCollector();
  FactList run(const CollectionConfig& config) const override;
};

class MemoryDevicesCollector final : public CollectorBase {
 public:
  MemoryDevicesCollector();
  FactList run(const CollectionConfig& config) const override;
};

using CollectorPtr = std::shared_ptr<Collector>;

}  // namespace hwpersonal
