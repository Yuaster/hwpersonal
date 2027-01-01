#include "hwpersonal/runtime_dispatch.hpp"

#include <string>

#include "hwpersonal/persistence.hpp"
#include "hwpersonal/utils/file_io.hpp"

namespace hwpersonal {

std::string runtime_snapshot_to_json(const RuntimeFactSnapshot& snapshot) {
  const std::string observed_at =
      snapshot.observed_at.empty() ? utc_timestamp_now() : snapshot.observed_at;
  JsonValue root = JsonValue::object();
  root["version"] = snapshot.version;
  root["mode"] = snapshot.mode;
  root["sample_window_ms"] = snapshot.sample_window_ms;
  root["observed_at"] = observed_at;
  root["facts"] =
      fact_layer_to_json_facts(snapshot.facts, observed_at);
  return root.dump(2) + "\n";
}

bool save_runtime_snapshot_file(const RuntimeFactSnapshot& snapshot,
                                const std::string& path,
                                std::string* error) {
  return utils::write_text_file(path, runtime_snapshot_to_json(snapshot),
                                "runtime snapshot file", error);
}

std::optional<RuntimeFactSnapshot> load_runtime_snapshot_file(
    const std::string& path, std::string* error) {
  const auto root = utils::read_json_file(path, "runtime snapshot file", error);
  if (!root) {
    return std::nullopt;
  }
  if (!root->is_object()) {
    if (error != nullptr) *error = "runtime snapshot root must be an object: " + path;
    return std::nullopt;
  }
  const auto version_it = root->find("version");
  const auto mode_it = root->find("mode");
  const auto window_it = root->find("sample_window_ms");
  const auto observed_it = root->find("observed_at");
  const auto facts_it = root->find("facts");
  if (version_it == root->end() || !version_it->is_string() ||
      mode_it == root->end() || !mode_it->is_string() ||
      window_it == root->end() || !window_it->is_number_integer() ||
      window_it->get<long long>() < 0 ||
      observed_it == root->end() || !observed_it->is_string() ||
      facts_it == root->end() || !facts_it->is_object()) {
    if (error != nullptr) {
      *error = "runtime snapshot requires version/mode/observed_at strings, "
               "non-negative sample_window_ms and object facts: " + path;
    }
    return std::nullopt;
  }
  auto facts = parse_facts_object(*facts_it, version_it->get<std::string>(),
                                  observed_it->get<std::string>(), error);
  if (!facts) {
    return std::nullopt;
  }
  RuntimeFactSnapshot snapshot;
  snapshot.version = version_it->get<std::string>();
  snapshot.mode = mode_it->get<std::string>();
  snapshot.sample_window_ms = window_it->get<long long>();
  snapshot.observed_at = observed_it->get<std::string>();
  snapshot.facts = std::move(*facts);
  snapshot.json = runtime_snapshot_to_json(snapshot);
  return snapshot;
}

}  // namespace hwpersonal
