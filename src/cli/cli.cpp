#include "hwpersonal/cli.hpp"

#include <fstream>
#include <iostream>
#include <string>
#include <utility>
#include <vector>

#include "hwpersonal/collectors.hpp"
#include "hwpersonal/config.hpp"
#include "hwpersonal/dispatch.hpp"
#include "hwpersonal/traits.hpp"

#ifndef HWPERSONAL_VERSION
#define HWPERSONAL_VERSION "0.1.0"
#endif

namespace hwpersonal {
namespace {

void print_usage(std::ostream& out) {
  out << "Usage:\n"
      << "  hwpersonal [facts|traits] [--config PATH] [--collector NAME]... [--output PATH]\n"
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
      std::cout << collector.name << "\n";
    }
    return 0;
  }

  if (command != "facts" && command != "traits") {
    std::cerr << "Unknown command: " << command << "\n";
    print_usage(std::cerr);
    return 2;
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
  if (!selected_collectors.empty() && result.facts.empty()) {
    std::cerr << "Collector returned no facts: " << selected_collectors.front() << "\n";
    return 3;
  }

  const std::string output =
      command == "traits" ? traits_to_json(build_traits_layer(result.facts)) : result.json;

  if (output_path.empty()) {
    std::cout << output;
    return 0;
  }

  std::ofstream out(output_path);
  if (!out) {
    std::cerr << "Failed to open output file: " << output_path << "\n";
    return 1;
  }
  out << output;
  if (!out.good()) {
    std::cerr << "Failed to write output file: " << output_path << "\n";
    return 1;
  }
  return 0;
}

}  // namespace hwpersonal
