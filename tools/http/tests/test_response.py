import unittest

from hwpersonal_http.response import filter_result


class ResponseFilterTest(unittest.TestCase):
    def test_facts_only_keeps_requested_collectors(self) -> None:
        result = {
            "version": "0.1",
            "observed_at": "now",
            "facts": {
                "cpu_arch": {"bit_width": {"value": 64}},
                "disk_devices": {"device_count": {"value": 1}},
                "numa": {"numa_node_count": {"value": 1}},
            },
        }
        filtered = filter_result(result, "facts", ["cpu_arch", "disk_devices"])
        self.assertEqual(set(filtered["facts"]), {"cpu_arch", "disk_devices"})
        self.assertEqual(filtered["observed_at"], "now")

    def test_traits_filters_both_facts_and_traits(self) -> None:
        result = {
            "facts": {"cpu_arch": {}, "numa": {}},
            "traits": {"cpu_arch": {}, "cpu_capability": {}, "numa": {}},
        }
        filtered = filter_result(result, "traits", ["cpu_arch", "cpu_capability"])
        self.assertEqual(set(filtered["facts"]), {"cpu_arch"})
        self.assertEqual(set(filtered["traits"]), {"cpu_arch", "cpu_capability"})

    def test_complete_traits_filters_runtime_facts(self) -> None:
        result = {
            "facts": {"cpu_arch": {}, "numa": {}},
            "runtime": {
                "mode": "request",
                "facts": {"memory_capacity_runtime": {}, "cpu_quota_runtime": {}},
            },
            "traits": {"cpu_arch": {}, "memory_capacity_runtime": {}},
        }
        filtered = filter_result(result, "complete-traits", ["cpu_arch", "memory_capacity_runtime"])
        self.assertEqual(set(filtered["facts"]), {"cpu_arch"})
        self.assertEqual(set(filtered["runtime"]["facts"]), {"memory_capacity_runtime"})
        self.assertEqual(set(filtered["traits"]), {"cpu_arch", "memory_capacity_runtime"})
        self.assertEqual(filtered["runtime"]["mode"], "request")

    def test_timed_runtime_filters_each_sample(self) -> None:
        result = {
            "mode": "timed",
            "sample_count": 2,
            "samples": [
                {"facts": {"cpu_quota_runtime": {}, "memory_capacity_runtime": {}}},
                {"facts": {"cpu_quota_runtime": {}, "memory_capacity_runtime": {}}},
            ],
        }
        filtered = filter_result(result, "runtime", ["memory_capacity_runtime"])
        self.assertEqual(filtered["sample_count"], 2)
        for sample in filtered["samples"]:
            self.assertEqual(set(sample["facts"]), {"memory_capacity_runtime"})

    def test_topology_tree_is_not_key_filtered(self) -> None:
        result = {"topology": {"type": "Machine", "children": []}}
        filtered = filter_result(result, "topology", ["cpu_arch"])
        self.assertEqual(filtered, result)


if __name__ == "__main__":
    unittest.main()
