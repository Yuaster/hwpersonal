#include "hwpersonal/traits_parts.hpp"

#include <algorithm>
#include <limits>

namespace hwpersonal::traits {

void append_disk_health_runtime(const FactLayer& facts, JsonValue& out) {
  const auto* health = trait_fact_value(facts, "disk_health_runtime.disk_health");
  if (health == nullptr || !health->is_object() || health->empty()) return;

  int device_count = 0;
  int available_count = 0;
  int smart_failed_count = 0;
  int low_spare_count = 0;
  double max_temperature = 0.0;
  double max_percentage_used = 0.0;
  double total_media_errors = 0.0;
  double max_power_on_hours = 0.0;
  bool has_temperature = false;
  bool has_percentage_used = false;
  bool has_media_errors = false;
  bool has_power_on_hours = false;

  for (auto it = health->begin(); it != health->end(); ++it) {
    if (!it.value().is_object()) continue;
    ++device_count;
    const auto& row = it.value();
    if (const auto available = row.find("available");
        available != row.end() && available->is_boolean() &&
        available->get<bool>()) {
      ++available_count;
    }
    if (const auto passed = row.find("smart_passed");
        passed != row.end() && passed->is_boolean() && !passed->get<bool>()) {
      ++smart_failed_count;
    }
    if (const auto temp = row.find("temperature_celsius");
        temp != row.end() && temp->is_number()) {
      const double value = temp->get<double>();
      max_temperature = has_temperature ? std::max(max_temperature, value) : value;
      has_temperature = true;
    }
    if (const auto used = row.find("percentage_used");
        used != row.end() && used->is_number()) {
      const double value = used->get<double>();
      max_percentage_used = has_percentage_used ? std::max(max_percentage_used, value) : value;
      has_percentage_used = true;
    }
    if (const auto spare = row.find("available_spare_percent");
        spare != row.end() && spare->is_number()) {
      const auto threshold = row.find("available_spare_threshold_percent");
      if (threshold != row.end() && threshold->is_number() &&
          spare->get<double>() < threshold->get<double>()) {
        ++low_spare_count;
      }
    }
    if (const auto errors = row.find("media_errors");
        errors != row.end() && errors->is_number()) {
      total_media_errors += errors->get<double>();
      has_media_errors = true;
    }
    if (const auto hours = row.find("power_on_hours");
        hours != row.end() && hours->is_number()) {
      const double value = hours->get<double>();
      max_power_on_hours = has_power_on_hours ? std::max(max_power_on_hours, value) : value;
      has_power_on_hours = true;
    }
  }

  JsonValue summary = JsonValue::object();
  summary["device_count"] = device_count;
  summary["available_count"] = available_count;
  summary["smart_failed_count"] = smart_failed_count;
  summary["low_spare_count"] = low_spare_count;
  if (has_temperature) summary["max_temperature_celsius"] = max_temperature;
  if (has_percentage_used) summary["max_percentage_used"] = max_percentage_used;
  if (has_media_errors) summary["total_media_errors"] = total_media_errors;
  if (has_power_on_hours) summary["max_power_on_hours"] = max_power_on_hours;
  out["disk_health_runtime"] = std::move(summary);
}

}  // namespace hwpersonal::traits
