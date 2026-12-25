#include "hwpersonal/collectors.hpp"

#include "hwpersonal/platform/x86/cpuid.hpp"

namespace hwpersonal {

IsaX86Collector::IsaX86Collector() : CollectorBase("isa_x86") {}

FactList IsaX86Collector::run(const CollectionConfig& config) const {
  FactList facts;
  const auto flags = platform::x86::read_isa_flags();
  bool supported = false;
#if defined(__x86_64__) || defined(__i386__)
  supported = true;
#endif

  for (const auto& [name, value] : flags) {
    if (!config.enabled("isa_x86", name)) {
      continue;
    }
    add_fact(facts, "isa_x86", name, value, "bool",
             supported ? FactStatus::Ok : FactStatus::Unsupported, "cpuid");
  }
  return facts;
}

}  // namespace hwpersonal
