"""Request parsing and normalization for the collection HTTP API."""

from __future__ import annotations

from dataclasses import dataclass
from typing import Any, Dict, List, Optional, Sequence, Set, Tuple

from .constants import VERSION, VIEWS
from .errors import RequestError
from .settings import ServerSettings
from .validation import (
    is_int,
    validate_collection_config,
    validate_performance_config,
)


@dataclass
class CollectRequest:
    view: str
    parts: List[str]
    overrides: Dict[str, Dict[str, bool]]
    static_config: Optional[Dict[str, Any]]
    metrics_config: Optional[Dict[str, Any]]
    performance_config: Optional[Dict[str, Any]]
    options: Dict[str, Any]


def _extract_parts(
    payload: Dict[str, Any],
    view: str,
    static_config: Optional[Dict[str, Any]],
    metrics_config: Optional[Dict[str, Any]],
    settings: ServerSettings,
) -> Tuple[List[str], Dict[str, Dict[str, bool]]]:
    raw = payload.get("parts", payload.get("include"))
    if raw is None and isinstance(payload.get("collectors"), list):
        raw = payload["collectors"]

    overrides: Dict[str, Dict[str, bool]] = {}
    if raw is None:
        derived: Set[str] = set()
        for config in (static_config, metrics_config):
            if isinstance(config, dict) and isinstance(config.get("collectors"), dict):
                derived.update(config["collectors"].keys())
        if not derived:
            raise RequestError(
                400,
                "parts is required (a list of collector/part names or an object with metric toggles)",
            )
        raw_parts: Sequence[Any] = sorted(derived)
    elif isinstance(raw, list):
        if not raw:
            raise RequestError(400, "parts must not be empty")
        raw_parts = raw
    elif isinstance(raw, dict):
        if not raw:
            raise RequestError(400, "parts must not be empty")
        selected: List[str] = []
        for name, value in raw.items():
            if not isinstance(name, str) or not name:
                raise RequestError(400, "parts keys must be non-empty strings")
            if isinstance(value, bool):
                if value:
                    selected.append(name)
                continue
            if isinstance(value, dict):
                if not value:
                    raise RequestError(400, f"parts.{name} metric map must not be empty")
                metrics: Dict[str, bool] = {}
                for metric, enabled in value.items():
                    if not isinstance(metric, str) or not isinstance(enabled, bool):
                        raise RequestError(
                            400,
                            f"parts.{name}.{metric} must be a boolean",
                        )
                    metrics[metric] = enabled
                overrides[name] = metrics
                selected.append(name)
                continue
            raise RequestError(
                400,
                f"parts.{name} must be a boolean or a metric boolean map",
            )
        if not selected:
            raise RequestError(400, "parts must contain at least one enabled part")
        raw_parts = selected
    else:
        raise RequestError(400, "parts must be a list or an object")

    parts: List[str] = []
    seen: Set[str] = set()
    for item in raw_parts:
        if not isinstance(item, str) or not item:
            raise RequestError(400, "parts entries must be non-empty strings")
        if item in seen:
            continue
        seen.add(item)
        parts.append(item)

    known = settings.view_known_parts(view)
    if known:
        unknown = [part for part in parts if part not in known]
        if unknown:
            raise RequestError(400, f"unknown part for view '{view}': {unknown[0]}")
    missing_override = [part for part in overrides if part not in seen]
    if missing_override:
        raise RequestError(
            400,
            f"metric override found for unselected part: {missing_override[0]}",
        )
    return parts, overrides


def _validate_options(payload: Dict[str, Any]) -> Dict[str, Any]:
    options: Dict[str, Any] = {}
    raw_options = payload.get("options")
    if raw_options is not None:
        if not isinstance(raw_options, dict):
            raise RequestError(400, "options must be a JSON object")
        options.update(raw_options)
    for key in ("mode", "sample_window_ms", "interval_ms", "count", "duration_ms"):
        if key in payload:
            options.setdefault(key, payload[key])

    allowed = {"mode", "sample_window_ms", "interval_ms", "count", "duration_ms"}
    unknown = sorted(set(options.keys()) - allowed)
    if unknown:
        raise RequestError(400, f"options has unknown key: {unknown[0]}")

    result: Dict[str, Any] = {}
    if "mode" in options:
        if options["mode"] not in ("request", "timed"):
            raise RequestError(400, "options.mode must be 'request' or 'timed'")
        result["mode"] = options["mode"]
    for key, minimum in (
        ("sample_window_ms", 0),
        ("count", 0),
        ("duration_ms", 0),
    ):
        if key in options:
            value = options[key]
            if not is_int(value) or value < minimum:
                raise RequestError(400, f"options.{key} must be an integer >= {minimum}")
            result[key] = value
    if "interval_ms" in options:
        value = options["interval_ms"]
        if not is_int(value) or value <= 0:
            raise RequestError(400, "options.interval_ms must be an integer > 0")
        result["interval_ms"] = value
    return result


def normalize_request(
    payload: Any,
    path_view: Optional[str],
    settings: ServerSettings,
) -> CollectRequest:
    if not isinstance(payload, dict):
        raise RequestError(400, "request body must be a JSON object")

    aliases = ("view", "command", "type", "kind")
    view_values = [payload[key] for key in aliases if key in payload]
    if path_view is not None:
        view_values.append(path_view)
    if not view_values:
        view = "facts"
    else:
        view = view_values[0]
        if not isinstance(view, str) or view not in VIEWS:
            raise RequestError(400, f"unknown view: {view!r}")
        if any(value != view for value in view_values[1:]):
            raise RequestError(400, "conflicting view values in request")

    known_keys = {
        "view",
        "command",
        "type",
        "kind",
        "parts",
        "include",
        "collectors",
        "version",
        "default_enabled",
        "_comment",
        "config",
        "facts_config",
        "static_config",
        "metrics",
        "metrics_config",
        "performance",
        "performance_config",
        "options",
        "mode",
        "sample_window_ms",
        "interval_ms",
        "count",
        "duration_ms",
    }
    unknown = sorted(set(payload.keys()) - known_keys)
    if unknown:
        raise RequestError(400, f"unknown request key: {unknown[0]}")

    supplied_static: Optional[Dict[str, Any]] = None
    supplied_metrics: Optional[Dict[str, Any]] = None

    # Also accept a config-file-shaped body, e.g.
    #   {"view":"facts","collectors":{"cpu_arch":{"isa_architecture":true}}}
    # with optional version/default_enabled at the top level.
    config_like = None
    if isinstance(payload.get("collectors"), dict):
        config_like = {
            "version": payload.get("version", VERSION),
            "default_enabled": payload.get("default_enabled", True),
            "collectors": payload["collectors"],
        }
        if "_comment" in payload:
            config_like["_comment"] = payload["_comment"]
    elif "version" in payload or "default_enabled" in payload:
        raise RequestError(
            400, "top-level version/default_enabled requires a collectors object"
        )

    static_candidates = []
    for key in ("facts_config", "static_config"):
        if key in payload:
            static_candidates.append(payload[key])
    if "config" in payload:
        if view in ("runtime", "runtime-traits"):
            supplied_metrics = payload["config"]
        else:
            static_candidates.append(payload["config"])
    if config_like is not None:
        if view in ("runtime", "runtime-traits"):
            if supplied_metrics is not None and supplied_metrics != config_like:
                raise RequestError(400, "conflicting metrics config values in request")
            supplied_metrics = config_like
        else:
            static_candidates.append(config_like)
    if static_candidates:
        if any(item != static_candidates[0] for item in static_candidates[1:]):
            raise RequestError(400, "conflicting static config values in request")
        supplied_static = validate_collection_config(static_candidates[0], "config")

    for key in ("metrics", "metrics_config"):
        if key in payload:
            candidate = validate_collection_config(payload[key], "metrics_config")
            if supplied_metrics is not None and candidate != supplied_metrics:
                raise RequestError(400, "conflicting metrics config values in request")
            supplied_metrics = candidate

    if view in ("runtime", "runtime-traits") and supplied_static is not None:
        raise RequestError(
            400,
            "config is not supported by runtime views; use metrics_config",
        )
    if view in ("facts", "traits", "topology") and supplied_metrics is not None:
        raise RequestError(400, "metrics_config is only supported by runtime views")

    supplied_performance: Optional[Dict[str, Any]] = None
    for key in ("performance", "performance_config"):
        if key in payload:
            candidate = validate_performance_config(payload[key])
            if supplied_performance is not None and candidate != supplied_performance:
                raise RequestError(400, "conflicting performance config values in request")
            supplied_performance = candidate

    options = _validate_options(payload)
    parts, overrides = _extract_parts(
        payload, view, supplied_static, supplied_metrics, settings
    )

    if view not in ("runtime", "runtime-traits", "complete-traits"):
        for key in ("sample_window_ms", "mode", "interval_ms", "count", "duration_ms"):
            if key in options:
                raise RequestError(
                    400,
                    f"options.{key} is only supported by runtime views",
                )

    if view in ("runtime-traits", "complete-traits"):
        if options.get("mode", "request") != "request":
            raise RequestError(400, f"options.mode is not supported by view '{view}'")
        for key in ("interval_ms", "count", "duration_ms"):
            if key in options:
                raise RequestError(400, f"options.{key} is not supported by view '{view}'")

    if supplied_performance is not None and view not in (
        "runtime",
        "runtime-traits",
        "complete-traits",
    ):
        raise RequestError(400, "performance config is only supported by runtime views")

    return CollectRequest(
        view=view,
        parts=parts,
        overrides=overrides,
        static_config=supplied_static,
        metrics_config=supplied_metrics,
        performance_config=supplied_performance,
        options=options,
    )
