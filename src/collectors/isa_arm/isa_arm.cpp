#include "hwpersonal/collectors.hpp"

#include "hwpersonal/platform/arm64/hwcap.hpp"

namespace hwpersonal {

FactList collect_isa_arm(const CollectionConfig& config) {
  FactList facts;
  const auto info = platform::arm64::read_isa_info();
  const FactStatus status = info.supported ? FactStatus::Ok : FactStatus::Unsupported;
  const std::string source = "auxv:AT_HWCAP/AT_HWCAP2";

  auto add_bool = [&](const std::string& name, bool value) {
    if (config.enabled("isa_arm", name)) {
      add_fact(facts, "isa_arm", name, value, "bool", status, source);
    }
  };

  add_bool("asimd", info.asimd);
  add_bool("sve", info.sve);
  add_bool("sve2", info.sve2);
  add_bool("bf16", info.bf16);
  add_bool("i8mm", info.i8mm);
  add_bool("fp16", info.fp16);
  add_bool("sme", info.sme);
  add_bool("sme2", info.sme2);

  if (config.enabled("isa_arm", "sve_vl_bytes")) {
    if (info.sve_vl_bytes) {
      add_fact(facts, "isa_arm", "sve_vl_bytes", *info.sve_vl_bytes, "bytes", status,
               "prctl(PR_SVE_GET_VL)");
    } else {
      add_fact(facts, "isa_arm", "sve_vl_bytes", nullptr, "bytes",
               info.supported ? FactStatus::NotAvailable : FactStatus::Unsupported,
               "prctl(PR_SVE_GET_VL)");
    }
  }
  return facts;
}

}  // namespace hwpersonal
