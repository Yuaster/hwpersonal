"""Runtime settings, default configs, and hwpersonal binary discovery."""

from __future__ import annotations

import json
import os
import shutil
from pathlib import Path
from typing import Any, Dict, List, Optional, Set

from .constants import DEFAULT_TIMEOUT_SECONDS, TRAIT_ONLY_PARTS


def load_json_file(path: Path) -> Optional[Dict[str, Any]]:
    try:
        with path.open("r", encoding="utf-8") as fh:
            value = json.load(fh)
    except (OSError, ValueError):
        return None
    return value if isinstance(value, dict) else None


class ServerSettings:
    def __init__(
        self,
        repo_root: Path,
        binary: Optional[str] = None,
        timeout: float = DEFAULT_TIMEOUT_SECONDS,
    ) -> None:
        self.repo_root = Path(repo_root)
        self.binary = binary or os.environ.get("HWPERSONAL_BIN") or ""
        self.timeout = timeout
        self.static_default = load_json_file(self.repo_root / "config" / "collectors.json")
        self.metrics_default = load_json_file(self.repo_root / "config" / "metrics.json")
        self.performance_default = load_json_file(
            self.repo_root / "config" / "performance.json"
        )
        self.static_names: List[str] = self._names_from_config(self.static_default)
        self.runtime_names: List[str] = self._names_from_config(self.metrics_default)
        self.static_name_set: Set[str] = set(self.static_names)
        self.runtime_name_set: Set[str] = set(self.runtime_names)

    @staticmethod
    def _names_from_config(config: Optional[Dict[str, Any]]) -> List[str]:
        if not isinstance(config, dict):
            return []
        collectors = config.get("collectors")
        if not isinstance(collectors, dict):
            return []
        return sorted(collectors.keys())

    def resolved_binary(self) -> Optional[str]:
        candidate = self.binary
        if candidate:
            if os.path.sep in candidate or (os.path.altsep and os.path.altsep in candidate):
                path = Path(candidate)
                if not path.is_absolute():
                    cwd_path = Path.cwd() / path
                    if cwd_path.is_file() and os.access(cwd_path, os.X_OK):
                        return str(cwd_path.resolve())
                    path = self.repo_root / path
                return str(path) if path.is_file() and os.access(path, os.X_OK) else None
            return shutil.which(candidate)
        for path in (
            self.repo_root / "build" / "release" / "hwpersonal",
            self.repo_root / "build" / "hwpersonal",
            self.repo_root / "hwpersonal",
        ):
            if path.is_file() and os.access(path, os.X_OK):
                return str(path)
        return shutil.which("hwpersonal")

    def view_known_parts(self, view: str) -> Set[str]:
        if view == "facts":
            return set(self.static_name_set)
        if view == "traits":
            return set(self.static_name_set) | set(TRAIT_ONLY_PARTS)
        if view in ("runtime", "runtime-traits"):
            return set(self.runtime_name_set)
        if view == "complete-traits":
            return (
                set(self.static_name_set)
                | set(self.runtime_name_set)
                | set(TRAIT_ONLY_PARTS)
            )
        if view == "topology":
            return set(self.static_name_set)
        return set()
