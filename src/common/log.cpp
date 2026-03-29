#include "log.h"

#include <iostream>
#include <mutex>
#include <sstream>

#include "time_utils.h"

namespace dofs::common {

namespace {

const char* to_string(LogLevel level) {
  switch (level) {
    case LogLevel::Debug:
      return "DEBUG";
    case LogLevel::Info:
      return "INFO";
    case LogLevel::Warn:
      return "WARN";
    case LogLevel::Error:
      return "ERROR";
  }
  return "UNKNOWN";
}

std::mutex& log_mutex() {
  static std::mutex mutex;
  return mutex;
}

}  // namespace

void log(LogLevel level,
         const std::string& component,
         const std::string& message,
         const std::string& device_id,
         std::uint64_t sequence) {
  std::lock_guard lock(log_mutex());
  std::ostringstream builder;
  builder << format_timestamp_utc(now_system_time()) << " "
          << "level=" << to_string(level) << " "
          << "component=" << component << " "
          << "device_id=" << (device_id.empty() ? "-" : device_id) << " "
          << "sequence=" << sequence << " "
          << "message=" << message << '\n';
  std::cout << builder.str();
}

}  // namespace dofs::common
