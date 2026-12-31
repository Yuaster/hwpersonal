#pragma once

#include <string>

namespace hwpersonal::platform::x86 {

struct X86CpuIdentity {
  bool supported = false;
  std::string vendor;
  std::string brand_string;
  int family = -1;
  int model = -1;
  int stepping = -1;
  // Lower-case upstream microarchitecture identifier, or "unknown".
  std::string microarchitecture = "unknown";
};

X86CpuIdentity read_cpu_identity();

}  // namespace hwpersonal::platform::x86
