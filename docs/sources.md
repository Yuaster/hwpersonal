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

适配内容：从 CPUID 读取 vendor/family/model/stepping/brand string，将上游枚举返回值映射为本项目小写字符串标识（如 `intel_skylake`、`amd_zen4`、`zhaoxin_lujiazui`），未知返回 `unknown`。

### 2.8 `src/platform/arm64/cpu_identity.cpp`

复用来源：`pytorch/cpuinfo` commit `0d9e8c7`：

- `src/arm/uarch.c`：完整 AArch64 implementer/vendor 与 part ID 到 uarch 的映射，包括 ARM Cortex-A32/A35/A53/A55/A57/A65/A72/A73/A75/A76/A77/A78/A510/A520/A710/A715/A720/A725/A320、Cortex-X1/X2/X3/X4/X925、Neoverse E1/N1/V1/N2/V2/V3、Lumex C1/C2，以及 Broadcom、Cavium、Huawei、NVIDIA、APM、Qualcomm、Samsung、Apple 等 implementer 的专用 part ID 和 vendor 修正；
- `src/arm/midr.h`：MIDR implementer/variant/part/revision 掩码；
- `src/arm/linux/init.c`：从 sysfs MIDR 或 `/proc/cpuinfo` 的 `CPU implementer`/`CPU variant`/`CPU part`/`CPU revision` 字段获取标识。

### 2.9 `src/platform/linux/runtime*.cpp` 与 CPU 动态 collector

复用来源：

- `read_allowed_cpus()` 位于 `src/platform/linux/affinity.cpp`，适配自 `hwloc 2.16.0 hwloc/topology-linux.c` 的 `hwloc_linux_find_kernel_nr_cpus()` 和 `hwloc_linux_get_tid_cpubind()`（BSD-3-Clause），保留动态 CPU set 分配、`sched_getaffinity()` 和 `/proc/self/status` 回退；静态 `cpu_mapping` 与动态 `cpu_virtualization_runtime`/`cpu_isolation_runtime` 共用该读取函数，避免各自复制 hwloc 逻辑；
- `src/platform/linux/runtime.cpp` 负责 `/proc/stat`、CPU PSI、loadavg、当前进程 stat、cgroup v2 CPU 接口、isolated/nohz_full、scheduler/IRQ affinity 与共享采样缓存 `RuntimeSampleCache`；`runtime_cpu.cpp` 负责 cpufreq/cpuinfo/vulnerabilities，`runtime_stats.cpp` 负责 schedstat/softirqs/softnet/interrupts，`runtime_devices.cpp` 负责 thermal/cooling/RAPL/resctrl；这些公共内部解析共用同目录 `runtime_internal.hpp`；
- Linux kernel procfs/sysfs/cgroup v2 接口说明：`/proc/stat`、`/proc/pressure/cpu`、`/proc/loadavg`、`/proc/self/stat`、`/proc/self/cgroup`、`/sys/fs/cgroup/.../{cpu.max,cpu.weight,cpu.stat,cpuset.cpus.effective}`、`/sys/devices/system/cpu/isolated`/`nohz_full`/`smt/active`、`/proc/irq/*/smp_affinity_list`，以及 `sched_getscheduler`/`sched_getparam`/`getpriority` 系统调用；其余 CPU 动态读取的 node_exporter 来源见 2.11；
- CPU list/cpumask、sysfs 文本读取等公共解析复用本项目 `src/platform/linux/sysfs.cpp` 中已适配自 `hwloc`/`cpuinfo` 的实现。

动态 collector 文件：

- `src/collectors/cpu_mapping/runtime_virtualization.cpp`；
- `src/collectors/cpu_mapping/runtime_isolation.cpp`；
- `src/collectors/cpu_cores/runtime_quota.cpp`；
- `src/collectors/cpu_cores/runtime_utilization.cpp`；
- `src/collectors/cpu_cores/runtime_schedstat.cpp`；
- `src/collectors/cpu_cores/runtime_stat.cpp`；
- `src/collectors/cpu_cores/runtime_interrupts.cpp`；
- `src/collectors/cpu_cores/runtime_softirqs.cpp`；
- `src/collectors/cpu_cores/runtime_softnet.cpp`；
- `src/collectors/cpu_frequency/runtime_frequency.cpp`；
- `src/collectors/cpu_thermal/runtime_thermal.cpp`；
- `src/collectors/cpu_power/runtime_rapl.cpp`；
- `src/collectors/cache_l3/runtime_resctrl.cpp`；
- `src/collectors/cpu_microarch/runtime_vulnerabilities.cpp`；
- `src/collectors/cpu_microarch/runtime_cpu_info.cpp`；
- `src/collectors/numa/runtime_numa.cpp`。

其中 `runtime_utilization.cpp`、`runtime_frequency.cpp`、`runtime_quota.cpp`、`runtime_isolation.cpp` 及其余 node_exporter 对齐 collector 见 2.11；NUMA runtime collector 的 numactl 来源见 2.12。

### 2.10 `src/topology/topology_builder.cpp` 与 `src/app/topology_dispatch_bus.cpp`

- 拓扑对象模型参考 `hwloc` 的层级概念：`Machine` → `Package` → `Die` → `Core` → `PU`，以及 `Cache`、`NUMANode` 对象、`cpuset`/`nodeset`、对象 `os_index` 和 `attributes`；
- 本项目不链接 `hwloc`，也不直接调用其拓扑 API；`TopologyDispatchBus` 从静态 `FactLayer`（已适配的 `cpu_mapping`、`cache_*`、`numa` 等 facts）投影出嵌套树；
- `Cache` 对象按共享 CPU 集合挂到包含其全部 CPU 的最深拓扑节点，`NUMANode` 挂在 `Machine.memory_children`；
- 顶层输出为 `{"version","observed_at","topology":{...}}`，Schema 为 `schema/topology.schema.json`。

### 2.11 `prometheus/node_exporter` 动态 CPU collector 移植

上游版本为 `prometheus/node_exporter` commit `c6e43ff0230c20abfd84f2b5d92adb8eea4b5c88`（Apache-2.0），参考源码位于 `/home/user/node_exporter/collector/`；许可证原文为 `docs/licenses/node-exporter-LICENSE`。移植时保留 Linux procfs/sysfs 路径、字段解析顺序和 Prometheus 指标语义，将 Go 的 `procfs/sysfs` 读取逻辑改为本项目现有的 C++ 文本读取与 JSON fact 组装；`cpu_linux.go`、`cpufreq_*.go`、`pressure_linux.go` 等文件头部版权说明同步保留在对应 C++ 文件头。为便于维护，平台读取实现按职责拆分在 `src/platform/linux/runtime.cpp`（core/procfs/cgroup/affinity 之外的基础运行时）、`runtime_cpu.cpp`（cpufreq/cpuinfo/vulnerabilities）、`runtime_stats.cpp`（schedstat/softirqs/softnet/interrupts）、`runtime_devices.cpp`（thermal/cooling/RAPL/resctrl），共享内部解析在 `runtime_internal.hpp`。

| node_exporter collector/文件 | 本项目实现 | 移植内容与指标映射 |
|---|---|---|
| `cpu_linux.go`（`/proc/stat` CPU 时间、guest、online、isolated、thermal throttle、`/proc/cpuinfo` info/flags/bugs/frequency） | `src/collectors/cpu_cores/runtime_utilization.cpp`、`src/collectors/cpu_mapping/runtime_isolation.cpp`、`src/collectors/cpu_frequency/runtime_frequency.cpp`、`src/collectors/cpu_microarch/runtime_cpu_info.cpp`、`src/platform/linux/runtime.cpp`、`src/platform/linux/runtime_cpu.cpp` | 保留 per-CPU 时间累计值（`user`/`nice`/`system`/`idle`/`iowait`/`irq`/`softirq`/`steal`）及换算为秒的规则，输出 `cpu_seconds_total`、`cpu_guest_seconds_total`、`cpu_online`、`cpu_isolated`、`core_throttles_total`、`package_throttles_total`；`/proc/cpuinfo` 输出 `cpu_info`、`cpu_flags`、`cpu_bugs` 及 `cpuinfo_frequency_hertz`。`cpu_online` 与上游一致，仅在 `cpu0/online` 存在时输出；`cpu_info`/`flag_info`/`bug_info` 上游默认关闭，这里按项目“指标默认启用”约定默认输出，其中 `cpu_flags`/`cpu_bugs` 取第一个 CPU |
| `cpufreq_common.go`、`cpufreq_linux.go` | `src/collectors/cpu_frequency/runtime_frequency.cpp`、`src/platform/linux/runtime_cpu.cpp` | 按上游改为逐 online CPU 读取 `/sys/devices/system/cpu/cpuN/cpufreq`，kHz 转 Hz，输出 `frequency_hertz`、`frequency_avg_hertz`、`frequency_min_hertz`、`frequency_max_hertz`、`scaling_frequency_hertz`、`scaling_frequency_min_hertz`、`scaling_frequency_max_hertz`、`scaling_governor`（每个 CPU 下按可用 governor 输出启用布尔状态）；保留本项目已有的 `per_cpu_current_frequency_khz`、`current_to_max_frequency_ratio`、`cpufreq_*` 等 fact 作为兼容扩展 |
| `pressure_linux.go` | `src/collectors/cpu_cores/runtime_quota.cpp`、`src/platform/linux/runtime.cpp` | 保留 `/proc/pressure/cpu` 解析及 `PSI` 语义；在已有 `psi_*` 指标外补充 node_exporter 的 `pressure_cpu_waiting_seconds_total`（`some.total` 微秒转秒） |
| `schedstat_linux.go` + `procfs/schedstat.go` | `src/collectors/cpu_cores/runtime_schedstat.cpp`、`src/platform/linux/runtime_stats.cpp` | 保留 `/proc/schedstat` `cpuN` 行解析（`running_ns`、`waiting_ns`、`timeslices`），输出 `running_seconds_total`、`waiting_seconds_total`、`timeslices_total`（`ns/1e9`） |
| `stat_linux.go` | `src/collectors/cpu_cores/runtime_stat.cpp`、`src/platform/linux/runtime.cpp` | 保留 `/proc/stat` 中 `intr` 总中断、`ctxt`、`processes`、`btime`、`procs_running`、`procs_blocked` 以及可选 `softirq` 向量统计，输出 `intr_total`、`context_switches_total`、`forks_total`、`boot_time_seconds`、`procs_running`、`procs_blocked`、`softirqs_total` |
| `interrupts_common.go`、`interrupts_linux.go` | `src/collectors/cpu_cores/runtime_interrupts.cpp`、`src/platform/linux/runtime_stats.cpp` | 保留 `/proc/interrupts` CPU 列对齐、IRQ 名称/`info`/`devices` 解析，输出 `interrupts_total` 表（每个 IRQ 下含 `info`、`devices`、`per_cpu`） |
| `softirqs_common.go`、`softirqs_linux.go` + `procfs` | `src/collectors/cpu_cores/runtime_softirqs.cpp`、`src/platform/linux/runtime_stats.cpp` | 保留 `/proc/softirqs` 表头 CPU 列与每行类型统计，输出 `softirqs_functions_total` 表（`cpuN` → 各软中断类型计数） |
| `softnet_linux.go` + `procfs/net_softnet.go` | `src/collectors/cpu_cores/runtime_softnet.cpp`、`src/platform/linux/runtime_stats.cpp` | 保留 `/proc/net/softnet_stat` 十六进制列解析（兼容新版第 13/14 列 backlog/index），输出 `processed_total`、`dropped_total`、`times_squeezed_total`、`cpu_collision_total`、`received_rps_total`、`flow_limit_count_total`、`backlog_len` |
| `thermal_zone_linux.go` | `src/collectors/cpu_thermal/runtime_thermal.cpp`、`src/platform/linux/runtime_devices.cpp` | 保留 `/sys/class/thermal/thermal_zone*` 的 `type`/`temp`（毫摄氏度转摄氏度）以及 `cooling_device*` 的 `type`/`cur_state`/`max_state`，名称剥离 `thermal_zone`/`cooling_device` 前缀（对应上游 `zone`/`name` 标签），输出 `thermal_zone_temp_celsius`、`cooling_device_cur_state`、`cooling_device_max_state` |
| `rapl_linux.go` + `procfs/sysfs/class_powercap.go` | `src/collectors/cpu_power/runtime_rapl.cpp`、`src/platform/linux/runtime_devices.cpp` | 保留 `/sys/class/powercap` 目录扫描、`name`/`energy_uj` 读取、微焦转焦换算，以及从名称 `-N` 后缀或重名计数生成 `index` 的规则；输出 `rapl_joules_total` 表（以唯一 `path` 为键，含 `index`、`path`、`name`、`joules_total`） |
| `resctrl_linux.go` + `procfs/resctrlfs/mon_data.go` | `src/collectors/cache_l3/runtime_resctrl.cpp`、`src/platform/linux/runtime_devices.cpp` | 保留 `/sys/fs/resctrl/mon_data/mon_<resource>_<id>` 解析，仅输出 `L3`，domain id 去除前导零；读取 `mbm_total_bytes`、`mbm_local_bytes`、`llc_occupancy`，输出 `resctrl_memory_bandwidth_bytes_total`、`resctrl_llc_occupancy_bytes` |
| `cpu_vulnerabilities_linux.go` + `procfs/sysfs/vulnerability.go` | `src/collectors/cpu_microarch/runtime_vulnerabilities.cpp`、`src/platform/linux/runtime_cpu.cpp` | 保留 `/sys/devices/system/cpu/vulnerabilities/*` 读取和状态归类（`not affected`/`vulnerable`/`mitigation`/`unknown`，其余内容归为 `unknown`），输出 `cpu_vulnerabilities_info` 表（codename → `state`、`mitigation`） |

除下面列出的未移植项外，node_exporter 中与 CPU 动态指标直接相关的 Linux collector 已覆盖（`cpu`、`cpufreq`、`pressure` 的 CPU 部分、`schedstat`、`stat`、`interrupts`、`softirqs`、`softnet`、`thermal_zone`、`rapl`、`resctrl`、`cpu_vulnerabilities`）；`loadavg` 的 `load1/5/15` 语义对应本项目已有的 `loadavg_1m/5m/15m`。

仍未移植的 node_exporter collector：`perf_linux.go`（需要长期持有 `perf_event_open` fd、PMU/软件/缓存/跟踪点事件和权限，且上游默认禁用，当前请求/定时动态总线以无持久 fd 的快照采集为主）、`processes_linux.go` 与 `cgroups_linux.go`（属于进程/线程与 cgroup 资源汇总，不属于纯 CPU 硬件动态指标；本项目的 cgroup CPU quota/stat 已在 `runtime_quota.cpp` 中实现）。

### 2.12 `numactl/numactl libnuma` NUMA 移植

上游版本为 `numactl/numactl` commit `542d051afd602dff57da7547485c8dbf4376e1b1`；参考源码位于 `/home/user/numactl`。本项目只适配 `libnuma.c`、`sysfs.c`、`distance.c`、`numaif.h` 中 LGPL-2.1 的 NUMA 读取/查询逻辑，不复制 GPL-2.0 的 `numactl.c` 命令工具实现；许可证原文为 `docs/licenses/numactl-LICENSE.LGPL2.1`，并保留 `docs/licenses/numactl-LICENSE.GPL2` 说明上游仓库许可证。项目不链接 `libnuma`。

| numactl/libnuma 来源 | 本项目实现 | 移植内容 |
|---|---|---|
| `libnuma.c` `set_configured_nodes()`、`set_possible_max_node()`、`numa_node_to_cpus_v2()`、`numa_node_of_cpu()` | `src/platform/linux/numa.cpp` `read_numa_online_nodes()`、`read_numa_possible_nodes()`、`read_numa_nodes()`；`src/collectors/numa/numa.cpp` | 保留 `/sys/devices/system/node/online`/`possible`/`nodeN` 枚举、`nodeN/cpumap` 优先与 `cpulist` fallback、memory-only 节点容错；新增 `numa_cpu_to_node` 逐 CPU 反查 |
| `libnuma.c` `numa_node_size64()`、`set_task_constraints()` | `src/platform/linux/numa.cpp` `read_numa_nodes()`；`src/collectors/numa/numa.cpp`、`src/collectors/numa/runtime_numa.cpp` | 解析 `nodeN/meminfo` 的 `MemTotal`/`MemFree`/`MemUsed`，kB 转 bytes；静态输出 `numa_memory_total_bytes`，运行时输出 `numa_node_memory_bytes` |
| `libnuma.c` `numa_get_mempolicy`/`numa_get_mems_allowed`/`numa_preferred`/`numa_get_interleave_node`、`numaif.h` | `src/platform/linux/numa.cpp` `read_numa_policy()`、`read_numa_mems_allowed()`；`src/collectors/numa/runtime_numa.cpp` | 使用 `SYS_get_mempolicy` + 动态 nodemask 大小循环查询当前 policy mode/nodemask、preferred/interleave node、`MPOL_F_MEMS_ALLOWED`；`Mems_allowed_list` fallback；映射 `default/preferred/bind/interleave/local/preferred_many/weighted_interleave` |
| `libnuma.c` `numa_get_run_node_mask_v2()` | `src/platform/linux/numa.cpp` `read_numa_run_node_mask()` | 将 `sched_getaffinity` 可见 CPU 与各节点 `cpumap` 求交，输出当前进程可运行节点集合 |
| `libnuma.c` `numa_get_interleave_mask()`/weighted interleave, `numactl.c --show` 行为参考 | `src/collectors/numa/runtime_numa.cpp` | 通过 `/sys/kernel/mm/mempolicy/weighted_interleave/nodeN` 输出 `numa_weighted_interleave_weights`；通过 `/sys/fs/cgroup/.../cpuset.mems.effective` 输出 `numa_cpuset_mems_effective`；通过 `/proc/sys/kernel/numa_balancing` 输出 `numa_balancing` |
| `numactl --hardware` 的节点内存/大页补充需求 | `src/platform/linux/numa.cpp` `read_numa_hugepage_pools()`、`src/collectors/numa/runtime_numa.cpp` | 解析 `nodeN/hugepages/hugepages-*/{nr_hugepages,free_hugepages,resv_hugepages,surplus_hugepages}`，输出 `numa_node_hugepages` |

## 3. 非直接复制部分

以下内容仍为本项目自身的薄封装，不涉及重新实现上游检测算法：

- `src/collectors/cpu_arch/cpu_arch.cpp`：`uname`、编译平台位宽/字节序；
- `src/core/fact/`、`src/core/output/json.cpp`、`src/core/registry/`、`src/config/`：本项目 fact 模型、JSON 输出（使用 `nlohmann/json`）、配置解析与注册；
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
