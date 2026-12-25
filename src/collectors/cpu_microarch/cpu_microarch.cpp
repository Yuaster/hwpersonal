/*
 * x86 CPU identity/microarchitecture adapted from google/cpu_features 0.11.0
 * (Apache-2.0). AArch64 identity/microarchitecture adapted from
 * pytorch/cpuinfo commit 0d9e8c7 (BSD-2-Clause). See docs/sources.md.
 */

#include "hwpersonal/collectors.hpp"

#include "hwpersonal/platform/arm64/cpu_identity.hpp"
#include "hwpersonal/platform/x86/cpu_identity.hpp"

namespace hwpersonal {
namespace {

void append_unsupported(FactList& facts, const std::string& collector,
                        const std::string& metric, const std::string& source) {
  add_fact(facts, collector, metric, nullptr, "enum", FactStatus::Unsupported, source);
}

}  // namespace

CpuMicroarchCollector::CpuMicroarchCollector() : CollectorBase("cpu_microarch") {}

FactList CpuMicroarchCollector::run(const CollectionConfig& config) const {
  FactList facts;

#if defined(__x86_64__) || defined(__i386__)
  const auto identity = platform::x86::read_cpu_identity();
  const std::string source = "cpuid";
  const FactStatus status = identity.supported ? FactStatus::Ok : FactStatus::Unsupported;

  if (config.enabled("cpu_microarch", "vendor")) {
    add_fact(facts, "cpu_microarch", "vendor", identity.vendor, "string", status, source);
  }
  if (config.enabled("cpu_microarch", "brand_string")) {
    add_fact(facts, "cpu_microarch", "brand_string", identity.brand_string, "string",
             status, source);
  }
  if (config.enabled("cpu_microarch", "family")) {
    add_fact(facts, "cpu_microarch", "family", identity.family, "id", status, source);
  }
  if (config.enabled("cpu_microarch", "model")) {
    add_fact(facts, "cpu_microarch", "model", identity.model, "id", status, source);
  }
  if (config.enabled("cpu_microarch", "stepping")) {
    add_fact(facts, "cpu_microarch", "stepping", identity.stepping, "id", status, source);
  }
  if (config.enabled("cpu_microarch", "microarchitecture")) {
    add_fact(facts, "cpu_microarch", "microarchitecture", identity.microarchitecture, "enum",
             status, source);
  }

  for (const char* metric : {"arm_implementer", "arm_part", "arm_variant", "arm_revision",
                             "arm_midr"}) {
    if (config.enabled("cpu_microarch", metric)) {
      append_unsupported(facts, "cpu_microarch", metric, source);
    }
  }
#elif defined(__aarch64__)
  const auto identity = platform::arm64::read_cpu_identity();
  const std::string source =
      identity.source.empty() ? "cpuid-procfs" : identity.source;
  const FactStatus status = identity.supported ? FactStatus::Ok : FactStatus::Unsupported;

  if (config.enabled("cpu_microarch", "vendor")) {
    add_fact(facts, "cpu_microarch", "vendor", identity.vendor, "string", status, source);
  }
  if (config.enabled("cpu_microarch", "microarchitecture")) {
    add_fact(facts, "cpu_microarch", "microarchitecture", identity.microarchitecture, "enum",
             status, source);
  }
  if (config.enabled("cpu_microarch", "arm_implementer")) {
    add_fact(facts, "cpu_microarch", "arm_implementer", identity.implementer, "id", status,
             source);
  }
  if (config.enabled("cpu_microarch", "arm_part")) {
    add_fact(facts, "cpu_microarch", "arm_part", identity.part, "id", status, source);
  }
  if (config.enabled("cpu_microarch", "arm_variant")) {
    add_fact(facts, "cpu_microarch", "arm_variant", identity.variant, "id", status, source);
  }
  if (config.enabled("cpu_microarch", "arm_revision")) {
    add_fact(facts, "cpu_microarch", "arm_revision", identity.revision, "id", status, source);
  }
  if (config.enabled("cpu_microarch", "arm_midr")) {
    add_fact(facts, "cpu_microarch", "arm_midr", identity.midr, "id", status, source);
  }

  for (const char* metric : {"brand_string", "family", "model", "stepping"}) {
    if (config.enabled("cpu_microarch", metric)) {
      append_unsupported(facts, "cpu_microarch", metric, source);
    }
  }
#else
  for (const char* metric : {"vendor", "brand_string", "family", "model", "stepping",
                             "microarchitecture", "arm_implementer", "arm_part",
                             "arm_variant", "arm_revision", "arm_midr"}) {
    if (config.enabled("cpu_microarch", metric)) {
      append_unsupported(facts, "cpu_microarch", metric, "platform");
    }
  }
#endif

  return facts;
}

}  // namespace hwpersonal
