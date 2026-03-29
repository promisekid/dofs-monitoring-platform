#include "time_utils.h"

#include <ctime>
#include <iomanip>
#include <sstream>

namespace dofs::common {

TimePoint now_system_time() {
  return Clock::now();
}

std::uint64_t now_unix_us() {
  return static_cast<std::uint64_t>(
      std::chrono::duration_cast<std::chrono::microseconds>(
          now_system_time().time_since_epoch())
          .count());
}

std::string format_timestamp_utc(TimePoint value) {
  const auto time = Clock::to_time_t(value);
  std::tm utc_tm{};
#ifdef _WIN32
  gmtime_s(&utc_tm, &time);
#else
  gmtime_r(&time, &utc_tm);
#endif

  std::ostringstream builder;
  builder << std::put_time(&utc_tm, "%Y-%m-%dT%H:%M:%SZ");
  return builder.str();
}

}  // namespace dofs::common
