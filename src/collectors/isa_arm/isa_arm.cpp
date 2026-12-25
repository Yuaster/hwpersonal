#include "hwpersonal/collectors.hpp"

#include "hwpersonal/platform/arm64/hwcap.hpp"

namespace hwpersonal {

IsaArmCollector::IsaArmCollector() : CollectorBase("isa_arm") {}

FactList IsaArmCollector::run(const CollectionConfig& config) const {
  FactList facts;
  const auto info = platform::arm64::read_isa_info();
  const FactStatus status = info.supported ? FactStatus::Ok : FactStatus::Unsupported;
  const std::string source = "auxv:AT_HWCAP/AT_HWCAP2";

  auto add_bool = [&](const std::string& name, bool value) {
    if (config.enabled("isa_arm", name)) {
      add_fact(facts, "isa_arm", name, value, "bool", status, source);
    }
  };

  add_bool("fp", info.fp);
  add_bool("asimd", info.asimd);
  add_bool("aes", info.aes);
  add_bool("pmull", info.pmull);
  add_bool("sha1", info.sha1);
  add_bool("sha2", info.sha2);
  add_bool("crc32", info.crc32);
  add_bool("atomics", info.atomics);
  add_bool("fhm", info.fhm);
  add_bool("jscvt", info.jscvt);
  add_bool("fcma", info.fcma);
  add_bool("sha3", info.sha3);
  add_bool("sm3", info.sm3);
  add_bool("sm4", info.sm4);
  add_bool("asimddp", info.asimddp);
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
