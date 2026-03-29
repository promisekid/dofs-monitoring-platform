#pragma once

#include <functional>
#include <memory>
#include <mutex>

#include "in_memory_result_store.h"
#include "result_store.h"
#include "store_factory.h"

namespace dofs::storage {

struct MySqlRuntime;

class MySqlResultStore final : public ResultStore {
 public:
  explicit MySqlResultStore(StoreOptions options);
  ~MySqlResultStore() override;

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
  void execute_safely(std::string_view action, const std::function<void()>& callback) noexcept;

  StoreOptions options_;
  InMemoryResultStore cache_;
  std::unique_ptr<MySqlRuntime> runtime_;
  mutable std::mutex mysql_mutex_;
};

}  // namespace dofs::storage
