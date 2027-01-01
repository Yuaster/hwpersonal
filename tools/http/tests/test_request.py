import unittest
from pathlib import Path

from hwpersonal_http.errors import RequestError
from hwpersonal_http.request import normalize_request
from hwpersonal_http.settings import ServerSettings

REPO_ROOT = Path(__file__).resolve().parents[3]


class RequestNormalizationTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls) -> None:
        cls.settings = ServerSettings(REPO_ROOT, binary="hwpersonal")

    def test_parts_list_for_facts(self) -> None:
        request = normalize_request(
            {"view": "facts", "parts": ["cpu_arch", "disk_devices"]},
            None,
            self.settings,
        )
        self.assertEqual(request.view, "facts")
        self.assertEqual(request.parts, ["cpu_arch", "disk_devices"])
        self.assertEqual(request.overrides, {})

    def test_parts_object_metric_override(self) -> None:
        request = normalize_request(
            {
                "view": "facts",
                "parts": {"cpu_arch": {"isa_architecture": True}},
            },
            None,
            self.settings,
        )
        self.assertEqual(request.parts, ["cpu_arch"])
        self.assertEqual(request.overrides, {"cpu_arch": {"isa_architecture": True}})

    def test_config_like_body_derives_parts(self) -> None:
        request = normalize_request(
            {
                "_comment": ["配置说明", "应被 HTTP 服务忽略"],
                "version": "0.1",
                "default_enabled": False,
                "collectors": {"cpu_arch": {"bit_width": True}},
            },
            None,
            self.settings,
        )
        self.assertEqual(request.view, "facts")
        self.assertEqual(request.parts, ["cpu_arch"])
        self.assertIsNotNone(request.static_config)
        self.assertFalse(request.static_config["default_enabled"])

    def test_path_view_conflict_rejected(self) -> None:
        with self.assertRaises(RequestError) as ctx:
            normalize_request({"view": "traits", "parts": ["cpu_arch"]}, "facts", self.settings)
        self.assertEqual(ctx.exception.status, 400)

    def test_unknown_part_rejected(self) -> None:
        with self.assertRaises(RequestError) as ctx:
            normalize_request(
                {"view": "facts", "parts": ["does_not_exist"]},
                None,
                self.settings,
            )
        self.assertEqual(ctx.exception.status, 400)

    def test_runtime_options_rejected_for_facts(self) -> None:
        with self.assertRaises(RequestError):
            normalize_request(
                {
                    "view": "facts",
                    "parts": ["cpu_arch"],
                    "options": {"sample_window_ms": 10},
                },
                None,
                self.settings,
            )

    def test_complete_traits_accepts_both_configs(self) -> None:
        request = normalize_request(
            {
                "view": "complete-traits",
                "facts_config": {
                    "version": "0.1",
                    "default_enabled": False,
                    "collectors": {"cpu_arch": {"bit_width": True}},
                },
                "metrics_config": {
                    "version": "0.1",
                    "default_enabled": False,
                    "collectors": {"memory_capacity_runtime": {"meminfo": True}},
                },
            },
            None,
            self.settings,
        )
        self.assertEqual(request.parts, ["cpu_arch", "memory_capacity_runtime"])
        self.assertIsNotNone(request.static_config)
        self.assertIsNotNone(request.metrics_config)


if __name__ == "__main__":
    unittest.main()
