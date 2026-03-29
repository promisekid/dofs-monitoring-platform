#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>

#include "store_types.h"

namespace dofs::storage {

class ResultStore {
 public:
  virtual ~ResultStore() = default;

  virtual void mark_device_seen(const std::string& device_id,
                                std::uint16_t channel_count,
                                std::uint64_t last_sequence,
                                std::uint64_t seen_at) = 0;
  virtual void refresh_device_states(std::uint64_t now_us,
                                     std::uint64_t offline_after_ms) = 0;
  virtual void record_signal_batch(const signal_processor::SignalBatch& batch) = 0;
  virtual void record_processing_snapshot(
      const signal_processor::ProcessingSnapshot& snapshot) = 0;
  virtual void record_config_change(const ConfigChangeRecord& change) = 0;
  virtual void increment_received_frames() = 0;
  virtual void increment_invalid_frames() = 0;
  virtual void increment_processed_frames() = 0;
  [[nodiscard]] virtual StoreSnapshot snapshot() const = 0;
  [[nodiscard]] virtual std::optional<WaveformWindow> read_waveform(
      std::string_view device_id,
      std::uint16_t channel_no,
      std::size_t limit) const = 0;
};

using ResultStorePtr = std::unique_ptr<ResultStore>;

}  // namespace dofs::storage
