"""Validation helpers for configuration objects accepted by the service."""

from __future__ import annotations

from typing import Any, Dict

from .constants import ALLOWED_CONFIG_KEYS
from .errors import RequestError


def is_int(value: Any) -> bool:
    return isinstance(value, int) and not isinstance(value, bool)


def _validate_comment(value: Any, label: str) -> None:
    if isinstance(value, str):
        return
    if isinstance(value, list) and all(isinstance(item, str) for item in value):
        return
    raise RequestError(
        400, f"{label}._comment must be a string or an array of strings"
    )


def validate_collection_config(value: Any, label: str) -> Dict[str, Any]:
    if not isinstance(value, dict):
        raise RequestError(400, f"{label} must be a JSON object")
    unknown = sorted(set(value.keys()) - ALLOWED_CONFIG_KEYS)
    if unknown:
        raise RequestError(400, f"{label} has unknown key: {unknown[0]}")
    if "_comment" in value:
        _validate_comment(value["_comment"], label)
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
        "_comment",
        "version",
        "core_to_core_latency",
        "multithread",
        "disk_benchmark",
        "memory_benchmark",
    }
    unknown = sorted(set(value.keys()) - allowed)
    if unknown:
        raise RequestError(400, f"performance has unknown key: {unknown[0]}")
    if "_comment" in value:
        _validate_comment(value["_comment"], "performance")
    if "version" in value and not isinstance(value["version"], str):
        raise RequestError(400, "performance.version must be a string")
    return value
