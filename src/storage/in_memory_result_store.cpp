#include "in_memory_result_store.h"

#include <algorithm>
#include <sstream>

namespace dofs::storage {

namespace {

template <typename T>
void trim_front(std::deque<T>& values, std::size_t limit) {
  while (values.size() > limit) {
    values.pop_front();
  }
}

}  // namespace

void InMemoryResultStore::mark_device_seen(const std::string& device_id,
                                           std::uint16_t channel_count,
                                           std::uint64_t last_sequence,
                                           std::uint64_t seen_at) {
  std::lock_guard lock(mutex_);
  auto& device = devices_[device_id];
  device.device_id = device_id;
  device.online = true;
  device.channel_count = channel_count;
  device.last_sequence = last_sequence;
  device.last_seen_at = seen_at;
}

void InMemoryResultStore::refresh_device_states(std::uint64_t now_us,
                                                std::uint64_t offline_after_ms) {
  std::lock_guard lock(mutex_);
  const auto offline_after_us = offline_after_ms * 1000;
  for (auto& [_, device] : devices_) {
    device.online =
        device.last_seen_at != 0 && now_us >= device.last_seen_at &&
        (now_us - device.last_seen_at) <= offline_after_us;
  }
}

void InMemoryResultStore::record_signal_batch(const signal_processor::SignalBatch& batch) {
  std::lock_guard lock(mutex_);
  auto& channels = waveforms_[batch.device_id];
  if (channels.size() < batch.channels.size()) {
    channels.resize(batch.channels.size());
  }

  for (std::size_t channel_index = 0; channel_index < batch.channels.size(); ++channel_index) {
    auto& buffer = channels[channel_index];
    if (!buffer.samples.empty() && buffer.last_sequence + 1 != batch.first_sequence) {
      buffer.samples.clear();
      buffer.first_sequence = 0;
      buffer.last_sequence = 0;
    }

    if (buffer.samples.empty()) {
      buffer.first_sequence = batch.first_sequence;
    }

    for (const auto sample : batch.channels[channel_index]) {
      buffer.samples.push_back(sample);
    }

    trim_front(buffer.samples, kMaxWaveformSamples);
    buffer.last_sequence = batch.last_sequence;
    buffer.updated_at = batch.timestamp_us;
    if (!buffer.samples.empty()) {
      buffer.first_sequence =
          buffer.last_sequence - static_cast<std::uint64_t>(buffer.samples.size()) + 1;
    }
  }
}

void InMemoryResultStore::record_processing_snapshot(
    const signal_processor::ProcessingSnapshot& snapshot) {
  std::lock_guard lock(mutex_);

  for (const auto& event : snapshot.events) {
    recent_events_.push_back(event);
  }
  for (const auto& alarm : snapshot.alarm_changes) {
    recent_alarms_.push_back(alarm);
  }

  trim_front(recent_events_, kMaxRecentEvents);
  trim_front(recent_alarms_, kMaxRecentAlarms);
  metrics_.active_alarm_count = snapshot.active_alarm_count;
}

void InMemoryResultStore::record_config_change(const ConfigChangeRecord& change) {
  std::lock_guard lock(mutex_);
  recent_config_changes_.push_back(change);
  trim_front(recent_config_changes_, kMaxRecentConfigChanges);
}

void InMemoryResultStore::increment_received_frames() {
  std::lock_guard lock(mutex_);
  ++metrics_.frames_received;
}

void InMemoryResultStore::increment_invalid_frames() {
  std::lock_guard lock(mutex_);
  ++metrics_.invalid_frames;
}

void InMemoryResultStore::increment_processed_frames() {
  std::lock_guard lock(mutex_);
  ++metrics_.frames_processed;
}

StoreSnapshot InMemoryResultStore::snapshot() const {
  std::lock_guard lock(mutex_);

  StoreSnapshot snapshot;
  snapshot.devices.reserve(devices_.size());
  for (const auto& [_, device] : devices_) {
    snapshot.devices.push_back(device);
  }
  snapshot.recent_events.assign(recent_events_.begin(), recent_events_.end());
  snapshot.recent_alarms.assign(recent_alarms_.begin(), recent_alarms_.end());
  snapshot.recent_config_changes.assign(recent_config_changes_.begin(),
                                        recent_config_changes_.end());
  snapshot.metrics = metrics_;
  return snapshot;
}

std::optional<WaveformWindow> InMemoryResultStore::read_waveform(
    std::string_view device_id, std::uint16_t channel_no, std::size_t limit) const {
  std::lock_guard lock(mutex_);

  const auto device = waveforms_.find(std::string(device_id));
  if (device == waveforms_.end() || channel_no >= device->second.size()) {
    return std::nullopt;
  }

  const auto& buffer = device->second[channel_no];
  if (buffer.samples.empty()) {
    return std::nullopt;
  }

  const auto capped_limit = std::min(limit, buffer.samples.size());
  const auto start_offset = buffer.samples.size() - capped_limit;
  std::vector<float> samples(buffer.samples.begin() + static_cast<std::ptrdiff_t>(start_offset),
                             buffer.samples.end());
  const auto metrics = signal_processor::SignalPipeline::compute_metrics(samples);

  WaveformWindow waveform;
  waveform.device_id = std::string(device_id);
  waveform.channel_no = channel_no;
  waveform.updated_at = buffer.updated_at;
  waveform.last_sequence = buffer.last_sequence;
  waveform.first_sequence = buffer.first_sequence +
                            static_cast<std::uint64_t>(start_offset);
  waveform.peak_value = metrics.peak_abs;
  waveform.rms_value = metrics.rms;
  waveform.energy_value = metrics.energy;
  waveform.samples = std::move(samples);
  return waveform;
}

}  // namespace dofs::storage
