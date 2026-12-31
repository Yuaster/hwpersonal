#include "hwpersonal/fact.hpp"

#include <algorithm>
#include <ctime>
#include <iomanip>
#include <set>
#include <sstream>
#include <utility>

namespace hwpersonal {

const char* fact_status_name(FactStatus status) {
  switch (status) {
    case FactStatus::Ok:
      return "ok";
    case FactStatus::NotAvailable:
      return "n/a";
    case FactStatus::Unsupported:
      return "unsupported";
    case FactStatus::PermissionDenied:
      return "permission_denied";
    case FactStatus::Error:
      return "error";
  }
  return "error";
}

const Fact* FactLayer::find(const std::string& path) const {
  const auto it = std::find_if(facts.begin(), facts.end(),
                               [&](const Fact& fact) { return fact.path == path; });
  return it == facts.end() ? nullptr : &*it;
}

std::vector<std::string> FactLayer::collector_names() const {
  std::set<std::string> names;
  for (const Fact& fact : facts) {
    const size_t dot = fact.path.find('.');
    names.insert(dot == std::string::npos ? fact.path : fact.path.substr(0, dot));
  }
  return {names.begin(), names.end()};
}

void add_fact(FactList& facts,
              const std::string& collector,
              const std::string& metric,
              JsonValue value,
              const std::string& unit,
              FactStatus status,
              const std::string& source,
              const std::string& scope) {
  Fact fact;
  fact.path = collector + "." + metric;
  fact.value = std::move(value);
  fact.unit = unit;
  fact.status = status;
  fact.scope = scope;
  fact.source = source;
  facts.push_back(std::move(fact));
}

std::string utc_timestamp_now() {
  const std::time_t now = std::time(nullptr);
  std::tm tm{};
#if defined(_WIN32)
  gmtime_s(&tm, &now);
#else
  gmtime_r(&now, &tm);
#endif
  std::ostringstream out;
  out << std::put_time(&tm, "%Y-%m-%dT%H:%M:%SZ");
  return out.str();
}

}  // namespace hwpersonal
