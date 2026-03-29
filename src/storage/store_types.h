#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "signal_pipeline.h"

namespace dofs::storage {

struct DeviceState {
  std::string device_id;
  bool online = false;
  std::uint16_t channel_count = 0;
  std::uint64_t last_sequence = 0;
  std::uint64_t last_seen_at = 0;
};

struct SystemMetrics {
  std::uint64_t frames_received = 0;
  std::uint64_t frames_processed = 0;
  std::uint64_t invalid_frames = 0;
  std::size_t active_alarm_count = 0;
};

struct ConfigChangeRecord {
  std::string operator_name;
  std::string change_type;
  std::string payload_json;
  std::uint64_t created_at = 0;
};

struct WaveformWindow {
  std::string device_id;
  std::uint16_t channel_no = 0;
  std::uint64_t first_sequence = 0;
  std::uint64_t last_sequence = 0;
  std::uint64_t updated_at = 0;
  double peak_value = 0.0;
  double rms_value = 0.0;
  double energy_value = 0.0;
  std::vector<float> samples;
};

struct StoreSnapshot {
  std::vector<DeviceState> devices;
  std::vector<signal_processor::SignalEvent> recent_events;
  std::vector<signal_processor::AlarmRecord> recent_alarms;
  std::vector<ConfigChangeRecord> recent_config_changes;
  SystemMetrics metrics;
};

}  // namespace dofs::storage
