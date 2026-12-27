#pragma once

#include <map>
#include <optional>
#include <string>

namespace hwpersonal::platform::arm64 {

struct ArmIsaInfo {
  bool supported = false;
  std::map<std::string, bool> flags;
  std::optional<int> sve_vl_bytes;
  std::optional<int> sme_vl_bytes;
};

// Reads AArch64 auxiliary vector capability bits, /proc/cpuinfo Features
// fallback, and SVE/SME vector length. On non-AArch64 builds, supported is
// false and all feature flags are false.
ArmIsaInfo read_isa_info();

}  // namespace hwpersonal::platform::arm64
