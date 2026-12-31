#include "hwpersonal/collectors.hpp"

#include <bit>

#include "hwpersonal/platform/api.hpp"

namespace hwpersonal {

CpuArchCollector::CpuArchCollector() : CollectorBase("cpu_arch") {}

FactList CpuArchCollector::run(const CollectionConfig& config) const {
  FactList facts;

  if (config.enabled("cpu_arch", "isa_architecture")) {
    const auto architecture = platform::read_os_architecture();
    add_fact(facts, "cpu_arch", "isa_architecture", architecture.name, "enum",
             FactStatus::Ok, architecture.source);
  }

  if (config.enabled("cpu_arch", "bit_width")) {
    add_fact(facts, "cpu_arch", "bit_width", static_cast<int>(sizeof(void*) * 8), "bits",
             FactStatus::Ok, "platform");
  }

  if (config.enabled("cpu_arch", "endianness")) {
    const std::string endian =
        std::endian::native == std::endian::little ? "little" : "big";
    add_fact(facts, "cpu_arch", "endianness", endian, "enum", FactStatus::Ok, "platform");
  }

  return facts;
}

}  // namespace hwpersonal
