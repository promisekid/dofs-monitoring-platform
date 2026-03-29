#pragma once

#include <cstdint>
#include <string>

namespace dofs::device_simulator {

struct SimulatorOptions {
  std::string host = "127.0.0.1";
  std::uint16_t port = 19001;
  std::string device_id = "DEV-001";
  std::uint16_t channel_count = 4;
  std::uint16_t samples_per_channel = 64;
  std::uint32_t sample_rate_hz = 1000;
  std::uint32_t frame_count = 100;
  std::uint32_t reconnect_delay_ms = 1000;
  std::string csv_path;
};

class SimulatorApp {
 public:
  explicit SimulatorApp(SimulatorOptions options = {});
  int run();

 private:
  int run_with_synthetic_data();
  int run_with_csv_data();

  SimulatorOptions options_;
};

}  // namespace dofs::device_simulator
