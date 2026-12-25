#include "hwpersonal/collectors.hpp"

#include <bit>
#include <sys/utsname.h>

namespace hwpersonal {

CpuArchCollector::CpuArchCollector() : CollectorBase("cpu_arch") {}

FactList CpuArchCollector::run(const CollectionConfig& config) const {
  FactList facts;

  if (config.enabled("cpu_arch", "isa_architecture")) {
    std::string arch = "unknown";
    std::string source = "uname";
    struct utsname uts {};
    if (uname(&uts) == 0) {
      arch = uts.machine;
    } else {
#if defined(__x86_64__)
      arch = "x86_64";
#elif defined(__i386__)
      arch = "i686";
#elif defined(__aarch64__)
      arch = "aarch64";
#elif defined(__arm__)
      arch = "arm";
#else
      arch = "unknown";
#endif
      source = "compile-definition";
    }
    add_fact(facts, "cpu_arch", "isa_architecture", arch, "enum", FactStatus::Ok, source);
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
