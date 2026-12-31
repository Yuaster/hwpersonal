#include "hwpersonal/collectors.hpp"

#include <optional>

#include "hwpersonal/platform/api.hpp"

namespace hwpersonal {

IsaArmCollector::IsaArmCollector() : CollectorBase("isa_arm") {}

FactList IsaArmCollector::run(const CollectionConfig& config) const {
  FactList facts;
  const auto profile = platform::read_isa_profile();
  const std::string source = "auxv:AT_HWCAP/AT_HWCAP2";
  if (!profile.supported || profile.architecture != "aarch64") {
    if (config.enabled("isa_arm", "unsupported")) {
      add_fact(facts, "isa_arm", "unsupported", nullptr, "enum",
               FactStatus::Unsupported, source);
    }
    return facts;
  }

  for (const auto& [name, value] : profile.flags) {
    if (config.enabled("isa_arm", name)) {
      add_fact(facts, "isa_arm", name, value, "bool", FactStatus::Ok, source);
    }
  }

  auto add_vector_length = [&](const char* name, const std::optional<int>& value,
                               const char* value_source) {
    if (!config.enabled("isa_arm", name)) {
      return;
    }
    if (value) {
      add_fact(facts, "isa_arm", name, *value, "bytes", FactStatus::Ok, value_source);
    } else {
      add_fact(facts, "isa_arm", name, nullptr, "bytes",
               FactStatus::NotAvailable, value_source);
    }
  };

  add_vector_length("sve_vl_bytes", profile.sve_vl_bytes, "prctl(PR_SVE_GET_VL)");
  add_vector_length("sme_vl_bytes", profile.sme_vl_bytes, "prctl(PR_SME_GET_VL)");
  return facts;
}

}  // namespace hwpersonal
