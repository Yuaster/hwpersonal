#include "hwpersonal/traits_dispatch.hpp"

#include <string>

#include "hwpersonal/persistence.hpp"
#include "hwpersonal/utils/file_io.hpp"

namespace hwpersonal {

bool save_traits_layer_file(const TraitsLayer& traits,
                            const std::string& path,
                            std::string* error) {
  return utils::write_text_file(path, traits_to_json(traits), "traits file", error);
}

std::optional<TraitsLayer> load_traits_layer_file(const std::string& path,
                                                  std::string* error) {
  const auto root = utils::read_json_file(path, "traits file", error);
  if (!root) {
    return std::nullopt;
  }
  if (!root->is_object()) {
    if (error != nullptr) *error = "traits file root must be an object: " + path;
    return std::nullopt;
  }
  const auto version_it = root->find("version");
  const auto observed_it = root->find("observed_at");
  const auto facts_it = root->find("facts");
  const auto traits_it = root->find("traits");
  if (version_it == root->end() || !version_it->is_string() ||
      observed_it == root->end() || !observed_it->is_string() ||
      facts_it == root->end() || !facts_it->is_object() ||
      traits_it == root->end() || !traits_it->is_object()) {
    if (error != nullptr) {
      *error = "traits file requires string version/observed_at and object facts/traits: " +
               path;
    }
    return std::nullopt;
  }
  auto facts = parse_facts_object(*facts_it, version_it->get<std::string>(),
                                  observed_it->get<std::string>(), error);
  if (!facts) {
    return std::nullopt;
  }
  TraitsLayer layer;
  layer.version = version_it->get<std::string>();
  layer.observed_at = observed_it->get<std::string>();
  layer.source_facts = std::move(*facts);
  layer.data = *traits_it;
  return layer;
}

}  // namespace hwpersonal
