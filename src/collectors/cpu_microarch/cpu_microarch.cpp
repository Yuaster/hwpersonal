/*
 * x86 CPU microarchitecture adapted from google/cpu_features 0.11.0
 * (Apache-2.0). AArch64 microarchitecture adapted from
 * pytorch/cpuinfo commit 0d9e8c7 (BSD-2-Clause). See docs/sources.md.
 */

#include "hwpersonal/collectors.hpp"

#include "hwpersonal/platform/arm64/cpu_identity.hpp"
#include "hwpersonal/platform/x86/cpu_identity.hpp"

namespace hwpersonal {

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
#elif defined(__aarch64__)
  const auto identity = platform::arm64::read_cpu_identity();
  const std::string source =
      identity.source.empty() ? "cpuid-procfs" : identity.source;
  const FactStatus status = identity.supported ? FactStatus::Ok : FactStatus::Unsupported;
  if (config.enabled("cpu_microarch", "microarchitecture")) {
    add_fact(facts, "cpu_microarch", "microarchitecture", identity.microarchitecture,
             "enum", status, source);
  }
#else
  if (config.enabled("cpu_microarch", "microarchitecture")) {
    add_fact(facts, "cpu_microarch", "microarchitecture", nullptr, "enum",
             FactStatus::Unsupported, "platform");
  }
#endif

  return facts;
}

}  // namespace hwpersonal
