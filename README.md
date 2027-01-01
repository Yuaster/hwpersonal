# hwpersonal — CPU 与本地存储硬件画像采集器

C++ 实现的 CPU、本地块设备与内存硬件信息采集项目。目标是在 Linux 环境下采集 `x86_64` 与 `AArch64` 的 CPU 静态硬件事实、本地磁盘设备/容量/拓扑事实、内存拓扑/设备/运行时容量压力事实，输出可追溯、可分来源、可合并的 facts/traits 数据，为后续自适应推理引擎的策略选择器提供输入。

当前已完成**静态事实层（facts）**采集、**CPU/磁盘/内存动态事实层**采集、**hwloc 风格拓扑树**投影、独立调度总线和 traits 聚合：18 个静态 collector + 16 个 CPU/NUMA/性能/磁盘/内存动态 collector 按硬件信息部位划分，静态开关由 `config/collectors.json` 控制，动态开关由 `config/metrics.json` 控制，性能微基准参数由 `config/performance.json` 控制，统一入口支持 `facts`、`traits`、`runtime`、`runtime-traits`、`complete-traits` 与 `topology` 输出。核心采集逻辑复用并适配自 `hwloc`、`pytorch/cpuinfo`、`google/cpu_features`、`prometheus/node_exporter`、`numactl/numactl libnuma`，再按本项目硬件部位重新组织进 `src/platform/` 与 `src/collectors/`；项目不链接这些硬件采集项目。通用 JSON 库 `nlohmann/json` 通过包管理器引入。

## 1. 目标与范围

### 1.1 当前目标

- 语言与构建：C++20，CMake（`CMakePresets.json` 提供 `vcpkg-debug`/`vcpkg-release` presets）。
- 目标平台：Linux，支持 `x86_64` 与 `AArch64`；已在 WSL Ubuntu x86_64 和真实 Kunpeng 920 AArch64 服务器上完成构建与测试。
- 采集对象：CPU、本地块设备与内存拓扑/设备静态硬件指标，以及 CPU 调度、cgroup、NUMA、磁盘 IO/文件系统空间、内存容量/压力/虚拟内存/带宽延迟相关运行时动态指标；不包含 GPU。
- 实现方式：collector 直接访问 Linux `sysfs`/`procfs`、系统调用、`uname`，以及架构相关的 `CPUID`/`XGETBV`、`auxv`/`prctl`；不依赖硬件采集项目，仅使用通用 JSON 库 `nlohmann/json`。
- 输出：每个 fact 保留 `value`、`unit`、`status`、`scope`、`source` 和 `observed_at`，便于后续归一化、合并和 traits 聚合。

### 1.2 本阶段纳入的静态字段

按当前硬件表调整后的 CPU 静态范围：

| 层级 | 纳入内容 |
|---|---|
| `cpu/base` | 指令集架构、位宽、字节序；物理核数/逻辑线程数 |
| `cpu/topology` | 物理核 ↔ 逻辑 CPU 映射（package/die/core/cluster/sibling，含 package/die/cluster 的 CPU 集合）；逐物理核明细与 `cpu_capacity`；SMT 状态；核心类型（异构核条件项）；每核频率上限（P1/成本模型输入）；NUMA 归属；共享缓存域 |
| `cpu/microarch` | 完整 x86 特性 flags（`cpu_features` 的 `X86Features` 覆盖范围）；ARM/AArch64 特性 flags（HWCAP/HWCAP2）与 SVE/SME VL；`cpu_microarch.microarchitecture` 作为 uarch 标识/调优输入；`vector_registers` 与 `amx_tile` 提供寄存器文件/AMX tile 几何与片上容量约束 |
| `cpu/cache/l1`、`l2`、`l3` | L1I/L1D/L2/L3 容量、ways、sets、每实例 `line_bytes`、实例数、共享范围、L3 slice/域容量 |
| `cpu/cache/other` | 缓存行 `line_bytes` |
| `storage/devices` | 本地块设备身份、容量、块大小、接口/协议、队列能力、PCIe/NUMA 位置、分区与设备映射关系 |
| `memory/topology` | NUMA/HMAT 内存访问属性（read/write bandwidth、latency）、memory-side cache、派生 memory tier（CXL/扩展内存作为内核 NUMA/HMAT 节点暴露时纳入） |
| `memory/devices` | SMBIOS 内存模块/通道信息、内存类型/速率/位宽/容量、理论峰值带宽派生（不采集厂商/型号/序列号等库存字符串） |

以下内容由 traits 或策略层派生，不作为本采集器初始阶段的原始 facts：

- **已实现于 `cpu_capability` trait**：理论峰值算力（基于物理核数、静态 max 频率和 ISA 向量宽度/FMA 单元的上界估算，带 `method=analytical`、`theoretical=true`、`assumptions` 和缺失输入说明）；FP32/FP16/BF16/INT8/INT4/FP8 数据能力矩阵；gather/scatter/permute/lookup/reduction/strided-load 操作能力矩阵；NUMA `nodes_per_socket`/`numa_mode` 派生字段；
- **仍后续规划**：向量寄存器文件完整规格、AMX tile 细节（仅未来支持 JIT/运行时调 tile 时再考虑）。

### 1.3 当前不纳入但后续预留

当前仍以 CPU 静态 facts 为主，以下内容不在已实现范围内，但已预留分层目录和扩展边界：

- RISC-V（按当前要求暂不实现）；
- GPU、TPU 或其他加速器：统一放 `src/collectors/accelerator/`，通过 `static_accelerator.cpp` 和 `dynamic_accelerator.cpp` 区分静态/动态；
- 运行时动态指标：已实现 CPU 调度/cgroup/PSI/频率/隔离、NUMA policy/节点内存/大页/numastat/numa_maps、磁盘 IO/空间、内存容量/压力/虚拟内存/带宽延迟及 CPU/磁盘/内存性能微基准；
- 所有实测类指标：CPU 持续算力、缓存带宽/延迟、core-to-core 延迟、磁盘顺序/随机读写、内存 read/write/copy/triad 带宽与 pointer-chase 延迟、线程扩展和 NUMA local/remote 测量；统一位于对应硬件部位的 `runtime_*.cpp`；
- CPU 内置压缩/解压加速器 IAA；
- `sector_bytes`、CLFLUSH 粒度、缓存行以外的缓存性能细节；
- 逐核 ISA 差异（如果未来支持异构核绑定再通过绑核 + 小探针补充）；
- persona、archetype、taxonomy 分类标签。

上述内容当前尚未实现，仅保留后续扩展规划，不改变现有 facts/traits 调度链路。

## 2. 采集架构

```text
                 ┌─ cpu_arch / cpu_cores / cpu_mapping / smt ──────┐
                 ├─ core_type / cpu_frequency / numa ──────────────┤
Linux 系统接口 ──┼─ cache_l1 / cache_l2 / cache_l3 / cache_other ───┼─► facts 合并/归一化/校验 ─► JSON facts
x86/ARM 架构探针 └─ isa_x86 / isa_arm ──────────────────────────────┘        └─► traits 派生（后续）
```

collector 按**硬件信息部位**划分，一个硬件信息部分对应一个 collector，不按上游项目或数据来源划分目录。每个 collector 可以调用多个 Linux/架构接口，并在字段 `source` 中记录实际来源。

当前 collector 采用对象式实现：所有 collector 继承 `Collector` 抽象接口，通过 `CollectorBase` 统一名称，由 `registered_collectors()` 返回 `std::shared_ptr<Collector>` 注册表；`FactDispatchBus` 只依赖 `Collector::name()` / `Collector::run()` 调度，不直接耦合具体 collector 实现。静态 collector、动态 runtime collector、静态 traits feature 和动态 runtime traits feature 的注册表统一集中在 `src/core/registry/registry.cpp`，声明统一放在 `include/hwpersonal/registry.hpp`。

### 2.1 Collector 分工与当前数据源

| Collector | 覆盖字段 | 当前数据源 | 配置键 |
|---|---|---|---|
| `cpu_arch` | 指令集架构、位宽、字节序 | `uname`、编译平台信息 | `isa_architecture`、`bit_width`、`endianness` |
| `cpu_microarch` | CPU 微架构标识、向量寄存器文件规格、AMX tile 规格 | x86 CPUID（含 leaf `0xD`/`0x1D`）；ARM sysfs MIDR / `/proc/cpuinfo` / `prctl`；uarch 查表复用上游 | `microarchitecture`、`vector_registers`、`amx_tile` |
| `cpu_cores` | 物理核/逻辑线程数量、在线 CPU 列表 | `sysfs` 拓扑、`online`、`sysconf` fallback | `physical_cores`、`logical_cpus`、`online_cpu_list` |
| `cpu_mapping` | 逻辑 CPU → package/die/core/cluster/siblings 及对应 CPU 集合；`cpu_capacity`；allowed cpuset；allowed 拓扑汇总（逻辑 CPU/物理核/每核最大线程数/package/die/cluster/NUMA 节点数）；逐物理核明细；拓扑汇总（含 die/cluster 明细） | `sysfs` 拓扑（`core_cpus`/`package_cpus`/`die_cpus`/`cluster_cpus` 及旧文件名 fallback）、`cpu_capacity`、`sched_getaffinity`、`/proc/self/status` fallback、逐核缓存/MIDR、NUMA cpulist | `logical_to_physical`、`thread_siblings`、`allowed_cpuset`、`allowed_topology_summary`、`per_core_details`、`topology_summary` |
| `smt` | SMT 状态、每核线程数 | `sysfs` 拓扑 | `smt_active`、`threads_per_core` |
| `core_type` | 核心类型、各类型 CPU 列表 | `sysfs` `cpu_core/cpus`、`cpu_atom/cpus`；缺失时按 homogeneous 输出 | `core_types`、`core_type_cpu_lists` |
| `cpu_frequency` | 每核最大频率、基础频率 | `sysfs` `cpufreq` | `per_cpu_max_frequency_khz`、`base_frequency_mhz` |
| `numa` | NUMA 节点数、CPU 归属、CPU→node 反查、online 节点、距离矩阵、节点内存总量（bytes）、节点详情（含 `cpu_count`/memory/distance） | `sysfs` `/sys/devices/system/node/node*/{cpumap,cpulist,distance,meminfo}`、`online`；纯内存节点容错；节点/内存策略解析进一步对齐 `numactl/numactl libnuma` | `numa_node_count`、`numa_cpu_membership`、`numa_cpu_to_node`、`numa_online_nodes`、`numa_distance_matrix`、`numa_memory_total_bytes`、`numa_node_details` |
| `cache_l1` | L1D 容量/ways/sets/line_bytes/共享 CPU 列表/id/inclusive | `sysfs` `cpu*/cache/index*` + CPUID inclusive | `size_bytes`、`ways`、`sets`、`line_bytes`、`shared_cpu_list`、`cache_id`、`inclusive` |
| `cache_l2` | L2 容量/ways/sets/line_bytes/共享 CPU 列表/id/inclusive | `sysfs` `cpu*/cache/index*` + CPUID inclusive | `size_bytes`、`ways`、`sets`、`line_bytes`、`shared_cpu_list`、`cache_id`、`inclusive` |
| `cache_l3` | L3 总量、实例数、每 slice 容量、ways/sets/line_bytes/共享/id/inclusive | `sysfs` `cpu*/cache/index*` + CPUID inclusive | `total_size_bytes`、`instance_count`、`size_bytes_per_slice`、`ways`、`sets`、`line_bytes`、`shared_cpu_list`、`cache_id`、`inclusive` |
| `cache_other` | 缓存行大小 | `sysfs` `coherency_line_size` | `line_bytes` |
| `tlb` | 静态 TLB 结构：level/type/page size/ways/sets/entries/fully associative/shared logical processors | x86 CPUID leaf `0x18` deterministic TLB parameters, leaf `0x02` legacy descriptors (`google/cpu_features GetX86CacheInfo()` 适配)；AArch64 无标准 CPUID/sysfs 接口，输出 `unsupported` | `tlb_entries` |
| `isa_x86` | 完整 x86 静态 flags（`cpu_features` 的 `X86Features` + 项目已有 VMX/SVM/SMEP/SMAP）；不支持平台仅输出单个 `unsupported` 标记 | CPUID + XGETBV（OS 状态位门控）；AMD/Hygon 额外 CPUID 叶子；`HasSecondFMA` 品牌字符串判断 | 见 `config/collectors.json` |
| `isa_arm` | 完整 AArch64 HWCAP/HWCAP2 静态 flags，以及 SVE/SME VL；不支持平台仅输出单个 `unsupported` 标记 | `auxv` HWCAP/HWCAP2、`/proc/cpuinfo` Features fallback、`prctl(PR_SVE_GET_VL)`、`prctl(PR_SME_GET_VL)`；MIDR 白名单补 FP16/RDM | 见 `config/collectors.json` |
| `disk_devices` | 块设备数量、设备明细（身份、容量、块大小、队列、写缓存、discard、PCIe/NUMA、分区/backing devices）、设备映射 | `/sys/block`、`/sys/class/block`、`/sys/block/*/queue/*`、`/sys/bus/pci/devices`、NVMe sysfs | `device_count`、`devices`、`device_mapping` |
| `memory_topology` | HMAT/numa access attributes、memory-side cache、派生 memory tiers、CXL region/memdev 容量与交织信息 | `/sys/devices/system/node/node*/access*/initiators/*`、`memory_side_cache/index*/*`（hwloc 2.16 适配）、`/sys/bus/cxl/devices` | `memory_access_attributes`、`memory_side_cache`、`memory_tiers`、`cxl_devices` |
| `memory_devices` | SMBIOS Type 16/17/37 内存模块、类型、配置速率、位宽、容量、通道数与理论峰值带宽 | `/sys/firmware/dmi/tables/DMI`（自行解析 SMBIOS/DMTF 布局，字段参考 MIT `smbios-lib`） | `memory_devices`、`memory_summary` |

`cpu_microarch` 的寄存器/AMX 规格字段：

| 字段 | 内容 |
|---|---|
| `vector_registers` | 顶层 `register_file_count`、`register_file_width_bits`；x86 下为 `xmm`/`ymm`/`zmm`/`opmask`，ARM 下为 `neon`/`sve`；每类含 `supported`、`count`、`width_bits`、`total_bytes` |
| `amx_tile` | CPUID leaf `0x1D` 返回值：`hardware_supported`、`max_palette`、`palette`、`tile_registers`、`max_rows`、`bytes_per_row`、`bytes_per_tile`、`total_tile_bytes`、`tile_config_bytes`；无 AMX 时 `status: "n/a"` |

### 2.2 输出格式与状态

统一入口输出 JSON：

```json
{
  "version": "0.1",
  "observed_at": "2026-12-25T08:35:10Z",
  "facts": {
    "cpu_arch": {
      "isa_architecture": {
        "value": "x86_64",
        "unit": "enum",
        "status": "ok",
        "scope": "host",
        "source": "uname",
        "observed_at": "2026-12-25T08:35:10Z"
      }
    }
  }
}
```

- JSON 由 `nlohmann/json` 序列化（2 空格缩进；对象键顺序按库默认字典序输出，JSON 语义不依赖键顺序）；
- `status` 取值：`ok`、`n/a`、`unsupported`、`permission_denied`、`error`；
- `scope` 当前主要为 `host`，进程可用的 `allowed_cpuset` 标记为 `effective`；
- 缓存容量、ways、sets、line_bytes、shared_cpu_list 按缓存实例去重后以数组输出；L1/L2 数组元素对应去重后的缓存实例，L3 的 `total_size_bytes` 为各实例之和；
- `cpu_frequency` 在未暴露 `cpufreq` 的环境（例如当前 WSL）输出 `status: "n/a"` 和 `value: null`，不会伪造数值；
- `isa_arm` 在 x86 构建中只输出单个 `unsupported` 事实（`status: "unsupported"`，`value: null`）；`isa_x86` 在 AArch64 构建中同理；
- `cpu_microarch` 输出 `microarchitecture`（uarch 标识）、`vector_registers`（XMM/YMM/ZMM/opmask 或 NEON/SVE 的寄存器数量、位宽和总字节数）和 `amx_tile`（AMX tile 数量、最大行数、每行字节、每 tile/总 tile 字节和 TILECFG 字节数）；不支持的能力输出 `status: "unsupported"` 或 `n/a`。

### 2.3 事实层调度总线与内部对象

`FactDispatchBus` 负责编排事实层采集：

```text
CollectionConfig(JSON bool)
        │
        ▼
FactDispatchBus::dispatch(selected_collectors)
   ├─ 按 collector_enabled() 跳过所有指标均为 false 的 collector
   ├─ 调用启用 collector 的采集函数
   ├─ 按 config.enabled(collector, metric) 过滤单个 fact
   └─ 生成 FactLayer（内部事实对象）与同一时刻的 JSON 字符串
                │
                ├─ DispatchResult.facts  → 供后续 traits 聚合层使用
                └─ DispatchResult.json   → CLI/stdout/文件输出
```

- `CollectionConfig` 使用 `nlohmann/json` 解析 `config/collectors.json`，校验类型、顶层键和 bool 值，失败时提供 `last_error()`；
- `FactDispatchBus::dispatch()` 返回 `DispatchResult`：
  - `facts`：`FactLayer` 内部对象，包含 `version`、`observed_at` 和 `FactList`，支持 `find(path)`、`collector_names()`；
  - `json`：由同一个 `FactLayer` 序列化得到的 JSON 字符串；
  - `scheduled_collectors` / `skipped_collectors`：调度记录；
  - `errors`：未知 collector 或 collector 执行异常信息；
  - `validation_errors`：规范化后的 fact 结构校验错误；
- 调度前按 collector 是否有任一启用指标决定是否运行，调度后再次按 metric bool 过滤，并对 `FactLayer` 做规范化（排序、补时间戳）和校验（路径、唯一性、unit/scope/source、OK/null 一致性）；
- `src/core/merge/` 提供多来源合并与冲突保留接口，`src/core/normalize/` 和 `src/core/validate/` 分别负责规范化与校验。

### 2.4 特征层（traits）聚合

`src/traits/` 与 `src/collectors/` 采用相同的硬件信息部位划分，每个目录负责该部位从 `FactLayer` 到 traits 的聚合；traits 不重新采集硬件信息。

当前已实现基础 traits 聚合（`TraitsDispatchBus` / `build_traits_layer()` / `traits_to_json()`）：

- `cpu_arch`：ISA、位宽、字节序；
- `cpu_microarch`：`microarchitecture`、`vector_registers`、`amx_tile`；向量寄存器数量/位宽和 AMX tile 几何可用于 LUT/tile 布局与片上容量约束；
- `cpu_cores`、`smt`、`core_type`：核数、online CPU 列表、SMT、核心类型与各类型数量；
- `cpu_mapping`：逻辑 CPU 数、allowed CPU 数、物理核数、拓扑汇总、allowed 拓扑汇总（allowed 逻辑 CPU/物理核/每核最大线程数/package/die/cluster/NUMA 节点）；
- `cpu_frequency`：可用频率的最小值/最大值与 CPU 数；
- `numa`：节点数、CPU 归属/CPU→node 映射、online 节点、距离矩阵、节点内存总量（bytes）、节点详情、总内存、`nodes_per_socket` 与 `numa_mode`；
- `cpu_capability`：数据类型/点积支持矩阵、gather/scatter/permute/lookup/reduction/strided-load 能力矩阵，以及理论峰值算力（`theoretical_peak`）；
- `cache_l1`/`cache_l2`/`cache_l3`/`cache_other`：容量、实例数、ways、sets、id/inclusive、缓存行；
- `tlb`：TLB entry 数量、类型计数、支持的页大小和 entries 最小/最大值；
- `isa_x86`/`isa_arm`：启用的扩展列表与 SVE/SME VL；
- `disk_devices`：设备/物理盘/分区/dm/md 数量、物理盘总容量、dm/md 逻辑设备容量、物理盘传输类型分布、机械盘/非机械盘/NVMe 数量与 NUMA 节点数量；`disk_count`、`total_capacity_bytes`、机械盘/NVMe/传输/NUMA 统计只基于 `device_type == "disk"` 的物理盘，避免 LVM/RAID/device-mapper 重复计数；
- `memory_topology`：HMAT/numa 访问属性节点数、memory-side cache 节点数、memory tier 数量与容量/带宽/延迟/缓存汇总、CXL 设备数量与条目；
- `memory_devices`：SMBIOS DIMM 数量/容量/类型/配置速率、通道数、每插槽通道数、整机/每插槽理论峰值带宽、单 tier 时按容量加权的每 NUMA 节点理论峰值估算。

`TraitsDispatchBus` 的特征调度规则：

- 每个特征对应一个独立函数，通过 `registered_traits_features()` 注册（当前 19 个静态特征函数，与 `src/traits/` 硬件部位目录对应）；
- 特征函数只接收事实层总线生成的 `FactLayer`，不直接访问 sysfs/CPUID/procfs；
- 调度结果 `TraitsDispatchResult` 同时包含 `traits` 对象、`json` 字符串、`scheduled_features` 和 `errors`；
- `TraitsLayer` 持有完整 `source_facts`，traits JSON 同时输出完整 `facts` 投影和派生 `traits`，保证特征层内容不少于事实层；
- 事实层对象可以通过 `save_fact_layer_file()` 持久化，之后由 `load_fact_layer_file()` 或 `TraitsDispatchBus::dispatch_from_file()` 恢复；持久化格式即 `facts` 输出 JSON（`schema/facts.schema.json`）；
- 特征层结果可通过 `save_traits_layer_file()` 写入文件，也可通过 `load_traits_layer_file()` 从持久化 traits JSON 恢复完整 `TraitsLayer`（包含 `source_facts` 与 `traits`）；
- 静态 traits JSON Schema 见 `schema/traits.schema.json`。

可通过以下命令输出静态 traits JSON：

```bash
# 即时执行事实层采集，再执行特征层聚合
./build/release/hwpersonal traits --config config/collectors.json

# 从持久化的事实层 JSON 文件恢复事实对象后执行特征层聚合，并写入结果文件
./build/release/hwpersonal traits --facts-file tmp/facts.json --output tmp/traits.json

# 即时事实层采集后写入 traits 结果文件
./build/release/hwpersonal traits --config config/collectors.json --output tmp/traits.json
```

#### 2.4.1 动态 CPU 特征层总线（RuntimeTraitsDispatchBus）

`RuntimeTraitsDispatchBus`（`include/hwpersonal/runtime_traits_dispatch.hpp`、`src/app/runtime_traits_dispatch_bus.cpp`）只消费 `RuntimeFactSnapshot` 或动态 `FactLayer`，不重新采集硬件，也不访问静态 `FactLayer`：

- 特征函数按硬件部位放在 `src/traits/<硬件部位>/runtime_*.cpp`，每个动态 collector 对应一个动态特征函数，通过 `registered_runtime_traits_features()` 注册，共 16 个；
- 特征 key 使用动态 collector 名（例如 `cpu_virtualization_runtime`、`cpu_utilization_runtime`、`cpu_quota_runtime`），与静态特征 key（例如 `cpu_frequency`、`cpu_cores`）不冲突；
- `RuntimeTraitsLayer` 持有 `version`、`observed_at`、`mode`、`sample_window_ms`、动态 `source_facts` 和聚合后的 `data`；
- 聚合内容包括利用率与每核百分比摘要、调度/PSI/节流聚合、resctrl 摘要、`numa_runtime` 的 NUMA policy/mems/run-node/cpuset/内存/大页/AnonHugePages/numastat/numa_maps 摘要、磁盘 IO/空间/性能摘要，以及内存容量/有效预算/水位预留/每 NUMA 节点预算/OOM 策略/压力/THP/多页大小大页/带宽延迟/PMU 摘要等；
- `RuntimeTraitsDispatchResult` 返回 `traits`、`json`、`scheduled_features` 和 `errors`；结果可通过 `save_runtime_traits_layer_file()` 写入文件，通过 `load_runtime_traits_layer_file()` 或 `RuntimeTraitsDispatchBus::dispatch_from_file()` 从持久化 runtime snapshot / runtime traits JSON 恢复；
- 动态 traits JSON 结构为 `{"version","mode","sample_window_ms","observed_at","facts","traits"}`，其中 `facts` 为完整动态 facts 投影；Schema 见 `schema/runtime_traits.schema.json`。

```bash
# 采集动态 CPU facts 并聚合动态特征
./build/release/hwpersonal runtime-traits --config config/metrics.json --sample-window-ms 100

# 只基于指定动态 collector facts 聚合，并写入结果文件
./build/release/hwpersonal runtime-traits --config config/metrics.json \
  --collector cpu_utilization_runtime --sample-window-ms 100 --output tmp/runtime_traits.json

# 从持久化的 runtime snapshot（或 runtime-traits JSON）恢复并聚合
./build/release/hwpersonal runtime-traits --runtime-file tmp/runtime_snapshot.json \
  --output tmp/runtime_traits.json
```

#### 2.4.2 完整特征层总线（CompleteTraitsDispatchBus）

`CompleteTraitsDispatchBus`（`include/hwpersonal/complete_traits_dispatch.hpp`、`src/app/complete_traits_dispatch_bus.cpp`）组合静态和动态两条特征层总线：

- 输入为静态 `FactLayer` 和动态 `RuntimeFactSnapshot`；内部分别调用 `TraitsDispatchBus` 与 `RuntimeTraitsDispatchBus`；
- `CompleteTraitsLayer` 保留 `static_facts` 与完整 `runtime_snapshot`，`data` 是静态特征和动态特征合并后的扁平 traits 对象（静态 key + 动态 `*_runtime` key）；若出现重复 key 会记录错误而不是静默覆盖；
- 在扁平合并之外额外产出跨层派生特征 `combined_cpu`，汇总静态/动态 CPU 数一致性、allowed 逻辑 CPU/物理核/每核最大线程数/NUMA 节点数、静态与运行时频率、利用率、配额/PSI、SMT 一致性、L3 容量与 resctrl 占用率等；字段在缺少相应静态或动态事实时自动省略；
- `CompleteTraitsDispatchResult` 返回 `traits`、`json`、`scheduled_static_features`、`scheduled_runtime_features` 和 `errors`；
- 完整 traits JSON 结构为 `{"version","observed_at","facts","runtime":{"version","mode","sample_window_ms","observed_at","facts"},"traits"}`；其中顶层 `facts` 为静态 facts，`runtime.facts` 为动态 facts，`traits` 包含静态、动态及 `combined_cpu` 特征；Schema 见 `schema/complete_traits.schema.json`；
- 结果可通过 `save_complete_traits_layer_file()` 写入文件，通过 `load_complete_traits_layer_file()` 或 `CompleteTraitsDispatchBus::dispatch_from_files()` 从持久化静态 facts/runtime snapshot 恢复。

```bash
# 同时采集静态 facts 和动态 facts，输出完整特征层
./build/release/hwpersonal complete-traits --config config/collectors.json \
  --metrics-config config/metrics.json --sample-window-ms 100

# 输出到文件
./build/release/hwpersonal complete-traits --config config/collectors.json \
  --metrics-config config/metrics.json --sample-window-ms 100 --output tmp/complete_traits.json

# 从持久化的静态 facts 和 runtime snapshot 恢复并合并
./build/release/hwpersonal complete-traits --facts-file tmp/facts.json \
  --runtime-file tmp/runtime_snapshot.json --output tmp/complete_traits.json
```

### 2.5 扩展边界与分层约定

后续扩展仍按“静态 facts / 动态 metrics / traits”分层，避免把运行时采样结果混入当前静态事实层；**所有静态和动态 collector 都统一放在 `src/collectors/` 下**。

| 扩展方向 | 规划 collector 路径 | 规划 traits 路径 | 当前状态 |
|---|---|---|---|
| 缓存动态指标 | `cache_l1/runtime_cache_l1.cpp`、`cache_l2/runtime_cache_l2.cpp`、`cache_l3/runtime_cache_l3.cpp` | 对应 `traits/cache_*/runtime_*.cpp` | 已有 `cache_l3/runtime_resctrl.cpp` 与 `cpu_performance_runtime` 缓存微基准；独立缓存动态 collector 预留 |
| 其他硬件/加速器 | `src/collectors/accelerator/static_accelerator.cpp`、`src/collectors/accelerator/dynamic_accelerator.cpp` | `src/traits/accelerator/static_accelerator.cpp`、`src/traits/accelerator/dynamic_accelerator.cpp` | GPU/NPU/其他加速器预留，当前未实现 |

分层约定：

- **所有 collector，无论静态还是动态，都放在 `src/collectors/<硬件部位>/` 下**；同一硬件部位的静态/动态内容通过文件名区分（`runtime_*.cpp`、`dynamic_*.cpp`、`static_*.cpp`），动态 collector 使用独立 `runtime_*.cpp` 文件；
- 已有静态 collector 目录（例如 `cpu_frequency/`、`cpu_mapping/`、`cache_l1/l2/l3/`）复用原有目录结构；
- 当前 `src/collectors/` 中的静态 collector 输出静态 `FactLayer`；CPU/磁盘/内存动态 collector 通过独立的 `RuntimeFactDispatchBus` 输出独立 `FactLayer`，不写入静态 `FactLayer`；
- 动态 collector 使用独立的 `config/metrics.json` 和 `schema/metrics.schema.json`；
- `src/traits/` 按硬件部位划分；同一硬件部位下静态 facts 的 traits 与 runtime metrics 的 traits 通过不同源文件区分，避免同名覆盖；CPU/磁盘/内存动态 traits 由 `RuntimeTraitsDispatchBus` 调度，`CompleteTraitsDispatchBus` 负责合并静态和动态 traits；
- 除已实现的 CPU/磁盘/内存 collector 与 traits 外，独立缓存动态层和 GPU/NPU 加速器层仍为预留。

### 2.5.1 平台与 ISA 抽象层

collector、traits、app、topology、utils 不再直接依赖 `platform/linux`、`platform/x86` 或 `platform/arm64` 头文件。通用硬件能力通过 `hwpersonal/platform/api.hpp` 访问，Linux 专属运行时能力通过独立的 `hwpersonal/platform/linux_capabilities.hpp` 访问：

- `platform/api.hpp` 通用层：
  - `platform/cpu.hpp`：CPU 拓扑、cache、核心类型、频率、allowed CPU、线程绑定
  - `platform/numa.hpp`：NUMA 节点、距离、节点内存、policy、大页
  - `platform/system.hpp`：文件/路径、CPU 列表解析、当前运行架构
  - `platform/isa.hpp`：架构无关的 CPU identity、向量寄存器、AMX tile、ISA profile 和运行时能力
- `platform/linux_capabilities.hpp` Linux 能力层（非 Linux 后端提供空结果/安全 stub）：
  - `platform/runtime.hpp`：`/proc/stat`/cgroup/PSI/resctrl/cpuinfo 等运行时数据与 `RuntimeSampleCache`
  - `platform/storage.hpp`：块设备、磁盘统计、挂载信息、cgroup IO、IO pressure
  - `platform/memory.hpp`：meminfo、cgroup memory、PSI、HMAT/access attributes、memory-side cache、THP、大页、zone watermark、NUMA 统计、CXL sysfs
  - `platform/pmu.hpp`：通用 `perf_event_open` PMU 事件读取
  - `platform/sample_sources.hpp`：采样源位掩码，供 collector 声明所需采样源

平台后端位于 `src/platform/`：

- `src/platform/linux/platform_api.cpp`：Linux 后端实现公共平台接口
- `src/platform/linux/isa.cpp`：Linux 下 ISA/微架构/运行时能力的架构无关适配
- `src/platform/linux/*.cpp`、`*.hpp`：Linux 系统读取实现及后端内部头文件
- `src/platform/x86/*.cpp`、`*.hpp`：具体 x86 ISA 探测实现及后端内部头文件
- `src/platform/arm64/*.cpp`、`*.hpp`：具体 AArch64 ISA 探测实现及后端内部头文件
- `src/platform/common/*`：Linux/Windows 共用的 SMBIOS 解析与 `RuntimeSampleCache`
- `src/platform/windows/*`：Windows 平台后端实现

`include/hwpersonal/platform/` 保留公共接口声明，其中 `api.hpp` 是跨平台通用入口，`linux_capabilities.hpp` 集中 Linux 专属能力接口；后端内部头文件与实现放在各自 `src/platform/<platform>` 或 `src/platform/<arch>` 目录中，通过 `hwpersonal_core` 的私有 include 路径访问。新增平台或 ISA 时，上层通用 collector/traits 不需要修改；需要实现 `api.hpp` 声明的通用接口，并为 `linux_capabilities.hpp` 中的 Linux 能力提供空结果/安全 stub。

### 2.6 CPU 动态事实层（RuntimeFactDispatchBus）

CPU 动态数据采用独立事实层总线和独立结果对象，与静态 `FactDispatchBus` 分开运行：

- `RuntimeDispatchResult` 包含独立包装对象 `RuntimeFactSnapshot snapshot`（`version`、`observed_at`、`mode`、`sample_window_ms`、`facts`、`json`），以及 `scheduled_collectors`、`skipped_collectors`、`errors`、`validation_errors`；
- `RuntimeFactDispatchBus` 按 `config/metrics.json` 的 bool 开关调度 `registered_runtime_collectors()`；
- 每次 dispatch 创建 `RuntimeSampleCache`，根据本轮启用的 collector 声明的 `sample_sources()`，只对需要的 `/proc/stat`、cgroup `cpu.stat`、`/proc/diskstats` 或 cgroup `io.stat` 合并到同一个 `sample_window_ms` 采样窗口，避免无关 I/O 和多个 collector 分别等待；
- 动态 collector 文件按硬件部位放在既有 `src/collectors/` 目录，以 `runtime_*.cpp` 命名：

| 动态 collector | 文件 | 采集字段 |
|---|---|---|
| `cpu_virtualization_runtime` | `src/collectors/cpu_mapping/runtime_virtualization.cpp` | `allowed_cpu_mask`、`vcpu_count`、`visible_online_cpu_count`、`overcommit_ratio`、`steal_percent`、`sample_window_ms` |
| `cpu_quota_runtime` | `src/collectors/cpu_cores/runtime_quota.cpp` | `cpu.max`、`cpu_quota_cores`、`cpu_weight`、`nr_periods`/`nr_throttled`/`throttled_usec`、`throttle_ratio`、CPU PSI `some/full` avg10/60/300、`sample_window_ms` |
| `cpu_isolation_runtime` | `src/collectors/cpu_mapping/runtime_isolation.cpp` | `cpuset_cpus_effective`、`isolated_cpus`、`nohz_full_cpus`、`smt_active` |
| `cpu_utilization_runtime` | `src/collectors/cpu_cores/runtime_utilization.cpp` | 每核 user/system/idle 百分比、`cpu_utilization_percent`、`loadavg_1m/5m/15m`、`processes_running`、`processes_blocked`、`runqueue_per_cpu`、`cpu_seconds_total`、`cpu_online`、`sample_window_ms` |
| `cpu_frequency_runtime` | `src/collectors/cpu_frequency/runtime_frequency.cpp` | 每核 `cpuinfo_current/average/min/max_frequency_khz`、`scaling_current/min/max_frequency_khz`、`scaling_governor`、`scaling_available_governors`（移植自 node_exporter `cpufreq`） |
| `cpu_resctrl_runtime` | `src/collectors/cache_l3/runtime_resctrl.cpp` | `/sys/fs/resctrl/mon_data`：`resctrl_memory_bandwidth_bytes_total`、`resctrl_llc_occupancy_bytes`（移植自 node_exporter `resctrl`） |
| `numa_runtime` | `src/collectors/numa/runtime_numa.cpp` | `numa_available`、`numa_policy_mode`、`numa_policy_nodemask`、`numa_preferred_node`、`numa_interleave_node`、`numa_mems_allowed`、`numa_run_node_mask`、`numa_cpuset_mems_effective`、`numa_balancing`、`numa_node_memory_bytes`、`numa_node_hugepages`、`numa_node_stats`、`process_numa_maps`、`numa_weighted_interleave_weights`（移植自 numactl/numactl libnuma） |
| `cpu_capability_runtime` | `src/collectors/cpu_microarch/runtime_capability.cpp` | 运行时实际暴露能力：`xcr0_mask`、`xcomp_supported_mask`/`xcomp_permitted_mask`、`amx_tilecfg_permitted`/`amx_tiledata_permitted`、`runtime_isa_flags`、`sve_vl_bytes`/`sme_vl_bytes`/`sve_permitted`/`sme_permitted` |
| `cpu_performance_runtime` | `src/collectors/cpu_performance/runtime_benchmark.cpp` | CPU 微基准：单线程 `sustained_gflops_fp64/fp32`、`sustained_gops_int64`；多线程扩展 `multithread_gflops_fp64/fp32`、`multithread_gops_int64`、`multithread_scaling_summary`、`multithread_measurement_context`、`multithread_placement`、`multithread_smt_scaling`；`cache_latency_ns`、`cache_read_bandwidth_gbps`、`cache_write_bandwidth_gbps`、`core_to_core_latency_ns`、`core_to_core_latency_summary`；核间延迟参与 CPU 数由 `core_to_core_latency.max_cpus` 控制，线程扩展配置由 `config/performance.json` 的 `multithread` 控制 |
| `disk_io_runtime` | `src/collectors/disk_io/runtime_disk_io.cpp` | `/proc/diskstats`：`disk_io_counters`、`disk_io_rates`（IOPS/bytes/s/平均延迟/busy）；cgroup v2/v1 fallback：`cgroup_io_stat`、`cgroup_io_max`、`cgroup_io_weight`；IO PSI：`io_pressure` |
| `disk_space_runtime` | `src/collectors/disk_space/runtime_disk_space.cpp` | `filesystems`：挂载点容量、free/avail/used、inode、只读状态 |
| `disk_performance_runtime` | `src/collectors/disk_performance/runtime_disk_benchmark.cpp` | 可选文件型微基准 `disk_performance`：顺序/随机读、可选顺序/随机写；`config/metrics.json` 中默认关闭，参数由 `config/performance.json` 的 `disk_benchmark` 控制 |
| `memory_capacity_runtime` | `src/collectors/memory_capacity/runtime_memory_capacity.cpp` | `meminfo`（决策相关字段子集）、cgroup v2/v1 fallback `cgroup_memory`（current/max/high/low/min/swap）、`cgroup_memory_stat`（占用/回收/缺页字段子集）、`cgroup_memory_numa_stat`（按节点占用字段子集）、`oom_policy`（cgroup oom.group、overcommit、panic_on_oom、oom_kill_allocating_task）、`cgroup_memory_events`、`cgroup_memory_events_local` |
| `memory_pressure_runtime` | `src/collectors/memory_pressure/runtime_memory_pressure.cpp` | 系统 `memory_pressure` 与 cgroup `cgroup_memory_pressure` 的 PSI some/full avg10/60/300/total |
| `memory_vm_runtime` | `src/collectors/memory_vm/runtime_memory_vm.cpp` | `base_page_bytes`、`transparent_hugepage`、全局 `hugepages`（按页大小列出 total/free/reserved/surplus）、`zone_watermarks` |
| `memory_performance_runtime` | `src/collectors/memory_performance/runtime_memory_benchmark.cpp` | 标准微基准 `memory_performance`：单线程 read/write/copy/triad 带宽及加速/抖动标准差、pointer-chase 延迟及 block 抖动、core-first 多线程 read/write/copy/triad 扩展、NUMA local/remote（多节点时）带宽与延迟；另含 `memory_pmu`：基于 Linux `perf_event_open` 的 cycles/instructions/cache/LLC/L1D/dTLB/iTLB/bus_cycles 计数与 miss ratio/MPKI；默认开启，参数由 `config/performance.json` 的 `memory_benchmark` 控制 |

node_exporter 的移植映射、许可证以及未移植的 `perf`/`processes`/`cgroups` 说明见 `docs/sources.md` 2.11。

CLI 的 `runtime` 命令支持两种采集形式：

```bash
# 按请求采集：每次调用只生成一个动态事实快照
./build/release/hwpersonal runtime --config config/metrics.json --mode request --sample-window-ms 100

# 定时采集：每 interval-ms 采样一次，配合 --count 或 --duration-ms 控制结束
./build/release/hwpersonal runtime --config config/metrics.json --mode timed \
  --performance-config config/performance.json \
  --interval-ms 1000 --count 5 --sample-window-ms 100 --output tmp/runtime_samples.json
```

按请求模式输出单个 `RuntimeFactSnapshot` 包装对象（`schema/metrics.schema.json` 的 `snapshot`，且 `mode = "request"`）：

```json
{
  "version": "0.1",
  "mode": "request",
  "sample_window_ms": 100,
  "observed_at": "...",
  "facts": {}
}
```

定时模式输出外层 timed 结果对象，`samples` 中每个元素都是同样结构的 `RuntimeFactSnapshot`（`mode = "timed"`）：

```json
{
  "version": "0.1",
  "mode": "timed",
  "interval_ms": 1000,
  "sample_window_ms": 100,
  "sample_count": 5,
  "samples": [
    { "version": "0.1", "mode": "timed", "sample_window_ms": 100, "observed_at": "...", "facts": {} }
  ]
}
```

`--sample-window-ms 0` 会关闭两采样差值计算：依赖两次采样的 `steal_percent`、`throttle_ratio` 和利用率百分比输出 `n/a`，其余单次快照字段仍正常采集。

### 2.7 拓扑总线（TopologyDispatchBus）

`TopologyDispatchBus`（`src/app/topology_dispatch_bus.cpp`、`include/hwpersonal/topology_dispatch.hpp`）负责把静态 `FactLayer` 投影成类似 `hwloc` 的嵌套拓扑树，不链接 `hwloc` 库，也不重新采集硬件：

- 输入：静态 `FactLayer`（直接运行静态 `FactDispatchBus` 得到，或通过 `--facts-file` 从持久化 facts JSON 恢复）；
- 输出：`TopologyLayer` / `TopologyDispatchResult`，JSON 为 `{"version","observed_at","topology":{...}}`；
- CPU 层级：`Machine → Package → Die → Cluster → Core → PU`；
  - `cpuset` 由 `cpu_mapping.logical_to_physical` 等 facts 聚合得到；
  - `Core` / `PU` 汇总 `cpu_mapping.per_core_details` 中的 `threads_per_core`、`capacity`、`microarchitecture`、`core_type`、频率等属性；
- 缓存对象：从 `cache_l1`/`cache_l2`/`cache_l3` facts 生成 `type = "Cache"` 对象（含 level/type/size_bytes/ways/sets/line_bytes/cache_id/inclusive），挂到包含其全部共享 CPU 的最深拓扑节点下；
- NUMA 对象：从 `numa.*` facts 生成 `type = "NUMANode"` 对象，放在 `Machine.memory_children`，包含 cpuset、nodeset、cpu_count、memory_total_kb、memory_total_bytes、distance；若存在 `memory_topology` facts，还会附加 `memory_access_attributes`、`memory_side_cache`、`memory_tier`；
- `Machine.attributes` 汇总 ISA、位宽/字节序、物理核/逻辑 CPU 数、SMT、核心类型、microarchitecture、allowed cpuset、package/die/cluster 数量等；
- `Machine.storage_children` 从 `disk_devices.devices` 投影存储层级：`Storage → Controller → Disk / LogicalDevice → Partition`，存储节点的 `cpuset` 为空数组，设备/分区属性保留在 `attributes`；物理盘节点 `type = "Disk"`，`dm`/`md` 节点 `type = "LogicalDevice"`，因此遍历 `Disk` 节点得到的数量和容量与 `Storage` 汇总属性一致；`Storage` 的 `disk_count`/`total_capacity_bytes` 与 `disk_devices` traits 共享同一统计 helper，只统计 `device_type == "disk"` 的物理盘，`dm`/`md` 通过 `dm_count`/`md_count`/`dm_capacity_bytes`/`md_capacity_bytes` 单独统计；
- 拓扑构建实现位于 `src/topology/topology_builder.cpp`，仅消费 `FactLayer`，拓扑对象模型参考 `hwloc` 的 Machine/Package/Die/Core/PU/Cache/NUMANode 层级概念并映射为 JSON；Schema 为 `schema/topology.schema.json`。

```bash
# 即时采集静态 facts 并输出拓扑树
./build/release/hwpersonal topology --config config/collectors.json

# 从持久化静态 facts JSON 恢复后输出拓扑树
./build/release/hwpersonal topology --facts-file tmp/facts.json --output tmp/topology.json
```

## 3. 开源代码复用与来源标注

本项目按硬件信息部位组织采集器，核心采集逻辑**直接复用并适配上游源码**，而不是只参考接口重新实现。复用后的代码位于本项目的平台/collector 目录中，项目构建不链接 `hwloc`、`pytorch/cpuinfo`、`google/cpu_features` 的完整工程或库。精确的“上游文件 → 本项目函数”对应关系见 `docs/sources.md`。

| 上游项目 | 版本/commit | 复用内容（本项目文件） | 许可证 |
|---|---|---|---|
| `open-mpi/hwloc` | 2.16.0 | `hwloc/topology-linux.c`：cpumask 读取、sysfs 新旧拓扑文件名兼容与 AMD compute-unit core ID 判断、缓存发现及空 shared map/sysfs 不可用时回退、associativity 推导、频率/base_frequency/acpi_cppc fallback、PMU + CPUID 1AH/80000026H + capacity/base/max 频率/MIDR 核心类型识别、动态 allowed cpuset、NUMA 节点枚举；`hwloc/topology-x86.c`：Intel/AMD/Zhaoxin CPUID 缓存 fallback 及 sysfs 缺失时的 CPUID 拓扑 fallback。适配到 `src/platform/linux/sysfs.cpp`、`src/platform/x86/{cpuid_cache.cpp,cpuid_topology.cpp}`、`src/collectors/{cpu_mapping,numa,cpu_frequency,core_type}/` | BSD-3-Clause |
| `pytorch/cpuinfo` | `0d9e8c783663a96e299a6d9ee5ae5bb5ed96e07a` | `src/linux/cpulist.c` 的 CPU list 解析适配到 `src/platform/linux/sysfs.cpp`；`src/arm/linux/{hwcap.c,aarch64-isa.c,api.h}` 与 `src/arm/midr.h` 的 HWCAP/HWCAP2、SVE/SME VL、FP16/RDM 白名单适配到 `src/platform/arm64/hwcap.cpp`；`src/arm/uarch.c` 的完整 AArch64 vendor/uarch 映射适配到 `src/platform/arm64/cpu_identity.cpp` | BSD-2-Clause |
| `google/cpu_features` | 0.11.0 | `src/impl_x86__base_implementation.inl` 与 `include/internal/{bit_utils.h,cpuid_x86.h}`：完整 `X86Features`、`HasSecondFMA`、AMD/Hygon 额外 CPUID 位和 XGETBV/XCR0 门控适配到 `src/platform/x86/cpuid.cpp`；`include/cpu_features_cache_info.h` 与 `GetX86CacheInfo()` 的 leaf 2 TLB descriptor 表适配到 `src/platform/x86/cpuid_tlb.cpp`；`include/internal/hwcaps.h`、`include/cpuinfo_aarch64.h` 的完整 AArch64 HWCAP/HWCAP2 位表与 `/proc/self/auxv` 回退用于 `src/platform/arm64/hwcap.cpp` | Apache-2.0 |
| `numactl/numactl` | `542d051afd602dff57da7547485c8dbf4376e1b1` | `libnuma.c`、`sysfs.c`、`distance.c`、`numaif.h` 的 NUMA 节点枚举、节点内存（MemTotal/MemFree/MemUsed）、node cpumask、policy/mems-allowed/run-node-mask、cpuset mems、numa_balancing 与 weighted interleave sysfs 读取适配到 `src/platform/linux/numa.cpp`；供静态 `numa`、动态 `numa_runtime` 和 `numa` traits 使用 | LGPL-2.1（上游同时提供 GPL-2.0 的 numactl 工具许可证） |
| `nlohmann/json` | 3.12.0 | JSON facts 序列化（`src/core/output/json.cpp`），通过 vcpkg manifest 引入 | MIT |
| Linux kernel 接口 | Linux sysfs/procfs/cgroup UAPI（接口调用） | 拓扑、缓存、NUMA、静态频率上限、allowed cpuset、auxv/prctl，以及 CPU 动态 `/proc/stat`、CPU PSI、`cgroup v2/v1`、scheduler 的读取路径 | 接口使用遵循内核文档 |

说明：

- 所有直接复用的代码保留了上游版权/许可证说明，完整许可证原文位于 `docs/licenses/`；
- 目录名和 collector 划分仍按硬件信息部位组织，不按上游项目划分；为满足许可证要求，移植文件头部会保留上游项目名和版权信息；
- 上游项目不参与本项目构建链接；当前 vcpkg 只引入通用库 `nlohmann/json`；
- 项目没有 `third_party/` 目录存放上游完整工程；如果后续新增移植片段，需要同步更新 `docs/sources.md` 和 `docs/licenses/`；
- `numactl/numactl libnuma` 的 NUMA 解析逻辑已按 LGPL-2.1 登记并迁移到 `src/platform/linux/numa.cpp`，项目不链接 `libnuma`；许可证原文为 `docs/licenses/numactl-LICENSE.LGPL2.1`（同时保留上游 `docs/licenses/numactl-LICENSE.GPL2`，不复制 GPL-2.0 的 `numactl.c` 命令工具代码）。

## 4. 项目目录结构

```text
/home/user/hwpersonal/
├── .gitignore                     # 忽略 tmp/、build/ 等临时/构建产物
├── README.md
├── CMakeLists.txt                 # CMake 构建配置：链接 nlohmann_json 并注册 CTest
├── CMakePresets.json              # vcpkg Debug/Release presets（Ninja）
├── vcpkg.json                     # vcpkg manifest：仅声明 nlohmann-json
├── tmp/                           # 临时结果保存目录（不入库）
├── cmake/
│   └── toolchains/aarch64-linux-gnu.cmake  # AArch64 交叉编译工具链文件
├── config/
│   ├── collectors.json            # 静态 collector 指标布尔开关，默认全部启用
│   ├── collectors.schema.json     # 静态配置 JSON Schema
│   ├── metrics.json               # 动态 collector 指标布尔开关，默认全部启用
│   └── performance.json           # CPU/磁盘/内存微基准参数
├── docs/                          # 设计文档、来源记录
│   ├── sources.md                 # 上游文件 → 本项目代码映射
│   └── licenses/                  # 上游许可证原文
├── include/hwpersonal/            # 公共头文件
│   ├── fact.hpp                   # Fact/FactLayer/JsonValue/状态与 JSON 接口
│   ├── config.hpp                 # 配置加载模型与开关、错误信息
│   ├── collectors.hpp             # 静态 Collector 接口与对象类
│   ├── registry.hpp               # 统一注册表声明（collector + traits feature）
│   ├── dispatch.hpp               # FactDispatchBus 与 DispatchResult
│   ├── runtime_collectors.hpp     # 动态 RuntimeCollector 接口与类声明
│   ├── runtime_dispatch.hpp       # RuntimeFactDispatchBus 与 RuntimeDispatchResult
│   ├── topology.hpp               # TopologyObject/TopologyLayer 与拓扑投影接口
│   ├── topology_dispatch.hpp      # TopologyDispatchBus 与 TopologyDispatchResult
│   ├── merge.hpp                  # 多来源合并接口
│   ├── normalize.hpp              # 事实规范化接口
│   ├── validate.hpp               # 事实校验接口
│   ├── persistence.hpp            # 各层 JSON 持久化公共解析/文件接口声明
│   ├── traits.hpp                 # TraitsLayer 与 traits 聚合接口
│   ├── traits_dispatch.hpp        # 静态 TraitsDispatchBus
│   ├── runtime_traits_dispatch.hpp # 动态 RuntimeTraitsDispatchBus 与结果模型
│   ├── complete_traits_dispatch.hpp # 静态+动态 CompleteTraitsDispatchBus 与结果模型
│   ├── traits_parts.hpp           # 按部位拆分的静态/动态 traits 聚合声明
│   ├── utils/file_io.hpp          # 公共文本文件写入 helper（持久化/CLI 复用）
│   ├── cli.hpp                    # CLI 入口声明
│   └── platform/
│       ├── api.hpp                # 平台无关通用接口总入口
│       ├── linux_capabilities.hpp # Linux 专属能力接口入口
│       ├── sample_sources.hpp     # RuntimeSampleCache 采样源位掩码
│       ├── cpu.hpp / numa.hpp / system.hpp
│       ├── runtime.hpp / storage.hpp / memory.hpp / pmu.hpp
│       └── isa.hpp                # ISA/微架构/运行时能力公共接口
├── schema/
│   ├── facts.schema.json          # 静态 facts JSON Schema
│   ├── metrics.schema.json        # CPU 动态 facts（request/timed）JSON Schema
│   ├── traits.schema.json         # 静态 traits JSON Schema
│   ├── runtime_traits.schema.json # 动态 CPU traits JSON Schema
│   ├── complete_traits.schema.json # 静态+动态完整 traits JSON Schema
│   └── topology.schema.json       # hwloc 风格拓扑树 JSON Schema
├── src/
│   ├── main.cpp                   # 统一 CLI 入口（转发到 cli）
│   ├── app/fact_dispatch_bus.cpp  # 静态事实层调度总线和 FactLayer 组装
│   ├── app/runtime_fact_dispatch_bus.cpp # CPU 动态事实层调度总线
│   ├── app/topology_dispatch_bus.cpp # 拓扑投影调度总线
│   ├── app/traits_dispatch_bus.cpp # 静态特征层调度总线
│   ├── app/runtime_traits_dispatch_bus.cpp # 动态特征层调度总线
│   ├── app/complete_traits_dispatch_bus.cpp # 静态+动态完整特征层调度总线
│   ├── topology/topology_builder.cpp # FactLayer → hwloc 风格拓扑树投影
│   ├── cli/cli.cpp                # facts/traits/runtime/runtime-traits/complete-traits/topology CLI
│   ├── cli/cli_windows.cpp        # Windows Unicode wmain 入口（Linux 默认使用 src/main.cpp）
│   ├── config/config.cpp          # collectors/metrics/performance JSON 配置解析
│   ├── utils/                     # 公共辅助：int_vector_to_json、cache_helpers、traits_helpers、disk_summary、file_io
│   ├── platform/
│   │   ├── linux/platform_api.cpp # Linux 后端的公共平台接口实现
│   │   ├── linux/isa.cpp          # Linux 下 ISA/微架构/运行时能力中性适配
│   │   ├── linux/sysfs.cpp        # 复用/适配 hwloc + cpuinfo 的 sysfs 拓扑/缓存/频率逻辑
│   │   ├── linux/affinity.cpp     # 复用/适配 hwloc 的 allowed CPU-set/affinity/线程绑定读取
│   │   ├── linux/numa.cpp         # 复用/适配 numactl/libnuma 的 NUMA 节点/policy/内存/大页读取
│   │   ├── linux/runtime.cpp      # 动态 CPU procfs/cgroup/调度/IRQ/采样缓存核心读取
│   │   ├── linux/runtime_cpu.cpp  # 动态 procfs cpuinfo 读取
│   │   ├── linux/runtime_frequency.cpp # 动态 cpufreq 频率/governor 读取
│   │   ├── linux/runtime_devices.cpp # 动态 resctrl 读取
│   │   ├── linux/storage.cpp      # 磁盘/文件系统/cgroup IO 读取
│   │   ├── linux/memory.cpp       # 内存/NUMA/SMBIOS/HMAT/THP/CXL 等读取
│   │   ├── linux/pmu.cpp          # perf_event_open PMU 读取
│   │   ├── linux/*.hpp            # Linux 后端内部头文件
│   │   ├── common/smbios.cpp      # Linux/Windows 共用 SMBIOS Type 16/17/37 解析
│   │   ├── common/runtime_sample_cache.cpp # Linux/Windows 共用运行时采样缓存
│   │   ├── x86/cpuid_leaf.hpp     # x86 公共 CPUID leaf / vendor helper
│   │   ├── x86/cpuid.cpp          # 复用/适配 cpu_features 的 CPUID/XGETBV flags
│   │   ├── x86/cpuid_cache.cpp    # 复用/适配 hwloc 的 x86 CPUID 缓存 fallback
│   │   ├── x86/cpuid_tlb.cpp      # 复用/适配 cpu_features GetX86CacheInfo 和 CPUID leaf 18H TLB
│   │   ├── x86/cpuid_topology.cpp # 复用/适配 hwloc 的 x86 CPUID 拓扑 fallback
│   │   ├── x86/cpu_identity.cpp   # 复用/适配 cpu_features 的 x86 微架构识别
│   │   ├── x86/*.hpp              # x86 后端内部头文件（含 MSVC/GCC 兼容 CPUID 层）
│   │   ├── arm64/hwcap.cpp        # 复用/适配 cpuinfo 的 AArch64 HWCAP/SVE/MIDR 逻辑
│   │   ├── arm64/cpu_identity.cpp # 复用/适配 cpuinfo 的 ARM MIDR/uarch 逻辑
│   │   ├── arm64/*.hpp            # arm64 后端内部头文件
│   │   └── windows/*              # Windows 平台后端实现
│   ├── core/
│   │   ├── fact/fact.cpp          # Fact/FactLayer 构造与状态转换
│   │   ├── persistence/           # facts/traits/runtime snapshot/topology JSON 文件读写
│   │   ├── registry/registry.cpp  # collector 与 traits feature 统一注册表及名称校验
│   │   ├── registry/metric_catalog.cpp # 静态/动态 collector metric 元数据清单
│   │   ├── output/json.cpp        # JSON 序列化
│   │   ├── merge/fact_merge.cpp   # 多来源合并与冲突保留
│   │   ├── normalize/             # fact 规范化（排序/时间戳）
│   │   └── validate/              # fact 结构校验
│   ├── collectors/                # 每个硬件信息部位一个 collector（静态/动态同目录、不同文件）
│   │   ├── cpu_arch/
│   │   ├── cpu_microarch/         # 含运行态 runtime_capability.cpp
│   │   ├── cpu_cores/             # 含运行态 runtime_quota.cpp、runtime_utilization.cpp
│   │   ├── cpu_mapping/           # 含运行态 runtime_virtualization.cpp、runtime_isolation.cpp
│   │   ├── cpu_performance/       # 含运行态 runtime_benchmark.cpp（CPU 性能微基准）
│   │   ├── smt/
│   │   ├── core_type/
│   │   ├── cpu_frequency/         # runtime_frequency.cpp
│   │   ├── numa/                  # 含运行态 runtime_numa.cpp
│   │   ├── cache_l1/
│   │   ├── cache_l2/
│   │   ├── cache_l3/              # 含运行态 runtime_resctrl.cpp
│   │   ├── cache_other/
│   │   ├── tlb/
│   │   ├── isa_x86/
│   │   ├── isa_arm/
│   │   ├── disk_devices/
│   │   ├── disk_io/               # runtime_disk_io.cpp
│   │   ├── disk_space/            # runtime_disk_space.cpp
│   │   ├── disk_performance/      # runtime_disk_benchmark.cpp
│   │   ├── memory_topology/
│   │   ├── memory_devices/
│   │   ├── memory_capacity/       # runtime_memory_capacity.cpp
│   │   ├── memory_pressure/       # runtime_memory_pressure.cpp
│   │   ├── memory_vm/             # runtime_memory_vm.cpp
│   │   └── memory_performance/    # runtime_memory_benchmark.cpp
│   └── traits/                    # 特征层聚合；与 collectors 按相同信息部位划分
│       ├── traits_builder.cpp
│       ├── cpu_arch/
│       ├── cpu_microarch/         # 含 runtime_capability.cpp
│       ├── cpu_cores/             # 含 runtime_quota.cpp、runtime_utilization.cpp
│       ├── cpu_mapping/           # 含 runtime_virtualization.cpp、runtime_isolation.cpp
│       ├── cpu_performance/       # 含 runtime_benchmark.cpp
│       ├── cpu_capability/        # 静态派生能力矩阵/theoretical_peak
│       ├── smt/
│       ├── core_type/
│       ├── cpu_frequency/         # runtime_frequency.cpp
│       ├── numa/                  # 含运行态 runtime_numa.cpp
│       ├── cache_l1/
│       ├── cache_l2/
│       ├── cache_l3/              # 含 runtime_resctrl.cpp
│       ├── cache_other/
│       ├── tlb/
│       ├── isa_x86/
│       ├── isa_arm/
│       ├── disk_devices/
│       ├── disk_io/               # runtime_disk_io.cpp
│       ├── disk_space/            # runtime_disk_space.cpp
│       ├── disk_performance/      # runtime_disk_performance.cpp
│       ├── memory_topology/
│       ├── memory_devices/
│       ├── memory_capacity/       # runtime_memory_capacity.cpp
│       ├── memory_pressure/       # runtime_memory_pressure.cpp
│       ├── memory_vm/             # runtime_memory_vm.cpp
│       ├── memory_performance/    # runtime_memory_performance.cpp
│       └── combined_cpu/          # 静态+动态跨层特征 combined_cpu
├── tests/
│   ├── unit/                      # collector/fallback/config/dispatch/merge/traits/runtime 测试
│   └── fixtures/facts_required_metrics.json  # facts 输出字段 fixture
└── tools/
    └── http/                      # 独立 HTTP 服务（Python 标准库，无第三方运行时依赖）
        ├── hwpersonal_http/       # 请求解析、配置生成、响应过滤、HTTP 服务
        ├── tests/                 # unittest 单元/集成测试
        ├── examples/              # 请求 JSON 示例
        ├── server.py              # 兼容启动脚本
        ├── pyproject.toml         # 包元数据
        └── README.md
```

## 5. 构建、运行与测试

### 5.1 本机构建

要求 Linux 环境、支持 C++20 的编译器、CMake >= 3.16、Ninja（presets 使用 Ninja 生成器）以及 vcpkg。当前 WSL 中 vcpkg 位于 `/home/user/vcpkg`，构建时通过 `VCPKG_ROOT` 指定：

```bash
export VCPKG_ROOT=/home/user/vcpkg
export PATH=/home/user/.local/opt/vcpkg-tools/usr/bin:$PATH
export VCPKG_FORCE_SYSTEM_BINARIES=1

cd /home/user/hwpersonal
cmake --preset vcpkg-release
cmake --build --preset vcpkg-release
ctest --preset vcpkg-release --output-on-failure
```

如需 Debug 构建，使用 `vcpkg-debug` preset：

```bash
cmake --preset vcpkg-debug
cmake --build --preset vcpkg-debug
ctest --preset vcpkg-debug --output-on-failure
```

AArch64 原生构建已在实际服务器上验证（HiSilicon Kunpeng 920，64 个逻辑 CPU，2 个 NUMA 节点，openEuler 22.03，GCC 10.3.1，CMake 3.22）：

```bash
cmake -S . -B build/aarch64 -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_PREFIX_PATH=/path/to/nlohmann_json_prefix
cmake --build build/aarch64 -j
ctest --test-dir build/aarch64 --output-on-failure
```

有 vcpkg 的环境也可直接使用 `cmake --preset vcpkg-release` 进行原生 AArch64 构建。交叉编译工具链文件位于 `cmake/toolchains/aarch64-linux-gnu.cmake`，需要安装 `aarch64-linux-gnu-gcc/g++` 和 vcpkg `arm64-linux` triplet；主工具链应使用 vcpkg，并将该文件作为 `VCPKG_CHAINLOAD_TOOLCHAIN_FILE` 传入，文件头部注释给出了完整命令。当前 WSL 未安装交叉编译器，本地未执行交叉编译；原生 AArch64 编译与运行已在上述服务器验证。

#### 5.1.1 Windows 构建

Windows 平台使用 `src/platform/windows/platform_api.cpp` 和 `src/platform/windows/isa.cpp` 实现公共平台接口，至少需要 Visual Studio Build Tools（MSVC C++20）、CMake、Ninja 和 `nlohmann/json` 头文件。当前本机使用 VS BuildTools 2026 的 `cl.exe` 与 Ninja：

```powershell
# 先进入包含 vcvars64.bat 的开发者环境，或通过 vcvars64.bat 初始化 PATH
cmake -S . -B C:\Users\48427\hwpersonal_win_ninja -G Ninja `
  -DCMAKE_BUILD_TYPE=Release `
  -Dnlohmann_json_DIR=C:/Users/48427/hwpersonal_win_deps/lib/cmake/nlohmann_json
cmake --build C:\Users\48427\hwpersonal_win_ninja -j 8
ctest --test-dir C:\Users\48427\hwpersonal_win_ninja -C Release --output-on-failure
```

Windows 后端复用 Win32 API 实现 CPU 拓扑/cache/affinity、NUMA、内存容量、SMBIOS、逻辑盘/文件系统和线程绑定；x86 CPUID 复用 `platform/x86` 后端并支持 MSVC 内建 CPUID，包含静态 TLB CPUID leaf `0x18`/`0x02` 采集；运行时 CPU 频率通过 `CallNtPowerInformation(ProcessorInformation)` 读取当前/最大频率，并用注册表 `~MHz` 补齐最大频率兜底；SMBIOS 解析和 `RuntimeSampleCache` 位于 `src/platform/common/` 供 Linux/Windows 共用。Linux 专属能力（cgroup v2、PSI、resctrl、HMAT/CXL sysfs、`perf_event_open` PMU、cpufreq governor/min/avg 字段和可选磁盘文件微基准）在 Windows 上按事实状态输出 `n/a` 或 `unsupported`，不影响其他平台功能。

CLI 入口保持平台分离：非 Windows 构建默认使用 `src/main.cpp`（Linux/标准 `main`），Windows 构建使用 `src/cli/cli_windows.cpp` 的 Unicode `wmain` 入口，将宽字符命令行参数转换为 UTF-8 后复用同一个 `hwpersonal::run_cli()`；因此命令参数、配置和输出格式在 Linux 与 Windows 上保持一致。

### 5.2 统一入口

```bash
# 事实层采集：通过调度总线按配置采集全部启用的 collector
./build/release/hwpersonal facts --config config/collectors.json

# 与旧用法兼容：不写 facts 子命令默认也是事实层采集
./build/release/hwpersonal --config config/collectors.json

# 只运行指定 collector（用于单点验证，可重复指定）
./build/release/hwpersonal facts --config config/collectors.json --collector cache_l1
./build/release/hwpersonal facts --config config/collectors.json --collector isa_x86

# 将事实层 JSON 持久化到文件（stdout 不输出 JSON）
./build/release/hwpersonal facts --config config/collectors.json --output tmp/facts.json

# 事实层内部对象经 TraitsDispatchBus 聚合后输出
./build/release/hwpersonal traits --config config/collectors.json

# 从持久化的事实层 JSON 恢复 FactLayer 后聚合，并写入结果文件
./build/release/hwpersonal traits --facts-file tmp/facts.json --output tmp/traits.json

# 即时事实层采集后输出 traits 结果文件
./build/release/hwpersonal traits --config config/collectors.json --output tmp/traits.json

# CPU 动态事实层：按请求单次采集
./build/release/hwpersonal runtime --config config/metrics.json --mode request --sample-window-ms 100

# CPU 动态事实层：定时采集（每 1000ms 一次，共 3 次，输出 timed samples JSON）
./build/release/hwpersonal runtime --config config/metrics.json --mode timed \
  --interval-ms 1000 --count 3 --sample-window-ms 100 --output tmp/runtime_samples.json

# 只运行指定动态 collector（可重复指定）
./build/release/hwpersonal runtime --config config/metrics.json --mode request --collector cpu_utilization_runtime

# 动态 CPU 特征层：采集动态 facts 后聚合动态 traits
./build/release/hwpersonal runtime-traits --config config/metrics.json --sample-window-ms 100

# 完整特征层：聚合静态 traits + 动态 traits + 跨层 combined_cpu
./build/release/hwpersonal complete-traits --config config/collectors.json \
  --metrics-config config/metrics.json --sample-window-ms 100

# 从持久化的静态 facts / runtime snapshot 恢复完整特征层
./build/release/hwpersonal complete-traits --facts-file tmp/facts.json \
  --runtime-file tmp/runtime_snapshot.json

# hwloc 风格静态拓扑树：即时采集静态 facts 后投影
./build/release/hwpersonal topology --config config/collectors.json

# 从持久化 facts JSON 恢复后输出拓扑树
./build/release/hwpersonal topology --facts-file tmp/facts.json --output tmp/topology.json

# 其他入口
./build/release/hwpersonal list-collectors
./build/release/hwpersonal runtime --list-collectors
./build/release/hwpersonal --list-collectors
./build/release/hwpersonal --version
./build/release/hwpersonal --help
```

`--collector` 指定未知 collector、参数缺值、配置错误、输出文件错误或内部校验失败时都会返回非零。CLI 的 facts 输出来自 `FactDispatchBus::dispatch()` 的 `DispatchResult.json`，traits 输出来自 `build_traits_layer(result.facts)`。`runtime` 的 request 模式输出单个 `RuntimeFactSnapshot` JSON；timed 模式输出包含 `mode`、`interval_ms`、`sample_window_ms`、`sample_count`、`samples` 的 JSON，每个 `samples[i]` 都是独立动态 snapshot 包装对象。`runtime-traits` 输出 `RuntimeTraitsLayer` JSON；`complete-traits` 输出包含静态 `facts`、`runtime` 动态快照和合并后 `traits` 的完整特征层 JSON。

### 5.3 Docker 打包与运行

项目提供多阶段 `Dockerfile`，构建阶段使用 Ubuntu 24.04 的 CMake/Ninja 和系统 `nlohmann-json3-dev` 编译，运行阶段只保留二进制、`config/` 与 `schema/`。

```bash
# 构建镜像（支持 Docker BuildKit；多架构构建时由 buildx 选择对应平台）
docker build -t hwpersonal:local .

# 查看版本/帮助
docker run --rm hwpersonal:local --version
docker run --rm hwpersonal:local --help

# 运行静态 facts / traits
docker run --rm hwpersonal:local facts
docker run --rm hwpersonal:local traits

# 运行动态 CPU facts / traits（当前容器 cgroup v2 视角）
docker run --rm hwpersonal:local runtime --sample-window-ms 100
docker run --rm hwpersonal:local runtime-traits --sample-window-ms 100

# 运行完整特征层，并将结果写出到宿主机挂载目录
docker run --rm -v "$PWD/tmp:/out" hwpersonal:local \
  complete-traits --sample-window-ms 100 --output /out/complete_traits.json
```

容器运行说明：

- 镜像入口为 `hwpersonal`，工作目录为 `/opt/hwpersonal`，因此默认的 `config/collectors.json` 和 `config/metrics.json` 可直接使用；
- 当前容器内 `runtime_quota` 优先使用 cgroup v2 文件，并在 hybrid 或旧系统上回退到 cgroup v1 的 `cpu.max`/`cpu.shares`/`cpuacct.*` 等文件；内存容量和磁盘 IO 的 cgroup 指标也优先 v2 并回退 v1，确实不存在的字段才输出 `n/a`；
- 静态 facts 和大部分 procfs 指标读取容器可见的 `/proc`、`/sys`；resctrl 取决于宿主 resctrl 是否挂载及读取权限，缺失时按项目约定输出 `n/a`；
- 镜像默认以 root 运行以便读取宿主硬件接口；如集群要求非 root，可通过 `docker run --user UID:GID` 覆盖，但受权限保护的 sysfs 指标可能变为 `n/a`；
- 镜像不开放端口、不作为常驻服务运行，所有命令仍是 CLI 入口，默认输出到 stdout，也可通过 `--output` 写入挂载目录。

### 5.4 当前测试

`CMakeLists.txt` 已注册 CTest 测试：

- 每个通用 collector 一个单项测试：`collector_<name>`；
- 当前架构对应的 ISA collector 一个测试（x86_64 为 `collector_isa_x86`，AArch64 为 `collector_isa_arm`）；
- `collector_all`：通过 CLI/调度总线运行全部 collector 并输出完整 JSON；
- x86_64 下的 `platform_fallback`：校验 CPUID 缓存、拓扑、混合核心类型回退函数能正常返回；
- `arm64_identity`：校验 AArch64 MIDR 解码与 `/proc/cpuinfo` 按 CPU 解析；
- `arm64_platform`（仅 AArch64）：校验 AArch64 ISA 能力、MIDR、向量寄存器、运行时能力、拓扑与缓存平台接口；
- `fact_dispatch_bus`：校验配置布尔值调度、禁用指标/collector 跳过、内部 `FactLayer` 与 JSON 输出一致、校验错误、未知 collector 错误；
- `config_parse`：校验配置类型/未知顶层键错误、CPU list / cpumask / size 解析；
- `registry_consistency`：校验注册表名称和 metric 元数据名称非空唯一，默认配置与统一 metric 清单一致，并拒绝未知 collector 和未知 metric；
- `storage_consistency`：校验 traits 与 topology 对物理盘、`dm`、`md` 的磁盘数量和容量口径一致；
- `facts_fixture`：按 `tests/fixtures/facts_required_metrics.json` 校验完整 facts 输出字段；
- `merge_normalize`：校验合并冲突、规范化和重复路径校验；
- `traits`：校验事实对象到基础 traits 的聚合与 JSON 输出；
- `traits_dispatch`：校验 `TraitsDispatchBus` 特征函数调度、fact 文件持久化/恢复、`dispatch_from_file()`、traits 结果文件输出及缺失文件错误处理；
- `runtime_dispatch_bus`：校验动态总线默认启用 collector 调度、启用开关、内部 `FactLayer` 与 JSON 一致、指定 collector 和未知 collector 错误；
- `runtime_request` / `runtime_timed`：校验 CLI 的按请求单次采集和定时采样输出；
- `runtime_traits_dispatch`：校验 `RuntimeTraitsDispatchBus` 动态特征函数调度、动态 traits 聚合、JSON 输出及结果文件写入；
- `complete_traits_dispatch`：校验 `CompleteTraitsDispatchBus` 静态+动态特征合并、两个 source facts 层保留、完整特征层 JSON 输出、重复 trait key 错误处理；
- `runtime_traits` / `complete_traits`：校验 CLI 的 `runtime-traits` 和 `complete-traits` 命令输出；
- `topology_dispatch_bus`：校验静态 facts 到 Machine/Package/Die/Cluster/Core/PU/Cache/NUMANode 拓扑树的投影、JSON 输出及缺失 facts 错误；
- `topology`：校验 CLI topology 命令输出拓扑树。

当前 WSL x86_64 环境（GCC 15.2.0 + CMake 4.2.3）和真实 AArch64 环境（HiSilicon Kunpeng 920，openEuler 22.03，GCC 10.3.1 + CMake 3.22）均已通过全部 38 个 CTest 测试。WSL x86_64 实测输出示例：

- `cpu_arch`：`x86_64`、64 bit、little endian；
- `cpu_cores`：3 个物理核、6 个逻辑 CPU；
- `smt`：`smt_active = true`，每核 2 线程；
- `core_type`：`homogeneous`；
- `numa`：1 个 NUMA 节点，CPU 0-5；
- `cache_l1`：L1D 48 KiB × 3 实例，12-way，64 sets；
- `cache_l2`：512 KiB × 3 实例，8-way，1024 sets；
- `cache_l3`：12 MiB × 1 实例，16-way，12288 sets；
- `cache_other`：line 64 bytes；
- `cpu_frequency`：当前环境未暴露 `cpufreq`，输出 `n/a`；
- `isa_x86`：输出完整的 `X86Features` 静态能力位（含 SSE/AVX/AVX-512/AMX、缓存/内存/安全扩展等）；`isa_arm` 在 x86 上只输出单个 `unsupported` 标记；`cpu_mapping` 额外输出 package/die/cluster CPU 集合与 `cpu_capacity`。
- 动态 CPU facts 示例：`cpu_virtualization_runtime` 输出 allowed CPU mask / vCPU 数 / online CPU 数 / overcommit ratio / steal percent；`cpu_quota_runtime` 输出 cgroup v2/v1 CPU 配额、节流比例与 CPU PSI；`cpu_isolation_runtime` 输出 cpuset/isolated/nohz_full 与 SMT；`cpu_utilization_runtime` 输出每核 user/system/idle 利用率、累计 CPU 秒数、loadavg、processes 和运行队列（当前 WSL 无 `cpu0/online`，`cpu_online` 按上游语义输出 `n/a`）；`cpu_performance_runtime` 输出单线程/多线程算力扩展、线程放置与 SMT 扩展、缓存与核间延迟；`numa_runtime` 输出当前内存 policy、mems allowed、run-node mask、numa_balancing、节点内存 bytes/大页和 weighted interleave；resctrl collector 在 WSL 环境中不可用，按项目约定输出 `n/a`。

## 6. 采集配置

Configuration files live in `config/`. See `config/README.md` for field descriptions, switch rules, and examples. Standard JSON does not support `//` comments, so the config files use a top-level `_comment` string or string array; both the main binary and the HTTP service ignore it.

静态配置放在 `config/collectors.json`，CPU 动态配置放在 `config/metrics.json`（两者格式和 `CollectionConfig` 校验规则一致）：

- 顶层 `version`：配置版本；
- 顶层 `default_enabled`：缺省开关，当前为 `true`，即默认全部启用；
- `collectors`：按 `src/collectors/` 的硬件信息部位组织，每个指标一个布尔值；
- 将某个指标设为 `false` 即关闭该指标采集；全部指标默认为 `true`；
- 若某 collector 下所有指标都设为 `false`，调度总线会跳过该 collector；指定该 collector 单项采集时返回非零；
- 配置键与 collector 目录、traits 聚合目录保持一致；
- 当前由 `src/config/config.cpp` 使用 `nlohmann/json` 解析并校验类型、顶层键和 bool 值，并提供 `last_error()`；CLI 随后通过 `src/core/registry/metric_catalog.cpp` 的统一 metric 清单校验 collector 和 metric 名称，未知 collector 或未知 metric 直接报错；
- `validate_registered_names()` 在测试中校验四类注册表名称非空且无重复, 并校验静态/动态 metric 元数据清单与注册表 collector 集合一致；
- `config/collectors.schema.json` 记录配置 JSON Schema；静态/动态配置都使用这一格式；
- `config/metrics.json` 的 `collectors` 包含 16 个 CPU/NUMA/性能/磁盘/内存动态 collector 的 bool 开关；`disk_performance_runtime` 默认关闭，`memory_performance_runtime` 默认开启（含 `memory_performance` 与 `memory_pmu`），其余默认开启；
- `config/performance.json` 单独控制性能微基准参数，`runtime`、`runtime-traits`、`complete-traits` 默认读取该文件，也可用 `--performance-config PATH` 指定；
- 静态 `FactDispatchBus` 与动态 `RuntimeFactDispatchBus` 在调用 collector 前按 `collector_enabled(collector)` 判断是否调度，调用后按 `enabled(collector, metric)` 过滤 fact；collector 内部仍保留同样的 metric 开关判断。

当前配置覆盖的指标组：

| collectors 键 | 指标开关示例 |
|---|---|
| `cpu_arch` | `isa_architecture`、`bit_width`、`endianness` |
| `cpu_microarch` | `microarchitecture`、`vector_registers`、`amx_tile` |
| `cpu_cores` | `physical_cores`、`logical_cpus`、`online_cpu_list` |
| `cpu_mapping` | `logical_to_physical`、`thread_siblings`、`allowed_cpuset`、`allowed_topology_summary`、`per_core_details`、`topology_summary` |
| `smt` | `smt_active`、`threads_per_core` |
| `core_type` | `core_types`、`core_type_cpu_lists` |
| `cpu_frequency` | `per_cpu_max_frequency_khz`、`base_frequency_mhz` |
| `numa` | `numa_node_count`、`numa_cpu_membership`、`numa_cpu_to_node`、`numa_online_nodes`、`numa_distance_matrix`、`numa_memory_total_bytes`、`numa_node_details` |
| `cache_l1` / `cache_l2` | `size_bytes`、`ways`、`sets`、`line_bytes`、`shared_cpu_list`、`cache_id`、`inclusive` |
| `cache_l3` | `total_size_bytes`、`instance_count`、`size_bytes_per_slice`、`ways`、`sets`、`line_bytes`、`shared_cpu_list`、`cache_id`、`inclusive` |
| `cache_other` | `line_bytes` |
| `isa_x86` | 完整 `X86Features` 标志（如 `sse4a`、`fma4`、`erms`、`clflushopt`、`clwb`、`adx`、`lzcnt`、`avx512er`、`avx512pf`、`avx512_4vnniw`、`avx512_4fmaps`、`avx2`、`avx512_bf16`、`amx_*` 等） |
| `isa_arm` | 完整 HWCAP/HWCAP2 标志（如 `asimd`、`rdm`、`sha512`、`sve`、`sve2`、`sve2p1`、`sme`、`sme2`、`sme2p1`、`f8cvt`/`f8dp4` 等）及 `sve_vl_bytes`、`sme_vl_bytes`、`fp16` |
| `disk_devices` | `device_count`、`devices`、`device_mapping` |
| `disk_io_runtime` | `sample_window_ms`、`disk_io_counters`、`disk_io_rates`、`cgroup_io_stat`、`cgroup_io_max`、`cgroup_io_weight`、`io_pressure` |
| `disk_space_runtime` | `sample_window_ms`、`filesystems` |
| `disk_performance_runtime` | `disk_performance`（默认 `false`） |
| `memory_topology` | `memory_access_attributes`、`memory_side_cache`、`memory_tiers`、`cxl_devices` |
| `memory_devices` | `memory_devices`、`memory_summary` |
| `memory_capacity_runtime` | `sample_window_ms`、`meminfo`、`cgroup_memory`、`cgroup_memory_stat`、`cgroup_memory_numa_stat`、`oom_policy`、`cgroup_memory_events`、`cgroup_memory_events_local` |
| `memory_pressure_runtime` | `sample_window_ms`、`memory_pressure`、`cgroup_memory_pressure` |
| `memory_vm_runtime` | `sample_window_ms`、`base_page_bytes`、`transparent_hugepage`、`hugepages`、`zone_watermarks` |
| `memory_performance_runtime` | `memory_performance`（默认 `true`）、`memory_pmu`（默认 `true`） |

### 6.1 性能微基准配置 `config/performance.json`

性能微基准的线程扩展、核间延迟和磁盘微基准参数通过独立配置文件调整：

```json
{
  "version": "0.1",
  "core_to_core_latency": {
    "max_cpus": 16
  },
  "multithread": {
    "thread_counts": [1, 2, 4, 8, 16],
    "duration_ms": 10,
    "placement": "core_first"
  },
  "disk_benchmark": {
    "directory": "/var/tmp",
    "file_size_bytes": 16777216,
    "duration_ms": 200,
    "allow_write": false
  },
  "memory_benchmark": {
    "working_set_bytes": 67108864,
    "duration_ms": 200,
    "thread_counts": [1, 2, 4, 8, 16]
  }
}
```

- `core_to_core_latency.max_cpus`：参与 `core_to_core_latency_ns` / `core_to_core_latency_summary` 的最大 CPU 数，必须为 `>= 2` 的整数，默认 `16`；
- `multithread.thread_counts`：多线程扩展测试的线程数列表，必须是正整数数组，默认 `[1, 2, 4, 8, 16]`；实际测试时会跳过大于当前 allowed CPU 数的项并自动去重排序；
- `multithread.duration_ms`：每个线程数配置下、每种精度（FP64/FP32/INT64）的测试持续时间，单位毫秒，必须为 `>= 1` 的整数，默认 `10`；
- `multithread.placement`：worker 的 CPU 选择策略，默认 `"core_first"`，也可设为 `"allowed_order"`：
  - `"core_first"`：先为每个 allowed 物理核选择一个逻辑 CPU，再依次补充同一物理核的 SMT sibling（兄弟线程）；例如 3 核 6 线程上 1/2/4 线程依次选择 `[0]`、`[0,2]`、`[0,2,4,1]`；
  - `"allowed_order"`：按 allowed CPU 列表顺序取前 N 个 CPU；
- 多线程测试使用 `thread_counts` 中每个合法线程数，按 `placement` 选出的 N 个 CPU 绑定 worker，测量聚合吞吐，并输出：
  - `multithread_gflops_fp64` / `multithread_gflops_fp32`：线程数 → GFLOPs 映射；
  - `multithread_gops_int64`：线程数 → GOPS 映射；
  - `multithread_scaling_summary`：每种精度的 `thread_counts`、`peak_threads`、峰值吞吐、相对单线程 `speedup_vs_1_thread` 和 `parallel_efficiency`；
  - `multithread_measurement_context`：测试参数与 allowed 拓扑摘要（`duration_ms`、`placement`、`requested_thread_counts`、`tested_thread_counts`、`allowed_logical_cpus`、`allowed_physical_cores`、`max_threads_per_core`、`smt_available`、`allowed_package_count`、`allowed_numa_node_count`）；
  - `multithread_placement`：每个测试线程数的实际 CPU 列表、使用到的物理核数/SMT sibling 标记、package 与 NUMA 节点列表；
  - `multithread_smt_scaling`：每种精度只使用物理核（每物理核一个线程）与使用全部 allowed 逻辑线程的吞吐对比，包含 `physical_only_threads`、`physical_only_gflops/gops`、`all_logical_threads`、`all_logical_gflops/gops`、`smt_gain_ratio`、`smt_efficiency`；没有可用 SMT 时输出 `n/a`；
- `disk_benchmark.directory`：可选磁盘微基准的临时文件目录，默认 `/var/tmp`；
- `disk_benchmark.file_size_bytes`：测试文件大小，必须 `>= 4096` 字节，默认 `16777216`（16 MiB）；
- `disk_benchmark.duration_ms`：每项读写测试持续时间，必须 `>= 1`，默认 `200`；
- `disk_benchmark.allow_write`：是否执行顺序/随机写测试，默认 `false`（仍会创建并清理测试用临时文件）；
- `memory_benchmark.working_set_bytes`：内存带宽/延迟测试的工作集总字节数，必须 `>= 4096`，默认 `67108864`（64 MiB）；
- `memory_benchmark.duration_ms`：每个内存读写/延迟测试持续时间，必须 `>= 1`，默认 `200`；
- `memory_benchmark.thread_counts`：多线程带宽扩展测试（read/write/copy/triad）的线程数列表，默认 `[1, 2, 4, 8, 16]`；
- 配置中的 `max_cpus` 只影响核间延迟矩阵采样范围；`multithread` 只影响多线程算力扩展指标；`disk_benchmark` 只影响 `disk_performance_runtime`；`memory_benchmark` 只影响 `memory_performance_runtime`；
- 相关 CLI 参数：

```bash
./build/release/hwpersonal runtime --config config/metrics.json \
  --performance-config config/performance.json --mode request --sample-window-ms 100

./build/release/hwpersonal complete-traits --config config/collectors.json \
  --metrics-config config/metrics.json --performance-config config/performance.json \
  --sample-window-ms 100
```

## 7. 当前状态与后续工作

已完成的当前状态：

- 静态事实层 18 个 collector 已实现，统一入口和 JSON 序列化已打通；
- CPU/磁盘/内存动态事实层 16 个 runtime collector 已实现，独立 `RuntimeFactDispatchBus` 与静态 `FactDispatchBus` 分开运行，支持 request/timed 两种 CLI 采集形式；内存 `meminfo`/PSI 解析参考 `prometheus/node_exporter`，HMAT/memory-side cache 访问属性适配自 `open-mpi/hwloc`，SMBIOS 内存模块解析基于 DMTF SMBIOS 规范，`memory_capacity_runtime`/`memory_pressure_runtime`/`memory_vm_runtime`/`memory_performance_runtime` 默认开启；`memory_performance_runtime` 同时输出主动带宽/延迟微基准和通用 `perf_event_open` PMU 计数；
- hwloc 风格拓扑投影和独立 `TopologyDispatchBus` 已实现，CLI 提供 `topology` 命令，输出 CPU 层级树、Cache/NUMANode 对象以及 `storage_children` 磁盘层级；
- 新增 `cpu_microarch.microarchitecture` 微架构识别和 `cpu_mapping.per_core_details` 逐核明细；
- 事实层调度总线 `FactDispatchBus`、`RuntimeFactDispatchBus`、拓扑总线 `TopologyDispatchBus`、内部对象 `FactLayer`、规范化和校验、独立 CLI 入口已实现；
- 特征层调度总线 `TraitsDispatchBus`、动态 CPU 特征层总线 `RuntimeTraitsDispatchBus`、静态+动态完整特征层总线 `CompleteTraitsDispatchBus`、每特征一函数注册表、事实层文件持久化/恢复和 traits 结果文件输出已实现；CLI 提供 `traits`、`runtime-traits` 与 `complete-traits`；
- CPU 派生能力与微基准：已实现静态 `cpu_capability` trait（理论峰值、数据类型/点积能力矩阵、NUMA 模式派生）、`cpu_microarch` 的向量寄存器文件/AMX tile 规格、动态 `cpu_capability_runtime`（XCR0/XCOMP/AMX/SVE/SME/运行时 ISA flags）和 `cpu_performance_runtime`（单线程持续算力、core-first/SMT-aware 多线程算力扩展、线程放置与 SMT 扩展、缓存带宽/延迟、core-to-core 延迟微基准，参考 KCORES/core-to-core-latency-plus 思路，不复制源码）；
- JSON 输出使用 `nlohmann/json`，通过 vcpkg manifest 管理；
- 配置解析和指标开关已接入，调度总线按 JSON bool 值决定 collector/metric 采集；
- 拓扑/缓存/频率/核心类型/NUMA/亲和性、ISA、微架构识别、动态 CPU 采集已复用并适配 `hwloc`、`cpuinfo`、`cpu_features`、`prometheus/node_exporter`、`numactl/numactl libnuma` 代码，映射见 `docs/sources.md`；
- 已提供 `src/core/merge/`、`src/core/normalize/`、`src/core/validate/`、`src/traits/`、`src/topology/` 基础实现和 `schema/facts.schema.json`、`schema/metrics.schema.json`、`schema/traits.schema.json`、`schema/runtime_traits.schema.json`、`schema/complete_traits.schema.json`、`schema/topology.schema.json`；
- CPU、本地磁盘与内存的静态/动态 collector、traits、配置、拓扑投影和性能微基准已统一在 `src/collectors/` 与 `src/traits/` 下按硬件部位组织；独立缓存动态层和 GPU/NPU 加速器层为后续扩展；
- CMake 构建通过并启用 `-Wall -Wextra`，不依赖硬件采集项目；
- 当前 WSL x86_64 环境 CTest 38 项全部通过；
- AArch64 原生构建与 CTest 38 项已在真实 Kunpeng 920 服务器上通过，验证了 `isa_arm`、MIDR/微架构、拓扑（2 Package / 16 Cluster / 64 Core / 64 PU）、L1D/L2/L3、NUMA（2 节点）、SMBIOS 内存与磁盘采集；AArch64 下 TLB 明确输出 `unsupported`，PSI 不可用时相关动态指标输出 `n/a` 且 traits 正常省略。

后续建议顺序：

1. 在异构大小核 AArch64 设备上验证 `core_type` 的 capacity/MIDR 分类与主频差异场景；
2. 在真实裸机/服务器上验证 HMAT access attributes、memory-side cache、CXL NUMA 节点与 NUMA local/remote 实测；
3. 在 Docker/远程服务器环境重新采集完整硬件 facts/runtime/traits 和拓扑结果；
4. 补充缓存容量/共享域一致性检查及其他 ARM64 厂商平台（Ampere、Neoverse 等）的测试数据。

## 8. 许可证

除第三方代码继续保留其原始版权与许可证外，本项目采用 **GPL-3.0-or-later**（GNU General Public License version 3 or later）开源，完整许可证文本见仓库根目录 [`LICENSE`](LICENSE)。

第三方来源、版本与许可证记录见 [`docs/sources.md`](docs/sources.md)，原始许可证文件保存在 [`docs/licenses/`](docs/licenses/)。
