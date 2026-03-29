#include "signal_metrics_cuda.h"

#include <cuda_runtime.h>

#include <cmath>
#include <mutex>
#include <stdexcept>
#include <vector>

namespace dofs::signal_processor::cuda_accel {

namespace {

constexpr int kThreadsPerBlock = 256;
constexpr int kMaxBlocks = 128;

struct RuntimeState {
  bool initialized = false;
  bool available = false;
};

struct Workspace {
  float* device_samples = nullptr;
  float* device_block_peaks = nullptr;
  float* device_block_energies = nullptr;
  float* host_block_peaks = nullptr;
  float* host_block_energies = nullptr;
  std::size_t sample_capacity = 0;
  int block_capacity = 0;
  cudaStream_t stream = nullptr;

  ~Workspace() {
    if (device_samples != nullptr) {
      cudaFree(device_samples);
    }
    if (device_block_peaks != nullptr) {
      cudaFree(device_block_peaks);
    }
    if (device_block_energies != nullptr) {
      cudaFree(device_block_energies);
    }
    if (host_block_peaks != nullptr) {
      cudaFreeHost(host_block_peaks);
    }
    if (host_block_energies != nullptr) {
      cudaFreeHost(host_block_energies);
    }
    if (stream != nullptr) {
      cudaStreamDestroy(stream);
    }
  }
};

RuntimeState& runtime_state() {
  static RuntimeState state;
  return state;
}

Workspace& workspace() {
  static Workspace state;
  return state;
}

std::mutex& runtime_mutex() {
  static std::mutex mutex;
  return mutex;
}

void throw_if_failed(cudaError_t error, const char* message) {
  if (error != cudaSuccess) {
    throw std::runtime_error(std::string(message) + ": " + cudaGetErrorString(error));
  }
}

__global__ void metrics_reduce_kernel(const float* samples,
                                      std::size_t count,
                                      float* block_peaks,
                                      float* block_energies) {
  extern __shared__ float shared[];
  float* shared_peaks = shared;
  float* shared_energies = shared + blockDim.x;

  const auto thread_index = static_cast<std::size_t>(blockIdx.x) * blockDim.x + threadIdx.x;
  const auto stride = static_cast<std::size_t>(gridDim.x) * blockDim.x;

  float local_peak = 0.0F;
  float local_energy = 0.0F;
  for (std::size_t index = thread_index; index < count; index += stride) {
    const float value = fabsf(samples[index]);
    local_peak = fmaxf(local_peak, value);
    local_energy += value * value;
  }

  shared_peaks[threadIdx.x] = local_peak;
  shared_energies[threadIdx.x] = local_energy;
  __syncthreads();

  for (unsigned int stride_width = blockDim.x / 2; stride_width > 0; stride_width >>= 1) {
    if (threadIdx.x < stride_width) {
      shared_peaks[threadIdx.x] =
          fmaxf(shared_peaks[threadIdx.x], shared_peaks[threadIdx.x + stride_width]);
      shared_energies[threadIdx.x] += shared_energies[threadIdx.x + stride_width];
    }
    __syncthreads();
  }

  if (threadIdx.x == 0) {
    block_peaks[blockIdx.x] = shared_peaks[0];
    block_energies[blockIdx.x] = shared_energies[0];
  }
}

__global__ void metrics_reduce_batch_kernel(const float* channel_major_samples,
                                            std::size_t samples_per_channel,
                                            int blocks_per_channel,
                                            float* partial_peaks,
                                            float* partial_energies) {
  extern __shared__ float shared[];
  float* shared_peaks = shared;
  float* shared_energies = shared + blockDim.x;

  const int global_block = static_cast<int>(blockIdx.x);
  const int channel_index = global_block / blocks_per_channel;
  const int channel_block_index = global_block % blocks_per_channel;
  const std::size_t channel_offset =
      static_cast<std::size_t>(channel_index) * samples_per_channel;

  float local_peak = 0.0F;
  float local_energy = 0.0F;
  for (std::size_t index = static_cast<std::size_t>(channel_block_index) * blockDim.x +
                           static_cast<std::size_t>(threadIdx.x);
       index < samples_per_channel;
       index += static_cast<std::size_t>(blocks_per_channel) * blockDim.x) {
    const float value = fabsf(channel_major_samples[channel_offset + index]);
    local_peak = fmaxf(local_peak, value);
    local_energy += value * value;
  }

  shared_peaks[threadIdx.x] = local_peak;
  shared_energies[threadIdx.x] = local_energy;
  __syncthreads();

  for (unsigned int stride_width = blockDim.x / 2; stride_width > 0; stride_width >>= 1) {
    if (threadIdx.x < stride_width) {
      shared_peaks[threadIdx.x] =
          fmaxf(shared_peaks[threadIdx.x], shared_peaks[threadIdx.x + stride_width]);
      shared_energies[threadIdx.x] += shared_energies[threadIdx.x + stride_width];
    }
    __syncthreads();
  }

  if (threadIdx.x == 0) {
    partial_peaks[global_block] = shared_peaks[0];
    partial_energies[global_block] = shared_energies[0];
  }
}

}  // namespace

bool metrics_available() noexcept {
  auto& state = runtime_state();
  if (state.initialized) {
    return state.available;
  }

  std::lock_guard lock(runtime_mutex());
  if (state.initialized) {
    return state.available;
  }

  int device_count = 0;
  state.available = (cudaGetDeviceCount(&device_count) == cudaSuccess) && device_count > 0;
  state.initialized = true;
  return state.available;
}

SignalMetrics compute_metrics(const float* samples, std::size_t count) {
  SignalMetrics metrics;
  if (samples == nullptr || count == 0) {
    return metrics;
  }

  if (!metrics_available()) {
    throw std::runtime_error("CUDA device is not available");
  }

  const int blocks = static_cast<int>(
      std::min<std::size_t>(kMaxBlocks, (count + kThreadsPerBlock - 1) / kThreadsPerBlock));
  auto& ws = workspace();
  std::lock_guard lock(runtime_mutex());

  try {
    if (ws.stream == nullptr) {
      throw_if_failed(cudaStreamCreate(&ws.stream), "cudaStreamCreate");
    }

    if (count > ws.sample_capacity) {
      if (ws.device_samples != nullptr) {
        throw_if_failed(cudaFree(ws.device_samples), "cudaFree device_samples");
      }
      throw_if_failed(cudaMalloc(&ws.device_samples, count * sizeof(float)),
                      "cudaMalloc device_samples");
      ws.sample_capacity = count;
    }

    if (blocks > ws.block_capacity) {
      if (ws.device_block_peaks != nullptr) {
        throw_if_failed(cudaFree(ws.device_block_peaks), "cudaFree device_block_peaks");
      }
      if (ws.device_block_energies != nullptr) {
        throw_if_failed(cudaFree(ws.device_block_energies),
                        "cudaFree device_block_energies");
      }
      if (ws.host_block_peaks != nullptr) {
        throw_if_failed(cudaFreeHost(ws.host_block_peaks), "cudaFreeHost host_block_peaks");
      }
      if (ws.host_block_energies != nullptr) {
        throw_if_failed(cudaFreeHost(ws.host_block_energies),
                        "cudaFreeHost host_block_energies");
      }

      throw_if_failed(cudaMalloc(&ws.device_block_peaks, blocks * sizeof(float)),
                      "cudaMalloc device_block_peaks");
      throw_if_failed(cudaMalloc(&ws.device_block_energies, blocks * sizeof(float)),
                      "cudaMalloc device_block_energies");
      throw_if_failed(cudaMallocHost(&ws.host_block_peaks, blocks * sizeof(float)),
                      "cudaMallocHost host_block_peaks");
      throw_if_failed(cudaMallocHost(&ws.host_block_energies, blocks * sizeof(float)),
                      "cudaMallocHost host_block_energies");
      ws.block_capacity = blocks;
    }

    throw_if_failed(cudaMemcpyAsync(ws.device_samples,
                                    samples,
                                    count * sizeof(float),
                                    cudaMemcpyHostToDevice,
                                    ws.stream),
                    "cudaMemcpyAsync host_to_device");

    metrics_reduce_kernel<<<blocks,
                            kThreadsPerBlock,
                            static_cast<std::size_t>(kThreadsPerBlock * 2) * sizeof(float),
                            ws.stream>>>(ws.device_samples,
                                         count,
                                         ws.device_block_peaks,
                                         ws.device_block_energies);

    throw_if_failed(cudaGetLastError(), "metrics_reduce_kernel launch");

    throw_if_failed(cudaMemcpyAsync(ws.host_block_peaks,
                                    ws.device_block_peaks,
                                    blocks * sizeof(float),
                                    cudaMemcpyDeviceToHost,
                                    ws.stream),
                    "cudaMemcpyAsync peaks_to_host");
    throw_if_failed(cudaMemcpyAsync(ws.host_block_energies,
                                    ws.device_block_energies,
                                    blocks * sizeof(float),
                                    cudaMemcpyDeviceToHost,
                                    ws.stream),
                    "cudaMemcpyAsync energies_to_host");
    throw_if_failed(cudaStreamSynchronize(ws.stream), "cudaStreamSynchronize");

    double peak_abs = 0.0;
    double energy = 0.0;
    for (int block = 0; block < blocks; ++block) {
      peak_abs = std::max(peak_abs, static_cast<double>(ws.host_block_peaks[block]));
      energy += static_cast<double>(ws.host_block_energies[block]);
    }

    metrics.peak_abs = peak_abs;
    metrics.energy = energy;
    metrics.rms = std::sqrt(energy / static_cast<double>(count));
  } catch (...) {
    throw;
  }
  return metrics;
}

std::vector<SignalMetrics> compute_metrics_batch(const float* channel_major_samples,
                                                 std::size_t channel_count,
                                                 std::size_t samples_per_channel) {
  if (channel_major_samples == nullptr || channel_count == 0 || samples_per_channel == 0) {
    return {};
  }

  if (!metrics_available()) {
    throw std::runtime_error("CUDA device is not available");
  }

  auto& ws = workspace();
  std::lock_guard lock(runtime_mutex());
  const std::size_t total_samples = channel_count * samples_per_channel;
  const int blocks_per_channel = static_cast<int>(std::min<std::size_t>(
      32, std::max<std::size_t>(1, (samples_per_channel + (kThreadsPerBlock * 8 - 1)) /
                                       (kThreadsPerBlock * 8))));
  const int total_blocks = static_cast<int>(channel_count) * blocks_per_channel;

  try {
    if (ws.stream == nullptr) {
      throw_if_failed(cudaStreamCreate(&ws.stream), "cudaStreamCreate");
    }

    if (total_samples > ws.sample_capacity) {
      if (ws.device_samples != nullptr) {
        throw_if_failed(cudaFree(ws.device_samples), "cudaFree device_samples");
      }
      throw_if_failed(cudaMalloc(&ws.device_samples, total_samples * sizeof(float)),
                      "cudaMalloc device_samples");
      ws.sample_capacity = total_samples;
    }

    if (total_blocks > ws.block_capacity) {
      if (ws.device_block_peaks != nullptr) {
        throw_if_failed(cudaFree(ws.device_block_peaks), "cudaFree device_block_peaks");
      }
      if (ws.device_block_energies != nullptr) {
        throw_if_failed(cudaFree(ws.device_block_energies),
                        "cudaFree device_block_energies");
      }
      if (ws.host_block_peaks != nullptr) {
        throw_if_failed(cudaFreeHost(ws.host_block_peaks), "cudaFreeHost host_block_peaks");
      }
      if (ws.host_block_energies != nullptr) {
        throw_if_failed(cudaFreeHost(ws.host_block_energies),
                        "cudaFreeHost host_block_energies");
      }

      throw_if_failed(cudaMalloc(&ws.device_block_peaks, total_blocks * sizeof(float)),
                      "cudaMalloc device_block_peaks");
      throw_if_failed(cudaMalloc(&ws.device_block_energies, total_blocks * sizeof(float)),
                      "cudaMalloc device_block_energies");
      throw_if_failed(cudaMallocHost(&ws.host_block_peaks, total_blocks * sizeof(float)),
                      "cudaMallocHost host_block_peaks");
      throw_if_failed(cudaMallocHost(&ws.host_block_energies, total_blocks * sizeof(float)),
                      "cudaMallocHost host_block_energies");
      ws.block_capacity = total_blocks;
    }

    throw_if_failed(cudaMemcpyAsync(ws.device_samples,
                                    channel_major_samples,
                                    total_samples * sizeof(float),
                                    cudaMemcpyHostToDevice,
                                    ws.stream),
                    "cudaMemcpyAsync batch_host_to_device");

    metrics_reduce_batch_kernel<<<total_blocks,
                                  kThreadsPerBlock,
                                  static_cast<std::size_t>(kThreadsPerBlock * 2) * sizeof(float),
                                  ws.stream>>>(ws.device_samples,
                                               samples_per_channel,
                                               blocks_per_channel,
                                               ws.device_block_peaks,
                                               ws.device_block_energies);

    throw_if_failed(cudaGetLastError(), "metrics_reduce_batch_kernel launch");

    throw_if_failed(cudaMemcpyAsync(ws.host_block_peaks,
                                    ws.device_block_peaks,
                                    total_blocks * sizeof(float),
                                    cudaMemcpyDeviceToHost,
                                    ws.stream),
                    "cudaMemcpyAsync batch_peaks_to_host");
    throw_if_failed(cudaMemcpyAsync(ws.host_block_energies,
                                    ws.device_block_energies,
                                    total_blocks * sizeof(float),
                                    cudaMemcpyDeviceToHost,
                                    ws.stream),
                    "cudaMemcpyAsync batch_energies_to_host");
    throw_if_failed(cudaStreamSynchronize(ws.stream), "cudaStreamSynchronize");

    std::vector<SignalMetrics> results(channel_count);
    for (std::size_t channel = 0; channel < channel_count; ++channel) {
      double peak_abs = 0.0;
      double energy = 0.0;
      for (int block = 0; block < blocks_per_channel; ++block) {
        const auto index = static_cast<std::size_t>(channel) * blocks_per_channel + block;
        peak_abs = std::max(peak_abs, static_cast<double>(ws.host_block_peaks[index]));
        energy += static_cast<double>(ws.host_block_energies[index]);
      }
      results[channel].peak_abs = peak_abs;
      results[channel].energy = energy;
      results[channel].rms = std::sqrt(energy / static_cast<double>(samples_per_channel));
    }

    return results;
  } catch (...) {
    throw;
  }
}

}  // namespace dofs::signal_processor::cuda_accel
