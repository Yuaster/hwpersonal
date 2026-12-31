#include "hwpersonal/cli.hpp"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <string>
#include <vector>

namespace {

std::string wide_to_utf8(const wchar_t* text) {
  if (text == nullptr || *text == L'\0') return {};
  const int size = ::WideCharToMultiByte(CP_UTF8, 0, text, -1, nullptr, 0,
                                         nullptr, nullptr);
  if (size <= 1) return {};
  std::string result(static_cast<size_t>(size), '\0');
  ::WideCharToMultiByte(CP_UTF8, 0, text, -1, result.data(), size, nullptr,
                        nullptr);
  result.pop_back();  // remove trailing NUL written for -1 source length
  return result;
}

}  // namespace

// Windows CLI entry: converts Unicode command-line arguments to UTF-8 before
// passing them to the shared platform-neutral command dispatcher.
int wmain(int argc, wchar_t** argv) {
  ::SetConsoleOutputCP(CP_UTF8);
  ::SetConsoleCP(CP_UTF8);

  std::vector<std::string> storage;
  storage.reserve(static_cast<size_t>(argc > 0 ? argc : 0));
  for (int i = 0; i < argc; ++i) {
    storage.push_back(wide_to_utf8(argv[i]));
  }
  std::vector<char*> pointers;
  pointers.reserve(storage.size());
  for (std::string& arg : storage) {
    pointers.push_back(arg.data());
  }
  return hwpersonal::run_cli(static_cast<int>(pointers.size()), pointers.data());
}
