#pragma once

#include <cstdint>
#include <string>

namespace hwpersonal::platform::arm64 {

struct ArmCpuIdentity {
  bool supported = false;
  uint32_t midr = 0;
  int implementer = -1;
  int part = -1;
  int variant = -1;
  int revision = -1;
  std::string vendor = "unknown";
  std::string microarchitecture = "unknown";
  std::string source;
};

ArmCpuIdentity read_cpu_identity();

}  // namespace hwpersonal::platform::arm64
