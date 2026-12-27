#include "hwpersonal/persistence.hpp"

#include <string>

#include <nlohmann/json.hpp>

#include "hwpersonal/utils/file_io.hpp"

namespace hwpersonal {
namespace {

bool set_error(std::string* error, const std::string& message) {
  if (error != nullptr) {
    *error = message;
  }
  return false;
}

std::optional<FactStatus> parse_status(const std::string& value) {
  if (value == "ok") return FactStatus::Ok;
  if (value == "n/a") return FactStatus::NotAvailable;
  if (value == "unsupported") return FactStatus::Unsupported;
  if (value == "permission_denied") return FactStatus::PermissionDenied;
  if (value == "error") return FactStatus::Error;
  return std::nullopt;
}

}  // namespace

bool save_fact_layer_file(const FactLayer& layer,
                          const std::string& path,
                          std::string* error) {
  return utils::write_text_file(path, facts_to_json(layer), "fact file", error);
}

std::optional<FactLayer> parse_facts_object(const JsonValue& facts,
                                            const std::string& version,
                                            const std::string& observed_at,
                                            std::string* error) {
  if (!facts.is_object()) {
    set_error(error, "facts must be an object");
    return std::nullopt;
  }
  FactLayer layer;
  layer.version = version;
  layer.observed_at = observed_at;
  for (auto collector_it = facts.begin(); collector_it != facts.end(); ++collector_it) {
    if (!collector_it.value().is_object()) {
      set_error(error, "collector entry must be an object: " + collector_it.key());
      return std::nullopt;
    }
    for (auto metric_it = collector_it.value().begin();
         metric_it != collector_it.value().end(); ++metric_it) {
      const auto& entry = metric_it.value();
      if (!entry.is_object()) {
        set_error(error, "fact entry must be an object: " + collector_it.key() + "." +
                             metric_it.key());
        return std::nullopt;
      }
      const auto value_it = entry.find("value");
      const auto unit_it = entry.find("unit");
      const auto status_it = entry.find("status");
      const auto scope_it = entry.find("scope");
      const auto source_it = entry.find("source");
      if (value_it == entry.end() || unit_it == entry.end() || !unit_it->is_string() ||
          status_it == entry.end() || !status_it->is_string() ||
          scope_it == entry.end() || !scope_it->is_string() ||
          source_it == entry.end() || !source_it->is_string()) {
        set_error(error, "fact entry is missing required fields: " + collector_it.key() + "." +
                             metric_it.key());
        return std::nullopt;
      }
      const auto status = parse_status(status_it->get<std::string>());
      if (!status) {
        set_error(error, "unknown fact status '" + status_it->get<std::string>() + "' in " +
                             collector_it.key() + "." + metric_it.key());
        return std::nullopt;
      }

      Fact fact;
      fact.path = collector_it.key() + "." + metric_it.key();
      fact.value = *value_it;
      fact.unit = unit_it->get<std::string>();
      fact.status = *status;
      fact.scope = scope_it->get<std::string>();
      fact.source = source_it->get<std::string>();
      layer.facts.push_back(std::move(fact));
    }
  }
  return layer;
}

std::optional<FactLayer> parse_fact_layer_json(const JsonValue& root,
                                               std::string* error) {
  if (!root.is_object()) {
    set_error(error, "fact file root must be an object");
    return std::nullopt;
  }
  const auto version_it = root.find("version");
  const auto observed_it = root.find("observed_at");
  const auto facts_it = root.find("facts");
  if (version_it == root.end() || !version_it->is_string() ||
      observed_it == root.end() || !observed_it->is_string() ||
      facts_it == root.end() || !facts_it->is_object()) {
    set_error(error, "fact file requires string version/observed_at and object facts");
    return std::nullopt;
  }
  return parse_facts_object(*facts_it, version_it->get<std::string>(),
                            observed_it->get<std::string>(), error);
}

std::optional<FactLayer> load_fact_layer_file(const std::string& path, std::string* error) {
  const auto root = utils::read_json_file(path, "fact file", error);
  if (!root) {
    return std::nullopt;
  }
  return parse_fact_layer_json(*root, error);
}

}  // namespace hwpersonal
