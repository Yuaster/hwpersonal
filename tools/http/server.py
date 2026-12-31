#!/usr/bin/env python3
"""Compatibility launcher for the hwpersonal HTTP service.

The implementation lives in the ``hwpersonal_http`` package. Prefer:

    python3 -m hwpersonal_http

from this directory, or use this launcher from the repository root:

    python3 tools/http/server.py
"""

from pathlib import Path
import sys

sys.path.insert(0, str(Path(__file__).resolve().parent))

from hwpersonal_http.cli import main  # noqa: E402


if __name__ == "__main__":
    raise SystemExit(main())
