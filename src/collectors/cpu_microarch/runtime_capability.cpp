/*
 * Runtime-exposed CPU capability facts exposed through the platform-neutral
 * capability interface. Architecture-specific XCR0/XCOMP/AMX/SVE/SME probing
 * lives in the platform backend.
 */

#include "hwpersonal/runtime_collectors.hpp"

#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "hwpersonal/platform/api.hpp"

namespace hwpersonal {

CpuCapabilityRuntimeCollector::CpuCapabilityRuntimeCollector()
    : RuntimeCollectorBase("cpu_capability_runtime") {}

FactList CpuCapabilityRuntimeCollector::run(
    const CollectionConfig& config,
    const RuntimeCollectionContext& context) const {
  (void)context;
  FactList facts;
  const std::string collector = "cpu_capability_runtime";
  const auto caps = platform::read_runtime_capabilities();

  if (config.enabled(collector, "xcr0_mask")) {
    if (!caps.x86_architecture) {
      add_fact(facts, collector, "xcr0_mask", nullptr, "bitmask",
               FactStatus::Unsupported, "xgetbv(0)");
    } else if (caps.xcr0_mask) {
      add_fact(facts, collector, "xcr0_mask", *caps.xcr0_mask, "bitmask",
               FactStatus::Ok, "xgetbv(0)");
    } else {
      add_fact(facts, collector, "xcr0_mask", nullptr, "bitmask",
               FactStatus::NotAvailable, "xgetbv(0)");
    }
  }

  if (config.enabled(collector, "xcomp_supported_mask")) {
    if (!caps.x86_architecture) {
      add_fact(facts, collector, "xcomp_supported_mask", nullptr, "bitmask",
               FactStatus::Unsupported, "arch_prctl(ARCH_GET_XCOMP_SUPP)");
    } else if (caps.xcomp_supported_mask) {
      add_fact(facts, collector, "xcomp_supported_mask", *caps.xcomp_supported_mask,
               "bitmask", FactStatus::Ok, "arch_prctl(ARCH_GET_XCOMP_SUPP)");
    } else {
      add_fact(facts, collector, "xcomp_supported_mask", nullptr, "bitmask",
               FactStatus::NotAvailable, "arch_prctl(ARCH_GET_XCOMP_SUPP)");
    }
  }

  if (config.enabled(collector, "xcomp_permitted_mask")) {
    if (!caps.x86_architecture) {
      add_fact(facts, collector, "xcomp_permitted_mask", nullptr, "bitmask",
               FactStatus::Unsupported, "arch_prctl(ARCH_GET_XCOMP_PERM)");
    } else if (caps.xcomp_permitted_mask) {
      add_fact(facts, collector, "xcomp_permitted_mask", *caps.xcomp_permitted_mask,
               "bitmask", FactStatus::Ok, "arch_prctl(ARCH_GET_XCOMP_PERM)");
    } else {
      add_fact(facts, collector, "xcomp_permitted_mask", nullptr, "bitmask",
               FactStatus::NotAvailable, "arch_prctl(ARCH_GET_XCOMP_PERM)");
    }
  }

  if (config.enabled(collector, "amx_tilecfg_permitted")) {
    if (!caps.x86_architecture) {
      add_fact(facts, collector, "amx_tilecfg_permitted", nullptr, "bool",
               FactStatus::Unsupported, "arch_prctl(ARCH_GET_XCOMP_PERM)");
    } else if (caps.amx_tilecfg_permitted) {
      add_fact(facts, collector, "amx_tilecfg_permitted", *caps.amx_tilecfg_permitted,
               "bool", FactStatus::Ok, "arch_prctl(ARCH_GET_XCOMP_PERM)");
    } else {
      add_fact(facts, collector, "amx_tilecfg_permitted", nullptr, "bool",
               FactStatus::NotAvailable, "arch_prctl(ARCH_GET_XCOMP_PERM)");
    }
  }

  if (config.enabled(collector, "amx_tiledata_permitted")) {
    if (!caps.x86_architecture) {
      add_fact(facts, collector, "amx_tiledata_permitted", nullptr, "bool",
               FactStatus::Unsupported, "arch_prctl(ARCH_GET_XCOMP_PERM)");
    } else if (caps.amx_tiledata_permitted) {
      add_fact(facts, collector, "amx_tiledata_permitted", *caps.amx_tiledata_permitted,
               "bool", FactStatus::Ok, "arch_prctl(ARCH_GET_XCOMP_PERM)");
    } else {
      add_fact(facts, collector, "amx_tiledata_permitted", nullptr, "bool",
               FactStatus::NotAvailable, "arch_prctl(ARCH_GET_XCOMP_PERM)");
    }
  }

  if (config.enabled(collector, "runtime_isa_flags")) {
    JsonValue flags = JsonValue::array();
    for (const auto& flag : caps.runtime_isa_flags) flags.push_back(flag);
    if (!flags.empty()) {
      add_fact(facts, collector, "runtime_isa_flags", std::move(flags), "list",
               FactStatus::Ok, "procfs:/proc/cpuinfo(flags/Features)");
    } else {
      add_fact(facts, collector, "runtime_isa_flags", nullptr, "list",
               FactStatus::NotAvailable, "procfs:/proc/cpuinfo(flags/Features)");
    }
  }

  const auto add_arm_vector_length = [&](const char* metric,
                                         const std::optional<int>& value,
                                         const char* source) {
    if (!config.enabled(collector, metric)) return;
    if (!caps.aarch64_architecture) {
      add_fact(facts, collector, metric, nullptr, "bytes", FactStatus::Unsupported,
               source);
    } else if (value) {
      add_fact(facts, collector, metric, *value, "bytes", FactStatus::Ok, source);
    } else {
      add_fact(facts, collector, metric, nullptr, "bytes",
               caps.aarch64_isa_supported ? FactStatus::NotAvailable
                                          : FactStatus::Unsupported,
               source);
    }
  };
  add_arm_vector_length("sve_vl_bytes", caps.sve_vl_bytes,
                        "prctl(PR_SVE_GET_VL)");
  add_arm_vector_length("sme_vl_bytes", caps.sme_vl_bytes,
                        "prctl(PR_SME_GET_VL)");

  const auto add_arm_permitted = [&](const char* metric,
                                     const std::optional<bool>& value,
                                     const char* source) {
    if (!config.enabled(collector, metric)) return;
    if (!caps.aarch64_architecture) {
      add_fact(facts, collector, metric, nullptr, "bool", FactStatus::Unsupported,
               source);
    } else if (value) {
      add_fact(facts, collector, metric, *value, "bool", FactStatus::Ok, source);
    } else {
      add_fact(facts, collector, metric, nullptr, "bool",
               caps.aarch64_isa_supported ? FactStatus::NotAvailable
                                          : FactStatus::Unsupported,
               source);
    }
  };
  add_arm_permitted("sve_permitted", caps.sve_permitted,
                    "auxv/prctl(PR_SVE_GET_VL)");
  add_arm_permitted("sme_permitted", caps.sme_permitted,
                    "auxv/prctl(PR_SME_GET_VL)");

  return facts;
}

}  // namespace hwpersonal
