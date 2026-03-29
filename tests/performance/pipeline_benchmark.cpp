#include <chrono>
#include <cstdint>
#include <iomanip>
#include <iostream>
#include <vector>

#include "signal_pipeline.h"

namespace {

std::vector<std::vector<float>> make_channels(std::size_t channel_count,
                                              std::size_t samples_per_channel) {
  std::vector<std::vector<float>> channels(channel_count);
  for (std::size_t channel = 0; channel < channel_count; ++channel) {
    auto& values = channels[channel];
    values.reserve(samples_per_channel);
    for (std::size_t index = 0; index < samples_per_channel; ++index) {
      float sample = static_cast<float>(((index + channel * 13) % 100) / 100.0);
      if (channel == 1 && index > samples_per_channel / 3 &&
          index < samples_per_channel / 2) {
        sample = 0.98F;
      }
      values.push_back(sample);
    }
  }
  return channels;
}

std::vector<float> make_metric_channel(std::size_t sample_count) {
  std::vector<float> values;
  values.reserve(sample_count);
  for (std::size_t index = 0; index < sample_count; ++index) {
    float sample = static_cast<float>(((index * 7) % 1000) / 1000.0);
    if (index % 97 == 0) {
      sample = -0.99F;
    }
    values.push_back(sample);
  }
  return values;
}

std::vector<float> flatten_channel_major(const std::vector<std::vector<float>>& channels) {
  std::vector<float> flattened;
  if (channels.empty()) {
    return flattened;
  }

  const auto samples_per_channel = channels.front().size();
  flattened.reserve(channels.size() * samples_per_channel);
  for (const auto& channel : channels) {
    flattened.insert(flattened.end(), channel.begin(), channel.end());
  }
  return flattened;
}

}  // namespace

int main() {
  dofs::signal_processor::SignalPipeline pipeline;
  constexpr std::size_t channel_count = 4;
  constexpr std::size_t samples_per_channel = 256;
  constexpr std::size_t iterations = 20000;
  constexpr std::size_t metric_samples = 262144;
  constexpr std::size_t metric_iterations = 200;
  constexpr std::size_t batch_metric_channels = 64;
  constexpr std::size_t batch_metric_samples = 65536;
  constexpr std::size_t batch_metric_iterations = 50;

  const auto channels = make_channels(channel_count, samples_per_channel);
  const auto metric_channel = make_metric_channel(metric_samples);
  const auto batch_metric_channels_data =
      make_channels(batch_metric_channels, batch_metric_samples);
  const auto batch_metric_flattened = flatten_channel_major(batch_metric_channels_data);
  dofs::signal_processor::SignalBatch batch;
  batch.device_id = "BENCH-001";
  batch.first_sequence = 1;
  batch.last_sequence = samples_per_channel;
  batch.timestamp_us = 1'000'000;
  batch.channels = channels;

  volatile double scalar_sink = 0.0;
  volatile double simd_sink = 0.0;
  volatile double cuda_sink = 0.0;
  volatile double batch_scalar_sink = 0.0;
  volatile double batch_cuda_sink = 0.0;

  const auto scalar_begin = std::chrono::steady_clock::now();
  for (std::size_t iteration = 0; iteration < metric_iterations; ++iteration) {
    scalar_sink +=
        dofs::signal_processor::SignalPipeline::compute_metrics_scalar(metric_channel).energy;
  }
  const auto scalar_end = std::chrono::steady_clock::now();

  const auto simd_begin = std::chrono::steady_clock::now();
  for (std::size_t iteration = 0; iteration < metric_iterations; ++iteration) {
    simd_sink +=
        dofs::signal_processor::SignalPipeline::compute_metrics_simd(metric_channel).energy;
  }
  const auto simd_end = std::chrono::steady_clock::now();

  bool cuda_available = dofs::signal_processor::SignalPipeline::cuda_metrics_available();
  long long cuda_elapsed_us = -1;
  long long batch_scalar_elapsed_us = -1;
  long long batch_cuda_elapsed_us = -1;
  if (cuda_available) {
    const auto cuda_begin = std::chrono::steady_clock::now();
    for (std::size_t iteration = 0; iteration < metric_iterations; ++iteration) {
      cuda_sink +=
          dofs::signal_processor::SignalPipeline::compute_metrics_cuda(metric_channel).energy;
    }
    const auto cuda_end = std::chrono::steady_clock::now();
    cuda_elapsed_us =
        std::chrono::duration_cast<std::chrono::microseconds>(cuda_end - cuda_begin).count();

    const auto batch_scalar_begin = std::chrono::steady_clock::now();
    for (std::size_t iteration = 0; iteration < batch_metric_iterations; ++iteration) {
      for (const auto& channel : batch_metric_channels_data) {
        batch_scalar_sink +=
            dofs::signal_processor::SignalPipeline::compute_metrics_simd(channel).energy;
      }
    }
    const auto batch_scalar_end = std::chrono::steady_clock::now();
    batch_scalar_elapsed_us = std::chrono::duration_cast<std::chrono::microseconds>(
                                  batch_scalar_end - batch_scalar_begin)
                                  .count();

    const auto batch_cuda_begin = std::chrono::steady_clock::now();
    for (std::size_t iteration = 0; iteration < batch_metric_iterations; ++iteration) {
      const auto metrics =
          dofs::signal_processor::SignalPipeline::compute_metrics_cuda_batch_channel_major(
              batch_metric_flattened, batch_metric_channels, batch_metric_samples);
      for (const auto& metric : metrics) {
        batch_cuda_sink += metric.energy;
      }
    }
    const auto batch_cuda_end = std::chrono::steady_clock::now();
    batch_cuda_elapsed_us = std::chrono::duration_cast<std::chrono::microseconds>(
                                batch_cuda_end - batch_cuda_begin)
                                .count();
  }

  const auto begin = std::chrono::steady_clock::now();
  std::size_t total_events = 0;

  for (std::size_t index = 0; index < iterations; ++index) {
    batch.first_sequence = static_cast<std::uint64_t>(index * samples_per_channel + 1);
    batch.last_sequence = batch.first_sequence + samples_per_channel - 1;
    batch.timestamp_us = 1'000'000 + static_cast<std::uint64_t>(index * 1000);
    const auto snapshot = pipeline.process(batch);
    total_events += snapshot.events.size();
  }

  const auto end = std::chrono::steady_clock::now();
  const auto elapsed_us =
      std::chrono::duration_cast<std::chrono::microseconds>(end - begin).count();
  const auto avg_us = static_cast<double>(elapsed_us) / static_cast<double>(iterations);
  const auto throughput =
      static_cast<double>(iterations) / (static_cast<double>(elapsed_us) / 1'000'000.0);
  const auto scalar_elapsed_us =
      std::chrono::duration_cast<std::chrono::microseconds>(scalar_end - scalar_begin).count();
  const auto simd_elapsed_us =
      std::chrono::duration_cast<std::chrono::microseconds>(simd_end - simd_begin).count();
  const auto simd_speedup =
      simd_elapsed_us > 0 ? static_cast<double>(scalar_elapsed_us) /
                                static_cast<double>(simd_elapsed_us)
                          : 0.0;
  const auto cuda_speedup =
      (cuda_available && cuda_elapsed_us > 0)
          ? static_cast<double>(scalar_elapsed_us) / static_cast<double>(cuda_elapsed_us)
          : 0.0;
  const auto batch_cuda_speedup =
      (cuda_available && batch_scalar_elapsed_us > 0 && batch_cuda_elapsed_us > 0)
          ? static_cast<double>(batch_scalar_elapsed_us) /
                static_cast<double>(batch_cuda_elapsed_us)
          : 0.0;

  std::cout << "DOFS pipeline benchmark\n";
  std::cout << "default_metrics_impl="
            << dofs::signal_processor::SignalPipeline::to_string(
                   dofs::signal_processor::SignalPipeline::default_metrics_implementation())
            << '\n';
  std::cout << "cuda_metrics_available=" << (cuda_available ? "true" : "false") << '\n';
  std::cout << "iterations=" << iterations << '\n';
  std::cout << "channel_count=" << channel_count << '\n';
  std::cout << "samples_per_channel=" << samples_per_channel << '\n';
  std::cout << "metric_samples=" << metric_samples << '\n';
  std::cout << "metric_iterations=" << metric_iterations << '\n';
  std::cout << "batch_metric_channels=" << batch_metric_channels << '\n';
  std::cout << "batch_metric_samples=" << batch_metric_samples << '\n';
  std::cout << "batch_metric_iterations=" << batch_metric_iterations << '\n';
  std::cout << "scalar_metrics_elapsed_us=" << scalar_elapsed_us << '\n';
  std::cout << "simd_metrics_elapsed_us=" << simd_elapsed_us << '\n';
  std::cout << std::fixed << std::setprecision(3);
  std::cout << "simd_speedup_vs_scalar=" << simd_speedup << '\n';
  if (cuda_available) {
    std::cout << "cuda_metrics_elapsed_us=" << cuda_elapsed_us << '\n';
    std::cout << "cuda_speedup_vs_scalar=" << cuda_speedup << '\n';
    std::cout << "batch_scalar_metrics_elapsed_us=" << batch_scalar_elapsed_us << '\n';
    std::cout << "batch_cuda_metrics_elapsed_us=" << batch_cuda_elapsed_us << '\n';
    std::cout << "batch_cuda_speedup_vs_simd=" << batch_cuda_speedup << '\n';
  } else {
    std::cout << "cuda_metrics_elapsed_us=unavailable\n";
    std::cout << "cuda_speedup_vs_scalar=unavailable\n";
    std::cout << "batch_scalar_metrics_elapsed_us=unavailable\n";
    std::cout << "batch_cuda_metrics_elapsed_us=unavailable\n";
    std::cout << "batch_cuda_speedup_vs_simd=unavailable\n";
  }
  std::cout << "elapsed_us=" << elapsed_us << '\n';
  std::cout << "avg_batch_us=" << avg_us << '\n';
  std::cout << "throughput_batches_per_sec=" << throughput << '\n';
  std::cout << "total_events=" << total_events << '\n';
  std::cout << "scalar_sink=" << scalar_sink << '\n';
  std::cout << "simd_sink=" << simd_sink << '\n';
  std::cout << "cuda_sink=" << cuda_sink << '\n';
  std::cout << "batch_scalar_sink=" << batch_scalar_sink << '\n';
  std::cout << "batch_cuda_sink=" << batch_cuda_sink << '\n';
  return 0;
}
