"""Command-line entry point for the hwpersonal HTTP service."""

from __future__ import annotations

import argparse
import os
from pathlib import Path
from typing import Optional, Sequence

from .constants import (
    DEFAULT_HOST,
    DEFAULT_PORT,
    DEFAULT_TIMEOUT_SECONDS,
    VERSION,
)
from .http_server import make_server
from .settings import ServerSettings


def build_parser() -> argparse.ArgumentParser:
    parser = argparse.ArgumentParser(
        description="HTTP service exposing hwpersonal on-demand collection"
    )
    default_repo_root = Path(__file__).resolve().parents[3]
    parser.add_argument(
        "--host",
        default=os.environ.get("HWPERSONAL_HTTP_HOST", DEFAULT_HOST),
        help=f"listen address (default: {DEFAULT_HOST})",
    )
    parser.add_argument(
        "--port",
        type=int,
        default=int(os.environ.get("HWPERSONAL_HTTP_PORT", DEFAULT_PORT)),
        help=f"listen port (default: {DEFAULT_PORT})",
    )
    parser.add_argument(
        "--binary",
        default=os.environ.get("HWPERSONAL_BIN"),
        help="path or command name of the hwpersonal CLI binary",
    )
    parser.add_argument(
        "--repo-root",
        type=Path,
        default=default_repo_root,
        help="hwpersonal repository root (for default configs and cwd)",
    )
    parser.add_argument(
        "--timeout",
        type=float,
        default=DEFAULT_TIMEOUT_SECONDS,
        help=f"subprocess timeout in seconds (default: {DEFAULT_TIMEOUT_SECONDS:g})",
    )
    parser.add_argument(
        "--version",
        action="version",
        version=f"hwpersonal-http {VERSION}",
    )
    return parser


def main(argv: Optional[Sequence[str]] = None) -> int:
    parser = build_parser()
    args = parser.parse_args(argv)

    repo_root = args.repo_root.resolve()
    if args.port < 0 or args.port > 65535:
        parser.error("--port must be between 0 and 65535")
    if args.timeout <= 0:
        parser.error("--timeout must be > 0")
    settings = ServerSettings(
        repo_root=repo_root,
        binary=args.binary,
        timeout=args.timeout,
    )
    server = make_server(args.host, args.port, settings)
    host, port = server.server_address[:2]
    print(
        f"hwpersonal-http {VERSION} listening on http://{host}:{port} "
        f"(repo_root={repo_root}, binary={settings.resolved_binary() or 'not found'})",
        flush=True,
    )
    try:
        server.serve_forever()
    except KeyboardInterrupt:
        print("\nshutting down", flush=True)
    finally:
        server.server_close()
    return 0
