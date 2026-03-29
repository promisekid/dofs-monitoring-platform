#pragma once

#include <cstdint>
#include <string>

namespace dofs::common {

enum class LogLevel {
  Debug,
  Info,
  Warn,
  Error,
};

void log(LogLevel level,
         const std::string& component,
         const std::string& message,
         const std::string& device_id = "",
         std::uint64_t sequence = 0);

}  // namespace dofs::common
