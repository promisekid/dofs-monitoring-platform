#pragma once

#include <deque>
#include <map>
#include <mutex>
#include <string_view>
#include <string>

#include "result_store.h"

namespace dofs::storage {

class InMemoryResultStore final : public ResultStore {
 public:
  void mark_device_seen(const std::string& device_id,
                        std::uint16_t channel_count,
                        std::uint64_t last_sequence,
                        std::uint64_t seen_at) override;
  void refresh_device_states(std::uint64_t now_us,
                             std::uint64_t offline_after_ms) override;
  void record_signal_batch(const signal_processor::SignalBatch& batch) override;
  void record_processing_snapshot(
      const signal_processor::ProcessingSnapshot& snapshot) override;
  void record_config_change(const ConfigChangeRecord& change) override;
  void increment_received_frames() override;
  void increment_invalid_frames() override;
  void increment_processed_frames() override;
  [[nodiscard]] StoreSnapshot snapshot() const override;
  [[nodiscard]] std::optional<WaveformWindow> read_waveform(
      std::string_view device_id,
      std::uint16_t channel_no,
      std::size_t limit) const override;

 private:
  struct WaveformBuffer {
    std::uint64_t first_sequence = 0;
    std::uint64_t last_sequence = 0;
    std::uint64_t updated_at = 0;
    std::deque<float> samples;
  };

  static constexpr std::size_t kMaxRecentEvents = 64;
  static constexpr std::size_t kMaxRecentAlarms = 64;
  static constexpr std::size_t kMaxRecentConfigChanges = 32;
  static constexpr std::size_t kMaxWaveformSamples = 4096;

  mutable std::mutex mutex_;
  std::map<std::string, DeviceState> devices_;
  std::map<std::string, std::vector<WaveformBuffer>> waveforms_;
  std::deque<signal_processor::SignalEvent> recent_events_;
  std::deque<signal_processor::AlarmRecord> recent_alarms_;
  std::deque<ConfigChangeRecord> recent_config_changes_;
  SystemMetrics metrics_;
};

}  // namespace dofs::storage
