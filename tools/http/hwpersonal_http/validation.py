"""Validation helpers for configuration objects accepted by the service."""

from __future__ import annotations

from typing import Any, Dict

from .constants import ALLOWED_CONFIG_KEYS
from .errors import RequestError


def is_int(value: Any) -> bool:
    return isinstance(value, int) and not isinstance(value, bool)


def validate_collection_config(value: Any, label: str) -> Dict[str, Any]:
    if not isinstance(value, dict):
        raise RequestError(400, f"{label} must be a JSON object")
    unknown = sorted(set(value.keys()) - ALLOWED_CONFIG_KEYS)
    if unknown:
        raise RequestError(400, f"{label} has unknown key: {unknown[0]}")
    if "version" in value and not isinstance(value["version"], str):
        raise RequestError(400, f"{label}.version must be a string")
    if "default_enabled" in value and not isinstance(value["default_enabled"], bool):
        raise RequestError(400, f"{label}.default_enabled must be a boolean")
    collectors = value.get("collectors", {})
    if not isinstance(collectors, dict):
        raise RequestError(400, f"{label}.collectors must be an object")
    for collector, metrics in collectors.items():
        if not isinstance(collector, str) or not isinstance(metrics, dict):
            raise RequestError(400, f"{label}.collectors entries must be objects")
        for metric, enabled in metrics.items():
            if not isinstance(metric, str) or not isinstance(enabled, bool):
                raise RequestError(
                    400,
                    f"{label}.collectors.{collector}.{metric} must be a boolean",
                )
    return value


def validate_performance_config(value: Any) -> Dict[str, Any]:
    if not isinstance(value, dict):
        raise RequestError(400, "performance must be a JSON object")
    allowed = {
        "version",
        "core_to_core_latency",
        "multithread",
        "disk_benchmark",
        "memory_benchmark",
    }
    unknown = sorted(set(value.keys()) - allowed)
    if unknown:
        raise RequestError(400, f"performance has unknown key: {unknown[0]}")
    if "version" in value and not isinstance(value["version"], str):
        raise RequestError(400, "performance.version must be a string")
    return value
