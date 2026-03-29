#include <vector>

#include <gtest/gtest.h>

#include "signal_pipeline.h"

namespace {

dofs::signal_processor::SignalBatch make_batch(
    const std::vector<std::vector<float>>& channels,
    std::uint64_t timestamp_us = 1'000'000,
    std::uint64_t first_sequence = 1) {
  dofs::signal_processor::SignalBatch batch;
  batch.device_id = "DEV-001";
  batch.first_sequence = first_sequence;
  batch.last_sequence = first_sequence + channels[0].size() - 1;
  batch.timestamp_us = timestamp_us;
  batch.channels = channels;
  return batch;
}

}  // namespace

TEST(SignalPipelineTest, NormalizeChannelMajorSplitsByChannel) {
  const std::vector<std::int16_t> samples = {100, 200, 300, 400, 500, 600};
  const auto channels =
      dofs::signal_processor::SignalPipeline::normalize_channel_major(
          samples, 2, 3, 1000.0);

  ASSERT_EQ(channels.size(), 2U);
  EXPECT_FLOAT_EQ(channels[0][0], 0.1F);
  EXPECT_FLOAT_EQ(channels[0][2], 0.3F);
  EXPECT_FLOAT_EQ(channels[1][0], 0.4F);
  EXPECT_FLOAT_EQ(channels[1][2], 0.6F);
}

TEST(SignalPipelineTest, ComputeMetricsReturnsPeakRmsAndEnergy) {
  const std::vector<float> channel = {1.0F, -1.0F, 1.0F, -1.0F};
  const auto metrics =
      dofs::signal_processor::SignalPipeline::compute_metrics(channel);

  EXPECT_DOUBLE_EQ(metrics.peak_abs, 1.0);
  EXPECT_DOUBLE_EQ(metrics.energy, 4.0);
  EXPECT_DOUBLE_EQ(metrics.rms, 1.0);
}

TEST(SignalPipelineTest, ComputeMetricsSimdMatchesScalar) {
  std::vector<float> channel;
  channel.reserve(257);
  for (int index = 0; index < 257; ++index) {
    const auto sign = (index % 3 == 0) ? -1.0F : 1.0F;
    channel.push_back(sign * static_cast<float>((index % 17) / 16.0));
  }

  const auto scalar =
      dofs::signal_processor::SignalPipeline::compute_metrics_scalar(channel);
  const auto simd =
      dofs::signal_processor::SignalPipeline::compute_metrics_simd(channel);

  EXPECT_NEAR(simd.peak_abs, scalar.peak_abs, 1e-9);
  EXPECT_NEAR(simd.energy, scalar.energy, 1e-6);
  EXPECT_NEAR(simd.rms, scalar.rms, 1e-9);
}

TEST(SignalPipelineTest, ComputeMetricsCudaMatchesScalarWhenAvailable) {
  std::vector<float> channel;
  channel.reserve(4096);
  for (int index = 0; index < 4096; ++index) {
    const auto sign = (index % 5 == 0) ? -1.0F : 1.0F;
    channel.push_back(sign * static_cast<float>((index % 101) / 100.0));
  }

  const auto scalar =
      dofs::signal_processor::SignalPipeline::compute_metrics_scalar(channel);
  const auto cuda =
      dofs::signal_processor::SignalPipeline::compute_metrics_cuda(channel);

  EXPECT_NEAR(cuda.peak_abs, scalar.peak_abs, 1e-6);
  EXPECT_NEAR(cuda.energy, scalar.energy, 1e-3);
  EXPECT_NEAR(cuda.rms, scalar.rms, 1e-6);
}

TEST(SignalPipelineTest, ComputeMetricsCudaBatchMatchesScalarWhenAvailable) {
  constexpr std::size_t channel_count = 4;
  constexpr std::size_t samples_per_channel = 1024;

  std::vector<float> channel_major_samples;
  channel_major_samples.reserve(channel_count * samples_per_channel);

  std::vector<std::vector<float>> channels(channel_count);
  for (std::size_t channel = 0; channel < channel_count; ++channel) {
    channels[channel].reserve(samples_per_channel);
    for (std::size_t index = 0; index < samples_per_channel; ++index) {
      const auto sign = ((index + channel) % 7 == 0) ? -1.0F : 1.0F;
      const auto sample = sign * static_cast<float>(((index * 3 + channel * 11) % 101) / 100.0);
      channels[channel].push_back(sample);
      channel_major_samples.push_back(sample);
    }
  }

  const auto cuda_results =
      dofs::signal_processor::SignalPipeline::compute_metrics_cuda_batch_channel_major(
          channel_major_samples, channel_count, samples_per_channel);

  ASSERT_EQ(cuda_results.size(), channel_count);
  for (std::size_t channel = 0; channel < channel_count; ++channel) {
    const auto scalar =
        dofs::signal_processor::SignalPipeline::compute_metrics_scalar(channels[channel]);
    EXPECT_NEAR(cuda_results[channel].peak_abs, scalar.peak_abs, 1e-6);
    EXPECT_NEAR(cuda_results[channel].energy, scalar.energy, 1e-2);
    EXPECT_NEAR(cuda_results[channel].rms, scalar.rms, 1e-6);
  }
}

TEST(SignalPipelineTest, VibrationEventTriggersActiveAlarm) {
  dofs::signal_processor::SignalPipeline pipeline;
  const auto batch =
      make_batch({{0.1F, 0.2F, 0.95F, 0.2F}, {0.0F, 0.1F, 0.1F, 0.0F}});

  const auto snapshot = pipeline.process(batch);
  ASSERT_EQ(snapshot.events.size(), 1U);
  EXPECT_EQ(snapshot.events[0].event_type,
            dofs::signal_processor::EventType::Vibration);
  ASSERT_EQ(snapshot.alarm_changes.size(), 1U);
  EXPECT_EQ(snapshot.alarm_changes[0].status,
            dofs::signal_processor::AlarmStatus::Active);
}

TEST(SignalPipelineTest, EnergyEventTriggersActiveAlarm) {
  dofs::signal_processor::ProcessingConfig config;
  config.energy_warning = 1.0;
  config.energy_critical = 2.0;

  dofs::signal_processor::SignalPipeline pipeline(config);
  const auto batch =
      make_batch({{1.0F, 1.0F, 1.0F, 1.0F}, {0.0F, 0.0F, 0.0F, 0.0F}});

  const auto snapshot = pipeline.process(batch);
  ASSERT_EQ(snapshot.events.size(), 2U);
  EXPECT_EQ(snapshot.events[1].event_type,
            dofs::signal_processor::EventType::Energy);
}

TEST(SignalPipelineTest, AlarmRecoveryEmitsRecoveredStatusAfterCooldown) {
  dofs::signal_processor::ProcessingConfig config;
  config.cooldown_ms = 1;

  dofs::signal_processor::SignalPipeline pipeline(config);
  auto active_batch =
      make_batch({{0.9F, 0.9F, 0.9F, 0.9F}}, 1'000'000, 1);
  pipeline.process(active_batch);

  auto idle_batch =
      make_batch({{0.1F, 0.1F, 0.1F, 0.1F}}, 1'005'000, 5);
  const auto snapshot = pipeline.process(idle_batch);

  ASSERT_EQ(snapshot.alarm_changes.size(), 1U);
  EXPECT_EQ(snapshot.alarm_changes[0].status,
            dofs::signal_processor::AlarmStatus::Recovered);
}

TEST(SignalPipelineTest, UpdateConfigChangesThresholds) {
  dofs::signal_processor::SignalPipeline pipeline;
  dofs::signal_processor::ProcessingConfig config = pipeline.config();
  config.vibration_warning = 0.2;
  config.vibration_critical = 0.4;
  pipeline.update_config(config);

  const auto snapshot =
      pipeline.process(make_batch({{0.0F, 0.0F, 0.3F, 0.0F}}));
  ASSERT_EQ(snapshot.events.size(), 1U);
  EXPECT_EQ(snapshot.events[0].severity, dofs::signal_processor::Severity::Warning);
}
