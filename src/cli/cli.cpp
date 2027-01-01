#include "hwpersonal/cli.hpp"

#include <algorithm>
#include <chrono>
#include <iostream>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include <nlohmann/json.hpp>

#include "hwpersonal/collectors.hpp"
#include "hwpersonal/complete_traits_dispatch.hpp"
#include "hwpersonal/config.hpp"
#include "hwpersonal/dispatch.hpp"
#include "hwpersonal/persistence.hpp"
#include "hwpersonal/registry.hpp"
#include "hwpersonal/runtime_collectors.hpp"
#include "hwpersonal/runtime_dispatch.hpp"
#include "hwpersonal/runtime_traits_dispatch.hpp"
#include "hwpersonal/topology_dispatch.hpp"
#include "hwpersonal/traits_dispatch.hpp"
#include "hwpersonal/utils/file_io.hpp"

#ifndef HWPERSONAL_VERSION
#define HWPERSONAL_VERSION "0.1.0"
#endif

namespace hwpersonal {
namespace {

void print_usage(std::ostream& out) {
  out << "Usage:\n"
      << "  hwpersonal [facts] [--config PATH] [--collector NAME]... [--output PATH]\n"
      << "  hwpersonal traits [--config PATH] [--facts-file PATH] [--output PATH]\n"
      << "  hwpersonal runtime [--config PATH] [--mode request|timed]\n"
      << "                     [--interval-ms N] [--count N] [--duration-ms N]\n"
      << "                     [--sample-window-ms N] [--performance-config PATH]\n"
      << "                     [--collector NAME]... [--output PATH]\n"
      << "  hwpersonal runtime-traits [--config PATH] [--runtime-file PATH]\n"
      << "                            [--sample-window-ms N] [--performance-config PATH]\n"
      << "                            [--collector NAME]... [--output PATH]\n"
      << "  hwpersonal complete-traits [--config PATH] [--metrics-config PATH]\n"
      << "                             [--facts-file PATH] [--runtime-file PATH]\n"
      << "                             [--sample-window-ms N] [--performance-config PATH]\n"
      << "                             [--output PATH]\n"
      << "  hwpersonal topology [--config PATH] [--facts-file PATH] [--output PATH]\n"
      << "  hwpersonal list-collectors\n"
      << "  hwpersonal runtime --list-collectors\n"
      << "  hwpersonal --list-collectors\n"
      << "  hwpersonal --version\n"
      << "  hwpersonal --help\n";
}

bool parse_nonnegative_ll(const std::string& text, long long& value) {
  try {
    size_t pos = 0;
    const long long parsed = std::stoll(text, &pos, 10);
    if (pos != text.size() || parsed < 0) {
      return false;
    }
    value = parsed;
    return true;
  } catch (...) {
    return false;
  }
}

bool parse_positive_ll(const std::string& text, long long& value) {
  return parse_nonnegative_ll(text, value) && value > 0;
}

void print_errors(const std::vector<std::string>& errors) {
  for (const auto& error : errors) {
    std::cerr << error << "\n";
  }
}

bool validate_config(const CollectionConfig& config, bool runtime) {
  std::string error;
  if (!validate_collection_config(config, runtime, &error)) {
    std::cerr << "Invalid config: " << error << "\n";
    return false;
  }
  return true;
}

}  // namespace

int run_cli(int argc, char** argv) {
  std::string command = "facts";
  bool command_explicit = false;
  std::string config_path = "config/collectors.json";
  bool config_path_explicit = false;
  std::string metrics_config_path = "config/metrics.json";
  bool metrics_config_explicit = false;
  std::string performance_config_path = "config/performance.json";
  bool performance_config_explicit = false;
  std::string facts_file_path;
  std::string runtime_file_path;
  std::vector<std::string> selected_collectors;
  std::string output_path;
  bool list_collectors = false;

  std::string runtime_mode = "request";
  long long interval_ms = 1000;
  long long count = 1;
  bool count_explicit = false;
  long long duration_ms = 0;
  long long sample_window_ms = 100;
  bool runtime_timed_option_used = false;
  bool sample_window_option_used = false;

  for (int i = 1; i < argc; ++i) {
    const std::string arg = argv[i];
    if (arg == "facts" && !command_explicit) {
      command = "facts";
      command_explicit = true;
    } else if (arg == "traits" && !command_explicit) {
      command = "traits";
      command_explicit = true;
    } else if (arg == "runtime" && !command_explicit) {
      command = "runtime";
      command_explicit = true;
    } else if (arg == "runtime-traits" && !command_explicit) {
      command = "runtime-traits";
      command_explicit = true;
    } else if (arg == "complete-traits" && !command_explicit) {
      command = "complete-traits";
      command_explicit = true;
    } else if (arg == "topology" && !command_explicit) {
      command = "topology";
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
      config_path_explicit = true;
    } else if (arg == "--metrics-config") {
      if (i + 1 >= argc) {
        std::cerr << "Missing value for --metrics-config\n";
        print_usage(std::cerr);
        return 2;
      }
      metrics_config_path = argv[++i];
      metrics_config_explicit = true;
    } else if (arg == "--performance-config") {
      if (i + 1 >= argc) {
        std::cerr << "Missing value for --performance-config\n";
        print_usage(std::cerr);
        return 2;
      }
      performance_config_path = argv[++i];
      performance_config_explicit = true;
    } else if (arg == "--facts-file") {
      if (i + 1 >= argc) {
        std::cerr << "Missing value for --facts-file\n";
        print_usage(std::cerr);
        return 2;
      }
      facts_file_path = argv[++i];
    } else if (arg == "--runtime-file") {
      if (i + 1 >= argc) {
        std::cerr << "Missing value for --runtime-file\n";
        print_usage(std::cerr);
        return 2;
      }
      runtime_file_path = argv[++i];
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
    } else if (arg == "--mode") {
      if (i + 1 >= argc) {
        std::cerr << "Missing value for --mode\n";
        print_usage(std::cerr);
        return 2;
      }
      runtime_mode = argv[++i];
      runtime_timed_option_used = true;
    } else if (arg == "--interval-ms") {
      if (i + 1 >= argc || !parse_positive_ll(argv[i + 1], interval_ms)) {
        std::cerr << "--interval-ms requires a positive integer\n";
        return 2;
      }
      ++i;
      runtime_timed_option_used = true;
    } else if (arg == "--count") {
      if (i + 1 >= argc || !parse_nonnegative_ll(argv[i + 1], count)) {
        std::cerr << "--count requires a non-negative integer\n";
        return 2;
      }
      count_explicit = true;
      ++i;
      runtime_timed_option_used = true;
    } else if (arg == "--duration-ms") {
      if (i + 1 >= argc || !parse_nonnegative_ll(argv[i + 1], duration_ms)) {
        std::cerr << "--duration-ms requires a non-negative integer\n";
        return 2;
      }
      ++i;
      runtime_timed_option_used = true;
    } else if (arg == "--sample-window-ms") {
      if (i + 1 >= argc || !parse_nonnegative_ll(argv[i + 1], sample_window_ms)) {
        std::cerr << "--sample-window-ms requires a non-negative integer\n";
        return 2;
      }
      ++i;
      sample_window_option_used = true;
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
    if (command == "runtime" || command == "runtime-traits") {
      for (const auto& collector : registered_runtime_collectors()) {
        std::cout << collector->name() << "\n";
      }
    } else {
      for (const auto& collector : registered_collectors()) {
        std::cout << collector->name() << "\n";
      }
    }
    return 0;
  }

  if (command != "facts" && command != "traits" && command != "runtime" &&
      command != "runtime-traits" && command != "complete-traits" &&
      command != "topology") {
    std::cerr << "Unknown command: " << command << "\n";
    print_usage(std::cerr);
    return 2;
  }
  if (runtime_timed_option_used && command != "runtime") {
    std::cerr << "runtime options are only supported by the runtime command\n";
    return 2;
  }
  if (sample_window_option_used && command != "runtime" &&
      command != "runtime-traits" && command != "complete-traits") {
    std::cerr << "--sample-window-ms is only supported by runtime, runtime-traits and "
                 "complete-traits commands\n";
    return 2;
  }
  if (metrics_config_explicit && command != "complete-traits") {
    std::cerr << "--metrics-config is only supported by the complete-traits command\n";
    return 2;
  }
  if (performance_config_explicit && command != "runtime" &&
      command != "runtime-traits" && command != "complete-traits") {
    std::cerr << "--performance-config is only supported by the runtime, "
                 "runtime-traits and complete-traits commands\n";
    return 2;
  }
  if (!facts_file_path.empty() && command != "traits" && command != "topology" &&
      command != "complete-traits") {
    std::cerr << "--facts-file is only supported by the traits, complete-traits and "
                 "topology commands\n";
    return 2;
  }
  if (!runtime_file_path.empty() && command != "runtime-traits" &&
      command != "complete-traits") {
    std::cerr << "--runtime-file is only supported by the runtime-traits and "
                 "complete-traits commands\n";
    return 2;
  }
  if (!runtime_file_path.empty() && !selected_collectors.empty()) {
    std::cerr << "--collector cannot be combined with --runtime-file\n";
    return 2;
  }
  if ((command == "traits" || command == "topology" || command == "complete-traits") &&
      !selected_collectors.empty()) {
    std::cerr << "--collector is only supported by the facts, runtime and runtime-traits "
                 "commands\n";
    return 2;
  }
  if ((command == "runtime" || command == "runtime-traits") && !config_path_explicit) {
    config_path = "config/metrics.json";
  }

  if (command == "runtime-traits") {
    RuntimeFactSnapshot snapshot;
    if (!runtime_file_path.empty()) {
      std::string error;
      auto loaded = load_runtime_snapshot_file(runtime_file_path, &error);
      if (!loaded) {
        std::cerr << error << "\n";
        return 2;
      }
      snapshot = std::move(*loaded);
    } else {
      CollectionConfig metrics_config;
      if (!metrics_config.load(config_path)) {
        std::cerr << "Failed to load config: " << metrics_config.last_error() << "\n";
        return 1;
      }
      if (!validate_config(metrics_config, true)) {
        return 1;
      }
      PerformanceConfig performance_config;
      if (!performance_config.load(performance_config_path)) {
        std::cerr << "Failed to load performance config: "
                  << performance_config.last_error() << "\n";
        return 1;
      }
      RuntimeFactDispatchBus fact_bus(std::move(metrics_config));
      RuntimeDispatchOptions options;
      options.mode = "request";
      options.sample_window_ms = sample_window_ms;
      options.core_to_core_max_cpus = performance_config.core_to_core_max_cpus();
      options.multithread_thread_counts =
          performance_config.multithread_thread_counts();
      options.multithread_duration_ms =
          performance_config.multithread_duration_ms();
      options.multithread_placement = performance_config.multithread_placement();
      options.disk_benchmark_directory = performance_config.disk_benchmark_directory();
      options.disk_benchmark_file_size_bytes =
          performance_config.disk_benchmark_file_size_bytes();
      options.disk_benchmark_duration_ms = performance_config.disk_benchmark_duration_ms();
      options.disk_benchmark_allow_write = performance_config.disk_benchmark_allow_write();
      options.memory_benchmark_working_set_bytes =
          performance_config.memory_benchmark_working_set_bytes();
      options.memory_benchmark_duration_ms =
          performance_config.memory_benchmark_duration_ms();
      options.memory_benchmark_thread_counts =
          performance_config.memory_benchmark_thread_counts();
      const RuntimeDispatchResult fact_result =
          fact_bus.dispatch(options, selected_collectors);
      if (!fact_result.errors.empty()) {
        print_errors(fact_result.errors);
        return 2;
      }
      if (!fact_result.validation_errors.empty()) {
        for (const auto& error : fact_result.validation_errors) {
          std::cerr << "runtime fact validation error: " << error << "\n";
        }
        return 1;
      }
      if (!selected_collectors.empty() && fact_result.snapshot.facts.empty()) {
        std::cerr << "Runtime collector returned no facts: " << selected_collectors.front()
                  << "\n";
        return 3;
      }
      snapshot = fact_result.snapshot;
    }
    const RuntimeTraitsDispatchResult traits_result =
        RuntimeTraitsDispatchBus().dispatch(snapshot);
    if (!traits_result.errors.empty()) {
      print_errors(traits_result.errors);
      return 2;
    }
    if (output_path.empty()) {
      std::cout << traits_result.json;
      return 0;
    }
    std::string error;
    if (!save_runtime_traits_layer_file(traits_result.traits, output_path, &error)) {
      std::cerr << error << "\n";
      return 1;
    }
    return 0;
  }

  if (command == "complete-traits") {
    FactLayer static_facts;
    if (!facts_file_path.empty()) {
      std::string error;
      auto loaded = load_fact_layer_file(facts_file_path, &error);
      if (!loaded) {
        std::cerr << error << "\n";
        return 2;
      }
      static_facts = std::move(*loaded);
    } else {
      CollectionConfig static_config;
      if (!static_config.load(config_path)) {
        std::cerr << "Failed to load config: " << static_config.last_error() << "\n";
        return 1;
      }
      if (!validate_config(static_config, false)) {
        return 1;
      }
      FactDispatchBus static_bus(std::move(static_config));
      const DispatchResult static_result = static_bus.dispatch();
      if (!static_result.errors.empty()) {
        print_errors(static_result.errors);
        return 2;
      }
      if (!static_result.validation_errors.empty()) {
        for (const auto& error : static_result.validation_errors) {
          std::cerr << "fact validation error: " << error << "\n";
        }
        return 1;
      }
      static_facts = static_result.facts;
    }

    RuntimeFactSnapshot runtime_snapshot;
    if (!runtime_file_path.empty()) {
      std::string error;
      auto loaded = load_runtime_snapshot_file(runtime_file_path, &error);
      if (!loaded) {
        std::cerr << error << "\n";
        return 2;
      }
      runtime_snapshot = std::move(*loaded);
    } else {
      CollectionConfig metrics_config;
      if (!metrics_config.load(metrics_config_path)) {
        std::cerr << "Failed to load config: " << metrics_config.last_error() << "\n";
        return 1;
      }
      if (!validate_config(metrics_config, true)) {
        return 1;
      }
      PerformanceConfig performance_config;
      if (!performance_config.load(performance_config_path)) {
        std::cerr << "Failed to load performance config: "
                  << performance_config.last_error() << "\n";
        return 1;
      }
      RuntimeFactDispatchBus runtime_bus(std::move(metrics_config));
      RuntimeDispatchOptions options;
      options.mode = "request";
      options.sample_window_ms = sample_window_ms;
      options.core_to_core_max_cpus = performance_config.core_to_core_max_cpus();
      options.multithread_thread_counts =
          performance_config.multithread_thread_counts();
      options.multithread_duration_ms =
          performance_config.multithread_duration_ms();
      options.multithread_placement = performance_config.multithread_placement();
      options.disk_benchmark_directory = performance_config.disk_benchmark_directory();
      options.disk_benchmark_file_size_bytes =
          performance_config.disk_benchmark_file_size_bytes();
      options.disk_benchmark_duration_ms = performance_config.disk_benchmark_duration_ms();
      options.disk_benchmark_allow_write = performance_config.disk_benchmark_allow_write();
      options.memory_benchmark_working_set_bytes =
          performance_config.memory_benchmark_working_set_bytes();
      options.memory_benchmark_duration_ms =
          performance_config.memory_benchmark_duration_ms();
      options.memory_benchmark_thread_counts =
          performance_config.memory_benchmark_thread_counts();
      const RuntimeDispatchResult runtime_result = runtime_bus.dispatch(options);
      if (!runtime_result.errors.empty()) {
        print_errors(runtime_result.errors);
        return 2;
      }
      if (!runtime_result.validation_errors.empty()) {
        for (const auto& error : runtime_result.validation_errors) {
          std::cerr << "runtime fact validation error: " << error << "\n";
        }
        return 1;
      }
      runtime_snapshot = runtime_result.snapshot;
    }

    const CompleteTraitsDispatchResult complete_result =
        CompleteTraitsDispatchBus().dispatch(static_facts, runtime_snapshot);
    if (!complete_result.errors.empty()) {
      print_errors(complete_result.errors);
      return 2;
    }
    if (output_path.empty()) {
      std::cout << complete_result.json;
      return 0;
    }
    std::string error;
    if (!save_complete_traits_layer_file(complete_result.traits, output_path, &error)) {
      std::cerr << error << "\n";
      return 1;
    }
    return 0;
  }

  if (command == "traits" && !facts_file_path.empty()) {
    TraitsDispatchResult traits_result = TraitsDispatchBus().dispatch_from_file(facts_file_path);
    if (!traits_result.errors.empty()) {
      print_errors(traits_result.errors);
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

  if (command == "topology" && !facts_file_path.empty()) {
    TopologyDispatchResult topology_result =
        TopologyDispatchBus().dispatch_from_file(facts_file_path);
    if (!topology_result.errors.empty()) {
      print_errors(topology_result.errors);
      return 2;
    }
    if (output_path.empty()) {
      std::cout << topology_result.json;
      return 0;
    }
    std::string error;
    if (!save_topology_layer_file(topology_result.topology, output_path, &error)) {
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
  if (!validate_config(config, command == "runtime")) {
    return 1;
  }

  if (command == "runtime") {
    if (runtime_mode != "request" && runtime_mode != "timed") {
      std::cerr << "--mode must be 'request' or 'timed'\n";
      return 2;
    }
    if (runtime_mode == "timed") {
      if (interval_ms <= 0) {
        std::cerr << "--interval-ms must be > 0 in timed mode\n";
        return 2;
      }
      if (duration_ms > 0 && !count_explicit) {
        count = 0;  // run until duration_ms expires
      }
      if (count == 0 && duration_ms == 0) {
        std::cerr << "--count 0 requires --duration-ms > 0\n";
        return 2;
      }
    }

    PerformanceConfig performance_config;
    if (!performance_config.load(performance_config_path)) {
      std::cerr << "Failed to load performance config: "
                << performance_config.last_error() << "\n";
      return 1;
    }
    RuntimeFactDispatchBus bus(std::move(config));
    RuntimeDispatchOptions options;
    options.mode = runtime_mode;
    options.sample_window_ms = sample_window_ms;
    options.core_to_core_max_cpus = performance_config.core_to_core_max_cpus();
    options.multithread_thread_counts =
        performance_config.multithread_thread_counts();
    options.multithread_duration_ms =
        performance_config.multithread_duration_ms();
    options.multithread_placement = performance_config.multithread_placement();
    options.disk_benchmark_directory = performance_config.disk_benchmark_directory();
    options.disk_benchmark_file_size_bytes =
        performance_config.disk_benchmark_file_size_bytes();
    options.disk_benchmark_duration_ms = performance_config.disk_benchmark_duration_ms();
    options.disk_benchmark_allow_write = performance_config.disk_benchmark_allow_write();
    options.memory_benchmark_working_set_bytes =
        performance_config.memory_benchmark_working_set_bytes();
    options.memory_benchmark_duration_ms =
        performance_config.memory_benchmark_duration_ms();
    options.memory_benchmark_thread_counts =
        performance_config.memory_benchmark_thread_counts();

    if (runtime_mode == "request") {
      RuntimeDispatchResult result = bus.dispatch(options, selected_collectors);
      if (!result.errors.empty()) {
        print_errors(result.errors);
        return 2;
      }
      if (!result.validation_errors.empty()) {
        for (const auto& error : result.validation_errors) {
          std::cerr << "runtime fact validation error: " << error << "\n";
        }
        return 1;
      }
      if (!selected_collectors.empty() && result.snapshot.facts.empty()) {
        std::cerr << "Runtime collector returned no facts: " << selected_collectors.front()
                  << "\n";
        return 3;
      }
      if (output_path.empty()) {
        std::cout << result.snapshot.json;
        return 0;
      }
      std::string error;
      if (!utils::write_text_file(output_path, result.snapshot.json,
                                  "runtime output file", &error)) {
        std::cerr << error << "\n";
        return 1;
      }
      return 0;
    }

    nlohmann::json root;
    root["version"] = "0.1";
    root["mode"] = "timed";
    root["interval_ms"] = interval_ms;
    root["sample_window_ms"] = sample_window_ms;
    root["samples"] = nlohmann::json::array();
    const auto start = std::chrono::steady_clock::now();
    long long collected = 0;
    while (true) {
      RuntimeDispatchResult result = bus.dispatch(options, selected_collectors);
      if (!result.errors.empty()) {
        print_errors(result.errors);
        return 2;
      }
      if (!result.validation_errors.empty()) {
        for (const auto& error : result.validation_errors) {
          std::cerr << "runtime fact validation error: " << error << "\n";
        }
        return 1;
      }
      if (!selected_collectors.empty() && result.snapshot.facts.empty()) {
        std::cerr << "Runtime collector returned no facts: " << selected_collectors.front()
                  << "\n";
        return 3;
      }
      root["samples"].push_back(nlohmann::json::parse(result.snapshot.json));
      ++collected;

      const auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(
                               std::chrono::steady_clock::now() - start)
                               .count();
      if (count > 0 && collected >= count) {
        break;
      }
      if (duration_ms > 0 && elapsed >= duration_ms) {
        break;
      }
      long long sleep_ms = interval_ms;
      if (duration_ms > 0) {
        const long long remaining = duration_ms - elapsed;
        if (remaining <= 0) {
          break;
        }
        sleep_ms = std::min(sleep_ms, remaining);
      }
      if (sleep_ms > 0) {
        std::this_thread::sleep_for(std::chrono::milliseconds(sleep_ms));
      }
    }
    root["sample_count"] = collected;
    const std::string output = root.dump(2) + "\n";
    if (output_path.empty()) {
      std::cout << output;
      return 0;
    }
    std::string error;
    if (!utils::write_text_file(output_path, output, "runtime output file", &error)) {
      std::cerr << error << "\n";
      return 1;
    }
    return 0;
  }

  if (command == "topology") {
    FactDispatchBus static_bus(std::move(config));
    DispatchResult facts_result = static_bus.dispatch();
    if (!facts_result.errors.empty()) {
      print_errors(facts_result.errors);
      return 2;
    }
    if (!facts_result.validation_errors.empty()) {
      for (const auto& error : facts_result.validation_errors) {
        std::cerr << "fact validation error: " << error << "\n";
      }
      return 1;
    }
    if (facts_result.facts.empty()) {
      std::cerr << "Static fact collection returned no facts for topology\n";
      return 3;
    }
    TopologyDispatchResult topology_result =
        TopologyDispatchBus().dispatch(facts_result.facts);
    if (!topology_result.errors.empty()) {
      print_errors(topology_result.errors);
      return 2;
    }
    if (output_path.empty()) {
      std::cout << topology_result.json;
      return 0;
    }
    std::string error;
    if (!save_topology_layer_file(topology_result.topology, output_path, &error)) {
      std::cerr << error << "\n";
      return 1;
    }
    return 0;
  }

  FactDispatchBus bus(std::move(config));
  DispatchResult result = bus.dispatch(selected_collectors);

  if (!result.errors.empty()) {
    print_errors(result.errors);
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
      print_errors(traits_result.errors);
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
