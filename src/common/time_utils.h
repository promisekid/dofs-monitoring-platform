#pragma once

#include <chrono>
#include <cstdint>
#include <string>

namespace dofs::common {

using Clock = std::chrono::system_clock;
using TimePoint = Clock::time_point;

TimePoint now_system_time();
std::uint64_t now_unix_us();
std::string format_timestamp_utc(TimePoint value);

}  // namespace dofs::common
