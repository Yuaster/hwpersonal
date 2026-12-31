#pragma once

#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace hwpersonal::platform {

struct CpuIdentityInfo {
  bool supported = false;
  std::string microarchitecture = "unknown";
  std::string source;
};

struct VectorRegisterClassInfo {
  bool supported = false;
  int count = 0;
  int width_bits = 0;
};

struct VectorRegistersInfo {
  bool available = false;
  int register_file_count = 0;
  int register_file_width_bits = 0;
  std::map<std::string, VectorRegisterClassInfo> registers;
  std::string source;
};

struct AmxTileInfo {
  int max_palette = 0;
  int tile_registers = 0;
  int max_rows = 0;
  int bytes_per_row = 0;
  int bytes_per_tile = 0;
  int total_tile_bytes = 0;
};

struct AmxTileInfoResult {
  bool architecture_supported = false;
  bool hardware_supported = false;
  AmxTileInfo info;
  std::string source;
};

struct IsaProfile {
  std::string architecture = "unknown";
  bool supported = false;
  std::map<std::string, bool> flags;
  std::optional<int> sve_vl_bytes;
  std::optional<int> sme_vl_bytes;
  std::string source;
};

struct RuntimeCapabilities {
  std::string architecture = "unknown";
  bool x86_architecture = false;
  bool aarch64_architecture = false;
  bool aarch64_isa_supported = false;
  std::optional<std::uint64_t> xcr0_mask;
  std::optional<std::uint64_t> xcomp_supported_mask;
  std::optional<std::uint64_t> xcomp_permitted_mask;
  std::optional<bool> amx_tilecfg_permitted;
  std::optional<bool> amx_tiledata_permitted;
  std::optional<int> sve_vl_bytes;
  std::optional<int> sme_vl_bytes;
  std::optional<bool> sve_permitted;
  std::optional<bool> sme_permitted;
  std::vector<std::string> runtime_isa_flags;
};

CpuIdentityInfo read_cpu_identity(int cpu = 0);
VectorRegistersInfo read_vector_registers();
AmxTileInfoResult read_amx_tile_info();
IsaProfile read_isa_profile();
RuntimeCapabilities read_runtime_capabilities();

}  // namespace hwpersonal::platform
