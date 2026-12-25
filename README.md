# hwpersonal — CPU 静态硬件画像采集器

C++ 实现的 CPU 静态硬件信息采集项目。目标是在 Linux 环境下采集 `x86_64` 与 `AArch64` 的 CPU 静态硬件事实，输出可追溯、可分来源、可合并的 facts/traits 数据，为后续自适应推理引擎的策略选择器提供输入。

当前已完成**事实层（facts）**采集、事实层调度总线和 traits 聚合：15 个 collector 按硬件信息部位划分，配置开关由 `config/collectors.json` 控制，统一入口支持 `facts` 与 `traits` 输出。核心采集逻辑复用并适配自 `hwloc`、`pytorch/cpuinfo`、`google/cpu_features`，再按本项目硬件部位重新组织进 `src/platform/` 与 `src/collectors/`；项目不链接这些硬件采集项目。通用 JSON 库 `nlohmann/json` 通过包管理器引入。

## 1. 目标与范围

### 1.1 当前目标

- 语言与构建：C++20，CMake（`CMakePresets.json` 提供 `vcpkg-debug`/`vcpkg-release` presets）。
- 目标平台：Linux，优先 `x86_64`（当前 WSL Ubuntu 验证），同步提供 `AArch64` 条件实现。
- 采集对象：CPU 静态硬件指标，不包含 GPU、内存系统指标和运行时动态指标。
- 实现方式：collector 直接访问 Linux `sysfs`/`procfs`、系统调用、`uname`，以及架构相关的 `CPUID`/`XGETBV`、`auxv`/`prctl`；不依赖硬件采集项目，仅使用通用 JSON 库 `nlohmann/json`。
- 输出：每个 fact 保留 `value`、`unit`、`status`、`scope`、`source` 和 `observed_at`，便于后续归一化、合并和 traits 聚合。

### 1.2 本阶段纳入的静态字段

按当前硬件表调整后的 CPU 静态范围：

| 层级 | 纳入内容 |
|---|---|
| `cpu/base` | 指令集架构、位宽、字节序；物理核数/逻辑线程数 |
| `cpu/topology` | 物理核 ↔ 逻辑 CPU 映射（package/die/core/cluster/sibling）；逐物理核明细；SMT 状态；核心类型（异构核条件项）；每核频率上限（P1/成本模型输入）；NUMA 归属；共享缓存域 |
| `cpu/microarch` | x86 向量/矩阵扩展 flags；ARM 向量/矩阵扩展 flags 与 SVE VL；x86 vendor/family/model/stepping/brand/uarch；ARM implementer/part/variant/revision/MIDR/uarch |
| `cpu/cache/l1`、`l2`、`l3` | L1D/L2/L3 容量、ways、sets、实例数、共享范围、L3 slice/域容量 |
| `cpu/cache/other` | 缓存行 `line_bytes` |

以下内容由 traits 或策略层派生，不作为本采集器初始阶段的原始 facts：

- 理论峰值算力（由核数、频率、ISA/微架构的 `ops_per_cycle` 派生）；
- 数据类型与点积支持统一矩阵（由 x86/ARM ISA flags 映射）；
- gather/scatter/lookup 能力统一映射（由 ISA flags 映射，仅在有 LUT 类策略时需要）；
- 向量寄存器文件完整规格、AMX tile 细节（仅未来支持 JIT/运行时调 tile 时再考虑）。

### 1.3 当前不纳入但后续预留

当前仍以 CPU 静态 facts 为主，以下内容不在已实现范围内，但已预留分层目录和扩展边界：

- RISC-V（按当前要求暂不实现）；
- GPU、TPU 或其他加速器：统一放 `src/collectors/accelerator/`，通过 `static_accelerator.cpp` 和 `dynamic_accelerator.cpp` 区分静态/动态；
- 内存系统：当前已采集 NUMA 节点归属、距离矩阵和节点内存总量等静态事实；后续内存相关 collector 统一放 `src/collectors/memory/`，通过 `static_memory.cpp` 和 `dynamic_memory.cpp` 区分静态内存硬件与动态内存使用/带宽/延迟；
- 运行时动态指标：cgroup quota/throttling、PSI、CPU 利用率、当前频率、governor/EPP、调度隔离、IRQ 亲和、NUMA 动态策略等，后续以 `runtime_*.cpp` 文件直接放入对应的 CPU/拓扑部位目录（如 `cpu_frequency/runtime_frequency.cpp`、`cpu_mapping/runtime_topology.cpp`），不建立独立 `*_runtime/` 目录，也不混入静态 `FactLayer`；
- 所有实测类指标：实测持续算力、缓存带宽/延迟/随机访问、实测内存带宽、核心间通信延迟等，预留为对应硬件部位目录下的 `runtime_*.cpp` / `dynamic_*.cpp` 文件，例如 `cache_l3/runtime_cache_l3.cpp`、`memory/dynamic_memory.cpp`、`core_to_core_latency/dynamic_core_to_core_latency.cpp`；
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

当前 collector 采用对象式实现：所有 collector 继承 `Collector` 抽象接口，通过 `CollectorBase` 统一名称，由 `registered_collectors()` 返回 `std::shared_ptr<Collector>` 注册表；`FactDispatchBus` 只依赖 `Collector::name()` / `Collector::run()` 调度，不直接耦合具体 collector 实现。

### 2.1 Collector 分工与当前数据源

| Collector | 覆盖字段 | 当前数据源 | 配置键 |
|---|---|---|---|
| `cpu_arch` | 指令集架构、位宽、字节序 | `uname`、编译平台信息 | `isa_architecture`、`bit_width`、`endianness` |
| `cpu_microarch` | CPU 原始标识与微架构 | x86 CPUID；ARM sysfs MIDR / `/proc/cpuinfo`；uarch 查表复用上游 | `vendor`、`brand_string`、`family`、`model`、`stepping`、`microarchitecture`、`arm_implementer`、`arm_part`、`arm_variant`、`arm_revision`、`arm_midr` |
| `cpu_cores` | 物理核/逻辑线程数量、在线/可能/存在/离线 CPU 列表 | `sysfs` 拓扑、`online`/`possible`/`present`/`offline`、`sysconf` fallback | `physical_cores`、`logical_cpus`、`online_cpu_list`、`possible_cpu_list`、`present_cpu_list`、`offline_cpu_list` |
| `cpu_mapping` | 逻辑 CPU → package/die/core/cluster/siblings；allowed cpuset；逐物理核明细；拓扑汇总 | `sysfs` 拓扑、`sched_getaffinity`、`/proc/self/status` fallback、逐核缓存/MIDR | `logical_to_physical`、`thread_siblings`、`allowed_cpuset`、`per_core_details`、`topology_summary` |
| `smt` | SMT 状态、每核线程数 | `sysfs` 拓扑 | `smt_active`、`threads_per_core` |
| `core_type` | 核心类型、各类型 CPU 列表 | `sysfs` `cpu_core/cpus`、`cpu_atom/cpus`；缺失时按 homogeneous 输出 | `core_types`、`core_type_cpu_lists` |
| `cpu_frequency` | 每核最大频率、基础频率 | `sysfs` `cpufreq` | `per_cpu_max_frequency_khz`、`base_frequency_mhz` |
| `numa` | NUMA 节点数、CPU 归属、online/possible、距离矩阵、节点内存总量、节点详情 | `sysfs` `/sys/devices/system/node/node*/{cpulist,distance,meminfo}`、`online`/`possible` | `numa_node_count`、`numa_cpu_membership`、`numa_online_nodes`、`numa_possible_nodes`、`numa_distance_matrix`、`numa_memory_total_kb`、`numa_node_details` |
| `cache_l1` | L1D 容量/ways/sets/共享 CPU 列表/id/inclusive | `sysfs` `cpu*/cache/index*` + CPUID inclusive | `size_bytes`、`ways`、`sets`、`shared_cpu_list`、`cache_id`、`inclusive` |
| `cache_l1i` | L1I 容量/ways/sets/共享 CPU 列表/id/inclusive | `sysfs` `cpu*/cache/index*` + CPUID inclusive | `size_bytes`、`ways`、`sets`、`shared_cpu_list`、`cache_id`、`inclusive` |
| `cache_l2` | L2 容量/ways/sets/共享 CPU 列表/id/inclusive | `sysfs` `cpu*/cache/index*` + CPUID inclusive | `size_bytes`、`ways`、`sets`、`shared_cpu_list`、`cache_id`、`inclusive` |
| `cache_l3` | L3 总量、实例数、每 slice 容量、ways/sets/共享/id/inclusive | `sysfs` `cpu*/cache/index*` + CPUID inclusive | `total_size_bytes`、`instance_count`、`size_bytes_per_slice`、`ways`、`sets`、`shared_cpu_list`、`cache_id`、`inclusive` |
| `cache_other` | 缓存行大小 | `sysfs` `coherency_line_size` | `line_bytes` |
| `isa_x86` | x86 SIMD/矩阵扩展 flags | CPUID + XGETBV（OS 状态位门控） | 见 `config/collectors.json` |
| `isa_arm` | ARM/AArch64 扩展 flags 与 SVE VL | `auxv` HWCAP/HWCAP2、`prctl(PR_SVE_GET_VL)` | 见 `config/collectors.json` |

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
- 缓存容量、ways、sets、shared_cpu_list 按缓存实例去重后以数组输出；L1/L2 数组元素对应去重后的缓存实例，L3 的 `total_size_bytes` 为各实例之和；
- `cpu_frequency` 在未暴露 `cpufreq` 的环境（例如当前 WSL）输出 `status: "n/a"` 和 `value: null`，不会伪造数值；
- `isa_arm` 在 x86 构建中为条件空实现，输出 `status: "unsupported"`；`isa_x86` 在 AArch64 构建中同理；
- `cpu_microarch` 输出 x86 vendor/brand/family/model/stepping/uarch 或 ARM implementer/part/variant/revision/MIDR/uarch；另一架构字段输出 `status: "unsupported"`。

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
- `cpu_microarch`：vendor、brand_string、microarchitecture、family/model/stepping，以及 ARM implementer/part/variant/revision/MIDR；
- `cpu_cores`、`smt`、`core_type`：核数、online/possible/present/offline 列表、SMT、核心类型与各类型数量；
- `cpu_mapping`：逻辑 CPU 数、allowed CPU 数、物理核数、拓扑汇总；
- `cpu_frequency`：可用频率的最小值/最大值与 CPU 数；
- `numa`：节点数、CPU 归属、online/possible 节点、距离矩阵、节点内存总量、节点详情与总内存；
- `cache_l1`/`cache_l1i`/`cache_l2`/`cache_l3`/`cache_other`：容量、实例数、ways、sets、id/inclusive、缓存行；
- `isa_x86`/`isa_arm`：启用的扩展列表与 SVE VL。

`TraitsDispatchBus` 的特征调度规则：

- 每个特征对应一个独立函数，通过 `registered_traits_features()` 注册（当前 14 个特征函数，与 `src/traits/` 硬件部位目录对应）；
- 特征函数只接收事实层总线生成的 `FactLayer`，不直接访问 sysfs/CPUID/procfs；
- 调度结果 `TraitsDispatchResult` 同时包含 `traits` 对象、`json` 字符串、`scheduled_features` 和 `errors`；
- `TraitsLayer` 持有完整 `source_facts`，traits JSON 同时输出完整 `facts` 投影和派生 `traits`，保证特征层内容不少于事实层；
- 事实层对象可以通过 `save_fact_layer_file()` 持久化，之后由 `load_fact_layer_file()` 或 `TraitsDispatchBus::dispatch_from_file()` 恢复；持久化格式即 `facts` 输出 JSON（`schema/facts.schema.json`）；
- 特征层结果可通过 `save_traits_layer_file()` 写入文件。

可通过以下命令输出 traits JSON：

```bash
# 即时执行事实层采集，再执行特征层聚合
./build/release/hwpersonal traits --config config/collectors.json

# 从持久化的事实层 JSON 文件恢复事实对象后执行特征层聚合，并写入结果文件
./build/release/hwpersonal traits --facts-file tmp/facts.json --output tmp/traits.json

# 即时事实层采集后写入 traits 结果文件
./build/release/hwpersonal traits --config config/collectors.json --output tmp/traits.json
```

### 2.5 未来扩展预留：动态信息、内存与其他硬件

后续扩展仍按“静态 facts / 动态 metrics / traits”分层，避免把运行时采样结果混入当前静态事实层；但**所有静态和动态 collector 都统一放在 `src/collectors/` 下**，不再使用单独的 `src/metrics/` 目录。

| 扩展方向 | 规划 collector 路径 | 规划 traits 路径 | 规划内容 |
|---|---|---|---|
| 动态 CPU 信息 | 对应既有目录，例如 `cpu_frequency/runtime_frequency.cpp`、`cpu_mapping/runtime_topology.cpp`、`cpu_cores/runtime_scheduler.cpp` | 对应既有 traits 目录，例如 `traits/cpu_frequency/runtime_frequency.cpp` | 当前频率、利用率、cgroup quota/throttling、PSI、governor/EPP、调度隔离、IRQ 亲和、CPU 运行时状态 |
| 内存静态硬件 | `src/collectors/memory/static_memory.cpp` | `src/traits/memory/static_memory.cpp` | 内存拓扑、通道/DIMM、类型/频率、ECC 等静态内存硬件事实（在现有 NUMA 静态事实之外扩展） |
| 内存动态指标 | `src/collectors/memory/dynamic_memory.cpp` | `src/traits/memory/dynamic_memory.cpp` | 内存使用量、可用量、每 NUMA 节点内存使用、内存带宽/延迟实测 |
| 缓存动态指标 | `cache_l1/runtime_cache_l1.cpp`、`cache_l1i/runtime_cache_l1i.cpp`、`cache_l2/runtime_cache_l2.cpp`、`cache_l3/runtime_cache_l3.cpp` | 对应 `traits/cache_*/runtime_*.cpp` | 缓存带宽、延迟、miss/命中行为等运行时测量（当前静态缓存几何仍由 `cache_*` facts 提供） |
| 核心间通信延迟 | `src/collectors/core_to_core_latency/dynamic_core_to_core_latency.cpp` | `src/traits/core_to_core_latency/dynamic_core_to_core_latency.cpp` | 类似双线程绑核 + 缓存一致性 compare-exchange 的实测延迟矩阵、热力图、统计摘要 |
| 其他硬件/加速器 | `src/collectors/accelerator/static_accelerator.cpp`、`src/collectors/accelerator/dynamic_accelerator.cpp` | `src/traits/accelerator/static_accelerator.cpp`、`src/traits/accelerator/dynamic_accelerator.cpp` | GPU/NPU/其他加速器的静态与动态指标；与当前 CPU facts 分层独立 |

分层约定：

- **所有 collector，无论静态还是动态，都放在 `src/collectors/<硬件部位>/` 下**；同一硬件部位的静态/动态内容通过文件名区分（`runtime_*.cpp`、`dynamic_*.cpp`、`static_*.cpp`），不建立单独的 `*_runtime/` 目录；
- 已有静态 collector 目录（例如 `cpu_frequency/`、`cpu_mapping/`、`cache_l1/l2/l3/`）后续直接新增 `runtime_*.cpp` 等文件，不移动静态实现；
- 当前 `src/collectors/` 中的现有 collector 只承载静态硬件 facts，输出 `FactLayer`；未来静态内存/加速器硬件事实也放 `src/collectors/`；
- 未来动态 collector 可在内部或调度层使用独立的 runtime metrics 结果对象、`config/metrics.json` 和 `schema/metrics.schema.json`，但不写入静态 `FactLayer`；
- `src/traits/` 继续按硬件部位划分；同一硬件部位下静态 facts 的 traits 与 runtime metrics 的 traits 通过不同源文件区分（`static_*.cpp` / `dynamic_*.cpp` / `runtime_*.cpp`），避免同名覆盖；
- NUMA 静态事实已包含节点 CPU 归属、distance matrix 和节点 `MemTotal`；未来的动态 NUMA 内存使用、带宽和延迟放到 `src/collectors/memory/dynamic_memory.cpp`；
- 上述规划中的目录和文件当前尚未创建，collector、runtime metrics、schema 或 traits 函数均未实现。

## 3. 开源代码复用与来源标注

本项目按硬件信息部位组织采集器，核心采集逻辑**直接复用并适配上游源码**，而不是只参考接口重新实现。复用后的代码位于本项目的平台/collector 目录中，项目构建不链接 `hwloc`、`pytorch/cpuinfo`、`google/cpu_features` 的完整工程或库。精确的“上游文件 → 本项目函数”对应关系见 `docs/sources.md`。

| 上游项目 | 版本/commit | 复用内容（本项目文件） | 许可证 |
|---|---|---|---|
| `open-mpi/hwloc` | 2.16.0 | `hwloc/topology-linux.c`：cpumask 读取、sysfs 新旧拓扑文件名兼容与 AMD compute-unit core ID 判断、缓存发现及空 shared map/sysfs 不可用时回退、associativity 推导、频率/base_frequency/acpi_cppc fallback、PMU + CPUID 1AH/80000026H + capacity/base/max 频率/MIDR 核心类型识别、动态 allowed cpuset、NUMA 节点枚举；`hwloc/topology-x86.c`：Intel/AMD/Zhaoxin CPUID 缓存 fallback 及 sysfs 缺失时的 CPUID 拓扑 fallback。适配到 `src/platform/linux/sysfs.cpp`、`src/platform/x86/{cpuid_cache.cpp,cpuid_topology.cpp}`、`src/collectors/{cpu_mapping,numa,cpu_frequency,core_type}/` | BSD-3-Clause |
| `pytorch/cpuinfo` | `0d9e8c783663a96e299a6d9ee5ae5bb5ed96e07a` | `src/linux/cpulist.c` 的 CPU list 解析适配到 `src/platform/linux/sysfs.cpp`；`src/arm/linux/{hwcap.c,aarch64-isa.c,api.h}` 与 `src/arm/midr.h` 的 HWCAP/HWCAP2、SVE VL、SME/BF16/I8MM/FP16 及 MIDR 白名单逻辑适配到 `src/platform/arm64/hwcap.cpp` | BSD-2-Clause |
| `google/cpu_features` | 0.11.0 | `src/impl_x86__base_implementation.inl` 与 `include/internal/{bit_utils.h,cpuid_x86.h}`：CPUID leaves、XGETBV/XCR0 门控、CPUID 位判断适配到 `src/platform/x86/cpuid.cpp`；`/proc/self/auxv` 回退模式用于 AArch64 HWCAP 读取 | Apache-2.0 |
| `nlohmann/json` | 3.12.0 | JSON facts 序列化（`src/core/output/json.cpp`），通过 vcpkg manifest 引入 | MIT |
| Linux kernel 接口 | Linux sysfs/procfs/UAPI（接口调用） | 拓扑、缓存、NUMA、cpufreq、allowed cpuset、auxv/prctl 的读取路径 | 接口使用遵循内核文档 |

说明：

- 所有直接复用的代码保留了上游版权/许可证说明，完整许可证原文位于 `docs/licenses/`；
- 目录名和 collector 划分仍按硬件信息部位组织，不按上游项目划分；为满足许可证要求，移植文件头部会保留上游项目名和版权信息；
- 上游项目不参与本项目构建链接；当前 vcpkg 只引入通用库 `nlohmann/json`；
- 项目没有 `third_party/` 目录存放上游完整工程；如果后续新增移植片段，需要同步更新 `docs/sources.md` 和 `docs/licenses/`；
- `numactl`/`libnuma` 当前不进入静态采集主链路，如后续需要运行时绑定策略再单独评估和登记许可证。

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
│   ├── collectors.json            # 各 collector 指标布尔开关，默认全部启用
│   └── collectors.schema.json     # 配置 JSON Schema
├── docs/                          # 设计文档、来源记录
│   ├── sources.md                 # 上游文件 → 本项目代码映射
│   └── licenses/                  # 上游许可证原文
├── include/hwpersonal/            # 公共头文件
│   ├── fact.hpp                   # Fact/FactLayer/JsonValue/状态与 JSON 接口
│   ├── config.hpp                 # 配置加载模型与开关、错误信息
│   ├── collectors.hpp             # Collector 接口、对象类与统一注册入口
│   ├── dispatch.hpp               # FactDispatchBus 与 DispatchResult
│   ├── merge.hpp                  # 多来源合并接口
│   ├── normalize.hpp              # 事实规范化接口
│   ├── validate.hpp               # 事实校验接口
│   ├── persistence.hpp            # facts JSON 文件读写方案
│   ├── traits.hpp                 # TraitsLayer 与 traits 聚合接口
│   ├── traits_dispatch.hpp        # TraitsDispatchBus 与特征函数注册表
│   ├── traits_parts.hpp           # 按部位拆分的 traits 聚合声明
│   ├── cli.hpp                    # CLI 入口声明
│   └── platform/{linux,x86,arm64}/# 平台接口头文件
├── schema/
│   └── facts.schema.json          # facts JSON Schema（未来 metrics.schema.json 预留）
├── src/
│   ├── main.cpp                   # 统一 CLI 入口（转发到 cli）
│   ├── app/fact_dispatch_bus.cpp  # 事实层调度总线和 FactLayer 组装
│   ├── app/traits_dispatch_bus.cpp # 特征层调度总线和特征函数注册表
│   ├── cli/cli.cpp                # facts/traits/list-collectors/--version CLI
│   ├── config/config.cpp          # nlohmann/json 解析 collectors.json
│   ├── utils/                     # 公共辅助：int_vector_to_json、cache_helpers、traits_helpers
│   ├── platform/
│   │   ├── linux/sysfs.cpp        # 复用/适配 hwloc + cpuinfo 的 sysfs 拓扑/缓存/频率逻辑
│   │   ├── x86/cpuid.cpp          # 复用/适配 cpu_features 的 CPUID/XGETBV flags
│   │   ├── x86/cpuid_cache.cpp    # 复用/适配 hwloc 的 x86 CPUID 缓存 fallback
│   │   ├── x86/cpuid_topology.cpp # 复用/适配 hwloc 的 x86 CPUID 拓扑 fallback
│   │   ├── x86/cpu_identity.cpp   # 复用/适配 cpu_features 的 vendor/brand/uarch
│   │   ├── arm64/hwcap.cpp        # 复用/适配 cpuinfo 的 AArch64 HWCAP/SVE/MIDR 逻辑
│   │   └── arm64/cpu_identity.cpp # 复用/适配 cpuinfo 的 ARM MIDR/uarch 逻辑
│   ├── core/
│   │   ├── fact/fact.cpp          # Fact/FactLayer 构造与状态转换
│   │   ├── persistence/           # 事实层 JSON 文件读写
│   │   ├── registry/registry.cpp  # collector 注册表
│   │   ├── output/json.cpp        # JSON 序列化
│   │   ├── merge/fact_merge.cpp   # 多来源合并与冲突保留
│   │   ├── normalize/             # fact 规范化（排序/时间戳）
│   │   └── validate/              # fact 结构校验
│   ├── collectors/                # 每个硬件信息部位一个 collector（静态/动态同目录、不同文件）
│   │   ├── cpu_arch/
│   │   ├── cpu_microarch/
│   │   ├── cpu_cores/
│   │   ├── cpu_mapping/
│   │   ├── smt/
│   │   ├── core_type/
│   │   ├── cpu_frequency/
│   │   ├── numa/
│   │   ├── cache_l1/
│   │   ├── cache_l1i/
│   │   ├── cache_l2/
│   │   ├── cache_l3/
│   │   ├── cache_other/
│   │   ├── isa_x86/
│   │   └── isa_arm/
│   └── traits/                    # 特征层聚合；与 collectors 按相同信息部位划分
│       ├── traits_builder.cpp
│       ├── cpu_arch/
│       ├── cpu_microarch/
│       ├── cpu_cores/
│       ├── cpu_mapping/
│       ├── smt/
│       ├── core_type/
│       ├── cpu_frequency/
│       ├── numa/
│       ├── cache_l1/
│       ├── cache_l1i/
│       ├── cache_l2/
│       ├── cache_l3/
│       ├── cache_other/
│       ├── isa_x86/
│       └── isa_arm/
└── tests/
    ├── unit/                      # collector/fallback/config/dispatch/merge/traits 测试
    └── fixtures/facts_required_metrics.json  # facts 输出字段 fixture
```

## 5. 构建、运行与测试

### 5.1 构建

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

AArch64 交叉编译工具链文件位于 `cmake/toolchains/aarch64-linux-gnu.cmake`，需要安装 `aarch64-linux-gnu-gcc/g++` 和对应 vcpkg triplet；当前 WSL 尚未安装该交叉编译器，因此 AArch64 目标目前只做了代码路径与工具链准备，未在本机完成真实编译运行验证。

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

# 其他入口
./build/release/hwpersonal list-collectors
./build/release/hwpersonal --list-collectors
./build/release/hwpersonal --version
./build/release/hwpersonal --help
```

`--collector` 指定未知 collector、参数缺值、配置错误、输出文件错误或内部校验失败时都会返回非零。CLI 的 facts 输出来自 `FactDispatchBus::dispatch()` 的 `DispatchResult.json`，traits 输出来自 `build_traits_layer(result.facts)`。

### 5.3 当前测试

`CMakeLists.txt` 已注册 CTest 测试：

- 每个通用 collector 一个单项测试：`collector_<name>`；
- 当前架构对应的 ISA collector 一个测试（x86_64 为 `collector_isa_x86`，AArch64 为 `collector_isa_arm`）；
- `collector_all`：通过 CLI/调度总线运行全部 collector 并输出完整 JSON；
- x86_64 下的 `platform_fallback`：校验 CPUID 缓存、拓扑、混合核心类型回退函数能正常返回；
- `fact_dispatch_bus`：校验配置布尔值调度、禁用指标/collector 跳过、内部 `FactLayer` 与 JSON 输出一致、校验错误、未知 collector 错误；
- `config_parse`：校验配置类型/未知顶层键错误、CPU list / cpumask / size 解析；
- `facts_fixture`：按 `tests/fixtures/facts_required_metrics.json` 校验完整 facts 输出字段；
- `merge_normalize`：校验合并冲突、规范化和重复路径校验；
- `traits`：校验事实对象到基础 traits 的聚合与 JSON 输出；
- `traits_dispatch`：校验 `TraitsDispatchBus` 特征函数调度、fact 文件持久化/恢复、`dispatch_from_file()`、traits 结果文件输出及缺失文件错误处理。

当前 WSL x86_64 环境（GCC 15.2.0 + CMake 4.2.3）已通过 `ctest --preset vcpkg-release`，共 22 个测试。实测输出示例：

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
- `isa_x86`：输出 AVX2、FMA、F16C、AVX-512 系列等能力位；`isa_arm` 在 x86 上标记为 `unsupported`。

## 6. 采集配置

项目配置统一放在 `config/collectors.json`：

- 顶层 `version`：配置版本；
- 顶层 `default_enabled`：缺省开关，当前为 `true`，即默认全部启用；
- `collectors`：按 `src/collectors/` 的硬件信息部位组织，每个指标一个布尔值；
- 将某个指标设为 `false` 即关闭该指标采集；全部指标默认为 `true`；
- 若某 collector 下所有指标都设为 `false`，调度总线会跳过该 collector；指定该 collector 单项采集时返回非零；
- 配置键与 collector 目录、traits 聚合目录保持一致；
- 当前由 `src/config/config.cpp` 使用 `nlohmann/json` 解析并校验类型、顶层键和 bool 值，并提供 `last_error()`；
- `config/collectors.schema.json` 记录配置 JSON Schema；
- 调度总线在调用 collector 前按 `collector_enabled(collector)` 判断是否调度，调用后按 `enabled(collector, metric)` 过滤 fact；collector 内部仍保留同样的 metric 开关判断。

当前配置覆盖的指标组：

| collectors 键 | 指标开关示例 |
|---|---|
| `cpu_arch` | `isa_architecture`、`bit_width`、`endianness` |
| `cpu_microarch` | `vendor`、`brand_string`、`family`、`model`、`stepping`、`microarchitecture`、`arm_implementer`、`arm_part`、`arm_variant`、`arm_revision`、`arm_midr` |
| `cpu_cores` | `physical_cores`、`logical_cpus` |
| `cpu_mapping` | `logical_to_physical`、`thread_siblings`、`allowed_cpuset`、`per_core_details` |
| `smt` | `smt_active`、`threads_per_core` |
| `core_type` | `core_types`、`core_type_cpu_lists` |
| `cpu_frequency` | `per_cpu_max_frequency_khz`、`base_frequency_mhz` |
| `numa` | `numa_node_count`、`numa_cpu_membership`、`numa_online_nodes`、`numa_possible_nodes`、`numa_distance_matrix`、`numa_memory_total_kb`、`numa_node_details` |
| `cache_l1` / `cache_l1i` / `cache_l2` | `size_bytes`、`ways`、`sets`、`shared_cpu_list`、`cache_id`、`inclusive` |
| `cache_l3` | `total_size_bytes`、`instance_count`、`size_bytes_per_slice`、`ways`、`sets`、`shared_cpu_list`、`cache_id`、`inclusive` |
| `cache_other` | `line_bytes` |
| `isa_x86` | `avx2`、`fma`、`f16c`、`avx512f`、`avx512_bf16`、`amx_tile`、`amx_bf16` 等 |
| `isa_arm` | `asimd`、`sve`、`sve_vl_bytes`、`sve2`、`bf16`、`i8mm`、`fp16`、`sme`、`sme2` |

## 7. 当前状态与后续工作

已完成的当前状态：

- 事实层 15 个 collector 已实现，统一入口和 JSON 序列化已打通；
- 新增 `cpu_microarch` 原始标识/微架构识别和 `cpu_mapping.per_core_details` 逐核明细；
- 事实层调度总线 `FactDispatchBus`、内部对象 `FactLayer`、规范化和校验、独立 CLI 入口已实现；
- 特征层调度总线 `TraitsDispatchBus`、每特征一函数的注册表、事实层文件持久化/恢复和 traits 结果文件输出已实现；
- JSON 输出使用 `nlohmann/json`，通过 vcpkg manifest 管理；
- 配置解析和指标开关已接入，调度总线按 JSON bool 值决定 collector/metric 采集；
- 拓扑/缓存/频率/核心类型/NUMA/亲和性、ISA、CPU 标识及微架构识别已复用并适配 `hwloc`、`cpuinfo`、`cpu_features` 代码，映射见 `docs/sources.md`；
- 已提供 `src/core/merge/`、`src/core/normalize/`、`src/core/validate/`、`src/traits/` 基础实现和 `schema/facts.schema.json`；
- 已明确未来动态信息、内存、缓存实测、核心间延迟和其他硬件统一在 `src/collectors/` 与 `src/traits/` 下按硬件部位、以不同源文件区分静态/动态内容（当前尚未实现）；
- CMake 构建通过并启用 `-Wall -Wextra`，不依赖硬件采集项目；
- 当前 WSL x86_64 环境 CTest 22 项全部通过；
- AArch64 已提供交叉工具链文件，但本机缺少 `aarch64-linux-gnu-g++`，尚未完成真实 AArch64 编译/运行验证；
- 尚未创建 Git 提交。

后续建议顺序：

1. 准备 AArch64 原生/交叉环境，验证 `isa_arm`、拓扑、缓存与 NUMA 采集；
2. 增加基于 fixture 的字段完整性、状态和配置开关测试；
3. 实现 facts 合并、归一化与校验，再实现 `src/traits/` 聚合层；
4. 补充缓存容量/共享域一致性检查、异构核与频率场景的测试数据。
