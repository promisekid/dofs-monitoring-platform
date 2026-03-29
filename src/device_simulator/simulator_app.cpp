#include "simulator_app.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <fstream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

#include <winsock2.h>
#include <ws2tcpip.h>

#include "frame.h"
#include "log.h"
#include "time_utils.h"
#include "winsock_utils.h"

namespace dofs::device_simulator {

namespace {

SOCKET connect_to_server(const SimulatorOptions& options) {
  SOCKET socket = ::socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
  if (socket == INVALID_SOCKET) {
    return INVALID_SOCKET;
  }

  sockaddr_in address{};
  address.sin_family = AF_INET;
  address.sin_port = htons(options.port);
  inet_pton(AF_INET, options.host.c_str(), &address.sin_addr);

  if (connect(socket, reinterpret_cast<sockaddr*>(&address), sizeof(address)) != 0) {
    common::close_socket(socket);
    return INVALID_SOCKET;
  }

  return socket;
}

std::vector<std::int16_t> build_synthetic_samples(const SimulatorOptions& options,
                                                  std::uint64_t frame_index) {
  const auto total = static_cast<std::size_t>(options.channel_count) *
                     static_cast<std::size_t>(options.samples_per_channel);
  std::vector<std::int16_t> samples(total, 0);

  for (std::size_t channel = 0; channel < options.channel_count; ++channel) {
    for (std::size_t sample_index = 0; sample_index < options.samples_per_channel;
         ++sample_index) {
      const auto global_index =
          frame_index * options.samples_per_channel + sample_index;
      double amplitude = 8000.0 + static_cast<double>(channel) * 1500.0;
      if (channel == 1 && frame_index % 20 == 10) {
        amplitude = 30000.0;
      }
      if (channel == 2 && frame_index % 30 == 12) {
        amplitude = 25000.0;
      }

      const auto angle =
          2.0 * 3.14159265358979323846 * (global_index % 100) / 100.0;
      auto value = amplitude * std::sin(angle);
      if (channel == 1 && frame_index % 20 == 10 && sample_index > 20 &&
          sample_index < 40) {
        value = 32700.0;
      }
      if (channel == 2 && frame_index % 30 == 12) {
        value += 18000.0 * std::sin(8.0 * angle);
      }

      value = std::clamp(value, -32768.0, 32767.0);
      samples[channel * options.samples_per_channel + sample_index] =
          static_cast<std::int16_t>(value);
    }
  }

  return samples;
}

std::vector<std::vector<std::int16_t>> read_csv_frames(const SimulatorOptions& options) {
  std::ifstream input(options.csv_path);
  if (!input.is_open()) {
    throw std::runtime_error("failed to open csv: " + options.csv_path);
  }

  std::vector<std::array<std::int16_t, 4>> rows;
  std::string line;
  while (std::getline(input, line)) {
    if (line.empty()) {
      continue;
    }
    std::stringstream line_stream(line);
    std::string cell;
    std::array<std::int16_t, 4> row{};
    for (std::size_t index = 0; index < options.channel_count; ++index) {
      if (!std::getline(line_stream, cell, ',')) {
        throw std::runtime_error("csv column count is too small");
      }
      row[index] = static_cast<std::int16_t>(std::stoi(cell));
    }
    rows.push_back(row);
  }

  std::vector<std::vector<std::int16_t>> frames;
  const auto frame_rows = options.samples_per_channel;
  for (std::size_t offset = 0; offset + frame_rows <= rows.size();
       offset += frame_rows) {
    std::vector<std::int16_t> frame_data(static_cast<std::size_t>(options.channel_count) *
                                             frame_rows,
                                         0);
    for (std::size_t row_index = 0; row_index < frame_rows; ++row_index) {
      for (std::size_t channel = 0; channel < options.channel_count; ++channel) {
        frame_data[channel * frame_rows + row_index] =
            rows[offset + row_index][channel];
      }
    }
    frames.push_back(std::move(frame_data));
  }
  return frames;
}

bool send_frame(SOCKET socket,
                const SimulatorOptions& options,
                protocol::MessageType message_type,
                std::uint64_t sequence,
                const std::vector<std::int16_t>& samples) {
  protocol::FrameHeader header;
  header.message_type = message_type;
  header.device_id = options.device_id;
  header.sequence = sequence;
  header.timestamp_us = common::now_unix_us();
  header.channel_count = options.channel_count;
  header.samples_per_channel = options.samples_per_channel;
  header.sample_format = protocol::SampleFormat::Int16;

  const auto bytes = protocol::encode_frame(header, samples);
  return common::send_all(socket, bytes);
}

}  // namespace

SimulatorApp::SimulatorApp(SimulatorOptions options) : options_(std::move(options)) {}

int SimulatorApp::run() {
  if (!options_.csv_path.empty()) {
    return run_with_csv_data();
  }
  return run_with_synthetic_data();
}

int SimulatorApp::run_with_synthetic_data() {
  std::uint64_t sequence = 1;
  std::uint32_t sent_frames = 0;

  while (sent_frames < options_.frame_count) {
    const auto socket = connect_to_server(options_);
    if (socket == INVALID_SOCKET) {
      common::log(common::LogLevel::Warn,
                  "device_simulator",
                  "connect failed, retry later");
      std::this_thread::sleep_for(
          std::chrono::milliseconds(options_.reconnect_delay_ms));
      continue;
    }

    common::log(common::LogLevel::Info,
                "device_simulator",
                "connected to ingest server",
                options_.device_id,
                sequence);

    while (sent_frames < options_.frame_count) {
      const auto samples = build_synthetic_samples(options_, sent_frames);
      if (!send_frame(socket,
                      options_,
                      protocol::MessageType::Data,
                      sequence,
                      samples)) {
        common::log(common::LogLevel::Warn,
                    "device_simulator",
                    "send failed, reconnecting",
                    options_.device_id,
                    sequence);
        break;
      }

      if (sent_frames % 10 == 0) {
        const std::vector<std::int16_t> empty_samples;
        send_frame(socket,
                   options_,
                   protocol::MessageType::Heartbeat,
                   sequence,
                   empty_samples);
      }

      ++sent_frames;
      sequence += options_.samples_per_channel;
      std::this_thread::sleep_for(std::chrono::milliseconds(
          static_cast<int>(1000.0 *
                           static_cast<double>(options_.samples_per_channel) /
                           static_cast<double>(options_.sample_rate_hz))));
    }

    common::close_socket(socket);
  }

  return 0;
}

int SimulatorApp::run_with_csv_data() {
  const auto frames = read_csv_frames(options_);
  std::uint64_t sequence = 1;
  std::uint32_t sent_frames = 0;

  while (sent_frames < std::min<std::uint32_t>(
                               options_.frame_count,
                               static_cast<std::uint32_t>(frames.size()))) {
    const auto socket = connect_to_server(options_);
    if (socket == INVALID_SOCKET) {
      common::log(common::LogLevel::Warn,
                  "device_simulator",
                  "connect failed, retry later");
      std::this_thread::sleep_for(
          std::chrono::milliseconds(options_.reconnect_delay_ms));
      continue;
    }

    while (sent_frames < frames.size() && sent_frames < options_.frame_count) {
      if (!send_frame(socket,
                      options_,
                      protocol::MessageType::Data,
                      sequence,
                      frames[sent_frames])) {
        break;
      }
      ++sent_frames;
      sequence += options_.samples_per_channel;
    }

    common::close_socket(socket);
  }

  return 0;
}

}  // namespace dofs::device_simulator
