# hwpersonal configuration guide

The `config/` directory contains three JSON configuration files:

| File | Purpose | Command option |
|---|---|---|
| `collectors.json` | Static facts collector/metric switches | `--config` for `facts`, `traits`, `complete-traits`, `topology` |
| `metrics.json` | Runtime collector/metric switches | `--config` for `runtime`, `runtime-traits`; `--metrics-config` for `complete-traits` |
| `performance.json` | CPU, disk, and memory benchmark parameters | `--performance-config` for `runtime`, `runtime-traits`, `complete-traits` |

## Configuration comments

Standard JSON does not support `//` or `/* */` comments. To keep the files valid JSON for the C++ parser, JSON Schema, and the `tools/http` service, use a top-level `"_comment"` field instead:

```json
{
  "_comment": [
    "First note line",
    "Second note line"
  ],
  "version": "0.1"
}
```

- `_comment` can be a string or an array of strings.
- Both the main binary and the HTTP service ignore `_comment`.
- Keep `_comment` at the top level only.

## 1. `collectors.json`: static facts configuration

Top-level fields:

| Field | Type | Description |
|---|---|---|
| `_comment` | string / string[] | Optional notes ignored by the program |
| `version` | string | Configuration version, currently `"0.1"` |
| `default_enabled` | bool | Default value for collectors or metrics not listed explicitly; defaults to `true` |
| `collectors` | object | `collector name -> { metric name: bool }` |

Switch rules:

- `true` enables the metric.
- `false` disables the metric.
- If all metrics under a collector are `false`, the collector is skipped.
- Unlisted collectors or metrics fall back to `default_enabled`.
- Collector keys listed under `collectors` and metric keys under each collector must exist in the selected static or runtime registry metric catalog; unknown collector names and unknown metric names are rejected during CLI config validation.
- Names must use lowercase letters, digits, and underscores.

Example: collect only CPU architecture facts.

```json
{
  "version": "0.1",
  "default_enabled": false,
  "collectors": {
    "cpu_arch": {
      "isa_architecture": true,
      "bit_width": true,
      "endianness": true
    }
  }
}
```

Usage:

```bash
./build/release/hwpersonal facts --config config/collectors.json
./build/release/hwpersonal traits --config config/collectors.json
./build/release/hwpersonal complete-traits \
  --config config/collectors.json \
  --metrics-config config/metrics.json \
  --sample-window-ms 100
```

Run a single registered collector for a quick check:

```bash
./build/release/hwpersonal facts --config config/collectors.json --collector memory_devices
```

List static collectors:

```bash
./build/release/hwpersonal --list-collectors
```

`collectors.schema.json` contains the JSON Schema for this file.

## 2. `metrics.json`: runtime configuration

The structure is the same as `collectors.json`:

```json
{
  "_comment": "Runtime collection notes",
  "version": "0.1",
  "default_enabled": true,
  "collectors": {
    "cpu_utilization_runtime": {
      "sample_window_ms": true,
      "cpu_utilization_percent": true,
      "loadavg_1m": true
    }
  }
}
```

Notes:

- Keys under `collectors` are runtime collector names such as `cpu_utilization_runtime`, `cpu_frequency_runtime`, `numa_runtime`, `disk_io_runtime`, and `memory_capacity_runtime`.
- Sampling collectors share the same `sample_window_ms` window within one dispatch.
- `disk_performance_runtime` is disabled by default. Check `performance.json` before enabling it.
- `memory_performance_runtime` is enabled by default and includes the memory microbenchmark and `memory_pmu`.
- `--collector NAME` can restrict a run to one runtime collector.

List runtime collectors:

```bash
./build/release/hwpersonal runtime --list-collectors
```

Example: collect only runtime memory capacity.

```json
{
  "version": "0.1",
  "default_enabled": false,
  "collectors": {
    "memory_capacity_runtime": {
      "sample_window_ms": true,
      "meminfo": true
    }
  }
}
```

Usage:

```bash
./build/release/hwpersonal runtime \
  --config config/metrics.json \
  --sample-window-ms 100
```

## 3. `performance.json`: benchmark parameters

Top-level fields:

| Field | Description |
|---|---|
| `_comment` | Optional notes ignored by the program |
| `version` | Configuration version |
| `core_to_core_latency` | CPU core-to-core latency test parameters |
| `multithread` | CPU multithread scaling test parameters |
| `disk_benchmark` | File-based sequential/random disk test parameters |
| `memory_benchmark` | Memory bandwidth and latency test parameters |

### `core_to_core_latency`

| Field | Default | Constraint |
|---|---:|---|
| `max_cpus` | `16` | Integer, must be `>= 2` |

### `multithread`

| Field | Default | Constraint |
|---|---|---|
| `thread_counts` | `[1, 2, 4, 8, 16]` | Non-empty array of positive integers; sorted and deduplicated |
| `duration_ms` | `10` | Integer, `>= 1` |
| `placement` | `"core_first"` | `"core_first"` or `"allowed_order"` |

### `disk_benchmark`

| Field | Default | Constraint |
|---|---:|---|
| `directory` | `"/var/tmp"` | Non-empty string; directory for temporary test files |
| `file_size_bytes` | `16777216` | Integer, `>= 4096` |
| `duration_ms` | `200` | Integer, `>= 1` |
| `allow_write` | `false` | Boolean; write tests run only when `true`; the temporary file is removed afterwards |

### `memory_benchmark`

| Field | Default | Constraint |
|---|---:|---|
| `working_set_bytes` | `67108864` | Integer, `>= 4096` |
| `duration_ms` | `200` | Integer, `>= 1` |
| `thread_counts` | `[1, 2, 4, 8, 16]` | Non-empty array of positive integers; sorted and deduplicated |

Usage:

```bash
./build/release/hwpersonal runtime \
  --config config/metrics.json \
  --performance-config config/performance.json \
  --collector cpu_performance_runtime
```

## 4. Validation and extension

- Unknown top-level keys are rejected with `Failed to load config` or `Failed to load performance config`.
- Field types are validated, and errors identify the offending field.
- The `config`, `facts_config`, `metrics_config`, and `performance` fields accepted by `tools/http` use the same semantics. See `tools/http/README.md`.
- When adding a collector or metric, update the implementation, the registry, the relevant JSON configuration, and this guide.
