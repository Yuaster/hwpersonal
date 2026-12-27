#include "hwpersonal/collectors.hpp"

#include <optional>

#include "hwpersonal/platform/arm64/hwcap.hpp"

namespace hwpersonal {

IsaArmCollector::IsaArmCollector() : CollectorBase("isa_arm") {}

FactList IsaArmCollector::run(const CollectionConfig& config) const {
  FactList facts;
  const auto info = platform::arm64::read_isa_info();
  const FactStatus status = info.supported ? FactStatus::Ok : FactStatus::Unsupported;
  const std::string source = "auxv:AT_HWCAP/AT_HWCAP2";

  for (const auto& [name, value] : info.flags) {
    if (config.enabled("isa_arm", name)) {
      add_fact(facts, "isa_arm", name, value, "bool", status, source);
    }
  }

  auto add_vector_length = [&](const char* name, const std::optional<int>& value,
                               const char* value_source) {
    if (!config.enabled("isa_arm", name)) {
      return;
    }
    if (value) {
      add_fact(facts, "isa_arm", name, *value, "bytes", status, value_source);
    } else {
      add_fact(facts, "isa_arm", name, nullptr, "bytes",
               info.supported ? FactStatus::NotAvailable : FactStatus::Unsupported,
               value_source);
    }
  };

  add_vector_length("sve_vl_bytes", info.sve_vl_bytes, "prctl(PR_SVE_GET_VL)");
  add_vector_length("sme_vl_bytes", info.sme_vl_bytes, "prctl(PR_SME_GET_VL)");
  return facts;
}

}  // namespace hwpersonal
