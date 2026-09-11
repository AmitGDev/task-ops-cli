#ifdef _WIN32
#include <windows.h>  // NOLINT(misc-include-cleaner)

// Only the Win32 environment lookup uses std::array, so including it
// unconditionally trips misc-include-cleaner on the Linux build.
#include <array>
#endif

#include <chrono>
#include <cstddef>
#include <cstdio>
#include <exception>
#include <expected>
#include <filesystem>
#include <format>
#include <fstream>
#include <iostream>
#include <iterator>
#include <optional>
#include <print>
#include <span>
#include <string>
#include <string_view>

namespace {

// Constants
constexpr std::string_view kProductFolder = "TaskOps";
constexpr std::string_view kWatchedFolder = "watched";
constexpr std::string_view kOrdersFolder = "orders";
constexpr std::string_view kSignalFile = "signal.txt";
constexpr std::string_view kDefaultCommand = "execute";

#ifdef _WIN32
// Used when %ProgramData% is unset, matching the launcher's own fallback.
constexpr std::string_view kDefaultDataRoot = "C:\\ProgramData";
#else
constexpr std::string_view kDefaultDataRoot = "/var/lib";
#endif

// Parsed command line options.
struct Options {
  // No instance -> the default host instance directly under
  // <data root>/TaskOps/ (no name subfolder). Set -> a named instance,
  // <data root>/TaskOps/<instance>/. Mirrors run.py's own priority-2/
  // --instance resolution, so this tool and the launcher always agree on
  // where a given instance's watched folder lives.
  std::optional<std::string> instance;
  std::string command = std::string(kDefaultCommand);
};

}  // namespace

// Functions below are file-local via 'static' rather than an anonymous
// namespace, which is the form the enabled llvm-prefer-static-over-anonymous-
// namespace check requires. Types and constants stay in the namespace above.

#ifdef _WIN32
// Get environment variable as expected string. The Win32 API is used instead
// of std::getenv to avoid the MSVC C4996 deprecation warning and the
// concurrency-mt-unsafe lint on the Windows build.
[[nodiscard]] static std::expected<std::string, std::string>
GetEnvironmentVar(std::string_view env_var_name) {
  // Convert to null-terminated string for C API
  const std::string env_var_str(env_var_name);
  // NOLINTBEGIN(misc-include-cleaner)
  // std::array keeps the buffer bounds-aware; .data() is the explicit hand-off
  // to the C API instead of an implicit array-to-pointer decay.
  std::array<char, MAX_PATH> buffer{};
  const DWORD length =
      GetEnvironmentVariableA(env_var_str.c_str(), buffer.data(), MAX_PATH);
  // NOLINTEND(misc-include-cleaner)

  if (length == 0) {
    return std::unexpected(
        std::format("Environment variable '{}' not found", env_var_name));
  }
  // NOLINTBEGIN(misc-include-cleaner)
  if (length >= MAX_PATH) {
    return std::unexpected(std::format(
        "Environment variable '{}' exceeds buffer size", env_var_name));
  }
  // NOLINTEND(misc-include-cleaner)

  // On success the API returns the length excluding the terminator, so use it
  // explicitly rather than relying on the buffer being null-terminated.
  return std::string(buffer.data(), length);
}
#endif

// Platform base directory that holds the product folder. On Windows this is
// %ProgramData%, with the well-known default as a fallback - mirrors the
// Python launcher's own os.environ.get(..., r"C:\ProgramData") fallback, so
// both tools land on the same path even in that edge case. On other
// platforms it is the conventional machine-wide state directory.
[[nodiscard]] static std::filesystem::path GetDataRoot() {
#ifdef _WIN32
  // Prefer the environment so a relocated ProgramData is honored.
  if (auto program_data = GetEnvironmentVar("ProgramData")) {
    return {*program_data};
  }
#endif
  return {kDefaultDataRoot};
}

// Resolve the target watched/orders folder for the given options. Built from
// separate components rather than a "watched\\orders" literal so the path is
// correct on platforms where the backslash is not a separator.
[[nodiscard]] static std::filesystem::path
ResolveWatchedFolder(const Options& options) {
  auto instance_root = GetDataRoot() / kProductFolder;
  if (options.instance) {
    instance_root /= *options.instance;
  }
  return instance_root / kWatchedFolder / kOrdersFolder;
}

// Write signal file with command and timestamp
[[nodiscard]] static std::expected<void, std::string>
WriteSignalFile(const std::filesystem::path& file_path,
                std::string_view command) {
  try {
    std::ofstream file(file_path);
    if (!file.is_open()) {
      return std::unexpected(
          std::format("Cannot open file for writing: {}", file_path.string()));
    }

    const auto now = std::chrono::system_clock::now();
    const auto timestamp = std::chrono::floor<std::chrono::seconds>(now);

    file << std::format("{},{}", command, timestamp.time_since_epoch().count());

    if (!file) {
      return std::unexpected(
          std::format("Failed to write to file: {}", file_path.string()));
    }

    return {};
  } catch (const std::exception& e)  // NOLINT(misc-include-cleaner)
  {
    return std::unexpected(
        std::format("Exception while writing file: {}", e.what()));
  }
}

// Parse --instance NAME and --command CMD. Unrecognized arguments are
// ignored rather than rejected, matching the launcher's own permissive
// forwarding of unknown flags.
//
// Iterators are used instead of indexing so a flag's value is only touched
// after an explicit end-of-range check, with no unchecked operator[].
[[nodiscard]] static Options ParseArguments(std::span<char* const> args) {
  Options options;

  for (auto it = args.begin(); it != args.end(); ++it) {
    const std::string_view arg = *it;
    const auto next = std::next(it);
    if (next == args.end()) {
      // A flag with no value cannot match anything below.
      break;
    }

    if (arg == "--instance") {
      options.instance = *next;
      it = next;
    } else if (arg == "--command") {
      options.command = *next;
      it = next;
    }
  }

  return options;
}

int main(int argc, char** argv) {  // NOLINT(bugprone-exception-escape)
  try {
    // Wrap argv in a span instead of doing pointer arithmetic on it, and drop
    // argv[0] (the program name) since only the flags are parsed.
    const std::span<char*> raw_args(argv, static_cast<std::size_t>(argc));
    const auto args = raw_args.empty() ? raw_args : raw_args.subspan(1);
    const Options options = ParseArguments(args);

    const auto deploy_folder = ResolveWatchedFolder(options);

    // Create the watched folder if it doesn't exist
    if (!std::filesystem::exists(deploy_folder) &&
        !std::filesystem::create_directories(deploy_folder)) {
      std::println(
          stderr,
          "Error: Failed to create directory: {}",  // NOLINT(misc-include-cleaner)
          deploy_folder.string());
      return 1;
    }

    // Path to the signal file
    const auto signal_file = deploy_folder / kSignalFile;

    // Write the signal file
    // NOLINTBEGIN(misc-include-cleaner)
    auto result = WriteSignalFile(signal_file, options.command);
    if (result) {
      std::println("Successfully wrote signal to: {}", signal_file.string());
      return 0;
    }
    std::println(stderr, "Error: {}", result.error());
  } catch (const std::filesystem::filesystem_error& e) {
    // No stacktrace here: current() inside a handler captures the catch site,
    // not the throw site, and std::stacktrace needs an extra link library on
    // libstdc++, so it added a dependency for little diagnostic value.
    std::println(stderr, "Filesystem error: {}", e.what());
  } catch (const std::exception& e) {
    std::println(stderr, "Unexpected error: {}", e.what());
  }
  // NOLINTEND(misc-include-cleaner)
  return 1;
}
