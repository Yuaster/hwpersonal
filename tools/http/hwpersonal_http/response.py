"""Response filtering helpers for requested hardware parts."""

from __future__ import annotations

import copy
from typing import Any, Dict, Sequence


def _filter_section(section: Any, parts: set) -> Any:
    if not isinstance(section, dict):
        return section
    return {key: value for key, value in section.items() if key in parts}


def filter_result(result: Dict[str, Any], view: str, parts: Sequence[str]) -> Dict[str, Any]:
    """Keep only requested hardware sections in the CLI output."""
    if view == "topology":
        # Topology is a tree rather than collector-keyed sections. The
        # selected static collectors are already restricted through the
        # generated config; leave the resulting tree intact.
        return result

    wanted = set(parts)
    filtered = copy.deepcopy(result)
    if isinstance(filtered.get("facts"), dict):
        filtered["facts"] = _filter_section(filtered["facts"], wanted)
    if isinstance(filtered.get("traits"), dict):
        filtered["traits"] = _filter_section(filtered["traits"], wanted)
    if isinstance(filtered.get("runtime"), dict):
        runtime = filtered["runtime"]
        if isinstance(runtime.get("facts"), dict):
            runtime["facts"] = _filter_section(runtime["facts"], wanted)
    if isinstance(filtered.get("samples"), list):
        filtered["samples"] = [
            filter_result(sample, view, parts) if isinstance(sample, dict) else sample
            for sample in filtered["samples"]
        ]
    return filtered
