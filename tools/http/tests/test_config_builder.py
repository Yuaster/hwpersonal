import json
import tempfile
import unittest
from pathlib import Path

from hwpersonal_http.config_builder import build_command
from hwpersonal_http.request import normalize_request
from hwpersonal_http.settings import ServerSettings

REPO_ROOT = Path(__file__).resolve().parents[3]


class ConfigBuilderTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls) -> None:
        cls.settings = ServerSettings(
            REPO_ROOT,
            binary=str(REPO_ROOT / "build" / "release" / "hwpersonal"),
            timeout=30,
        )

    def test_facts_command_restricts_config_and_collectors(self) -> None:
        request = normalize_request(
            {"view": "facts", "parts": ["cpu_arch", "disk_devices"]},
            None,
            self.settings,
        )
        with tempfile.TemporaryDirectory() as temp_name:
            temp_dir = Path(temp_name)
            cmd = build_command(self.settings, request, temp_dir)
            config_path = temp_dir / "collectors.json"
            self.assertTrue(config_path.is_file())
            self.assertIn("--config", cmd)
            self.assertIn("cpu_arch", cmd)
            self.assertIn("disk_devices", cmd)
            config = json.loads(config_path.read_text(encoding="utf-8"))
            self.assertFalse(config["default_enabled"])
            self.assertEqual(set(config["collectors"]), {"cpu_arch", "disk_devices"})

    def test_parts_metric_override_becomes_exact_collector_map(self) -> None:
        request = normalize_request(
            {
                "view": "facts",
                "parts": {"cpu_arch": {"isa_architecture": True}},
            },
            None,
            self.settings,
        )
        with tempfile.TemporaryDirectory() as temp_name:
            temp_dir = Path(temp_name)
            build_command(self.settings, request, temp_dir)
            config = json.loads((temp_dir / "collectors.json").read_text(encoding="utf-8"))
            self.assertEqual(config["collectors"]["cpu_arch"], {"isa_architecture": True})

    def test_supplied_default_enabled_semantics_preserved(self) -> None:
        request = normalize_request(
            {
                "view": "facts",
                "parts": ["cpu_arch"],
                "config": {
                    "version": "0.1",
                    "default_enabled": True,
                    "collectors": {"cpu_arch": {"bit_width": True}},
                },
            },
            None,
            self.settings,
        )
        with tempfile.TemporaryDirectory() as temp_name:
            temp_dir = Path(temp_name)
            build_command(self.settings, request, temp_dir)
            config = json.loads((temp_dir / "collectors.json").read_text(encoding="utf-8"))
            self.assertFalse(config["default_enabled"])
            self.assertTrue(config["collectors"]["cpu_arch"]["bit_width"])
            self.assertTrue(config["collectors"]["cpu_arch"]["isa_architecture"])

    def test_complete_traits_uses_both_config_paths(self) -> None:
        request = normalize_request(
            {
                "view": "complete-traits",
                "parts": ["cpu_arch", "memory_capacity_runtime"],
            },
            None,
            self.settings,
        )
        with tempfile.TemporaryDirectory() as temp_name:
            temp_dir = Path(temp_name)
            cmd = build_command(self.settings, request, temp_dir)
            self.assertIn("--config", cmd)
            self.assertIn("--metrics-config", cmd)
            static_config = json.loads((temp_dir / "collectors.json").read_text(encoding="utf-8"))
            metrics_config = json.loads((temp_dir / "metrics.json").read_text(encoding="utf-8"))
            self.assertEqual(set(static_config["collectors"]), {"cpu_arch"})
            self.assertEqual(set(metrics_config["collectors"]), {"memory_capacity_runtime"})


if __name__ == "__main__":
    unittest.main()
