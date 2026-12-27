#include "hwpersonal/collectors.hpp"

#include "hwpersonal/platform/x86/cpuid.hpp"

namespace hwpersonal {

IsaX86Collector::IsaX86Collector() : CollectorBase("isa_x86") {}

FactList IsaX86Collector::run(const CollectionConfig& config) const {
  FactList facts;
  bool supported = false;
#if defined(__x86_64__) || defined(__i386__)
  supported = true;
#endif
  if (!supported) {
    if (config.enabled("isa_x86", "unsupported")) {
      add_fact(facts, "isa_x86", "unsupported", nullptr, "enum",
               FactStatus::Unsupported, "cpuid");
    }
    return facts;
  }

  const auto flags = platform::x86::read_isa_flags();
  for (const auto& [name, value] : flags) {
    if (!config.enabled("isa_x86", name)) {
      continue;
    }
    add_fact(facts, "isa_x86", name, value, "bool", FactStatus::Ok, "cpuid");
  }
  return facts;
}

}  // namespace hwpersonal
