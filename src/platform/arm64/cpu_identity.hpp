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

ArmCpuIdentity read_cpu_identity(int cpu = 0);

// Pure MIDR decoding and /proc/cpuinfo parsing helpers shared by the runtime
// probe and unit tests.
ArmCpuIdentity decode_midr(uint32_t midr);
bool parse_cpuinfo_midr(const std::string& cpuinfo, int cpu, uint32_t& midr);

}  // namespace hwpersonal::platform::arm64
