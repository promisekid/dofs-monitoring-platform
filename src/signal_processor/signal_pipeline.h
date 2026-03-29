#pragma once

#include <cstdint>
#include <map>
#include <mutex>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace dofs::signal_processor {

enum class EventType { Vibration, Energy };
enum class Severity { None = 0, Warning = 1, Critical = 2 };
enum class AlarmStatus { Active, Recovered };

struct ProcessingConfig {
  std::size_t channel_count = 4;
  double vibration_warning = 0.60;
  double vibration_critical = 0.85;
  double energy_warning = 10.0;
  double energy_critical = 18.0;
  std::uint64_t cooldown_ms = 800;
  double normalization_scale = 32768.0;
};

struct SignalBatch {
  std::string device_id;
  std::uint64_t first_sequence = 0;
  std::uint64_t last_sequence = 0;
  std::uint64_t timestamp_us = 0;
  std::vector<std::vector<float>> channels;
};

struct SignalMetrics {
  double peak_abs = 0.0;
  double rms = 0.0;
  double energy = 0.0;
};

enum class MetricsImplementation {
  Scalar,
  Simd,
  Cuda,
};

struct SignalEvent {
  std::string device_id;
  std::pair<std::uint64_t, std::uint64_t> sequence_range;
  std::uint16_t channel_no = 0;
  EventType event_type = EventType::Vibration;
  Severity severity = Severity::None;
  std::uint64_t started_at = 0;
  std::uint64_t ended_at = 0;
  std::uint64_t duration_ms = 0;
  double peak_value = 0.0;
  double rms_value = 0.0;
  double energy_value = 0.0;
};

struct AlarmRecord {
  std::string alarm_key;
  std::string device_id;
  std::uint16_t channel_no = 0;
  EventType event_type = EventType::Vibration;
  Severity severity = Severity::None;
  AlarmStatus status = AlarmStatus::Active;
  std::uint64_t changed_at = 0;
  std::uint64_t started_at = 0;
  std::uint64_t ended_at = 0;
};

struct ProcessingSnapshot {
  std::vector<SignalEvent> events;
  std::vector<AlarmRecord> alarm_changes;
  std::size_t active_alarm_count = 0;
  std::size_t total_events_generated = 0;
};

class SignalPipeline {
 public:
  explicit SignalPipeline(ProcessingConfig config = {});

  ProcessingSnapshot process(const SignalBatch& batch);
  void update_config(const ProcessingConfig& config);
  ProcessingConfig config() const;

  static std::vector<std::vector<float>> normalize_channel_major(
      const std::vector<std::int16_t>& samples,
      std::uint16_t channel_count,
      std::uint16_t samples_per_channel,
      double normalization_scale);

  static SignalMetrics compute_metrics(const std::vector<float>& channel);
  static SignalMetrics compute_metrics_scalar(const std::vector<float>& channel);
  static SignalMetrics compute_metrics_simd(const std::vector<float>& channel);
  static SignalMetrics compute_metrics_cuda(const std::vector<float>& channel);
  static std::vector<SignalMetrics> compute_metrics_cuda_batch_channel_major(
      const std::vector<float>& channel_major_samples,
      std::size_t channel_count,
      std::size_t samples_per_channel);
  static MetricsImplementation default_metrics_implementation();
  static bool cuda_metrics_available();
  static const char* to_string(MetricsImplementation implementation);

 private:
  struct ActiveAlarmState {
    Severity severity = Severity::None;
    std::uint64_t started_at = 0;
    std::uint64_t last_seen_at = 0;
  };

  static std::string alarm_key(const std::string& device_id,
                               std::uint16_t channel_no,
                               EventType event_type);
  static Severity severity_from_value(double value,
                                      double warning_threshold,
                                      double critical_threshold);
  static std::uint64_t sequence_duration_ms(const SignalBatch& batch);

  ProcessingConfig config_;
  std::size_t total_events_generated_ = 0;
  std::map<std::string, ActiveAlarmState> active_alarms_;
  mutable std::mutex mutex_;
};

const char* to_string(EventType value);
const char* to_string(Severity value);
const char* to_string(AlarmStatus value);

}  // namespace dofs::signal_processor
