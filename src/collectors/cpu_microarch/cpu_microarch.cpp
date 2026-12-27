/*
 * x86 CPU microarchitecture and register-file details adapted from
 * google/cpu_features 0.11.0 (Apache-2.0). AArch64 microarchitecture and
 * vector register lengths adapted from pytorch/cpuinfo commit 0d9e8c7
 * (BSD-2-Clause). See docs/sources.md.
 */

#include "hwpersonal/collectors.hpp"

#include <map>
#include <string>
#include <utility>

#include "hwpersonal/platform/arm64/cpu_identity.hpp"
#include "hwpersonal/platform/arm64/hwcap.hpp"
#include "hwpersonal/platform/x86/cpu_identity.hpp"
#include "hwpersonal/platform/x86/cpuid.hpp"

namespace hwpersonal {
namespace {

#if defined(__x86_64__) || defined(__i386__) || defined(__aarch64__)

bool flag_enabled(const std::map<std::string, bool>& flags, const char* name) {
  const auto it = flags.find(name);
  return it != flags.end() && it->second;
}

JsonValue register_class(bool supported, int count, int width_bits) {
  JsonValue entry = JsonValue::object();
  entry["supported"] = supported;
  entry["count"] = supported ? count : 0;
  entry["width_bits"] = width_bits;
  entry["total_bytes"] = supported ? count * width_bits / 8 : 0;
  return entry;
}

#endif

#if defined(__x86_64__) || defined(__i386__)

JsonValue x86_vector_registers(const std::map<std::string, bool>& flags) {
  const bool x86_64 = sizeof(void*) == 8;
  const int general_count = x86_64 ? 16 : 8;
  const bool sse = flag_enabled(flags, "sse") || flag_enabled(flags, "sse2");
  const bool avx = flag_enabled(flags, "avx") || flag_enabled(flags, "avx2") ||
                   flag_enabled(flags, "avx512f");
  const bool avx512 = flag_enabled(flags, "avx512f");
  const int wide_count = avx512 ? (x86_64 ? 32 : 8) : general_count;
  const int register_file_width = avx512 ? 512 : (avx ? 256 : (sse ? 128 : 0));

  JsonValue registers = JsonValue::object();
  registers["register_file_count"] =
      avx512 ? (x86_64 ? 32 : 8) : (sse ? general_count : 0);
  registers["register_file_width_bits"] = register_file_width;
  registers["xmm"] = register_class(sse, wide_count, 128);
  registers["ymm"] = register_class(avx, wide_count, 256);
  registers["zmm"] = register_class(avx512, avx512 ? (x86_64 ? 32 : 8) : 0, 512);
  registers["opmask"] = register_class(avx512, 8, 64);
  return registers;
}

#endif

#if defined(__aarch64__)

JsonValue arm64_vector_registers(const platform::arm64::ArmIsaInfo& isa) {
  const bool neon = flag_enabled(isa.flags, "asimd") || flag_enabled(isa.flags, "fp");
  const bool sve = (flag_enabled(isa.flags, "sve") || flag_enabled(isa.flags, "sve2")) &&
                   isa.sve_vl_bytes && *isa.sve_vl_bytes > 0;
  const int sve_width = sve ? (*isa.sve_vl_bytes * 8) : 0;
  JsonValue registers = JsonValue::object();
  registers["register_file_count"] = (neon || sve) ? 32 : 0;
  registers["register_file_width_bits"] = sve ? sve_width : (neon ? 128 : 0);
  registers["neon"] = register_class(neon, 32, 128);
  registers["sve"] = register_class(sve, 32, sve_width);
  return registers;
}

#endif

}  // namespace

CpuMicroarchCollector::CpuMicroarchCollector() : CollectorBase("cpu_microarch") {}

FactList CpuMicroarchCollector::run(const CollectionConfig& config) const {
  FactList facts;

#if defined(__x86_64__) || defined(__i386__)
  const auto identity = platform::x86::read_cpu_identity();
  const FactStatus status = identity.supported ? FactStatus::Ok : FactStatus::Unsupported;
  if (config.enabled("cpu_microarch", "microarchitecture")) {
    add_fact(facts, "cpu_microarch", "microarchitecture", identity.microarchitecture,
             "enum", status, "cpuid");
  }
  if (config.enabled("cpu_microarch", "vector_registers")) {
    if (identity.supported) {
      const auto flags = platform::x86::read_isa_flags();
      add_fact(facts, "cpu_microarch", "vector_registers", x86_vector_registers(flags),
               "table", FactStatus::Ok, "cpuid");
    } else {
      add_fact(facts, "cpu_microarch", "vector_registers", nullptr, "table",
               FactStatus::Unsupported, "cpuid");
    }
  }
  if (config.enabled("cpu_microarch", "amx_tile")) {
    const auto amx = platform::x86::read_amx_tile_info();
    if (amx.supported) {
      JsonValue tile = JsonValue::object();
      tile["hardware_supported"] = true;
      tile["max_palette"] = amx.max_palette;
      tile["palette"] = 1;
      tile["tile_registers"] = amx.tile_registers;
      tile["max_rows"] = amx.max_rows;
      tile["bytes_per_row"] = amx.bytes_per_row;
      tile["bytes_per_tile"] = amx.bytes_per_tile;
      tile["total_tile_bytes"] = amx.total_tile_bytes;
      tile["tile_config_bytes"] = 64;
      add_fact(facts, "cpu_microarch", "amx_tile", std::move(tile), "table",
               FactStatus::Ok, "cpuid:leaf_1dh");
    } else {
      add_fact(facts, "cpu_microarch", "amx_tile", nullptr, "table",
               FactStatus::NotAvailable, "cpuid:leaf_1dh");
    }
  }
#elif defined(__aarch64__)
  const auto identity = platform::arm64::read_cpu_identity();
  const std::string source =
      identity.source.empty() ? "cpuid-procfs" : identity.source;
  const FactStatus status = identity.supported ? FactStatus::Ok : FactStatus::Unsupported;
  if (config.enabled("cpu_microarch", "microarchitecture")) {
    add_fact(facts, "cpu_microarch", "microarchitecture", identity.microarchitecture,
             "enum", status, source);
  }
  if (config.enabled("cpu_microarch", "vector_registers")) {
    if (identity.supported) {
      const auto isa = platform::arm64::read_isa_info();
      add_fact(facts, "cpu_microarch", "vector_registers",
               arm64_vector_registers(isa), "table", FactStatus::Ok,
               "auxv:AT_HWCAP/AT_HWCAP2,prctl");
    } else {
      add_fact(facts, "cpu_microarch", "vector_registers", nullptr, "table",
               FactStatus::Unsupported, "auxv:AT_HWCAP/AT_HWCAP2,prctl");
    }
  }
  if (config.enabled("cpu_microarch", "amx_tile")) {
    add_fact(facts, "cpu_microarch", "amx_tile", nullptr, "table",
             FactStatus::Unsupported, "platform");
  }
#else
  if (config.enabled("cpu_microarch", "microarchitecture")) {
    add_fact(facts, "cpu_microarch", "microarchitecture", nullptr, "enum",
             FactStatus::Unsupported, "platform");
  }
  if (config.enabled("cpu_microarch", "vector_registers")) {
    add_fact(facts, "cpu_microarch", "vector_registers", nullptr, "table",
             FactStatus::Unsupported, "platform");
  }
  if (config.enabled("cpu_microarch", "amx_tile")) {
    add_fact(facts, "cpu_microarch", "amx_tile", nullptr, "table",
             FactStatus::Unsupported, "platform");
  }
#endif

  return facts;
}

}  // namespace hwpersonal
