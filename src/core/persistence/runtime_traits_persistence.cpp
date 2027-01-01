#include "hwpersonal/runtime_traits_dispatch.hpp"

#include <string>

#include "hwpersonal/persistence.hpp"
#include "hwpersonal/utils/file_io.hpp"

namespace hwpersonal {

std::string runtime_traits_to_json(const RuntimeTraitsLayer& traits) {
  const std::string observed_at =
      traits.observed_at.empty() ? utc_timestamp_now() : traits.observed_at;
  JsonValue root = JsonValue::object();
  root["version"] = traits.version;
  root["mode"] = traits.mode;
  root["sample_window_ms"] = traits.sample_window_ms;
  root["observed_at"] = observed_at;
  root["facts"] = fact_layer_to_json_facts(traits.source_facts, observed_at);
  root["traits"] = traits.data;
  return root.dump(2) + "\n";
}

bool save_runtime_traits_layer_file(const RuntimeTraitsLayer& traits,
                                    const std::string& path,
                                    std::string* error) {
  return utils::write_text_file(path, runtime_traits_to_json(traits),
                                "runtime traits file", error);
}

std::optional<RuntimeTraitsLayer> load_runtime_traits_layer_file(
    const std::string& path, std::string* error) {
  const auto root = utils::read_json_file(path, "runtime traits file", error);
  if (!root) {
    return std::nullopt;
  }
  if (!root->is_object()) {
    if (error != nullptr) *error = "runtime traits root must be an object: " + path;
    return std::nullopt;
  }
  const auto version_it = root->find("version");
  const auto mode_it = root->find("mode");
  const auto window_it = root->find("sample_window_ms");
  const auto observed_it = root->find("observed_at");
  const auto facts_it = root->find("facts");
  const auto traits_it = root->find("traits");
  if (version_it == root->end() || !version_it->is_string() ||
      mode_it == root->end() || !mode_it->is_string() ||
      window_it == root->end() || !window_it->is_number_integer() ||
      window_it->get<long long>() < 0 ||
      observed_it == root->end() || !observed_it->is_string() ||
      facts_it == root->end() || !facts_it->is_object() ||
      traits_it == root->end() || !traits_it->is_object()) {
    if (error != nullptr) {
      *error = "runtime traits file requires version/mode/observed_at strings, "
               "non-negative sample_window_ms and object facts/traits: " + path;
    }
    return std::nullopt;
  }
  auto facts = parse_facts_object(*facts_it, version_it->get<std::string>(),
                                  observed_it->get<std::string>(), error);
  if (!facts) {
    return std::nullopt;
  }
  RuntimeTraitsLayer layer;
  layer.version = version_it->get<std::string>();
  layer.mode = mode_it->get<std::string>();
  layer.sample_window_ms = window_it->get<long long>();
  layer.observed_at = observed_it->get<std::string>();
  layer.source_facts = std::move(*facts);
  layer.data = *traits_it;
  return layer;
}

}  // namespace hwpersonal
