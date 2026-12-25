# 上游代码复用与来源记录

本项目按硬件信息部位组织采集器，但部分 Linux/架构相关的解析与检测逻辑直接复用并适配自以下开源项目。上游源码已重新组织到本项目的 `src/platform/` 与 `src/collectors/` 目录中；项目构建不链接这些硬件采集项目，也不包含其完整工程/构建系统。

## 1. 上游版本

| 项目 | 版本/commit | 本地来源 | 许可证 |
|---|---|---|---|
| `pytorch/cpuinfo` | `0d9e8c783663a96e299a6d9ee5ae5bb5ed96e07a` | `/home/user/cpuinfo` | BSD-2-Clause |
| `open-mpi/hwloc` | 2.16.0 | vcpkg buildtree 源码快照 `hwloc-2-*` | BSD-3-Clause |
| `google/cpu_features` | 0.11.0 | vcpkg buildtree 源码快照 `cpu-features/src/v0.11.0-*` | Apache-2.0 |
| `nlohmann/json` | 3.12.0 | vcpkg 依赖 | MIT |

许可证原文保存在 `docs/licenses/`：

- `hwloc-COPYING`
- `cpuinfo-LICENSE`
- `cpu-features-LICENSE`
- `nlohmann-json-LICENSE.MIT`

## 2. 代码映射

### 2.1 `src/platform/linux/sysfs.cpp`

复用来源：`hwloc 2.16.0 hwloc/topology-linux.c`，以及 `cpuinfo src/linux/cpulist.c`。

| 本项目函数/逻辑 | 上游来源 | 适配说明 |
|---|---|---|
| `parse_cpu_list()` / `parse_entry()` / `parse_number()` | `cpuinfo src/linux/cpulist.c` | 保留上游 CPU list/range 解析流程，回调改为写入 `std::vector<int>` |
| `read_path_as_cpumask()` | `hwloc hwloc__read_path_as_cpumask()` | 保留“逗号分隔 32-bit cpumask、右侧低位”的解析规则，输出改为 CPU 编号向量 |
| `online_cpus()` | `hwloc look_sysfscpu()` | 优先读 `/sys/devices/system/cpu/online`，缺失时扫描 `cpuN` 并检查 per-CPU `online`/`topology` 目录 |
| `read_cpu_topology()` | `hwloc look_sysfscpu()` | 复用新内核 `core_cpus` 与旧内核 `thread_siblings` 的 cpumask 兼容逻辑、`thread_siblings_list` fallback、在线 CPU 交集过滤；保留 AMD compute-unit `threadwithcoreid` 判断（sibling core_id 不同则视为独立 core）；读取 `physical_package_id`、`core_id`、`die_id`、`cluster_id`；sysfs 无 topology 目录时回退到 `src/platform/x86/cpuid_topology.cpp` |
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

- 复用优先读取 `/sys/devices/system/node/online`、缺失时扫描 `/sys/devices/system/node/nodeN` 的节点枚举逻辑；节点 CPU 归属仍来自 `nodeN/cpulist`。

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
- `OsPreserves` 与 `ParseCpuId()` 中本采集器需要的 AVX/AVX-512/AMX 字段判断。

适配内容：只保留本项目 `isa_x86` 配置需要的特性位，输出从上游结构体映射为 `std::map<std::string, bool>`。

### 2.6 `src/platform/arm64/hwcap.cpp`

复用来源：`pytorch/cpuinfo` commit `0d9e8c7`：

- `src/arm/linux/hwcap.c`：`getauxval(AT_HWCAP/AT_HWCAP2)` 读取；
- `src/arm/linux/api.h`：AArch64 HWCAP/HWCAP2 位定义；
- `src/arm/midr.h`：MIDR implementer/part 掩码和核心识别键；
- `src/arm/linux/aarch64-isa.c`：ASIMD/SVE/SVE2/BF16/I8MM/FP16/SME/SME2 映射、FP16 MIDR 白名单回退（Cortex-A55/A65/A75/A76/A77、Neoverse N1/V1/N2/V2/V3、Kryo、Exynos 等）、SVE VL `prctl(PR_SVE_GET_VL)`、SME 基础特性校验逻辑。

额外兼容：参考 `google/cpu_features` 的 `/proc/self/auxv` 和 `/proc/cpuinfo` Features fallback 模式：按 AArch64 `Elf64_auxv_t` 读取 HWCAP/HWCAP2，从 `/proc/cpuinfo` 的 `Features` 补全 asimd/sve/sve2/bf16/i8mm/fp16/sme/sme2，并在 MIDR sysfs 不存在时从 `CPU implementer`/`CPU part` 字段组装 MIDR。

### 2.7 `src/platform/x86/cpu_identity.cpp`

复用来源：`google/cpu_features 0.11.0`：

- `src/impl_x86__base_implementation.inl` 的 `GetX86Microarchitecture()`；
- `include/cpuinfo_x86.h` 的 vendor 字符串和微架构枚举集合。

适配内容：从 CPUID 读取 vendor/family/model/stepping/brand string，将上游枚举返回值映射为本项目小写字符串标识（如 `intel_skylake`、`amd_zen4`、`zhaoxin_lujiazui`），未知返回 `unknown`。

### 2.8 `src/platform/arm64/cpu_identity.cpp`

复用来源：`pytorch/cpuinfo` commit `0d9e8c7`：

- `src/arm/uarch.c`：ARM64 part ID 到 uarch 的映射（Cortex-A55/A65/A72/A75/A76/A77、Neoverse N1/V1/N2/V2、Cortex-X1/X2/X3、A510/A710/A715 等）；
- `src/arm/midr.h`：MIDR implementer/variant/part/revision 掩码；
- `src/arm/linux/init.c`：从 sysfs MIDR 或 `/proc/cpuinfo` 的 `CPU implementer`/`CPU variant`/`CPU part`/`CPU revision` 字段获取标识。

## 3. 非直接复制部分

以下内容仍为本项目自身的薄封装，不涉及重新实现上游检测算法：

- `src/collectors/cpu_arch/cpu_arch.cpp`：`uname`、编译平台位宽/字节序；
- `src/core/fact/`、`src/core/output/json.cpp`、`src/core/registry/`、`src/config/`：本项目 fact 模型、JSON 输出（使用 `nlohmann/json`）、配置解析与注册；
- `src/app/`、`src/cli/`：事实层调度总线、规范化/校验、traits 聚合和 CLI；
- `src/core/merge/`、`src/core/normalize/`、`src/core/validate/`：合并冲突保留、规范化和结构校验；
- 各 collector 的配置开关判断和 JSON fact 组装；
- `src/collectors/cache_l1/l2/l3/cache_other`、`cpu_cores`、`smt` 等对移植后的 sysfs 结果做字段拆分和输出；
- `src/traits/`：仅从 `FactLayer` 聚合/派生 traits，不采集硬件信息。

## 4. 维护约束

- 修改移植代码时，需保留对应文件头部的版权、许可证和来源说明；
- 新增上游代码片段时，在本文件补充“上游文件 → 本项目文件/函数”的记录，并保留上游 LICENSE/NOTICE；
- 不把上游项目作为 CMake 外部依赖链接，不将上游完整工程或构建系统直接放入本项目。
