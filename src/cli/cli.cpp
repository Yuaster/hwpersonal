#include "hwpersonal/cli.hpp"

#include <fstream>
#include <iostream>
#include <string>
#include <utility>
#include <vector>

#include "hwpersonal/collectors.hpp"
#include "hwpersonal/config.hpp"
#include "hwpersonal/dispatch.hpp"
#include "hwpersonal/persistence.hpp"
#include "hwpersonal/traits_dispatch.hpp"

#ifndef HWPERSONAL_VERSION
#define HWPERSONAL_VERSION "0.1.0"
#endif

namespace hwpersonal {
namespace {

void print_usage(std::ostream& out) {
  out << "Usage:\n"
      << "  hwpersonal [facts] [--config PATH] [--collector NAME]... [--output PATH]\n"
      << "  hwpersonal traits [--config PATH] [--facts-file PATH] [--output PATH]\n"
      << "  hwpersonal list-collectors\n"
      << "  hwpersonal --list-collectors\n"
      << "  hwpersonal --version\n"
      << "  hwpersonal --help\n";
}

}  // namespace

int run_cli(int argc, char** argv) {
  std::string command = "facts";
  bool command_explicit = false;
  std::string config_path = "config/collectors.json";
  std::string facts_file_path;
  std::vector<std::string> selected_collectors;
  std::string output_path;
  bool list_collectors = false;

  for (int i = 1; i < argc; ++i) {
    const std::string arg = argv[i];
    if (arg == "facts" && !command_explicit) {
      command = "facts";
      command_explicit = true;
    } else if (arg == "traits" && !command_explicit) {
      command = "traits";
      command_explicit = true;
    } else if ((arg == "list-collectors" || arg == "list") && !command_explicit) {
      list_collectors = true;
      command_explicit = true;
    } else if (arg == "--config") {
      if (i + 1 >= argc) {
        std::cerr << "Missing value for --config\n";
        print_usage(std::cerr);
        return 2;
      }
      config_path = argv[++i];
    } else if (arg == "--facts-file") {
      if (i + 1 >= argc) {
        std::cerr << "Missing value for --facts-file\n";
        print_usage(std::cerr);
        return 2;
      }
      facts_file_path = argv[++i];
    } else if (arg == "--collector") {
      if (i + 1 >= argc) {
        std::cerr << "Missing value for --collector\n";
        print_usage(std::cerr);
        return 2;
      }
      selected_collectors.emplace_back(argv[++i]);
    } else if (arg == "--output" || arg == "-o") {
      if (i + 1 >= argc) {
        std::cerr << "Missing value for " << arg << "\n";
        print_usage(std::cerr);
        return 2;
      }
      output_path = argv[++i];
    } else if (arg == "--list-collectors") {
      list_collectors = true;
    } else if (arg == "--version" || arg == "-V") {
      std::cout << "hwpersonal " << HWPERSONAL_VERSION << "\n";
      return 0;
    } else if (arg == "--help" || arg == "-h") {
      print_usage(std::cout);
      return 0;
    } else {
      std::cerr << "Unknown argument: " << arg << "\n";
      print_usage(std::cerr);
      return 2;
    }
  }

  if (list_collectors) {
    for (const auto& collector : registered_collectors()) {
      std::cout << collector->name() << "\n";
    }
    return 0;
  }

  if (command != "facts" && command != "traits") {
    std::cerr << "Unknown command: " << command << "\n";
    print_usage(std::cerr);
    return 2;
  }
  if (command == "facts" && !facts_file_path.empty()) {
    std::cerr << "--facts-file is only supported by the traits command\n";
    return 2;
  }
  if (command == "traits" && !selected_collectors.empty()) {
    std::cerr << "--collector is only supported by the facts command\n";
    return 2;
  }

  if (command == "traits" && !facts_file_path.empty()) {
    TraitsDispatchResult traits_result = TraitsDispatchBus().dispatch_from_file(facts_file_path);
    if (!traits_result.errors.empty()) {
      for (const auto& error : traits_result.errors) {
        std::cerr << error << "\n";
      }
      return 2;
    }
    if (output_path.empty()) {
      std::cout << traits_result.json;
      return 0;
    }
    std::string error;
    if (!save_traits_layer_file(traits_result.traits, output_path, &error)) {
      std::cerr << error << "\n";
      return 1;
    }
    return 0;
  }

  CollectionConfig config;
  if (!config.load(config_path)) {
    std::cerr << "Failed to load config: " << config.last_error() << "\n";
    return 1;
  }

  FactDispatchBus bus(std::move(config));
  DispatchResult result = bus.dispatch(selected_collectors);

  if (!result.errors.empty()) {
    for (const auto& error : result.errors) {
      std::cerr << error << "\n";
    }
    return 2;
  }
  if (!result.validation_errors.empty()) {
    for (const auto& error : result.validation_errors) {
      std::cerr << "fact validation error: " << error << "\n";
    }
    return 1;
  }
  if (command == "facts" && !selected_collectors.empty() && result.facts.empty()) {
    std::cerr << "Collector returned no facts: " << selected_collectors.front() << "\n";
    return 3;
  }

  if (command == "traits") {
    TraitsDispatchResult traits_result = TraitsDispatchBus().dispatch(result.facts);
    if (!traits_result.errors.empty()) {
      for (const auto& error : traits_result.errors) {
        std::cerr << error << "\n";
      }
      return 2;
    }
    if (output_path.empty()) {
      std::cout << traits_result.json;
      return 0;
    }
    std::string error;
    if (!save_traits_layer_file(traits_result.traits, output_path, &error)) {
      std::cerr << error << "\n";
      return 1;
    }
    return 0;
  }

  if (output_path.empty()) {
    std::cout << result.json;
    return 0;
  }
  std::string error;
  if (!save_fact_layer_file(result.facts, output_path, &error)) {
    std::cerr << error << "\n";
    return 1;
  }
  return 0;
}

}  // namespace hwpersonal
