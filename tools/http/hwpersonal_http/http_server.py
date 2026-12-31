"""HTTP server and request handler for the hwpersonal service."""

from __future__ import annotations

import json
import sys
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from typing import Any, Optional, Tuple
from urllib.parse import urlsplit

from .constants import (
    MAX_REQUEST_BODY_BYTES,
    TRAIT_ONLY_PARTS,
    VERSION,
    VIEWS,
)
from .errors import RequestError
from .runner import collect
from .settings import ServerSettings


class HwPersonalRequestHandler(BaseHTTPRequestHandler):
    server_version = "hwpersonal-http/" + VERSION
    protocol_version = "HTTP/1.1"

    @property
    def settings(self) -> ServerSettings:
        return self.server.settings  # type: ignore[attr-defined]

    def _send_json(self, status: int, body: Any) -> None:
        data = json.dumps(body, ensure_ascii=False, separators=(",", ":")).encode(
            "utf-8"
        )
        self.send_response(status)
        self.send_header("Content-Type", "application/json; charset=utf-8")
        self.send_header("Content-Length", str(len(data)))
        self.send_header("Cache-Control", "no-store")
        self.send_header("Access-Control-Allow-Origin", "*")
        self.end_headers()
        self.wfile.write(data)

    def _send_error_json(self, status: int, message: str) -> None:
        self._send_json(status, {"error": {"message": message}})

    def log_message(self, format: str, *args: Any) -> None:
        sys.stderr.write(
            "%s - - [%s] %s\n"
            % (self.address_string(), self.log_date_time_string(), format % args)
        )

    def do_OPTIONS(self) -> None:
        self.send_response(204)
        self.send_header("Access-Control-Allow-Origin", "*")
        self.send_header("Access-Control-Allow-Methods", "GET, POST, OPTIONS")
        self.send_header("Access-Control-Allow-Headers", "Content-Type")
        self.send_header("Content-Length", "0")
        self.end_headers()

    def do_GET(self) -> None:
        path = urlsplit(self.path).path.rstrip("/") or "/"
        if path == "/health":
            self._send_json(
                200,
                {
                    "status": "ok",
                    "service": "hwpersonal-http",
                    "version": VERSION,
                    "binary": self.settings.resolved_binary(),
                },
            )
            return
        if path in ("/", "/collectors"):
            self._send_json(
                200,
                {
                    "service": "hwpersonal-http",
                    "version": VERSION,
                    "views": list(VIEWS),
                    "static_collectors": self.settings.static_names,
                    "runtime_collectors": self.settings.runtime_names,
                    "trait_only_parts": sorted(TRAIT_ONLY_PARTS),
                    "endpoints": {"collect": "POST /collect"},
                },
            )
            return
        self._send_error_json(404, f"unknown endpoint: {path}")

    def do_POST(self) -> None:
        path = urlsplit(self.path).path.rstrip("/") or "/"
        path_view: Optional[str] = None
        if path in ("/", "/collect", "/v1/collect"):
            path_view = None
        elif path.startswith("/") and path[1:] in VIEWS:
            path_view = path[1:]
        else:
            self._send_error_json(404, f"unknown endpoint: {path}")
            return

        raw_length = self.headers.get("Content-Length")
        if raw_length is None:
            self._send_error_json(411, "Content-Length is required")
            return
        try:
            length = int(raw_length)
        except ValueError:
            self._send_error_json(400, "invalid Content-Length")
            return
        if length < 0:
            self._send_error_json(400, "invalid Content-Length")
            return
        if length > MAX_REQUEST_BODY_BYTES:
            self._send_error_json(
                413, f"request body exceeds {MAX_REQUEST_BODY_BYTES} bytes"
            )
            return
        raw_body = self.rfile.read(length)
        try:
            payload = json.loads(raw_body.decode("utf-8"))
        except (UnicodeDecodeError, ValueError) as exc:
            self._send_error_json(400, f"invalid JSON request body: {exc}")
            return

        try:
            result = collect(payload, self.settings, path_view)
        except RequestError as exc:
            self._send_error_json(exc.status, exc.message)
            return
        except Exception as exc:  # pragma: no cover - defensive server boundary
            self.log_error("unexpected request failure: %r", exc)
            self._send_error_json(500, f"internal server error: {exc}")
            return
        self._send_json(200, result)


class HwPersonalHTTPServer(ThreadingHTTPServer):
    daemon_threads = True
    allow_reuse_address = True

    def __init__(
        self,
        server_address: Tuple[str, int],
        settings: ServerSettings,
    ) -> None:
        super().__init__(server_address, HwPersonalRequestHandler)
        self.settings = settings


def make_server(
    host: str,
    port: int,
    settings: ServerSettings,
) -> HwPersonalHTTPServer:
    return HwPersonalHTTPServer((host, port), settings)
