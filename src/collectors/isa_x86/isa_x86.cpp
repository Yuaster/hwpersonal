#include "hwpersonal/collectors.hpp"

#include "hwpersonal/platform/api.hpp"

namespace hwpersonal {

IsaX86Collector::IsaX86Collector() : CollectorBase("isa_x86") {}

FactList IsaX86Collector::run(const CollectionConfig& config) const {
  FactList facts;
  const auto profile = platform::read_isa_profile();
  const bool supported = profile.supported &&
                         (profile.architecture == "x86_64" ||
                          profile.architecture == "i686");
  if (!supported) {
    if (config.enabled("isa_x86", "unsupported")) {
      add_fact(facts, "isa_x86", "unsupported", nullptr, "enum",
               FactStatus::Unsupported, "cpuid");
    }
    return facts;
  }

  for (const auto& [name, value] : profile.flags) {
    if (!config.enabled("isa_x86", name)) {
      continue;
    }
    add_fact(facts, "isa_x86", name, value, "bool", FactStatus::Ok, "cpuid");
  }
  return facts;
}

}  // namespace hwpersonal
