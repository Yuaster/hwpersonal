import json
import threading
import unittest
import urllib.error
import urllib.request
from pathlib import Path
from typing import Any, Optional, Tuple

from hwpersonal_http.http_server import make_server
from hwpersonal_http.settings import ServerSettings

REPO_ROOT = Path(__file__).resolve().parents[3]
BINARY = REPO_ROOT / "build" / "release" / "hwpersonal"


@unittest.skipUnless(BINARY.is_file(), "hwpersonal binary is not built")
class HttpIntegrationTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls) -> None:
        settings = ServerSettings(REPO_ROOT, binary=str(BINARY), timeout=60)
        cls.httpd = make_server("127.0.0.1", 0, settings)
        cls.port = cls.httpd.server_address[1]
        cls.thread = threading.Thread(target=cls.httpd.serve_forever, daemon=True)
        cls.thread.start()

    @classmethod
    def tearDownClass(cls) -> None:
        cls.httpd.shutdown()
        cls.httpd.server_close()

    def request(
        self,
        method: str,
        path: str,
        payload: Optional[Any] = None,
    ) -> Tuple[int, Any]:
        data = None
        headers = {}
        if payload is not None:
            data = json.dumps(payload).encode("utf-8")
            headers["Content-Type"] = "application/json"
        req = urllib.request.Request(
            f"http://127.0.0.1:{self.port}{path}",
            data=data,
            headers=headers,
            method=method,
        )
        try:
            with urllib.request.urlopen(req, timeout=60) as resp:
                return resp.status, json.loads(resp.read())
        except urllib.error.HTTPError as exc:
            try:
                return exc.code, json.loads(exc.read())
            finally:
                exc.close()

    def test_health_and_collectors(self) -> None:
        status, body = self.request("GET", "/health")
        self.assertEqual(status, 200)
        self.assertEqual(body["status"], "ok")
        status, body = self.request("GET", "/collectors")
        self.assertEqual(status, 200)
        self.assertIn("cpu_arch", body["static_collectors"])
        self.assertIn("memory_capacity_runtime", body["runtime_collectors"])

    def test_facts_filtering(self) -> None:
        status, body = self.request(
            "POST",
            "/collect",
            {"view": "facts", "parts": ["cpu_arch", "disk_devices"]},
        )
        self.assertEqual(status, 200, body)
        self.assertEqual(set(body["facts"]), {"cpu_arch", "disk_devices"})

    def test_metric_override_and_config_like_body(self) -> None:
        status, body = self.request(
            "POST",
            "/facts",
            {"parts": {"cpu_arch": {"isa_architecture": True}}},
        )
        self.assertEqual(status, 200, body)
        self.assertEqual(set(body["facts"]["cpu_arch"]), {"isa_architecture"})
        status, body = self.request(
            "POST",
            "/facts",
            {
                "version": "0.1",
                "default_enabled": False,
                "collectors": {"cpu_arch": {"bit_width": True}},
            },
        )
        self.assertEqual(status, 200, body)
        self.assertEqual(set(body["facts"]["cpu_arch"]), {"bit_width"})

    def test_traits_with_trait_only_part(self) -> None:
        status, body = self.request(
            "POST",
            "/collect",
            {"view": "traits", "parts": ["cpu_arch", "cpu_capability"]},
        )
        self.assertEqual(status, 200, body)
        self.assertEqual(set(body["facts"]), {"cpu_arch"})
        self.assertEqual(set(body["traits"]), {"cpu_arch", "cpu_capability"})

    def test_runtime_filtering(self) -> None:
        status, body = self.request(
            "POST",
            "/collect",
            {
                "view": "runtime",
                "parts": ["memory_capacity_runtime"],
                "options": {"sample_window_ms": 10},
            },
        )
        self.assertEqual(status, 200, body)
        self.assertEqual(set(body["facts"]), {"memory_capacity_runtime"})
        self.assertEqual(body["sample_window_ms"], 10)

    def test_complete_traits_filtering(self) -> None:
        status, body = self.request(
            "POST",
            "/collect",
            {
                "view": "complete-traits",
                "parts": ["cpu_arch", "memory_capacity_runtime"],
                "options": {"sample_window_ms": 10},
            },
        )
        self.assertEqual(status, 200, body)
        self.assertEqual(set(body["facts"]), {"cpu_arch"})
        self.assertEqual(set(body["runtime"]["facts"]), {"memory_capacity_runtime"})
        self.assertEqual(set(body["traits"]), {"cpu_arch", "memory_capacity_runtime"})

    def test_invalid_part_is_400(self) -> None:
        status, body = self.request(
            "POST",
            "/collect",
            {"view": "facts", "parts": ["does_not_exist"]},
        )
        self.assertEqual(status, 400)
        self.assertIn("error", body)


if __name__ == "__main__":
    unittest.main()
