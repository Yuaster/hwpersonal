/*
 * Neutral ISA/microarchitecture interface implementation for the Linux
 * backend. Architecture-specific probing remains below this layer in
 * platform/x86 and platform/arm64; collectors consume only platform/isa.hpp.
 */

#include "hwpersonal/platform/isa.hpp"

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
#include <unistd.h>
#endif

#include "hwpersonal/platform/arm64/cpu_identity.hpp"
#include "hwpersonal/platform/arm64/hwcap.hpp"
#include "hwpersonal/platform/linux/runtime.hpp"
#include "hwpersonal/platform/x86/cpu_identity.hpp"
#include "hwpersonal/platform/x86/cpuid.hpp"

namespace hwpersonal::platform {
namespace {

bool flag_enabled(const std::map<std::string, bool>& flags, const char* name) {
  const auto it = flags.find(name);
  return it != flags.end() && it->second;
}

VectorRegisterClassInfo register_class(bool supported, int count, int width_bits) {
  return {supported, supported ? count : 0, width_bits};
}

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

}  // namespace

CpuIdentityInfo read_cpu_identity(int cpu) {
  CpuIdentityInfo info;
#if defined(__x86_64__) || defined(__i386__)
  (void)cpu;
  const auto identity = x86::read_cpu_identity();
  info.supported = identity.supported;
  info.microarchitecture = identity.microarchitecture;
  info.source = "cpuid";
#elif defined(__aarch64__)
  const auto identity = arm64::read_cpu_identity(cpu);
  info.supported = identity.supported;
  info.microarchitecture = identity.microarchitecture;
  info.source = identity.source.empty() ? "sysfs:/sys/devices/system/cpu/cpu*/regs/identification/midr_el1"
                                         : identity.source;
#else
  (void)cpu;
  info.source = "platform";
#endif
  return info;
}

VectorRegistersInfo read_vector_registers() {
  VectorRegistersInfo info;
#if defined(__x86_64__) || defined(__i386__)
  const auto identity = x86::read_cpu_identity();
  info.available = identity.supported;
  info.source = "cpuid";
  const auto flags = x86::read_isa_flags();
  const bool x86_64 = sizeof(void*) == 8;
  const int general_count = x86_64 ? 16 : 8;
  const bool sse = flag_enabled(flags, "sse") || flag_enabled(flags, "sse2");
  const bool avx = flag_enabled(flags, "avx") || flag_enabled(flags, "avx2") ||
                   flag_enabled(flags, "avx512f");
  const bool avx512 = flag_enabled(flags, "avx512f");
  const int wide_count = avx512 ? (x86_64 ? 32 : 8) : general_count;
  info.register_file_count =
      avx512 ? (x86_64 ? 32 : 8) : (sse ? general_count : 0);
  info.register_file_width_bits =
      avx512 ? 512 : (avx ? 256 : (sse ? 128 : 0));
  info.registers["xmm"] = register_class(sse, wide_count, 128);
  info.registers["ymm"] = register_class(avx, wide_count, 256);
  info.registers["zmm"] =
      register_class(avx512, avx512 ? (x86_64 ? 32 : 8) : 0, 512);
  info.registers["opmask"] = register_class(avx512, 8, 64);
#elif defined(__aarch64__)
  const auto identity = arm64::read_cpu_identity();
  const auto isa = arm64::read_isa_info();
  info.available = identity.supported;
  info.source = "auxv:AT_HWCAP/AT_HWCAP2,prctl";
  const bool neon = flag_enabled(isa.flags, "asimd") || flag_enabled(isa.flags, "fp");
  const bool sve = (flag_enabled(isa.flags, "sve") || flag_enabled(isa.flags, "sve2")) &&
                   isa.sve_vl_bytes && *isa.sve_vl_bytes > 0;
  const int sve_width = sve ? (*isa.sve_vl_bytes * 8) : 0;
  info.register_file_count = (neon || sve) ? 32 : 0;
  info.register_file_width_bits = sve ? sve_width : (neon ? 128 : 0);
  info.registers["neon"] = register_class(neon, 32, 128);
  info.registers["sve"] = register_class(sve, 32, sve_width);
#else
  info.available = false;
  info.source = "platform";
#endif
  return info;
}

AmxTileInfoResult read_amx_tile_info() {
  AmxTileInfoResult result;
#if defined(__x86_64__) || defined(__i386__)
  result.architecture_supported = true;
  result.source = "cpuid:leaf_1dh";
  const auto amx = x86::read_amx_tile_info();
  result.hardware_supported = amx.supported;
  result.info.max_palette = amx.max_palette;
  result.info.tile_registers = amx.tile_registers;
  result.info.max_rows = amx.max_rows;
  result.info.bytes_per_row = amx.bytes_per_row;
  result.info.bytes_per_tile = amx.bytes_per_tile;
  result.info.total_tile_bytes = amx.total_tile_bytes;
#else
  result.source = "platform";
#endif
  return result;
}

IsaProfile read_isa_profile() {
  IsaProfile profile;
#if defined(__x86_64__) || defined(__i386__)
  profile.architecture = sizeof(void*) == 8 ? "x86_64" : "i686";
  profile.supported = true;
  profile.flags = x86::read_isa_flags();
  profile.source = "cpuid";
#elif defined(__aarch64__)
  profile.architecture = "aarch64";
  const auto isa = arm64::read_isa_info();
  profile.supported = isa.supported;
  profile.flags = isa.flags;
  profile.sve_vl_bytes = isa.sve_vl_bytes;
  profile.sme_vl_bytes = isa.sme_vl_bytes;
  profile.source = "auxv:AT_HWCAP/AT_HWCAP2";
#else
  profile.architecture = "unknown";
  profile.source = "platform";
#endif
  return profile;
}

RuntimeCapabilities read_runtime_capabilities() {
  RuntimeCapabilities caps;
#if defined(__x86_64__) || defined(__i386__)
  caps.architecture = sizeof(void*) == 8 ? "x86_64" : "i686";
  caps.x86_architecture = true;
  caps.xcr0_mask = read_xcr0();
  caps.xcomp_supported_mask = read_xcomp(0x1021UL);
  caps.xcomp_permitted_mask = read_xcomp(0x1022UL);
  if (const auto permitted = caps.xcomp_permitted_mask) {
    caps.amx_tilecfg_permitted = ((*permitted >> 17) & 1ULL) != 0;
    caps.amx_tiledata_permitted = ((*permitted >> 18) & 1ULL) != 0;
  }
#elif defined(__aarch64__)
  caps.architecture = "aarch64";
  caps.aarch64_architecture = true;
  const auto arm = arm64::read_isa_info();
  caps.aarch64_isa_supported = arm.supported;
  caps.sve_vl_bytes = arm.sve_vl_bytes;
  caps.sme_vl_bytes = arm.sme_vl_bytes;
  if (arm.supported) {
    const auto flag = [&](const char* name) {
      const auto it = arm.flags.find(name);
      return it != arm.flags.end() && it->second;
    };
    caps.sve_permitted = flag("sve");
    caps.sme_permitted = flag("sme");
  }
#endif
  const auto entries = linux::read_proc_cpuinfo();
  if (entries && !entries->empty()) {
    caps.runtime_isa_flags = entries->front().flags;
  }
  return caps;
}

}  // namespace hwpersonal::platform
