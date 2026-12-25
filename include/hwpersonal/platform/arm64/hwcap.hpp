#pragma once

#include <optional>
#include <string>

namespace hwpersonal::platform::arm64 {

struct ArmIsaInfo {
  bool supported = false;
  bool asimd = false;
  bool sve = false;
  bool sve2 = false;
  bool bf16 = false;
  bool i8mm = false;
  bool fp16 = false;
  bool sme = false;
  bool sme2 = false;
  std::optional<int> sve_vl_bytes;
};

// Reads AArch64 auxiliary vector capability bits and SVE vector length.
// On non-AArch64 builds, supported is false.
ArmIsaInfo read_isa_info();

}  // namespace hwpersonal::platform::arm64
