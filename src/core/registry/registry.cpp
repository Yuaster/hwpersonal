#include "hwpersonal/collectors.hpp"

#include <utility>

namespace hwpersonal {

CollectorBase::CollectorBase(std::string name) : name_(std::move(name)) {}

std::string CollectorBase::name() const {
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

}  // namespace hwpersonal
