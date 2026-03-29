#include "signal_pipeline.h"

#include <algorithm>
#include <cmath>
#include <stdexcept>

#if defined(__SSE__) || defined(_M_X64) || defined(_M_IX86_FP)
#include <immintrin.h>
#endif

#if defined(DOFS_HAS_CUDA) && DOFS_HAS_CUDA
#include "signal_metrics_cuda.h"
#endif

namespace dofs::signal_processor {

namespace {

std::optional<SignalEvent> make_event(const SignalBatch& batch,
                                      std::uint16_t channel_no,
                                      EventType event_type,
                                      Severity severity,
                                      const SignalMetrics& metrics) {
  if (severity == Severity::None) {
    return std::nullopt;
  }

  SignalEvent event;
  event.device_id = batch.device_id;
  event.sequence_range = {batch.first_sequence, batch.last_sequence};
  event.channel_no = channel_no;
  event.event_type = event_type;
  event.severity = severity;
  event.started_at = batch.timestamp_us;
  event.ended_at = batch.timestamp_us;
  event.duration_ms = 0;
  event.peak_value = metrics.peak_abs;
  event.rms_value = metrics.rms;
  event.energy_value = metrics.energy;
  return event;
}

}  // namespace

SignalPipeline::SignalPipeline(ProcessingConfig config) : config_(config) {}

ProcessingSnapshot SignalPipeline::process(const SignalBatch& batch) {
  std::lock_guard lock(mutex_);

  ProcessingSnapshot snapshot;
  const auto config_copy = config_;
  const auto frame_duration_ms = sequence_duration_ms(batch);

  for (std::size_t channel_index = 0; channel_index < batch.channels.size();
       ++channel_index) {
    const auto metrics = compute_metrics(batch.channels[channel_index]);

    const auto vibration_severity = severity_from_value(
        metrics.peak_abs, config_copy.vibration_warning, config_copy.vibration_critical);
    const auto energy_severity = severity_from_value(
        metrics.energy, config_copy.energy_warning, config_copy.energy_critical);

    auto maybe_vibration_event = make_event(
        batch, static_cast<std::uint16_t>(channel_index), EventType::Vibration,
        vibration_severity, metrics);
    auto maybe_energy_event = make_event(
        batch, static_cast<std::uint16_t>(channel_index), EventType::Energy,
        energy_severity, metrics);

    if (maybe_vibration_event.has_value()) {
      maybe_vibration_event->ended_at += frame_duration_ms * 1000;
      maybe_vibration_event->duration_ms = frame_duration_ms;
      snapshot.events.push_back(*maybe_vibration_event);
    }
    if (maybe_energy_event.has_value()) {
      maybe_energy_event->ended_at += frame_duration_ms * 1000;
      maybe_energy_event->duration_ms = frame_duration_ms;
      snapshot.events.push_back(*maybe_energy_event);
    }

    for (const auto event_type : {EventType::Vibration, EventType::Energy}) {
      const auto key =
          alarm_key(batch.device_id, static_cast<std::uint16_t>(channel_index), event_type);
      const auto active = active_alarms_.find(key);
      const auto severity =
          event_type == EventType::Vibration ? vibration_severity : energy_severity;
      const auto now_us = batch.timestamp_us;

      if (severity != Severity::None) {
        if (active == active_alarms_.end()) {
          active_alarms_[key] = {
              .severity = severity,
              .started_at = now_us,
              .last_seen_at = now_us,
          };

          snapshot.alarm_changes.push_back({
              .alarm_key = key,
              .device_id = batch.device_id,
              .channel_no = static_cast<std::uint16_t>(channel_index),
              .event_type = event_type,
              .severity = severity,
              .status = AlarmStatus::Active,
              .changed_at = now_us,
              .started_at = now_us,
              .ended_at = now_us,
          });
        } else {
          active->second.last_seen_at = now_us;
          active->second.severity =
              static_cast<int>(severity) > static_cast<int>(active->second.severity)
                  ? severity
                  : active->second.severity;
        }
      } else if (active != active_alarms_.end()) {
        const auto cooldown_us = config_copy.cooldown_ms * 1000;
        if (now_us >= active->second.last_seen_at &&
            now_us - active->second.last_seen_at >= cooldown_us) {
          snapshot.alarm_changes.push_back({
              .alarm_key = key,
              .device_id = batch.device_id,
              .channel_no = static_cast<std::uint16_t>(channel_index),
              .event_type = event_type,
              .severity = active->second.severity,
              .status = AlarmStatus::Recovered,
              .changed_at = now_us,
              .started_at = active->second.started_at,
              .ended_at = active->second.last_seen_at,
          });
          active_alarms_.erase(active);
        }
      }
    }
  }

  total_events_generated_ += snapshot.events.size();
  snapshot.active_alarm_count = active_alarms_.size();
  snapshot.total_events_generated = total_events_generated_;
  return snapshot;
}

void SignalPipeline::update_config(const ProcessingConfig& config) {
  std::lock_guard lock(mutex_);
  config_ = config;
}

ProcessingConfig SignalPipeline::config() const {
  std::lock_guard lock(mutex_);
  return config_;
}

std::vector<std::vector<float>> SignalPipeline::normalize_channel_major(
    const std::vector<std::int16_t>& samples,
    std::uint16_t channel_count,
    std::uint16_t samples_per_channel,
    double normalization_scale) {
  const auto expected = static_cast<std::size_t>(channel_count) *
                        static_cast<std::size_t>(samples_per_channel);
  if (samples.size() != expected) {
    throw std::runtime_error("sample dimensions do not match channel layout");
  }

  std::vector<std::vector<float>> channels(channel_count);
  for (auto& channel : channels) {
    channel.reserve(samples_per_channel);
  }

  for (std::size_t channel = 0; channel < channel_count; ++channel) {
    for (std::size_t sample_index = 0; sample_index < samples_per_channel; ++sample_index) {
      const auto raw = samples[channel * samples_per_channel + sample_index];
      channels[channel].push_back(static_cast<float>(raw / normalization_scale));
    }
  }

  return channels;
}

SignalMetrics SignalPipeline::compute_metrics(const std::vector<float>& channel) {
#if defined(__SSE__) || defined(_M_X64) || defined(_M_IX86_FP)
  return compute_metrics_simd(channel);
#else
  return compute_metrics_scalar(channel);
#endif
}

SignalMetrics SignalPipeline::compute_metrics_scalar(const std::vector<float>& channel) {
  SignalMetrics metrics;
  if (channel.empty()) {
    return metrics;
  }

  double energy = 0.0;
  double peak_abs = 0.0;
  for (const auto sample : channel) {
    const auto abs_value = std::abs(static_cast<double>(sample));
    peak_abs = std::max(peak_abs, abs_value);
    energy += abs_value * abs_value;
  }

  metrics.peak_abs = peak_abs;
  metrics.energy = energy;
  metrics.rms = std::sqrt(energy / static_cast<double>(channel.size()));
  return metrics;
}

SignalMetrics SignalPipeline::compute_metrics_simd(const std::vector<float>& channel) {
#if defined(__SSE__) || defined(_M_X64) || defined(_M_IX86_FP)
  SignalMetrics metrics;
  if (channel.empty()) {
    return metrics;
  }

  constexpr std::size_t simd_width = 4;
  const std::size_t simd_count = channel.size() / simd_width;
  const std::size_t simd_end = simd_count * simd_width;

  const auto* values = channel.data();
  const auto sign_mask = _mm_set1_ps(-0.0F);
  auto energy_sum = _mm_setzero_ps();
  auto peak_max = _mm_setzero_ps();

  for (std::size_t index = 0; index < simd_end; index += simd_width) {
    const auto samples = _mm_loadu_ps(values + index);
    const auto abs_values = _mm_andnot_ps(sign_mask, samples);
    peak_max = _mm_max_ps(peak_max, abs_values);
    energy_sum = _mm_add_ps(energy_sum, _mm_mul_ps(abs_values, abs_values));
  }

  alignas(16) float peak_buffer[simd_width];
  alignas(16) float energy_buffer[simd_width];
  _mm_store_ps(peak_buffer, peak_max);
  _mm_store_ps(energy_buffer, energy_sum);

  double peak_abs = 0.0;
  double energy = 0.0;
  for (std::size_t lane = 0; lane < simd_width; ++lane) {
    peak_abs = std::max(peak_abs, static_cast<double>(peak_buffer[lane]));
    energy += static_cast<double>(energy_buffer[lane]);
  }

  for (std::size_t index = simd_end; index < channel.size(); ++index) {
    const auto abs_value = std::abs(static_cast<double>(channel[index]));
    peak_abs = std::max(peak_abs, abs_value);
    energy += abs_value * abs_value;
  }

  metrics.peak_abs = peak_abs;
  metrics.energy = energy;
  metrics.rms = std::sqrt(energy / static_cast<double>(channel.size()));
  return metrics;
#else
  return compute_metrics_scalar(channel);
#endif
}

SignalMetrics SignalPipeline::compute_metrics_cuda(const std::vector<float>& channel) {
  if (channel.empty()) {
    return {};
  }

#if defined(DOFS_HAS_CUDA) && DOFS_HAS_CUDA
  if (cuda_accel::metrics_available()) {
    try {
      return cuda_accel::compute_metrics(channel.data(), channel.size());
    } catch (const std::exception&) {
      // Keep the public API stable even when CUDA runtime issues occur.
    }
  }
#endif

  return compute_metrics_scalar(channel);
}

std::vector<SignalMetrics> SignalPipeline::compute_metrics_cuda_batch_channel_major(
    const std::vector<float>& channel_major_samples,
    std::size_t channel_count,
    std::size_t samples_per_channel) {
  if (channel_count == 0 || samples_per_channel == 0) {
    return {};
  }

  const auto expected_samples = channel_count * samples_per_channel;
  if (channel_major_samples.size() != expected_samples) {
    throw std::runtime_error("channel-major dimensions do not match sample count");
  }

#if defined(DOFS_HAS_CUDA) && DOFS_HAS_CUDA
  if (cuda_accel::metrics_available()) {
    try {
      return cuda_accel::compute_metrics_batch(
          channel_major_samples.data(), channel_count, samples_per_channel);
    } catch (const std::exception&) {
      // Fall back to CPU below.
    }
  }
#endif

  std::vector<SignalMetrics> results;
  results.reserve(channel_count);
  for (std::size_t channel = 0; channel < channel_count; ++channel) {
    const auto begin = channel_major_samples.begin() +
                       static_cast<std::ptrdiff_t>(channel * samples_per_channel);
    const auto end = begin + static_cast<std::ptrdiff_t>(samples_per_channel);
    results.push_back(compute_metrics_scalar(std::vector<float>(begin, end)));
  }
  return results;
}

MetricsImplementation SignalPipeline::default_metrics_implementation() {
#if defined(__SSE__) || defined(_M_X64) || defined(_M_IX86_FP)
  return MetricsImplementation::Simd;
#else
  return MetricsImplementation::Scalar;
#endif
}

bool SignalPipeline::cuda_metrics_available() {
#if defined(DOFS_HAS_CUDA) && DOFS_HAS_CUDA
  return cuda_accel::metrics_available();
#else
  return false;
#endif
}

const char* SignalPipeline::to_string(MetricsImplementation implementation) {
  switch (implementation) {
    case MetricsImplementation::Scalar:
      return "scalar";
    case MetricsImplementation::Simd:
      return "simd";
    case MetricsImplementation::Cuda:
      return "cuda";
  }
  return "unknown";
}

std::string SignalPipeline::alarm_key(const std::string& device_id,
                                      std::uint16_t channel_no,
                                      EventType event_type) {
  return device_id + ":" + std::to_string(channel_no) + ":" +
         dofs::signal_processor::to_string(event_type);
}

Severity SignalPipeline::severity_from_value(double value,
                                             double warning_threshold,
                                             double critical_threshold) {
  if (value >= critical_threshold) {
    return Severity::Critical;
  }
  if (value >= warning_threshold) {
    return Severity::Warning;
  }
  return Severity::None;
}

std::uint64_t SignalPipeline::sequence_duration_ms(const SignalBatch& batch) {
  if (batch.last_sequence < batch.first_sequence) {
    return 0;
  }
  return batch.last_sequence - batch.first_sequence + 1;
}

const char* to_string(EventType value) {
  switch (value) {
    case EventType::Vibration:
      return "vibration";
    case EventType::Energy:
      return "energy";
  }
  return "unknown";
}

const char* to_string(Severity value) {
  switch (value) {
    case Severity::None:
      return "none";
    case Severity::Warning:
      return "warning";
    case Severity::Critical:
      return "critical";
  }
  return "unknown";
}

const char* to_string(AlarmStatus value) {
  switch (value) {
    case AlarmStatus::Active:
      return "active";
    case AlarmStatus::Recovered:
      return "recovered";
  }
  return "unknown";
}

}  // namespace dofs::signal_processor
