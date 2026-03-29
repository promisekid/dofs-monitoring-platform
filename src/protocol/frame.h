#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace dofs::protocol {

constexpr std::uint32_t kMagic = 0x444F4653U;
constexpr std::uint16_t kVersion = 1;
constexpr std::uint16_t kDeviceIdLength = 16;
constexpr std::size_t kHeaderSize = 60;

enum class MessageType : std::uint16_t {
  Data = 1,
  Heartbeat = 2,
  ConfigAck = 3,
};

enum class SampleFormat : std::uint16_t {
  Int16 = 1,
};

struct FrameHeader {
  std::uint32_t magic = kMagic;
  std::uint16_t version = kVersion;
  MessageType message_type = MessageType::Data;
  std::uint16_t header_size = static_cast<std::uint16_t>(kHeaderSize);
  std::uint32_t payload_size = 0;
  std::string device_id;
  std::uint64_t sequence = 0;
  std::uint64_t timestamp_us = 0;
  std::uint16_t channel_count = 0;
  std::uint16_t samples_per_channel = 0;
  SampleFormat sample_format = SampleFormat::Int16;
  std::uint32_t reserved = 0;
  std::uint32_t crc32 = 0;
};

struct DecodedFrame {
  FrameHeader header;
  std::vector<std::int16_t> samples;
};

std::uint32_t crc32(std::string_view bytes);
std::uint32_t crc32(const std::vector<std::uint8_t>& bytes);
bool is_ascii_device_id(std::string_view device_id);
std::vector<std::uint8_t> encode_frame(FrameHeader header,
                                       const std::vector<std::int16_t>& samples);

class StreamDecoder {
 public:
  void append(const std::uint8_t* data, std::size_t size);
  void append(const std::vector<std::uint8_t>& bytes);
  std::vector<DecodedFrame> extract_frames();
  std::vector<std::string> take_errors();

 private:
  bool parse_next_frame(DecodedFrame& frame);
  void push_error(std::string message);

  std::vector<std::uint8_t> buffer_;
  std::vector<std::string> errors_;
};

}  // namespace dofs::protocol
