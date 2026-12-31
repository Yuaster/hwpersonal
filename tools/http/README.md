# hwpersonal HTTP 服务

`tools/http/` 是独立于主 CLI 的轻量 HTTP 后端，只使用 Python 标准库，不修改 `src/`、CMake 或主程序入口。服务通过临时 JSON 配置调用现有 `hwpersonal` 二进制，按请求只返回指定部分的 `facts` / `traits` / `runtime` 结果。

## 目录结构

```text
tools/http/
├── hwpersonal_http/          # 服务 Python 包
│   ├── __init__.py
│   ├── __main__.py           # python -m hwpersonal_http 入口
│   ├── cli.py                # 命令行参数与 main()
│   ├── constants.py          # 常量与视图定义
│   ├── errors.py             # RequestError
│   ├── settings.py           # 默认配置、二进制查找、ServerSettings
│   ├── validation.py         # Collection/Performance 配置校验
│   ├── request.py            # 请求解析与归一化
│   ├── config_builder.py     # 临时配置生成与 CLI 命令构造
│   ├── runner.py             # 调用 hwpersonal 并处理结果
│   ├── response.py           # 按 parts 过滤响应
│   └── http_server.py        # HTTP handler / server
├── tests/                    # unittest 测试
├── examples/                 # 请求 JSON 示例
├── pyproject.toml            # 包元数据（无运行时依赖）
├── server.py                 # 兼容启动脚本，转发到包
└── README.md
```

## 启动

先构建主程序，例如 Linux 下：

```bash
cmake --build --preset vcpkg-release -j
```

推荐使用模块入口：

```bash
cd tools/http
python3 -m hwpersonal_http \
  --host 127.0.0.1 \
  --port 8080 \
  --binary ../../build/release/hwpersonal
```

也可以从仓库根目录直接使用兼容启动脚本：

```bash
python3 tools/http/server.py \
  --host 127.0.0.1 \
  --port 8080 \
  --binary build/release/hwpersonal
```

或者从仓库根目录通过 `PYTHONPATH` 运行模块：

```bash
PYTHONPATH=tools/http python3 -m hwpersonal_http \
  --host 127.0.0.1 \
  --port 8080
```

可选安装为本地命令：

```bash
python3 -m pip install -e tools/http
hwpersonal-http --host 127.0.0.1 --port 8080
```

可用参数：

- `--host`：监听地址，默认 `127.0.0.1`；需要对外提供服务时显式指定 `0.0.0.0`；
- `--port`：监听端口，默认 `8080`；
- `--binary`：`hwpersonal` 可执行文件路径或命令名，默认按 `HWPERSONAL_BIN`、`build/release/hwpersonal`、`build/hwpersonal`、`PATH` 顺序查找；相对路径按 `--repo-root` 解析；
- `--repo-root`：项目根目录，默认由包位置自动推导；
- `--timeout`：单次 CLI 调用超时秒数，默认 `120`；
- `--version`：输出 HTTP 服务版本。

环境变量：`HWPERSONAL_HTTP_HOST`、`HWPERSONAL_HTTP_PORT`、`HWPERSONAL_BIN`。

## 接口

| 方法 | 路径 | 说明 |
|---|---|---|
| `GET` | `/health` | 健康检查，返回服务状态与二进制路径 |
| `GET` | `/collectors` | 返回视图列表、静态/运行时 collector 名称和 trait-only part |
| `POST` | `/collect` | 主采集接口，请求体为 JSON 配置 |
| `POST` | `/v1/collect` | `/collect` 的版本化别名 |
| `POST` | `/facts`、`/traits`、`/runtime`、`/runtime-traits`、`/complete-traits`、`/topology` | 路径直接指定 `view` 的快捷入口 |

请求头需要 `Content-Type: application/json`，请求体最大 `1 MiB`。

## 请求 JSON 结构

推荐使用 `POST /collect`：

```json
{
  "view": "facts",
  "parts": ["cpu_arch", "disk_devices"],
  "options": {}
}
```

字段说明：

- `view`：采集视图，支持 `facts`（默认）、`traits`、`runtime`、`runtime-traits`、`complete-traits`、`topology`；别名 `command`、`type`、`kind`；
- `parts`：请求返回的硬件部分。可以是：
  - 字符串数组：`["cpu_arch", "memory_devices"]`，按默认配置采集这些部分；
  - 对象：`{"cpu_arch": true, "memory_devices": {"memory_devices": true, "memory_summary": true}}`，对象值表示对应部分的指标开关；`true` 表示使用默认指标，`false` 表示不选；
  - 省略时从请求携带的配置 `collectors` 键推导；
- `config` / `facts_config` / `static_config`：静态采集配置，格式同 `config/collectors.json`；`facts`、`traits`、`topology` 使用 `config` 或 `facts_config`，`complete-traits` 使用 `facts_config` / `static_config`；
- `metrics` / `metrics_config`：动态采集配置，格式同 `config/metrics.json`；`runtime`、`runtime-traits` 可用 `config` 或 `metrics_config`，`complete-traits` 使用 `metrics` / `metrics_config`；
- `performance` / `performance_config`：性能测试配置，格式同 `config/performance.json`，仅运行时视图支持；
- `options`：运行时选项，可包含 `mode`（`request`/`timed`）、`sample_window_ms`、`interval_ms`、`count`、`duration_ms`。也支持直接放在顶层，例如 `"sample_window_ms": 100`。

也兼容配置风格请求体，例如直接发送 `config/collectors.json` 的内容给 `POST /facts`：

```json
{
  "version": "0.1",
  "default_enabled": true,
  "collectors": {
    "cpu_arch": {"isa_architecture": true},
    "disk_devices": {"device_count": true}
  }
}
```

## 返回规则

服务返回的 JSON 结构与主 CLI 一致，只保留请求方指定的硬件部分：

- `facts` 视图：只保留 `facts` 中 `parts` 对应的 collector；
- `traits` 视图：只保留 `facts` 和 `traits` 中 `parts` 对应的部分；
- `runtime` 视图：只保留 `facts` 中 `parts` 对应的 runtime collector；`timed` 模式下过滤每个 `samples[].facts`；
- `runtime-traits` / `complete-traits`：过滤静态 `facts`、`runtime.facts` 和 `traits`；
- `topology`：拓扑是树结构，无 `facts`/`traits` 分区键；未显式传配置时会按 `parts` 构造受限静态配置，再返回对应拓扑树；
- `version`、`observed_at`、`mode`、`sample_window_ms` 等响应元数据保留。

请求的 `parts` 只接受当前 `view` 支持的部分，例如 `traits` 还支持 trait-only 的 `cpu_capability`，`complete-traits` 支持 `combined_cpu`。涉及 trait-only 依赖时会使用完整配置采集后再过滤返回内容。

## 示例

示例 JSON 位于 `examples/`：

- `examples/facts.json`：查询静态 CPU 架构和磁盘设备；
- `examples/facts_metric_override.json`：只查询 `cpu_arch.isa_architecture`；
- `examples/traits.json`：查询 traits 和 CPU 能力分析；
- `examples/runtime.json`：按需查询运行时内存容量；
- `examples/complete_traits.json`：同时查询静态和运行时完整 traits 指定部分。

```bash
curl -sS -X POST http://127.0.0.1:8080/collect \
  -H 'Content-Type: application/json' \
  -d @tools/http/examples/facts.json
```

```bash
curl -sS -X POST http://127.0.0.1:8080/collect \
  -H 'Content-Type: application/json' \
  -d '{
    "view": "facts",
    "parts": {
      "cpu_arch": {"isa_architecture": true}
    }
  }'
```

```bash
curl -sS -X POST http://127.0.0.1:8080/runtime \
  -H 'Content-Type: application/json' \
  -d @tools/http/examples/runtime.json
```

```bash
curl -sS -X POST http://127.0.0.1:8080/complete-traits \
  -H 'Content-Type: application/json' \
  -d @tools/http/examples/complete_traits.json
```

### 使用显式配置对象

```bash
curl -sS -X POST http://127.0.0.1:8080/collect \
  -H 'Content-Type: application/json' \
  -d '{
    "view": "runtime",
    "parts": ["memory_capacity_runtime"],
    "metrics_config": {
      "version": "0.1",
      "default_enabled": false,
      "collectors": {
        "memory_capacity_runtime": {
          "meminfo": true,
          "sample_window_ms": true
        }
      }
    }
  }'
```

## 错误响应

错误响应格式：

```json
{"error": {"message": "unknown part for view 'facts': does_not_exist"}}
```

常见状态码：

- `400`：JSON 格式/字段错误、未知 view/part、非法配置、CLI 配置校验失败；
- `404`：未知路径；
- `413`：请求体超过 `1 MiB`；
- `503`：找不到或无法执行 `hwpersonal` 二进制；
- `504`：CLI 执行超时；
- `500`：服务内部错误或 CLI 返回无效 JSON；
- `502`：CLI 非预期失败。

## 测试

在 `tools/http` 下运行：

```bash
cd tools/http
python3 -m unittest discover -s tests -t . -v
```

测试覆盖请求归一化、配置生成、响应过滤，以及依赖已构建 `hwpersonal` 二进制的 HTTP 集成测试；二进制不存在时集成测试会跳过。

## 隔离性

- HTTP 服务代码全部位于 `tools/http/`；
- 不修改 `src/`、主 CLI 入口、CMake 构建目标或现有配置文件；
- 每个请求使用独立临时目录生成配置并调用现有 `hwpersonal` CLI，请求结束后清理临时文件；
- 不引入第三方运行时依赖，Python 3.8+ 即可运行。
