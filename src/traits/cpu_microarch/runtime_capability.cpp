#include "hwpersonal/traits_parts.hpp"
#include "hwpersonal/utils/traits_helpers.hpp"

namespace hwpersonal::traits {

void append_cpu_capability_runtime(const FactLayer& facts, JsonValue& out) {
  JsonValue capability = JsonValue::object();
  traits_helpers::copy_trait_fields(
      facts, capability, "cpu_capability_runtime",
      {"xcr0_mask", "xcr0_bits", "xcomp_supported_mask", "xcomp_permitted_mask",
       "amx_tilecfg_permitted", "amx_tiledata_permitted", "runtime_isa_flags",
       "runtime_isa_flag_count", "sve_vl_bytes", "sme_vl_bytes", "sve_permitted",
       "sme_permitted"});
  if (!capability.empty()) {
    out["cpu_capability_runtime"] = std::move(capability);
  }
}

}  // namespace hwpersonal::traits
