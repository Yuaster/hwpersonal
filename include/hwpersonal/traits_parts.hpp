#pragma once

#include "hwpersonal/traits.hpp"

namespace hwpersonal::traits {

void append_cpu_arch(const FactLayer& facts, JsonValue& out);
void append_cpu_microarch(const FactLayer& facts, JsonValue& out);
void append_cpu_cores(const FactLayer& facts, JsonValue& out);
void append_cpu_mapping(const FactLayer& facts, JsonValue& out);
void append_smt(const FactLayer& facts, JsonValue& out);
void append_core_type(const FactLayer& facts, JsonValue& out);
void append_cpu_frequency(const FactLayer& facts, JsonValue& out);
void append_numa(const FactLayer& facts, JsonValue& out);
void append_cache_l1(const FactLayer& facts, JsonValue& out);
void append_cache_l2(const FactLayer& facts, JsonValue& out);
void append_cache_l3(const FactLayer& facts, JsonValue& out);
void append_cache_other(const FactLayer& facts, JsonValue& out);
void append_tlb(const FactLayer& facts, JsonValue& out);
void append_isa_x86(const FactLayer& facts, JsonValue& out);
void append_isa_arm(const FactLayer& facts, JsonValue& out);
void append_disk_devices(const FactLayer& facts, JsonValue& out);
void append_memory_topology(const FactLayer& facts, JsonValue& out);
void append_memory_devices(const FactLayer& facts, JsonValue& out);

// Dynamic CPU runtime traits (one feature per runtime collector/hardware part).
void append_cpu_virtualization_runtime(const FactLayer& facts, JsonValue& out);
void append_cpu_isolation_runtime(const FactLayer& facts, JsonValue& out);
void append_cpu_quota_runtime(const FactLayer& facts, JsonValue& out);
void append_cpu_utilization_runtime(const FactLayer& facts, JsonValue& out);
void append_cpu_resctrl_runtime(const FactLayer& facts, JsonValue& out);
void append_cpu_frequency_runtime(const FactLayer& facts, JsonValue& out);
void append_numa_runtime(const FactLayer& facts, JsonValue& out);
void append_cpu_capability(const FactLayer& facts, JsonValue& out);
void append_cpu_capability_runtime(const FactLayer& facts, JsonValue& out);
void append_cpu_performance_runtime(const FactLayer& facts, JsonValue& out);
void append_disk_io_runtime(const FactLayer& facts, JsonValue& out);
void append_disk_space_runtime(const FactLayer& facts, JsonValue& out);
void append_disk_performance_runtime(const FactLayer& facts, JsonValue& out);
void append_memory_capacity_runtime(const FactLayer& facts, JsonValue& out);
void append_memory_pressure_runtime(const FactLayer& facts, JsonValue& out);
void append_memory_vm_runtime(const FactLayer& facts, JsonValue& out);
void append_memory_performance_runtime(const FactLayer& facts, JsonValue& out);

// Cross-layer static + dynamic features used by CompleteTraitsDispatchBus.
void append_combined_cpu(const JsonValue& static_traits,
                         const JsonValue& runtime_traits,
                         JsonValue& out);

}  // namespace hwpersonal::traits
