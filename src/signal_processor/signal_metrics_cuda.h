#pragma once

#include <cstddef>
#include <vector>

#include "signal_pipeline.h"

namespace dofs::signal_processor::cuda_accel {

bool metrics_available() noexcept;
SignalMetrics compute_metrics(const float* samples, std::size_t count);
std::vector<SignalMetrics> compute_metrics_batch(const float* channel_major_samples,
                                                 std::size_t channel_count,
                                                 std::size_t samples_per_channel);

}  // namespace dofs::signal_processor::cuda_accel
