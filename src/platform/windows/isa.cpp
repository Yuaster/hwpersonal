/*
 * Windows implementation of the neutral ISA/microarchitecture interface.
 * x86 probing reuses the project's cpu_features/hwloc-adapted backend.
 */

#include "hwpersonal/platform/isa.hpp"

#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <vector>

#include "hwpersonal/platform/api.hpp"
#include "hwpersonal/platform/x86/cpu_identity.hpp"
#include "hwpersonal/platform/x86/cpuid.hpp"
#include "hwpersonal/platform/x86/cpuid_portable.hpp"

namespace hwpersonal::platform {
namespace {

bool flag_enabled(const std::map<std::string, bool>& flags, const char* name) {
  const auto it = flags.find(name);
  return it != flags.end() && it->second;
}

VectorRegisterClassInfo register_class(bool supported, int count, int width_bits) {
  return {supported, supported ? count : 0, width_bits};
}

#if defined(_M_X64) || defined(_M_IX86) || defined(__x86_64__) || defined(__i386__)
bool is_x86_architecture(const std::string& architecture) {
  return architecture == "x86_64" || architecture == "i686";
}

bool has_xsave_osxsave() {
  std::uint32_t eax = 0;
  std::uint32_t ebx = 0;
  std::uint32_t ecx = 0;
  std::uint32_t edx = 0;
  x86::detail::cpuid_count(1, 0, eax, ebx, ecx, edx);
  return (ecx & (1u << 26)) != 0 && (ecx & (1u << 27)) != 0;
}
#endif

}  // namespace

CpuIdentityInfo read_cpu_identity(int cpu) {
  CpuIdentityInfo info;
  (void)cpu;
#if defined(_M_X64) || defined(_M_IX86) || defined(__x86_64__) || defined(__i386__)
  const auto architecture = read_os_architecture();
  if (is_x86_architecture(architecture.name)) {
    const auto identity = x86::read_cpu_identity();
    info.supported = identity.supported;
    info.microarchitecture = identity.microarchitecture;
    info.source = "cpuid";
    return info;
  }
#endif
  info.source = "platform";
  return info;
}

VectorRegistersInfo read_vector_registers() {
  VectorRegistersInfo info;
#if defined(_M_X64) || defined(_M_IX86) || defined(__x86_64__) || defined(__i386__)
  const auto architecture = read_os_architecture();
  if (!is_x86_architecture(architecture.name)) {
    info.source = "platform";
    return info;
  }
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
#else
  info.source = "platform";
#endif
  return info;
}

AmxTileInfoResult read_amx_tile_info() {
  AmxTileInfoResult result;
#if defined(_M_X64) || defined(_M_IX86) || defined(__x86_64__) || defined(__i386__)
  const auto architecture = read_os_architecture();
  if (is_x86_architecture(architecture.name)) {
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
    return result;
  }
#endif
  result.source = "platform";
  return result;
}

IsaProfile read_isa_profile() {
  IsaProfile profile;
  const auto architecture = read_os_architecture();
  profile.architecture = architecture.name;
#if defined(_M_X64) || defined(_M_IX86) || defined(__x86_64__) || defined(__i386__)
  if (is_x86_architecture(architecture.name)) {
    profile.supported = true;
    profile.flags = x86::read_isa_flags();
    profile.source = "cpuid";
    return profile;
  }
#endif
  profile.supported = false;
  profile.source = "platform";
  return profile;
}

RuntimeCapabilities read_runtime_capabilities() {
  RuntimeCapabilities caps;
  const auto architecture = read_os_architecture();
  caps.architecture = architecture.name;
#if defined(_M_X64) || defined(_M_IX86) || defined(__x86_64__) || defined(__i386__)
  if (is_x86_architecture(architecture.name)) {
    caps.x86_architecture = true;
    if (has_xsave_osxsave()) {
      caps.xcr0_mask = x86::detail::xgetbv_value(0);
    }
    const auto flags = x86::read_isa_flags();
    for (const auto& [name, enabled] : flags) {
      if (enabled) caps.runtime_isa_flags.push_back(name);
    }
  }
#endif
  return caps;
}

}  // namespace hwpersonal::platform
