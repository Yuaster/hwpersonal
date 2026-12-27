#pragma once

#include <map>
#include <string>

namespace hwpersonal::platform::x86 {

// Returns the x86 feature flags used by the static profile.
// On non-x86 builds, every flag is false.
std::map<std::string, bool> read_isa_flags();

struct AmxTileInfo {
  bool supported = false;
  int max_palette = 0;
  int tile_registers = 0;
  int max_rows = 0;
  int bytes_per_row = 0;
  int bytes_per_tile = 0;
  int total_tile_bytes = 0;
};

// Reads AMX tile palette geometry from CPUID leaf 1DH. On non-x86 builds or
// CPUs without AMX tile support, supported is false.
AmxTileInfo read_amx_tile_info();

}  // namespace hwpersonal::platform::x86
