"""Build temporary hwpersonal configs and CLI commands from requests."""

from __future__ import annotations

import copy
import json
from pathlib import Path
from typing import Any, Dict, List, Optional, Sequence, Tuple

from .constants import TRAIT_ONLY_PARTS, VERSION
from .errors import RequestError
from .request import CollectRequest
from .settings import ServerSettings
from .validation import validate_collection_config


def _empty_collection_config() -> Dict[str, Any]:
    return {"version": VERSION, "default_enabled": False, "collectors": {}}


def _layer_parts(
    view: str,
    layer: str,
    parts: Sequence[str],
    settings: ServerSettings,
) -> Tuple[List[str], bool]:
    """Return parts relevant to a layer and whether full collection is needed."""
    if layer == "static":
        available = settings.static_name_set
    else:
        available = settings.runtime_name_set
    relevant = [part for part in parts if part in available]
    trait_only = any(part in TRAIT_ONLY_PARTS for part in parts)
    return relevant, trait_only


def _source_metrics(
    collector: str,
    supplied: Optional[Dict[str, Any]],
    template: Optional[Dict[str, Any]],
) -> Optional[Dict[str, Any]]:
    for config in (supplied, template):
        if not isinstance(config, dict):
            continue
        collectors = config.get("collectors")
        if isinstance(collectors, dict) and isinstance(collectors.get(collector), dict):
            return copy.deepcopy(collectors[collector])
    return None


def build_layer_config(
    settings: ServerSettings,
    request: CollectRequest,
    layer: str,
    template: Optional[Dict[str, Any]],
) -> Optional[Dict[str, Any]]:
    label = "config" if layer == "static" else "metrics_config"
    supplied = request.static_config if layer == "static" else request.metrics_config
    if supplied is not None:
        validate_collection_config(supplied, label)

    relevant, needs_full = _layer_parts(
        request.view, layer, request.parts, settings
    )

    # A trait-only part (cpu_capability / combined_cpu) depends on facts from
    # multiple collectors. Keep the supplied/default full config so the trait
    # can be computed, and let response filtering select the requested parts.
    if needs_full:
        if supplied is not None:
            return copy.deepcopy(supplied)
        if template is not None:
            return copy.deepcopy(template)
        return None

    if not relevant:
        return _empty_collection_config()

    selected: Dict[str, Dict[str, bool]] = {}
    supplied_default_enabled = True
    if isinstance(supplied, dict):
        supplied_default_enabled = bool(supplied.get("default_enabled", True))
    for part in relevant:
        override = request.overrides.get(part)
        if isinstance(override, dict):
            selected[part] = dict(override)
            continue
        template_metrics = _source_metrics(part, None, template)
        supplied_metrics = _source_metrics(part, supplied, None)
        if supplied_metrics is None:
            if template_metrics is None:
                raise RequestError(
                    400,
                    f"cannot determine metrics for part '{part}'; provide a config for it",
                )
            selected[part] = template_metrics
            continue
        if template_metrics is None:
            selected[part] = supplied_metrics
            continue
        # Preserve the supplied config's default_enabled semantics for metrics
        # omitted from a collector map, while making the generated config
        # self-contained with default_enabled=false.
        expanded: Dict[str, bool] = {}
        for metric in template_metrics:
            expanded[metric] = bool(
                supplied_metrics.get(metric, supplied_default_enabled)
            )
        for metric, enabled in supplied_metrics.items():
            if metric not in expanded:
                expanded[metric] = bool(enabled)
        selected[part] = expanded

    version = VERSION
    for config in (supplied, template):
        if isinstance(config, dict) and isinstance(config.get("version"), str):
            version = config["version"]
            break
    return {"version": version, "default_enabled": False, "collectors": selected}


def _write_json(path: Path, value: Dict[str, Any]) -> None:
    with path.open("w", encoding="utf-8") as fh:
        json.dump(value, fh, ensure_ascii=False, separators=(",", ":"))
        fh.write("\n")


def build_command(
    settings: ServerSettings,
    request: CollectRequest,
    temp_dir: Path,
) -> List[str]:
    view = request.view
    parts = request.parts
    options = request.options

    binary = settings.resolved_binary()
    if not binary:
        raise RequestError(
            503,
            "hwpersonal binary not found; pass --binary or build build/release/hwpersonal",
        )

    cmd: List[str] = [binary, view]

    static_config = build_layer_config(
        settings, request, "static", settings.static_default
    )
    metrics_config = build_layer_config(
        settings, request, "metrics", settings.metrics_default
    )

    if view in ("facts", "traits", "topology"):
        metrics_config = None
    if view in ("runtime", "runtime-traits"):
        static_config = None

    config_paths: Dict[str, str] = {}
    if static_config is not None:
        path = temp_dir / "collectors.json"
        _write_json(path, static_config)
        config_paths["static"] = str(path)
    if metrics_config is not None:
        path = temp_dir / "metrics.json"
        _write_json(path, metrics_config)
        config_paths["metrics"] = str(path)

    if view == "facts":
        if "static" in config_paths:
            cmd += ["--config", config_paths["static"]]
        if parts and all(part in settings.static_name_set for part in parts):
            for part in parts:
                cmd += ["--collector", part]
    elif view == "traits":
        if "static" in config_paths:
            cmd += ["--config", config_paths["static"]]
    elif view == "runtime":
        if "metrics" in config_paths:
            cmd += ["--config", config_paths["metrics"]]
        if parts and all(part in settings.runtime_name_set for part in parts):
            for part in parts:
                cmd += ["--collector", part]
        if "mode" in options:
            cmd += ["--mode", options["mode"]]
        for key, flag in (
            ("interval_ms", "--interval-ms"),
            ("count", "--count"),
            ("duration_ms", "--duration-ms"),
            ("sample_window_ms", "--sample-window-ms"),
        ):
            if key in options:
                cmd += [flag, str(options[key])]
    elif view == "runtime-traits":
        if "metrics" in config_paths:
            cmd += ["--config", config_paths["metrics"]]
        if parts and all(part in settings.runtime_name_set for part in parts):
            for part in parts:
                cmd += ["--collector", part]
        if "sample_window_ms" in options:
            cmd += ["--sample-window-ms", str(options["sample_window_ms"])]
    elif view == "complete-traits":
        if "static" in config_paths:
            cmd += ["--config", config_paths["static"]]
        if "metrics" in config_paths:
            cmd += ["--metrics-config", config_paths["metrics"]]
        if "sample_window_ms" in options:
            cmd += ["--sample-window-ms", str(options["sample_window_ms"])]
    elif view == "topology":
        if "static" in config_paths:
            cmd += ["--config", config_paths["static"]]

    if request.performance_config is not None:
        perf_path = temp_dir / "performance.json"
        _write_json(perf_path, request.performance_config)
        cmd += ["--performance-config", str(perf_path)]

    return cmd
