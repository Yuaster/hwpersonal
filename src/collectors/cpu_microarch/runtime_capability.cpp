/*
 * Runtime-exposed CPU capability facts: XCR0/XCOMP permission state, raw
 * /proc/cpuinfo flags, and AArch64 SVE/SME VL visibility. On x86 the XCR0
 * xgetbv and arch_prctl(ARCH_GET_XCOMP_*) query names follow Linux UAPI and
 * the numactl/procfs style used elsewhere in this project.
 */

#include "hwpersonal/runtime_collectors.hpp"

#include <cerrno>
#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#if defined(__x86_64__) || defined(__i386__)
#include <cpuid.h>
#endif

#ifdef __linux__
#include <sys/syscall.h>
#endif

#include "hwpersonal/platform/arm64/hwcap.hpp"
#include "hwpersonal/platform/linux/runtime.hpp"

namespace hwpersonal {
namespace {

#if defined(__x86_64__) || defined(__i386__)
bool has_xsave_osxsave() {
  unsigned int eax = 0;
  unsigned int ebx = 0;
  unsigned int ecx = 0;
  unsigned int edx = 0;
  if (!__get_cpuid(1, &eax, &ebx, &ecx, &edx)) return false;
  return (ecx & (1u << 26)) != 0 && (ecx & (1u << 27)) != 0;
}

std::optional<uint64_t> read_xcr0() {
  if (!has_xsave_osxsave()) return std::nullopt;
  uint32_t eax = 0;
  uint32_t edx = 0;
  asm volatile("xgetbv" : "=a"(eax), "=d"(edx) : "c"(0));
  return (static_cast<uint64_t>(edx) << 32) | eax;
}

std::optional<uint64_t> read_xcomp(unsigned long command) {
#ifdef SYS_arch_prctl
  unsigned long value = 0;
  errno = 0;
  if (syscall(SYS_arch_prctl, command, &value) == 0) {
    return static_cast<uint64_t>(value);
  }
#else
  (void)command;
#endif
  return std::nullopt;
}
#endif

void add_bool_or_na(FactList& facts,
                    const std::string& collector,
                    const char* metric,
                    const std::optional<bool>& value,
                    const char* source) {
  if (value) {
    add_fact(facts, collector, metric, *value, "bool", FactStatus::Ok, source);
  } else {
    add_fact(facts, collector, metric, nullptr, "bool",
             FactStatus::NotAvailable, source);
  }
}

}  // namespace

CpuCapabilityRuntimeCollector::CpuCapabilityRuntimeCollector()
    : RuntimeCollectorBase("cpu_capability_runtime") {}

FactList CpuCapabilityRuntimeCollector::run(
    const CollectionConfig& config,
    const RuntimeCollectionContext& context) const {
  (void)context;
  FactList facts;
  const std::string collector = "cpu_capability_runtime";

  if (config.enabled(collector, "xcr0_mask")) {
#if defined(__x86_64__) || defined(__i386__)
    const auto xcr0 = read_xcr0();
    if (xcr0) {
      add_fact(facts, collector, "xcr0_mask", *xcr0, "bitmask", FactStatus::Ok,
               "xgetbv(0)");
    } else {
      add_fact(facts, collector, "xcr0_mask", nullptr, "bitmask",
               FactStatus::NotAvailable, "xgetbv(0)");
    }
#else
    add_fact(facts, collector, "xcr0_mask", nullptr, "bitmask",
             FactStatus::Unsupported, "xgetbv(0)");
#endif
  }

  if (config.enabled(collector, "xcomp_supported_mask") ||
      config.enabled(collector, "xcomp_permitted_mask") ||
      config.enabled(collector, "amx_tilecfg_permitted") ||
      config.enabled(collector, "amx_tiledata_permitted")) {
#if defined(__x86_64__) || defined(__i386__)
    const auto supported = read_xcomp(0x1021UL /* ARCH_GET_XCOMP_SUPP */);
    const auto permitted = read_xcomp(0x1022UL /* ARCH_GET_XCOMP_PERM */);
    if (config.enabled(collector, "xcomp_supported_mask")) {
      if (supported) {
        add_fact(facts, collector, "xcomp_supported_mask", *supported, "bitmask",
                 FactStatus::Ok, "arch_prctl(ARCH_GET_XCOMP_SUPP)");
      } else {
        add_fact(facts, collector, "xcomp_supported_mask", nullptr, "bitmask",
                 FactStatus::NotAvailable, "arch_prctl(ARCH_GET_XCOMP_SUPP)");
      }
    }
    if (config.enabled(collector, "xcomp_permitted_mask")) {
      if (permitted) {
        add_fact(facts, collector, "xcomp_permitted_mask", *permitted, "bitmask",
                 FactStatus::Ok, "arch_prctl(ARCH_GET_XCOMP_PERM)");
      } else {
        add_fact(facts, collector, "xcomp_permitted_mask", nullptr, "bitmask",
                 FactStatus::NotAvailable, "arch_prctl(ARCH_GET_XCOMP_PERM)");
      }
    }
    if (config.enabled(collector, "amx_tilecfg_permitted")) {
      add_bool_or_na(facts, collector, "amx_tilecfg_permitted",
                     permitted ? std::optional<bool>(((*permitted >> 17) & 1ULL) != 0)
                               : std::nullopt,
                     "arch_prctl(ARCH_GET_XCOMP_PERM)");
    }
    if (config.enabled(collector, "amx_tiledata_permitted")) {
      add_bool_or_na(facts, collector, "amx_tiledata_permitted",
                     permitted ? std::optional<bool>(((*permitted >> 18) & 1ULL) != 0)
                               : std::nullopt,
                     "arch_prctl(ARCH_GET_XCOMP_PERM)");
    }
#else
    if (config.enabled(collector, "xcomp_supported_mask")) {
      add_fact(facts, collector, "xcomp_supported_mask", nullptr, "bitmask",
               FactStatus::Unsupported, "arch_prctl(ARCH_GET_XCOMP_SUPP)");
    }
    if (config.enabled(collector, "xcomp_permitted_mask")) {
      add_fact(facts, collector, "xcomp_permitted_mask", nullptr, "bitmask",
               FactStatus::Unsupported, "arch_prctl(ARCH_GET_XCOMP_PERM)");
    }
    if (config.enabled(collector, "amx_tilecfg_permitted")) {
      add_fact(facts, collector, "amx_tilecfg_permitted", nullptr, "bool",
               FactStatus::Unsupported, "arch_prctl(ARCH_GET_XCOMP_PERM)");
    }
    if (config.enabled(collector, "amx_tiledata_permitted")) {
      add_fact(facts, collector, "amx_tiledata_permitted", nullptr, "bool",
               FactStatus::Unsupported, "arch_prctl(ARCH_GET_XCOMP_PERM)");
    }
#endif
  }

  if (config.enabled(collector, "runtime_isa_flags")) {
    const auto entries = platform::linux::read_proc_cpuinfo();
    JsonValue flags = JsonValue::array();
    if (entries && !entries->empty()) {
      for (const auto& flag : entries->front().flags) {
        flags.push_back(flag);
      }
    }
    if (!flags.empty()) {
      add_fact(facts, collector, "runtime_isa_flags", std::move(flags), "list",
               FactStatus::Ok, "procfs:/proc/cpuinfo(flags/Features)");
    } else {
      add_fact(facts, collector, "runtime_isa_flags", nullptr, "list",
               FactStatus::NotAvailable, "procfs:/proc/cpuinfo(flags/Features)");
    }
  }

  if (config.enabled(collector, "sve_vl_bytes") ||
      config.enabled(collector, "sme_vl_bytes") ||
      config.enabled(collector, "sve_permitted") ||
      config.enabled(collector, "sme_permitted")) {
    const auto arm = platform::arm64::read_isa_info();
    if (config.enabled(collector, "sve_vl_bytes")) {
      if (arm.sve_vl_bytes) {
        add_fact(facts, collector, "sve_vl_bytes", *arm.sve_vl_bytes, "bytes",
                 FactStatus::Ok, "prctl(PR_SVE_GET_VL)");
      } else {
        add_fact(facts, collector, "sve_vl_bytes", nullptr, "bytes",
                 arm.supported ? FactStatus::NotAvailable : FactStatus::Unsupported,
                 "prctl(PR_SVE_GET_VL)");
      }
    }
    if (config.enabled(collector, "sme_vl_bytes")) {
      if (arm.sme_vl_bytes) {
        add_fact(facts, collector, "sme_vl_bytes", *arm.sme_vl_bytes, "bytes",
                 FactStatus::Ok, "prctl(PR_SME_GET_VL)");
      } else {
        add_fact(facts, collector, "sme_vl_bytes", nullptr, "bytes",
                 arm.supported ? FactStatus::NotAvailable : FactStatus::Unsupported,
                 "prctl(PR_SME_GET_VL)");
      }
    }
    if (config.enabled(collector, "sve_permitted")) {
      if (arm.supported) {
        add_fact(facts, collector, "sve_permitted",
                 arm.flags.count("sve") != 0 && arm.flags.at("sve"), "bool",
                 FactStatus::Ok, "auxv/prctl(PR_SVE_GET_VL)");
      } else {
        add_fact(facts, collector, "sve_permitted", nullptr, "bool",
                 FactStatus::Unsupported, "auxv/prctl(PR_SVE_GET_VL)");
      }
    }
    if (config.enabled(collector, "sme_permitted")) {
      if (arm.supported) {
        add_fact(facts, collector, "sme_permitted",
                 arm.flags.count("sme") != 0 && arm.flags.at("sme"), "bool",
                 FactStatus::Ok, "auxv/prctl(PR_SME_GET_VL)");
      } else {
        add_fact(facts, collector, "sme_permitted", nullptr, "bool",
                 FactStatus::Unsupported, "auxv/prctl(PR_SME_GET_VL)");
      }
    }
  }

  return facts;
}

}  // namespace hwpersonal
