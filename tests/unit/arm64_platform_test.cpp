#include <algorithm>

#include "hwpersonal/platform/api.hpp"

int main() {
  using namespace hwpersonal::platform;

  const auto architecture = read_os_architecture();
  if (architecture.name != "aarch64") {
    return 1;
  }

  const auto profile = read_isa_profile();
  if (!profile.supported || profile.architecture != "aarch64") {
    return 2;
  }
  const auto flag = [&](const char* name) {
    const auto it = profile.flags.find(name);
    return it != profile.flags.end() && it->second;
  };
  if (!flag("fp") || !flag("asimd")) {
    return 3;
  }

  const auto identity = read_cpu_identity(0);
  if (!identity.supported || identity.source.empty() ||
      identity.microarchitecture.empty()) {
    return 4;
  }

  const auto vector = read_vector_registers();
  if (!vector.available) {
    return 5;
  }
  const auto neon = vector.registers.find("neon");
  if (neon == vector.registers.end() || !neon->second.supported ||
      neon->second.count != 32 || neon->second.width_bits != 128) {
    return 6;
  }

  const auto runtime = read_runtime_capabilities();
  if (!runtime.aarch64_architecture || !runtime.aarch64_isa_supported) {
    return 7;
  }

  if (path_exists("/sys/devices/system/cpu/cpu0/topology")) {
    if (online_cpus().empty()) {
      return 8;
    }
    const auto topology = read_cpu_topology();
    if (topology.empty()) {
      return 9;
    }
    for (const auto& entry : topology) {
      if (entry.cpu < 0 || entry.core < 0) {
        return 10;
      }
      if (std::find(entry.siblings.begin(), entry.siblings.end(), entry.cpu) ==
          entry.siblings.end()) {
        return 11;
      }
    }
  }

  if (path_exists("/sys/devices/system/cpu/cpu0/cache/index0") &&
      read_cache_instances().empty()) {
    return 12;
  }
  return 0;
}
