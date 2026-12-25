#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

namespace hwpersonal {

enum class FactStatus {
  Ok,
  NotAvailable,
  Unsupported,
  PermissionDenied,
  Error,
};

const char* fact_status_name(FactStatus status);

using JsonValue = nlohmann::json;

struct Fact {
  std::string path;  // "<collector>.<metric>"
  JsonValue value = nullptr;
  std::string unit;
  FactStatus status = FactStatus::Ok;
  std::string scope = "host";
  std::string source;
};

using FactList = std::vector<Fact>;

// In-memory fact-layer object consumed by later traits aggregation.
struct FactLayer {
  std::string version = "0.1";
  std::string observed_at;
  FactList facts;

  bool empty() const { return facts.empty(); }
  size_t size() const { return facts.size(); }
  const Fact* find(const std::string& path) const;
  std::vector<std::string> collector_names() const;
};

void add_fact(FactList& facts,
              const std::string& collector,
              const std::string& metric,
              JsonValue value,
              const std::string& unit,
              FactStatus status,
              const std::string& source,
              const std::string& scope = "host");

std::string utc_timestamp_now();

// Builds the JSON "facts" object projection shared by facts/traits output.
JsonValue fact_layer_to_json_facts(const FactLayer& layer, const std::string& observed_at);

// Serializes a fact-layer object or a raw fact list to JSON.
std::string facts_to_json(const FactLayer& layer);
std::string facts_to_json(const FactList& facts, const std::string& version = "0.1");

}  // namespace hwpersonal
