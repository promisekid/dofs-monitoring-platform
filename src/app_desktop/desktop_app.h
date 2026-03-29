#pragma once

#include <cstdint>
#include <string>

namespace dofs::app_desktop {

struct DesktopOptions {
  std::string host = "127.0.0.1";
  std::uint16_t port = 18080;
  int refresh_interval_ms = 1000;
  int refresh_rounds = 5;
};

class DesktopApp {
 public:
  explicit DesktopApp(DesktopOptions options = {});
  int run();

 private:
  std::string http_get(const std::string& path) const;

  DesktopOptions options_;
};

}  // namespace dofs::app_desktop
