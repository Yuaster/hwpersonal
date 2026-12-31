"""Execute the existing hwpersonal CLI for a normalized request."""

from __future__ import annotations

import json
import subprocess
import tempfile
from pathlib import Path
from typing import Any, Dict, Optional

from .config_builder import build_command
from .errors import RequestError
from .request import normalize_request
from .response import filter_result
from .settings import ServerSettings


def collect(
    payload: Any,
    settings: ServerSettings,
    path_view: Optional[str] = None,
) -> Dict[str, Any]:
    request = normalize_request(payload, path_view, settings)
    with tempfile.TemporaryDirectory(prefix="hwpersonal-http-") as temp_name:
        temp_dir = Path(temp_name)
        cmd = build_command(settings, request, temp_dir)
        try:
            completed = subprocess.run(
                cmd,
                cwd=str(settings.repo_root),
                capture_output=True,
                text=True,
                encoding="utf-8",
                errors="replace",
                timeout=settings.timeout,
                check=False,
            )
        except subprocess.TimeoutExpired as exc:
            raise RequestError(
                504, f"hwpersonal timed out after {settings.timeout:g}s"
            ) from exc
        except OSError as exc:
            raise RequestError(503, f"failed to execute hwpersonal: {exc}") from exc

        if completed.returncode != 0:
            detail = (completed.stderr or completed.stdout or "").strip()
            if completed.returncode in (1, 2, 3):
                raise RequestError(
                    400,
                    detail or f"hwpersonal exited with status {completed.returncode}",
                )
            raise RequestError(
                502,
                detail or f"hwpersonal exited with status {completed.returncode}",
            )

        try:
            result = json.loads(completed.stdout)
        except ValueError as exc:
            raise RequestError(500, f"hwpersonal returned invalid JSON: {exc}") from exc
        if not isinstance(result, dict):
            raise RequestError(500, "hwpersonal returned a non-object JSON result")
        return filter_result(result, request.view, request.parts)
