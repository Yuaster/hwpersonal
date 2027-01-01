#include "hwpersonal/registry.hpp"

// Central metric-name catalog used by CLI configuration validation.
// Keep it in sync with config/collectors.json and config/metrics.json; the
// registry_consistency test verifies exact collector/metric agreement.
namespace hwpersonal {

const std::vector<CollectorMetricSpec>& registered_static_metric_specs() {
  static const std::vector<CollectorMetricSpec> specs = {
      {"cpu_arch", {"isa_architecture", "bit_width", "endianness"}},
      {"cpu_microarch", {"microarchitecture", "vector_registers", "amx_tile"}},
      {"cpu_cores", {"physical_cores", "logical_cpus", "online_cpu_list"}},
      {"cpu_mapping", {"logical_to_physical", "thread_siblings", "allowed_cpuset", "allowed_topology_summary", "per_core_details", "topology_summary"}},
      {"smt", {"smt_active", "threads_per_core"}},
      {"core_type", {"core_types", "core_type_cpu_lists"}},
      {"cpu_frequency", {"per_cpu_max_frequency_khz", "base_frequency_mhz"}},
      {"numa", {"numa_node_count", "numa_cpu_membership", "numa_cpu_to_node", "numa_online_nodes", "numa_distance_matrix", "numa_memory_total_bytes", "numa_node_details"}},
      {"cache_l1", {"size_bytes", "ways", "sets", "shared_cpu_list", "cache_id", "inclusive", "line_bytes"}},
      {"cache_l2", {"size_bytes", "ways", "sets", "shared_cpu_list", "cache_id", "inclusive", "line_bytes"}},
      {"cache_l3", {"total_size_bytes", "instance_count", "size_bytes_per_slice", "ways", "sets", "shared_cpu_list", "cache_id", "inclusive", "line_bytes"}},
      {"cache_other", {"line_bytes"}},
      {"tlb", {"tlb_entries"}},
      {"isa_x86", {"unsupported", "sse", "sse2", "sse3", "ssse3", "sse4_1", "sse4_2", "avx", "aes", "pclmulqdq", "sha", "bmi1", "bmi2", "popcnt", "movbe", "rdrand", "rdseed", "vmx", "svm", "smep", "smap", "avx2", "fma", "f16c", "avx_vnni", "avx512cd", "avx512_vp2intersect", "avx512f", "avx512dq", "avx512bw", "avx512vl", "avx512_vnni", "avx512_bf16", "avx512_fp16", "avx512_ifma", "avx512_vbmi", "avx512_vbmi2", "avx512_vpopcntdq", "avx512_bitalg", "gfni", "vaes", "vpclmulqdq", "amx_tile", "amx_bf16", "amx_int8", "amx_fp16", "fpu", "tsc", "cx8", "clfsh", "mmx", "sse4a", "fma4", "hle", "rtm", "erms", "clflushopt", "clwb", "smx", "sgx", "cx16", "dca", "ss", "adx", "lzcnt", "movdiri", "movdir64b", "fs_rep_mov", "fz_rep_movsb", "fs_rep_stosb", "fs_rep_cmpsb_scasb", "lam", "uai", "avx512er", "avx512pf", "avx512_4vnniw", "avx512_4vbmi2", "avx512_4fmaps", "avx512_second_fma"}},
      {"isa_arm", {"unsupported", "fp", "asimd", "evtstrm", "aes", "pmull", "sha1", "sha2", "crc32", "atomics", "fphp", "asimdhp", "cpuid", "rdm", "jscvt", "fcma", "lrcpc", "dcpop", "sha3", "sm3", "sm4", "asimddp", "sha512", "sve", "fhm", "dit", "uscat", "ilrcpc", "flagm", "ssbs", "sb", "paca", "pacg", "f8mm", "sme_mop4", "dcpodp", "sve2", "sveaes", "svepmull", "svebitperm", "svesha3", "svesm4", "flagm2", "frint", "svei8mm", "svef32mm", "svef64mm", "svebf16", "i8mm", "bf16", "dgh", "rng", "bti", "mte", "ecv", "afp", "rpres", "mte3", "sme", "smei16i64", "smef64f64", "smei8i32", "smef16f32", "smeb16f32", "smef32f32", "smefa64", "sve_vl_bytes", "wfxt", "ebf16", "sveebf16", "cssc", "rprfm", "sve2p1", "sme2", "sme2p1", "smei16i32", "smebi32i32", "smeb16b16", "smef16f16", "mops", "hbc", "sveb16b16", "lrcpc3", "lse128", "fpmr", "lut", "faminmax", "f8cvt", "f8fma", "f8dp4", "f8dp2", "f8e4m3", "f8e5m2", "smelutv2", "smef8f16", "smef8f32", "smesf8fma", "smesf8dp4", "smesf8dp2", "poe", "fp16", "sme_vl_bytes"}},
      {"disk_devices", {"device_count", "devices", "device_mapping"}},
      {"memory_topology", {"memory_access_attributes", "memory_side_cache", "memory_tiers", "cxl_devices"}},
      {"memory_devices", {"memory_devices", "memory_summary"}},
  };
  return specs;
}

const std::vector<CollectorMetricSpec>& registered_runtime_metric_specs() {
  static const std::vector<CollectorMetricSpec> specs = {
      {"cpu_virtualization_runtime", {"allowed_cpu_mask", "vcpu_count", "visible_online_cpu_count", "overcommit_ratio", "steal_percent", "sample_window_ms"}},
      {"cpu_quota_runtime", {"sample_window_ms", "cpu_max", "cpu_quota_cores", "cpu_weight", "nr_periods", "nr_throttled", "throttled_usec", "throttle_ratio", "psi_some_avg10", "psi_some_avg60", "psi_some_avg300", "psi_full_avg10", "psi_full_avg60", "psi_full_avg300"}},
      {"cpu_isolation_runtime", {"cpuset_cpus_effective", "isolated_cpus", "nohz_full_cpus", "smt_active"}},
      {"cpu_utilization_runtime", {"sample_window_ms", "per_cpu_user_percent", "per_cpu_system_percent", "per_cpu_idle_percent", "cpu_utilization_percent", "loadavg_1m", "loadavg_5m", "loadavg_15m", "processes_running", "processes_blocked", "runqueue_per_cpu", "cpu_seconds_total", "cpu_online"}},
      {"cpu_frequency_runtime", {"cpuinfo_current_frequency_khz", "cpuinfo_average_frequency_khz", "cpuinfo_min_frequency_khz", "cpuinfo_max_frequency_khz", "scaling_current_frequency_khz", "scaling_min_frequency_khz", "scaling_max_frequency_khz", "scaling_governor", "scaling_available_governors"}},
      {"cpu_resctrl_runtime", {"resctrl_memory_bandwidth_bytes_total", "resctrl_llc_occupancy_bytes"}},
      {"cpu_capability_runtime", {"xcr0_mask", "xcomp_supported_mask", "xcomp_permitted_mask", "amx_tilecfg_permitted", "amx_tiledata_permitted", "runtime_isa_flags", "sve_vl_bytes", "sme_vl_bytes", "sve_permitted", "sme_permitted"}},
      {"cpu_performance_runtime", {"sustained_gflops_fp64", "sustained_gflops_fp32", "sustained_gops_int64", "multithread_gflops_fp64", "multithread_gflops_fp32", "multithread_gops_int64", "multithread_scaling_summary", "multithread_measurement_context", "multithread_placement", "multithread_smt_scaling", "cache_latency_ns", "cache_read_bandwidth_gbps", "cache_write_bandwidth_gbps", "core_to_core_latency_ns", "core_to_core_latency_summary"}},
      {"numa_runtime", {"sample_window_ms", "numa_available", "numa_policy_mode", "numa_policy_nodemask", "numa_preferred_node", "numa_interleave_node", "numa_mems_allowed", "numa_run_node_mask", "numa_cpuset_mems_effective", "numa_balancing", "numa_node_memory_bytes", "numa_node_hugepages", "numa_node_stats", "process_numa_maps", "numa_weighted_interleave_weights"}},
      {"disk_io_runtime", {"sample_window_ms", "disk_io_counters", "disk_io_rates", "cgroup_io_stat", "cgroup_io_max", "cgroup_io_weight", "io_pressure"}},
      {"disk_space_runtime", {"sample_window_ms", "filesystems"}},
      {"disk_performance_runtime", {"disk_performance"}},
      {"memory_capacity_runtime", {"sample_window_ms", "meminfo", "cgroup_memory", "cgroup_memory_stat", "cgroup_memory_numa_stat", "oom_policy", "cgroup_memory_events", "cgroup_memory_events_local"}},
      {"memory_pressure_runtime", {"sample_window_ms", "memory_pressure", "cgroup_memory_pressure"}},
      {"memory_vm_runtime", {"sample_window_ms", "base_page_bytes", "transparent_hugepage", "hugepages", "zone_watermarks"}},
      {"memory_performance_runtime", {"memory_performance", "memory_pmu"}},
  };
  return specs;
}

}  // namespace hwpersonal
