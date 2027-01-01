#include <cstdint>
#include <string>

#include "platform/arm64/cpu_identity.hpp"

namespace {

int test_decode_midr() {
  using hwpersonal::platform::arm64::ArmCpuIdentity;
  using hwpersonal::platform::arm64::decode_midr;

  const ArmCpuIdentity empty = decode_midr(0);
  if (empty.supported || empty.microarchitecture != "unknown") {
    return 1;
  }

  const ArmCpuIdentity kunpeng = decode_midr(UINT32_C(0x481FD010));
  if (!kunpeng.supported || kunpeng.implementer != 0x48 ||
      kunpeng.variant != 0x1 || kunpeng.part != 0xD01 ||
      kunpeng.revision != 0 || kunpeng.vendor != "huawei" ||
      kunpeng.microarchitecture != "taishan_v110") {
    return 2;
  }

  const ArmCpuIdentity a76 = decode_midr(UINT32_C(0x410FD0B0));
  if (!a76.supported || a76.vendor != "arm" ||
      a76.microarchitecture != "cortex_a76") {
    return 3;
  }

  const ArmCpuIdentity v2 = decode_midr(UINT32_C(0x410FD4F0));
  if (!v2.supported || v2.vendor != "arm" ||
      v2.microarchitecture != "neoverse_v2") {
    return 4;
  }

  return 0;
}

int test_parse_cpuinfo_midr() {
  using hwpersonal::platform::arm64::parse_cpuinfo_midr;

  const std::string cpuinfo =
      "processor\t: 0\n"
      "BogoMIPS\t: 200.00\n"
      "Features\t: fp asimd\n"
      "CPU implementer\t: 0x41\n"
      "CPU architecture: 8\n"
      "CPU variant\t: 0x0\n"
      "CPU part\t: 0xd03\n"
      "CPU revision\t: 4\n"
      "\n"
      "processor\t: 1\n"
      "BogoMIPS\t: 200.00\n"
      "Features\t: fp asimd\n"
      "CPU implementer\t: 0x48\n"
      "CPU architecture: 8\n"
      "CPU variant\t: 0x1\n"
      "CPU part\t: 0xd01\n"
      "CPU revision\t: 0\n"
      "\n";

  uint32_t midr = 0;
  if (!parse_cpuinfo_midr(cpuinfo, 0, midr) || midr != UINT32_C(0x410FD034)) {
    return 1;
  }
  midr = 0;
  if (!parse_cpuinfo_midr(cpuinfo, 1, midr) || midr != UINT32_C(0x481FD010)) {
    return 2;
  }
  if (parse_cpuinfo_midr(cpuinfo, 2, midr)) {
    return 3;
  }
  if (parse_cpuinfo_midr(cpuinfo, -1, midr)) {
    return 4;
  }
  if (parse_cpuinfo_midr("processor : 0\nFeatures : fp asimd\n", 0, midr)) {
    return 5;
  }
  if (parse_cpuinfo_midr(
          "processor : 0\nCPU implementer : 0x41\nCPU architecture: 7\n"
          "CPU part : 0xd03\n",
          0, midr)) {
    return 6;
  }
  if (!parse_cpuinfo_midr(
          "processor : 0\nCPU implementer : 0x41\nCPU part : 0xd03\n",
          0, midr) ||
      midr != UINT32_C(0x410FD030)) {
    return 7;
  }
  return 0;
}

}  // namespace

int main() {
  if (const int rc = test_decode_midr(); rc != 0) {
    return rc;
  }
  if (const int rc = test_parse_cpuinfo_midr(); rc != 0) {
    return 10 + rc;
  }
  return 0;
}
