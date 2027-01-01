# 上游代码复用与来源记录

本项目按硬件信息部位组织采集器，但部分 Linux/架构相关的解析与检测逻辑直接复用并适配自以下开源项目。上游源码已重新组织到本项目的 `src/platform/` 与 `src/collectors/` 目录中；项目构建不链接这些硬件采集项目，也不包含其完整工程/构建系统。

## 1. 上游版本

| 项目 | 版本/commit | 本地来源 | 许可证 |
|---|---|---|---|
| `pytorch/cpuinfo` | `0d9e8c783663a96e299a6d9ee5ae5bb5ed96e07a` | `/home/user/cpuinfo` | BSD-2-Clause |
| `open-mpi/hwloc` | 2.16.0 | vcpkg buildtree 源码快照 `hwloc-2-*` | BSD-3-Clause |
| `google/cpu_features` | 0.11.0 | vcpkg buildtree 源码快照 `cpu-features/src/v0.11.0-*` | Apache-2.0 |
| `prometheus/node_exporter` | `c6e43ff0230c20abfd84f2b5d92adb8eea4b5c88`（2026-12-19） | `/home/user/node_exporter` | Apache-2.0 |
| `numactl/numactl` | `542d051afd602dff57da7547485c8dbf4376e1b1`（2026-12-21） | `/home/user/numactl` | LGPL-2.1（libnuma/sysfs/distance）；同时保留上游 GPL-2.0 许可证说明 |
| `nlohmann/json` | 3.12.0 | vcpkg 依赖 | MIT |

许可证原文保存在 `docs/licenses/`：

- `hwloc-COPYING`
- `cpuinfo-LICENSE`
- `cpu-features-LICENSE`
- `node-exporter-LICENSE`
- `numactl-LICENSE.LGPL2.1`
- `numactl-LICENSE.GPL2`
- `nlohmann-json-LICENSE.MIT`

## 2. 代码映射

### 2.1 `src/platform/linux/sysfs.cpp`

复用来源：`hwloc 2.16.0 hwloc/topology-linux.c`，以及 `cpuinfo src/linux/cpulist.c`。

| 本项目函数/逻辑 | 上游来源 | 适配说明 |
|---|---|---|
| `parse_cpu_list()` / `parse_entry()` / `parse_number()` | `cpuinfo src/linux/cpulist.c` | 保留上游 CPU list/range 解析流程，回调改为写入 `std::vector<int>` |
| `read_path_as_cpumask()` | `hwloc hwloc__read_path_as_cpumask()` | 保留“逗号分隔 32-bit cpumask、右侧低位”的解析规则，输出改为 CPU 编号向量 |
| `online_cpus()` | `hwloc look_sysfscpu()` | 优先读 `/sys/devices/system/cpu/online`，缺失时扫描 `cpuN` 并检查 per-CPU `online`/`topology` 目录 |
| `read_cpu_topology()` | `hwloc look_sysfscpu()` | 复用新内核 `core_cpus`/`package_cpus`/`die_cpus`/`cluster_cpus` 与旧内核 `thread_siblings`/`core_siblings` 的 cpumask 兼容逻辑、`*_list` fallback、在线 CPU 交集过滤；保留 AMD compute-unit `threadwithcoreid` 判断（sibling core_id 不同则视为独立 core）；读取 `physical_package_id`、`core_id`、`die_id`、`cluster_id`、`cpu_capacity`；sysfs 无 topology 目录时回退到 `src/platform/x86/cpuid_topology.cpp` |
| `read_cache_instances()` | `hwloc look_sysfscpu()` 缓存发现段 | 复用 `cache/index0..9` 遍历、`shared_cpu_map` 优先/`shared_cpu_list` fallback、空 shared map 时回退到核心 sibling 集合、仅处理 cacheset 首个 CPU 的去重方式，以及由 size/line/sets/physical_line_partition 推导 associativity 的规则；sysfs 无结果或缺少某个 level/type 时，用 x86 CPUID 缓存按 level/type 补齐 |
| `read_cpu_max_frequency_khz()`、`read_cpu_base_frequency_mhz()` | `hwloc hwloc_fill_sysfscpukinds_arrays()` | 复用 `cpufreq/cpuinfo_max_freq`、`cpufreq/base_frequency` 与 `acpi_cppc/nominal_freq` fallback 路径和单位换算 |
| `read_core_type_cpu_sets()` | `hwloc look_sysfscpukinds_by_freq()`、`look_sysfscpukinds_by_pmu_sets()`、`look_sysfscpukinds_by_midr_regs()` | 保留 `/sys/devices/cpu_core/cpus`、`/sys/devices/cpu_atom/cpus`、`/sys/devices/cpu_lowpower/cpus` PMU 分组；无 PMU 时按 `cpu_capacity`、基础频率、最大频率（忽略 10% 以内 turbo 差异）和 ARM `regs/identification/midr_el1` 分组 |

### 2.1.1 `src/platform/x86/cpuid_cache.cpp`

复用来源：`hwloc 2.16.0 hwloc/topology-x86.c`。

| 本项目函数/逻辑 | 上游来源 | 适配说明 |
|---|---|---|
| `add_amd_legacy_cache()` / `read_amd_caches_legacy()` | `setup__amd_cache_legacy()` / `read_amd_caches_legacy()` | 保留 AMD 旧 CPUID `0x80000005`/`0x80000006` 的 L1D/L1I/L2/L3 解码、ways 表和大小计算 |
| `read_amd_caches_topoext()` / `add_deterministic_cache()` | `read_amd_caches_topoext()` | 保留 AMD topoext `0x8000001D` 的确定性缓存解码 |
| `read_intel_caches()` | `read_intel_caches()` | 保留 Intel/Zhaoxin `CPUID.04H` 的 Data/Instruction/Unified 缓存解码、完全相联位处理 |
| `read_cpuid_caches()` 厂商路由 | `look_proc()` 缓存选择段 | 依据 CPUID vendor 和 `0x80000001` topoext 位选择 Intel/AMD/legacy 路径；在 sysfs 无缓存或缺少某个 level/type 时由 `read_cache_instances()` 合并回退 |

### 2.1.2 `src/platform/x86/cpuid_topology.cpp`

复用来源：`hwloc 2.16.0 hwloc/topology-x86.c`，作为 sysfs topology 目录不可用时的最后回退。

| 本项目函数/逻辑 | 上游来源 | 适配说明 |
|---|---|---|
| `read_extended_topo()` | `read_extended_topo()` | 复用 Intel `0x1F`/`0x0B` 与 AMD `0x80000026` 的 x2APIC 层级解析、无效 domain/无 thread 终止条件和 core/die/complex/package 提取 |
| `read_amd_cores_legacy()` / `read_amd_cores_topoext()` | 同名函数 | 保留 AMD `0x80000008`/`0x8000001E` 的 package/core 回退解析 |
| `read_intel_cores_legacy()` | `look_proc()` 中 `CPUID.04H`/legacy 逻辑 | 保留 Intel/Zhaoxin 最大逻辑处理器与 `CPUID.04H` 最大 core 数推导 |
| `read_cpuid_topology()` | `look_procs()` | 按 CPU 绑定、读取 CPUID、恢复原始 affinity mask；每个 CPU 读取后组合为 package/core/die/cluster 条目 |
| `read_cpuid_hybrid_core_types()` | `look_cpukinds_intel()`、`look_cpukinds_amd()`、`look_proc()` | 保留 Intel `CPUID.1AH`（Atom/Core）和 AMD `CPUID.80000026H`（P/E/LP）混合核心类型回退；由 `read_core_type_cpu_sets()` 在 PMU/capacity 不可用时调用 |

### 2.1.3 `src/platform/x86/cpuid_tlb.cpp`

复用来源：`google/cpu_features 0.11.0` 的 `include/cpu_features_cache_info.h` 与 `src/impl_x86__base_implementation.inl` 中 `GetCacheLevelInfo()` / `ParseLeaf2()` / `GetX86CacheInfo()` 的 TLB descriptor 表；补充 Intel SDM CPUID leaf `0x18` deterministic address translation parameters 解析。

| 本项目函数/逻辑 | 上游来源/规范 | 适配说明 |
|---|---|---|
| `read_leaf18_tlbs()` | Intel SDM CPUID leaf `0x18` | 解析 deterministic TLB 的 type、level、page size bitmap、ways、sets、entries、fully-associative 标志和 shared logical processors |
| `read_leaf2_tlbs()` | `google/cpu_features` `ParseLeaf2()` / `GetCacheLevelInfo()` 的 TLB 条目 | 当 leaf `0x18` 不可用时，从 CPUID leaf `0x02` descriptor bytes 中读取 TLB/DTLB/STLB 条目；仅保留 TLB 相关 descriptor |
| `read_x86_tlb_entries()` | `GetX86CacheInfo()` 路由思路 | 优先 leaf `0x18`，为空时回退 leaf `0x02`；非 x86 返回空 |

### 2.2 `src/collectors/cpu_mapping/cpu_mapping.cpp`

复用来源：`hwloc 2.16.0 hwloc/topology-linux.c`。

- `read_allowed_cpus()` 复用 `hwloc_linux_find_kernel_nr_cpus()` 和 `hwloc_linux_get_tid_cpubind()` 的动态 CPU set 分配、`sched_getaffinity()` 调用和逐 CPU 检查逻辑，避免依赖固定 `CPU_SETSIZE`。

### 2.3 `src/collectors/numa/numa.cpp`

复用来源：`hwloc 2.16.0 list_sysfsnode()`。

- 复用优先读取 `/sys/devices/system/node/online`、缺失时扫描 `/sys/devices/system/node/nodeN` 的节点枚举逻辑；节点 CPU 归属优先读取 `nodeN/cpumap`，缺失时回退到 `nodeN/cpulist`，并兼容空 CPU 集的纯内存节点。

### 2.4 `src/collectors/cpu_frequency/cpu_frequency.cpp`、`src/collectors/core_type/core_type.cpp`

复用来源：`hwloc 2.16.0 hwloc/topology-linux.c`。

- 频率与 CPU 类型判断委托给 `src/platform/linux/sysfs.cpp` 中移植的 `read_cpu_*` / `read_core_type_cpu_sets()`；
- collector 只负责按 `config/collectors.json` 开关输出 fact。

### 2.5 `src/platform/x86/cpuid.cpp`

复用来源：`google/cpu_features 0.11.0`：

- `src/impl_x86__base_implementation.inl`
- `include/internal/bit_utils.h`
- `include/internal/cpuid_x86.h`

复用内容包括：

- `Leaf`、`GetCpuidLeaf()`、`GetXCR0Eax()`、`SafeCpuIdEx()`、`ReadLeaves()`；
- `IsBitSet()`、`ExtractBitRange()`；
- `MASK_XMM`/`MASK_YMM`/`MASK_MASKREG`/`MASK_ZMM*`/`MASK_XTILE*` 和 `HasXmmOsXSave()`/`HasYmmOsXSave()`/`HasZmmOsXSave()`/`HasTmmOsXSave()`；
- `X86Features` 与 `ParseCpuId()` 的完整特性位判断：基础/标量扩展、x87/MMX/SSE 系列、AVX/AVX-512 子扩展、AMX、AES/SHA/GFNI/VAES、位操作/内存/安全扩展以及新的 FP/REP 指令标志；
- `HasSecondFMA()` 的 Intel Skylake-SP/Cannon Lake/Ice Lake 品牌字符串判断；
- `ParseExtraAMDCpuId()` 的 AMD/Hygon `sse4a`、`fma4`、`uai` 判断。

适配内容：保留上游特性位并额外输出本项目已有的 `vmx`/`svm`/`smep`/`smap` 字段；输出从上游结构体映射为 `std::map<std::string, bool>`，配置开关控制每个 flag。

### 2.6 `src/platform/arm64/hwcap.cpp`

复用来源：`pytorch/cpuinfo` commit `0d9e8c7` 与 `google/cpu_features` 0.11.0：

- `src/arm/linux/hwcap.c`：`getauxval(AT_HWCAP/AT_HWCAP2)` 读取；
- `src/arm/linux/api.h`：AArch64 HWCAP/HWCAP2 位定义；
- `src/arm/midr.h`：MIDR implementer/part 掩码和核心识别键；
- `src/arm/linux/aarch64-isa.c`：FP16/RDM MIDR 白名单回退（Cortex-A55/A65/A75/A76/A77、Neoverse N1/V1/N2/V2/V3、Kryo、Exynos 等）、SVE/SME vector length 的 `prctl(PR_SVE_GET_VL)`/`prctl(PR_SME_GET_VL)` 读取、SME/SME2 基础特性校验逻辑；
- `google/cpu_features 0.11.0` 的 `include/internal/hwcaps.h`、`include/cpuinfo_aarch64.h`、`src/impl_aarch64__base_implementation.inl`：完整 AArch64 HWCAP/HWCAP2 位表，包括基础 SIMD/加密、SVE/SVE2 子扩展、SME/SME2 子扩展、FP8、指针认证、MTE、原子/内存/分支提示等静态 ISA 标志。

额外兼容：参考 `google/cpu_features` 的 `/proc/self/auxv` 和 `/proc/cpuinfo` Features fallback 模式：按 AArch64 `Elf64_auxv_t` 读取 HWCAP/HWCAP2，从 `/proc/cpuinfo` 的 `Features` 补全对应 flag（`rdm` 兼容 `asimdrdm`、`fhm` 兼容 `asimdfhm`、`bf16` 兼容 `svebf16`），并在 MIDR sysfs 不存在时从 `CPU implementer`/`CPU part` 字段组装 MIDR。

### 2.7 `src/platform/x86/cpu_identity.cpp`

复用来源：`google/cpu_features 0.11.0`：

- `src/impl_x86__base_implementation.inl` 的 `GetX86Microarchitecture()`；
- `include/cpuinfo_x86.h` 的 vendor 字符串和微架构枚举集合。

适配内容：从 CPUID 读取 vendor/family/model/stepping/brand string，将上游枚举返回值映射为本项目小写字符串标识（如 `intel_skylake`、`amd_zen4`、`zhaoxin_lujiazui`），未知返回 `unknown`；这些原始身份字段用于内部推导 `microarchitecture`。`cpu_microarch.vector_registers` 基于 OS 可见 ISA flags 组合 XMM/YMM/ZMM/opmask（或 NEON/SVE）寄存器规格；`amx_tile` 直接读取 CPUID leaf `0x1D` 的 palette 几何字段（`total_tile_bytes`、`bytes_per_tile`、`bytes_per_row`、`max_names`、`max_rows`）。

### 2.8 `src/platform/arm64/cpu_identity.cpp`

复用来源：`pytorch/cpuinfo` commit `0d9e8c7`：

- `src/arm/uarch.c`：完整 AArch64 implementer/vendor 与 part ID 到 uarch 的映射，包括 ARM Cortex-A32/A35/A53/A55/A57/A65/A72/A73/A75/A76/A77/A78/A510/A520/A710/A715/A720/A725/A320、Cortex-X1/X2/X3/X4/X925、Neoverse E1/N1/V1/N2/V2/V3、Lumex C1/C2，以及 Broadcom、Cavium、Huawei、NVIDIA、APM、Qualcomm、Samsung、Apple 等 implementer 的专用 part ID 和 vendor 修正；
- `src/arm/midr.h`：MIDR implementer/variant/part/revision 掩码；
- `src/arm/linux/init.c`：从 sysfs MIDR 或 `/proc/cpuinfo` 的 `CPU implementer`/`CPU variant`/`CPU part`/`CPU revision` 字段获取标识。

### 2.9 `src/platform/linux/runtime*.cpp` 与 CPU 动态 collector

复用来源：

- `read_allowed_cpus()` 位于 `src/platform/linux/affinity.cpp`，适配自 `hwloc 2.16.0 hwloc/topology-linux.c` 的 `hwloc_linux_find_kernel_nr_cpus()` 和 `hwloc_linux_get_tid_cpubind()`（BSD-3-Clause），保留动态 CPU set 分配、`sched_getaffinity()` 和 `/proc/self/status` 回退；静态 `cpu_mapping` 与动态 `cpu_virtualization_runtime`/`cpu_isolation_runtime` 共用该读取函数，避免各自复制 hwloc 逻辑；
- `src/platform/linux/runtime.cpp` 负责 `/proc/stat`、CPU PSI、loadavg、cgroup v2 CPU 接口、isolated/nohz_full、SMT 与共享采样缓存 `RuntimeSampleCache`；`runtime_cpu.cpp` 负责 `/proc/cpuinfo` 解析（供运行时 ISA 能力采集复用），`runtime_frequency.cpp` 负责 cpufreq 频率与 governor 读取，`runtime_devices.cpp` 负责 resctrl；这些公共内部解析共用同目录 `runtime_internal.hpp`；
- Linux kernel procfs/sysfs/cgroup v2 接口说明：`/proc/stat`、`/proc/pressure/cpu`、`/proc/loadavg`、`/proc/self/cgroup`、`/sys/fs/cgroup/.../{cpu.max,cpu.weight,cpu.stat,cpuset.cpus.effective}`、`/sys/devices/system/cpu/isolated`/`nohz_full`/`smt/active`；其余 CPU 动态读取的 node_exporter 来源见 2.11；
- CPU list/cpumask、sysfs 文本读取等公共解析复用本项目 `src/platform/linux/sysfs.cpp` 中已适配自 `hwloc`/`cpuinfo` 的实现。

动态 collector 文件：

- `src/collectors/cpu_mapping/runtime_virtualization.cpp`；
- `src/collectors/cpu_mapping/runtime_isolation.cpp`；
- `src/collectors/cpu_cores/runtime_quota.cpp`；
- `src/collectors/cpu_cores/runtime_utilization.cpp`；
- `src/collectors/cpu_frequency/runtime_frequency.cpp`；
- `src/collectors/cache_l3/runtime_resctrl.cpp`；
- `src/collectors/numa/runtime_numa.cpp`；
- `src/collectors/cpu_microarch/runtime_capability.cpp`；
- `src/collectors/cpu_performance/runtime_benchmark.cpp`。

其中 `runtime_utilization.cpp`、`runtime_quota.cpp`、`runtime_isolation.cpp` 及其余 node_exporter 对齐 collector 见 2.11；NUMA runtime collector 的 numactl 来源见 2.12。

### 2.10 `src/topology/topology_builder.cpp` 与 `src/app/topology_dispatch_bus.cpp`

- 拓扑对象模型参考 `hwloc` 的层级概念：`Machine` → `Package` → `Die` → `Core` → `PU`，以及 `Cache`、`NUMANode` 对象、`cpuset`/`nodeset`、对象 `os_index` 和 `attributes`；
- 本项目不链接 `hwloc`，也不直接调用其拓扑 API；`TopologyDispatchBus` 从静态 `FactLayer`（已适配的 `cpu_mapping`、`cache_*`、`numa` 等 facts）投影出嵌套树；
- `Cache` 对象按共享 CPU 集合挂到包含其全部 CPU 的最深拓扑节点，`NUMANode` 挂在 `Machine.memory_children`；
- 顶层输出为 `{"version","observed_at","topology":{...}}`，Schema 为 `schema/topology.schema.json`。

### 2.11 `prometheus/node_exporter` 动态 CPU collector 移植

上游版本为 `prometheus/node_exporter` commit `c6e43ff0230c20abfd84f2b5d92adb8eea4b5c88`（Apache-2.0），参考源码位于 `/home/user/node_exporter/collector/`；许可证原文为 `docs/licenses/node-exporter-LICENSE`。移植时保留 Linux procfs/sysfs 路径、字段解析顺序和 Prometheus 指标语义，将 Go 的 `procfs/sysfs` 读取逻辑改为本项目现有的 C++ 文本读取与 JSON fact 组装；`cpu_linux.go`、`pressure_linux.go` 等文件头部版权说明同步保留在对应 C++ 文件头。为便于维护，平台读取实现按职责拆分在 `src/platform/linux/runtime.cpp`（core/procfs/cgroup/affinity 之外的基础运行时）、`runtime_cpu.cpp`（cpuinfo）、`runtime_devices.cpp`（resctrl），共享内部解析在 `runtime_internal.hpp`。

| node_exporter collector/文件 | 本项目实现 | 移植内容与指标映射 |
|---|---|---|
| `cpu_linux.go`（`/proc/stat` CPU 时间、online、isolated） | `src/collectors/cpu_cores/runtime_utilization.cpp`、`src/collectors/cpu_mapping/runtime_isolation.cpp`、`src/platform/linux/runtime.cpp` | 保留 per-CPU 时间累计值（`user`/`nice`/`system`/`idle`/`iowait`/`irq`/`softirq`/`steal`）及换算为秒的规则，输出 `cpu_seconds_total`、`cpu_online`、`isolated_cpus`/`nohz_full_cpus`；`cpu_online` 与上游一致，仅在 `cpu0/online` 存在时输出 |
| `cpufreq_linux.go`（`/sys/devices/system/cpu/cpu*/cpufreq/*`） | `src/platform/linux/runtime_frequency.cpp`、`src/collectors/cpu_frequency/runtime_frequency.cpp`、`src/traits/cpu_frequency/runtime_frequency.cpp` | 读取 `cpuinfo_cur_freq`/`cpuinfo_avg_freq`/`cpuinfo_min_freq`/`cpuinfo_max_freq`、`scaling_cur_freq`/`scaling_min_freq`/`scaling_max_freq`、`scaling_governor`、`scaling_available_governors`；频率统一换算为 kHz，支持 policy 目录 fallback |
| `pressure_linux.go` | `src/collectors/cpu_cores/runtime_quota.cpp`、`src/platform/linux/runtime.cpp` | 保留 `/proc/pressure/cpu` 解析及 `PSI` 语义，输出 `psi_some_avg10/60/300`、`psi_full_avg10/60/300` |
| `resctrl_linux.go` + `procfs/resctrlfs/mon_data.go` | `src/collectors/cache_l3/runtime_resctrl.cpp`、`src/platform/linux/runtime_devices.cpp` | 保留 `/sys/fs/resctrl/mon_data/mon_<resource>_<id>` 解析，仅输出 `L3`，domain id 去除前导零；读取 `mbm_total_bytes`、`mbm_local_bytes`、`llc_occupancy`，输出 `resctrl_memory_bandwidth_bytes_total`、`resctrl_llc_occupancy_bytes` |

当前保留的 node_exporter 相关 Linux collector 包括 `cpu` 的时间/online/isolated 部分、`cpufreq`、`pressure` 的 CPU 部分、`resctrl`；`loadavg` 的 `load1/5/15` 语义对应本项目已有的 `loadavg_1m/5m/15m`。

仍未移植的 node_exporter collector：`perf_linux.go`（需要长期持有 `perf_event_open` fd、PMU/软件/缓存/跟踪点事件和权限，且上游默认禁用，当前请求/定时动态总线以无持久 fd 的快照采集为主）、`processes_linux.go` 与 `cgroups_linux.go`（属于进程/线程与 cgroup 资源汇总，不属于纯 CPU 硬件动态指标；本项目的 cgroup CPU quota/stat 已在 `runtime_quota.cpp` 中实现）。

### 2.12 `numactl/numactl libnuma` NUMA 移植

上游版本为 `numactl/numactl` commit `542d051afd602dff57da7547485c8dbf4376e1b1`；参考源码位于 `/home/user/numactl`。本项目只适配 `libnuma.c`、`sysfs.c`、`distance.c`、`numaif.h` 中 LGPL-2.1 的 NUMA 读取/查询逻辑，不复制 GPL-2.0 的 `numactl.c` 命令工具实现；许可证原文为 `docs/licenses/numactl-LICENSE.LGPL2.1`，并保留 `docs/licenses/numactl-LICENSE.GPL2` 说明上游仓库许可证。项目不链接 `libnuma`。

| numactl/libnuma 来源 | 本项目实现 | 移植内容 |
|---|---|---|
| `libnuma.c` `set_configured_nodes()`、`set_possible_max_node()`、`numa_node_to_cpus_v2()`、`numa_node_of_cpu()` | `src/platform/linux/numa.cpp` `read_numa_online_nodes()`、`read_numa_nodes()`；`src/collectors/numa/numa.cpp` | 保留 `/sys/devices/system/node/online`/`nodeN` 枚举、`nodeN/cpumap` 优先与 `cpulist` fallback、memory-only 节点容错；新增 `numa_cpu_to_node` 逐 CPU 反查 |
| `libnuma.c` `numa_node_size64()`、`set_task_constraints()` | `src/platform/linux/numa.cpp` `read_numa_nodes()`；`src/collectors/numa/numa.cpp`、`src/collectors/numa/runtime_numa.cpp` | 解析 `nodeN/meminfo` 的 `MemTotal`/`MemFree`/`MemUsed`，kB 转 bytes；静态输出 `numa_memory_total_bytes`，运行时输出 `numa_node_memory_bytes` |
| `libnuma.c` `numa_get_mempolicy`/`numa_get_mems_allowed`/`numa_preferred`/`numa_get_interleave_node`、`numaif.h` | `src/platform/linux/numa.cpp` `read_numa_policy()`、`read_numa_mems_allowed()`；`src/collectors/numa/runtime_numa.cpp` | 使用 `SYS_get_mempolicy` + 动态 nodemask 大小循环查询当前 policy mode/nodemask、preferred/interleave node、`MPOL_F_MEMS_ALLOWED`；`Mems_allowed_list` fallback；映射 `default/preferred/bind/interleave/local/preferred_many/weighted_interleave` |
| `libnuma.c` `numa_get_run_node_mask_v2()` | `src/platform/linux/numa.cpp` `read_numa_run_node_mask()` | 将 `sched_getaffinity` 可见 CPU 与各节点 `cpumap` 求交，输出当前进程可运行节点集合 |
| `libnuma.c` `numa_get_interleave_mask()`/weighted interleave, `numactl.c --show` 行为参考 | `src/collectors/numa/runtime_numa.cpp` | 通过 `/sys/kernel/mm/mempolicy/weighted_interleave/nodeN` 输出 `numa_weighted_interleave_weights`；通过 `/sys/fs/cgroup/.../cpuset.mems.effective` 输出 `numa_cpuset_mems_effective`；通过 `/proc/sys/kernel/numa_balancing` 输出 `numa_balancing` |
| `numactl --hardware` 的节点内存/大页补充需求 | `src/platform/linux/numa.cpp` `read_numa_hugepage_pools()`、`src/collectors/numa/runtime_numa.cpp` | 解析 `nodeN/hugepages/hugepages-*/{nr_hugepages,free_hugepages,resv_hugepages,surplus_hugepages}`，输出 `numa_node_hugepages` |

### 2.13 本地磁盘 collector 移植与来源

磁盘静态/动态 collector 位于 `src/collectors/disk_*`，平台辅助读取位于 `src/platform/linux/storage.cpp`，事实到拓扑/traits 的投影位于 `src/topology/topology_builder.cpp` 和 `src/traits/disk_*`。

| 上游来源 | 本项目实现 | 适配内容 |
|---|---|---|
| `prometheus/node_exporter` `collector/diskstats_linux.go`（Apache-2.0） | `src/platform/linux/storage.cpp` `read_diskstats()`、`src/collectors/disk_io/runtime_disk_io.cpp` | 解析 `/proc/diskstats` 的读写完成/合并次数、扇区数、耗时、inflight、io_time、weighted_io_time、discard/flush 字段；保留“扇区按 512 B”“时间字段按 ms”换算规则及 loop/ram 等设备过滤，派生 IOPS、bytes/s、busy 比例和近似平均延迟 |
| `prometheus/node_exporter` `collector/filesystem_linux.go`（Apache-2.0） | `src/platform/linux/storage.cpp` `read_mount_info()`、`src/collectors/disk_space/runtime_disk_space.cpp` | 解析 `/proc/self/mountinfo`（含 octal 转义）、过滤 pseudo/virtual 文件系统、通过 `statvfs` 输出容量/free/avail/inode/只读状态 |
| `prometheus/node_exporter` `collector/diskstats_linux.go` 的 udev/sysfs 设备属性读取思路（Apache-2.0） | `src/platform/linux/storage.cpp` `read_block_devices()`、`src/collectors/disk_devices/disk_devices.cpp` | 读取 `/sys/block`、`/sys/class/block`、`/sys/block/*/queue/*`、`/sys/bus/pci/devices`，读取 model/vendor/serial/wwid/firmware、容量/块大小/队列/写缓存/discard/PCIe/NUMA/分区/backing device 关系 |
| `axboe/fio` 的 workload 设计思路（GPL-2.0） | `src/collectors/disk_performance/runtime_disk_benchmark.cpp` | 仅参考顺序/随机读写的固定时长、直接 IO 与临时文件测试模式；项目自身 C++ 实现，不引入 fio 依赖、不复制其源码；默认在 `config/metrics.json` 关闭 |

磁盘 collector 的许可证/来源记录与 node_exporter 原有记录共享 `docs/licenses/node-exporter-LICENSE`。

### 2.14 内存 collector 移植与来源

内存静态/动态 collector 位于 `src/collectors/memory_*`，平台辅助读取位于 `src/platform/linux/memory.cpp`，traits 位于 `src/traits/memory_*`。

| 上游来源 | 本项目实现 | 适配内容 |
|---|---|---|
| `open-mpi/hwloc` 2.16.0 `hwloc/topology-linux.c`（BSD-3-Clause）的 `read_node_initiators` / `memory_side_cache` 读取逻辑 | `src/platform/linux/memory.cpp` `read_memory_access_attributes()`、`read_memory_side_caches()`；`src/collectors/memory_topology/memory_topology.cpp` | 保留检查 `/sys/devices/system/node/nodeN/access1/initiators` 优先、回退 `access0` 的规则；读取 `read_bandwidth`、`read_latency`、`write_bandwidth`、`write_latency`；读取 `memory_side_cache/index*` 的 `size`、`line_size`；本项目额外派生 memory tiers 与 NUMANode 拓扑属性 |
| `prometheus/node_exporter` `collector/meminfo_linux.go`（Apache-2.0） | `src/platform/linux/memory.cpp` `read_proc_meminfo()`；`src/collectors/memory_capacity/runtime_memory_capacity.cpp` | 解析 `/proc/meminfo` 字段并保留 node_exporter 的字节/计数分类语义；输出归一化 `meminfo` 表；cgroup v2 `memory.*` 按 Linux cgroup 接口自行解析 |
| `prometheus/node_exporter` `collector/pressure_linux.go`（Apache-2.0） | `src/collectors/memory_pressure/runtime_memory_pressure.cpp`、`src/platform/linux/memory.cpp` | 复用 `/proc/pressure/memory` 的 PSI `some/full`、`avg10/60/300`、`total` 语义，并扩展到 cgroup `memory.pressure` |
| `google/cadvisor`（Apache-2.0）和 `influxdata/telegraf`（MIT）的内存/cgroup v2 字段映射参考 | `src/collectors/memory_capacity/runtime_memory_capacity.cpp`、`src/collectors/memory_vm/runtime_memory_vm.cpp` | 参考 `memory.current/max/high/low/min/swap.*/stat/events/numa_stat/oom.group`、THP/hugepages 字段清单；解析逻辑为本项目使用 Linux cgroup/sysfs/procfs 接口自行实现，未复制其源码；`meminfo`/`memory.stat`/`memory.numa_stat` 仅输出与容量、占用、回收和缺页决策相关的字段子集；全局大页按 `/sys/kernel/mm/hugepages/hugepages-*` 枚举所有页大小并回退 `/proc/meminfo`；OOM 策略同时读取 `/proc/sys/vm/{overcommit_memory,panic_on_oom,oom_kill_allocating_task}` |
| DMTF SMBIOS 3.x 规范；MIT `smbios-lib` 字段命名参考；Linux kernel `/sys/firmware/dmi/tables/DMI` | `src/platform/linux/memory.cpp` `parse_smbios_memory_devices()`、`read_smbios_memory_channel_count()`；`src/collectors/memory_devices/memory_devices.cpp` | 自行解析 SMBIOS Type 17 Memory Device 与 Type 37 Memory Channel，只提取容量、类型、速率、配置速率、数据位宽、memory technology、非易失/易失容量及已填充通道数；派生整机/每插槽理论峰值带宽，单 memory tier 时派生容量加权每节点估算；不采集厂商、型号、序列号、locator 等库存字符串；未复制 GPL `dmidecode`/`lshw` 源码 |
| Linux kernel CXL sysfs ABI（`/sys/bus/cxl/devices`） | `src/platform/linux/memory.cpp` `read_cxl_memory_entries()`；`src/collectors/memory_topology/memory_topology.cpp` | 读取 `region*`/`mem*` 的 size、ram_size、pmem_size、numa_node、interleave_ways、interleave_granularity、target_count；不链接 `libcxl`/`ndctl`，不读取序列号等身份字段 |
| STREAM benchmark 思路 / `bsc-mem/Mess-2.0`（BSD-3-Clause）的带宽-延迟测试设计思路 / Linux kernel pointer-chase 微基准与 `set_mempolicy` 绑内存节点机制 | `src/collectors/memory_performance/runtime_memory_benchmark.cpp`、`src/platform/linux/memory.cpp` | 本项目自行实现单线程 read/write/copy/triad 带宽及逐 pass 标准差、pointer-chase 延迟及分块标准差、core-first 多线程扩展以及 NUMA CPU node × memory node `MPOL_BIND` 矩阵测量（含 local/remote 标记）；不复制 STREAM/LIKWID/Mess 源码 |
| Linux `perf_event_open` ABI；`intel/pcm`（BSD-3-Clause）与 `libpfm4`（BSD-3-Clause）的内存层次/TLB/bus 事件命名参考 | `src/platform/linux/pmu.cpp`、`src/collectors/memory_performance/runtime_memory_benchmark.cpp` | 自行实现通用 per-thread `perf_event_open` 读取与多路复用缩放，采集 cycles/instructions/cache/LLC/L1D/dTLB/iTLB/bus_cycles 等事件并派生 IPC、miss ratio、MPKI；不链接 Intel PCM/libpfm4，不复制其源码；权限不足时输出 `n/a` |

内存 collector 默认不链接任何内存库；`hwloc`/`node_exporter` 既有许可证文件沿用 `docs/licenses/hwloc-COPYING`、`docs/licenses/node-exporter-LICENSE`。

### 2.15 Windows 平台后端

Windows 平台后端位于 `src/platform/windows/platform_api.cpp` 和 `src/platform/windows/isa.cpp`，通过公共接口 `hwpersonal/platform/api.hpp` 向 collector/traits 提供平台能力，不改变 Linux 后端路径：

| 来源/接口 | 本项目实现 | 内容 |
|---|---|---|
| Win32 `GetLogicalProcessorInformationEx`（`RelationProcessorCore`/`RelationProcessorPackage`/`RelationCache`/`RelationNumaNode`） | `read_cpu_topology()`、`read_cache_instances()`、`read_allowed_cpus()`、`read_numa_*()` | CPU/package/cache/NUMA 拓扑，cache 层级/大小/共享 CPU，SMT 与 allowed CPU |
| Win32 `GlobalMemoryStatusEx` | `read_proc_meminfo()`、`read_numa_nodes()` | Windows 物理内存可用/总量和节点容量；映射为项目统一 meminfo 字段 |
| Win32 `GetSystemFirmwareTable('RSMB')` + 公共 SMBIOS 解析器 | `read_smbios_memory_devices()`、`read_smbios_memory_channel_count()` | 实际 DIMM/内存通道采集；解析器与 Linux 共用 `src/platform/common/smbios.cpp` |
| Win32 `GetLogicalDrives`/`GetDiskFreeSpaceEx`/`GetVolumeInformation` | `read_block_devices()`、`read_mount_info()`、`read_filesystem_space()` | Windows 逻辑盘容量、文件系统和可用空间 |
| Win32 `SetThreadAffinityMask`/`GetProcessAffinityMask` | `read_allowed_cpus()`、`bind_current_thread_to_cpu()` | 运行时 CPU 亲和性；x86 CPUID fallback 通过 `cpuid_portable.hpp` 兼容 MSVC |
| MSVC `__cpuidex`/`_xgetbv` + 项目 x86 CPUID/MIDR 后端 | `src/platform/x86/cpuid_portable.hpp`、`src/platform/windows/isa.cpp` | x86 CPUID/AMX/vector register/微架构在 Windows 下采集 |
| Linux 专属接口（cgroup v2、PSI、resctrl、HMAT/CXL sysfs、perf_event_open、可选磁盘文件微基准） | Windows 后端返回 `n/a`/空集合/`unsupported` | 不影响 Linux 路径；Windows 不伪造不可用数据 |

Windows 后端复用项目已适配的 `platform/x86` CPUID 逻辑和公共 SMBIOS/RuntimeSampleCache 代码，未引入 GPL 外部工具或额外硬件采集库。Windows CLI 入口位于 `src/cli/cli_windows.cpp`（`wmain` + UTF-8 参数转换），默认 Linux/非 Windows 构建继续使用 `src/main.cpp` 与 `src/cli/cli.cpp`。

## 3. 非直接复制部分

以下内容仍为本项目自身的薄封装，不涉及重新实现上游检测算法：

- `src/collectors/cpu_arch/cpu_arch.cpp`：`uname`、编译平台位宽/字节序；
- `src/core/fact/`、`src/core/output/json.cpp`、`src/core/registry/`、`src/config/`：本项目 fact 模型、JSON 输出（使用 `nlohmann/json`）、配置解析与统一注册表；
- `src/app/`、`src/cli/`：静态/动态事实层调度总线、拓扑投影调度总线、规范化/校验、traits 聚合和 CLI；
- `src/core/merge/`、`src/core/normalize/`、`src/core/validate/`：合并冲突保留、规范化和结构校验；
- 各 collector 的配置开关判断和 JSON fact 组装；
- `src/collectors/cache_l1/l2/l3/cache_other`、`cpu_cores`、`smt` 等对移植后的 sysfs 结果做字段拆分和输出；
- 上述 `runtime_*.cpp` CPU/NUMA 动态 collector：读取 Linux 运行时接口/已适配的 node_exporter、numactl procfs/sysfs 结果并组装动态 fact；
- CPU 动态 traits（`src/traits/**/runtime_*.cpp`）、`RuntimeTraitsDispatchBus`、`CompleteTraitsDispatchBus` 及跨层 `combined_cpu`（`src/traits/combined_cpu/combined_cpu.cpp`）：本项目自身实现的特征聚合、持久化与总线，只消费动态/静态 facts/traits 对象，不复制新的上游算法；
- CPU 派生能力矩阵（`src/traits/cpu_capability/cpu_capability.cpp`）和运行时实际能力读取（`src/collectors/cpu_microarch/runtime_capability.cpp`）：本项目自身实现，使用 Linux UAPI（XGETBV/arch_prctl/PR_SVE_GET_VL）并从已有 ISA facts 派生 FP32/FP16/BF16/INT8/INT4/FP8 能力矩阵与理论峰值估算；
- CPU 性能微基准（`src/collectors/cpu_performance/runtime_benchmark.cpp`、`src/traits/cpu_performance/runtime_benchmark.cpp`）：本项目自身实现；core-to-core cache-line ping-pong 方法参考 `KCORES/core-to-core-latency-plus` 的思路，未复制其源码；
- `src/topology/topology_builder.cpp`：从静态 facts 投影 hwloc 风格嵌套拓扑对象，不直接访问 sysfs/CPUID；
- `src/traits/`：仅从 `FactLayer` 聚合/派生 traits，不采集硬件信息。

## 4. 维护约束

- 修改移植代码时，需保留对应文件头部的版权、许可证和来源说明；
- 新增上游代码片段时，在本文件补充“上游文件 → 本项目文件/函数”的记录，并保留上游 LICENSE/NOTICE；
- 不把上游项目作为 CMake 外部依赖链接，不将上游完整工程或构建系统直接放入本项目。
