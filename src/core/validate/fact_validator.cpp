#include "hwpersonal/validate.hpp"

#include <set>

namespace hwpersonal {

std::vector<std::string> validate_fact_layer(const FactLayer& layer) {
  std::vector<std::string> errors;
  if (layer.version.empty()) {
    errors.push_back("fact layer version is empty");
  }

  std::set<std::string> paths;
  for (const Fact& fact : layer.facts) {
    if (fact.path.empty()) {
      errors.push_back("fact path is empty");
      continue;
    }
    const size_t dot = fact.path.find('.');
    if (dot == std::string::npos || dot == 0 || dot + 1 == fact.path.size()) {
      errors.push_back("fact path must be '<collector>.<metric>': " + fact.path);
    }
    if (!paths.insert(fact.path).second) {
      errors.push_back("duplicate fact path: " + fact.path);
    }
    if (fact.unit.empty()) {
      errors.push_back("fact has empty unit: " + fact.path);
    }
    if (fact.scope.empty()) {
      errors.push_back("fact has empty scope: " + fact.path);
    }
    if (fact.source.empty()) {
      errors.push_back("fact has empty source: " + fact.path);
    }
    if (fact.status == FactStatus::Ok && fact.value.is_null()) {
      errors.push_back("ok fact has null value: " + fact.path);
    }
  }
  return errors;
}

}  // namespace hwpersonal
