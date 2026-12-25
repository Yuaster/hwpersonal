#include "hwpersonal/utils/json_helpers.hpp"

namespace hwpersonal {

JsonValue int_vector_to_json(const std::vector<int>& values) {
  JsonValue array = JsonValue::array();
  for (int value : values) {
    array.push_back(value);
  }
  return array;
}

}  // namespace hwpersonal
