#include "frame.h"

#include <algorithm>
#include <array>
#include <cstring>
#include <stdexcept>

namespace dofs::protocol {

namespace {

std::uint16_t read_u16_be(const std::uint8_t* ptr) {
  return static_cast<std::uint16_t>((ptr[0] << 8U) | ptr[1]);
}

std::uint32_t read_u32_be(const std::uint8_t* ptr) {
  return (static_cast<std::uint32_t>(ptr[0]) << 24U) |
         (static_cast<std::uint32_t>(ptr[1]) << 16U) |
         (static_cast<std::uint32_t>(ptr[2]) << 8U) |
         static_cast<std::uint32_t>(ptr[3]);
}

std::uint64_t read_u64_be(const std::uint8_t* ptr) {
  std::uint64_t value = 0;
  for (int i = 0; i < 8; ++i) {
    value = (value << 8U) | static_cast<std::uint64_t>(ptr[i]);
  }
  return value;
}

void write_u16_be(std::vector<std::uint8_t>& out, std::uint16_t value) {
  out.push_back(static_cast<std::uint8_t>((value >> 8U) & 0xFFU));
  out.push_back(static_cast<std::uint8_t>(value & 0xFFU));
}

void write_u32_be(std::vector<std::uint8_t>& out, std::uint32_t value) {
  out.push_back(static_cast<std::uint8_t>((value >> 24U) & 0xFFU));
  out.push_back(static_cast<std::uint8_t>((value >> 16U) & 0xFFU));
  out.push_back(static_cast<std::uint8_t>((value >> 8U) & 0xFFU));
  out.push_back(static_cast<std::uint8_t>(value & 0xFFU));
}

void write_u64_be(std::vector<std::uint8_t>& out, std::uint64_t value) {
  for (int shift = 56; shift >= 0; shift -= 8) {
    out.push_back(static_cast<std::uint8_t>((value >> shift) & 0xFFU));
  }
}

std::vector<std::uint8_t> sample_bytes(const std::vector<std::int16_t>& samples) {
  std::vector<std::uint8_t> bytes;
  bytes.reserve(samples.size() * sizeof(std::int16_t));
  for (const auto sample : samples) {
    const auto raw = static_cast<std::uint16_t>(sample);
    bytes.push_back(static_cast<std::uint8_t>((raw >> 8U) & 0xFFU));
    bytes.push_back(static_cast<std::uint8_t>(raw & 0xFFU));
  }
  return bytes;
}

std::string trim_device_id(const std::array<char, kDeviceIdLength>& raw) {
  std::string value(raw.data(), raw.size());
  const auto end = value.find('\0');
  if (end != std::string::npos) {
    value.resize(end);
  }
  return value;
}

}  // namespace

std::uint32_t crc32(std::string_view bytes) {
  std::uint32_t crc = 0xFFFFFFFFU;
  for (const auto ch : bytes) {
    crc ^= static_cast<std::uint8_t>(ch);
    for (int bit = 0; bit < 8; ++bit) {
      const bool lsb = (crc & 1U) != 0;
      crc >>= 1U;
      if (lsb) {
        crc ^= 0xEDB88320U;
      }
    }
  }
  return ~crc;
}

std::uint32_t crc32(const std::vector<std::uint8_t>& bytes) {
  return crc32(std::string_view(
      reinterpret_cast<const char*>(bytes.data()), bytes.size()));
}

bool is_ascii_device_id(std::string_view device_id) {
  if (device_id.empty() || device_id.size() > kDeviceIdLength) {
    return false;
  }

  return std::all_of(device_id.begin(), device_id.end(), [](char value) {
    const auto byte = static_cast<unsigned char>(value);
    return byte >= 32 && byte <= 126;
  });
}

std::vector<std::uint8_t> encode_frame(FrameHeader header,
                                       const std::vector<std::int16_t>& samples) {
  if (!is_ascii_device_id(header.device_id)) {
    throw std::runtime_error("device_id must be non-empty ASCII and <= 16 bytes");
  }

  const auto payload = sample_bytes(samples);
  header.payload_size = static_cast<std::uint32_t>(payload.size());
  header.header_size = static_cast<std::uint16_t>(kHeaderSize);
  header.crc32 = crc32(payload);

  std::vector<std::uint8_t> encoded;
  encoded.reserve(kHeaderSize + payload.size());

  write_u32_be(encoded, header.magic);
  write_u16_be(encoded, header.version);
  write_u16_be(encoded, static_cast<std::uint16_t>(header.message_type));
  write_u16_be(encoded, header.header_size);
  write_u32_be(encoded, header.payload_size);

  std::array<char, kDeviceIdLength> device_id_bytes{};
  std::copy(header.device_id.begin(),
            header.device_id.end(),
            device_id_bytes.begin());
  encoded.insert(encoded.end(),
                 reinterpret_cast<const std::uint8_t*>(device_id_bytes.data()),
                 reinterpret_cast<const std::uint8_t*>(device_id_bytes.data()) +
                     device_id_bytes.size());

  write_u64_be(encoded, header.sequence);
  write_u64_be(encoded, header.timestamp_us);
  write_u16_be(encoded, header.channel_count);
  write_u16_be(encoded, header.samples_per_channel);
  write_u16_be(encoded, static_cast<std::uint16_t>(header.sample_format));
  write_u32_be(encoded, header.reserved);
  write_u32_be(encoded, header.crc32);
  encoded.insert(encoded.end(), payload.begin(), payload.end());
  return encoded;
}

void StreamDecoder::append(const std::uint8_t* data, std::size_t size) {
  buffer_.insert(buffer_.end(), data, data + size);
}

void StreamDecoder::append(const std::vector<std::uint8_t>& bytes) {
  append(bytes.data(), bytes.size());
}

std::vector<DecodedFrame> StreamDecoder::extract_frames() {
  std::vector<DecodedFrame> frames;
  while (true) {
    DecodedFrame frame;
    if (!parse_next_frame(frame)) {
      break;
    }
    frames.push_back(std::move(frame));
  }
  return frames;
}

std::vector<std::string> StreamDecoder::take_errors() {
  auto errors = std::move(errors_);
  errors_.clear();
  return errors;
}

bool StreamDecoder::parse_next_frame(DecodedFrame& frame) {
  if (buffer_.size() < kHeaderSize) {
    return false;
  }

  while (buffer_.size() >= sizeof(std::uint32_t) &&
         read_u32_be(buffer_.data()) != kMagic) {
    push_error("invalid magic, dropped 1 byte while resynchronizing");
    buffer_.erase(buffer_.begin());
    if (buffer_.size() < kHeaderSize) {
      return false;
    }
  }

  const auto* ptr = buffer_.data();
  const auto version = read_u16_be(ptr + 4);
  const auto message_type = read_u16_be(ptr + 6);
  const auto header_size = read_u16_be(ptr + 8);
  const auto payload_size = read_u32_be(ptr + 10);

  if (version != kVersion) {
    push_error("unsupported frame version");
    buffer_.erase(buffer_.begin());
    return false;
  }

  if (header_size != kHeaderSize) {
    push_error("unexpected header_size");
    buffer_.erase(buffer_.begin());
    return false;
  }

  const auto total_size =
      static_cast<std::size_t>(header_size) + static_cast<std::size_t>(payload_size);
  if (buffer_.size() < total_size) {
    return false;
  }

  std::array<char, kDeviceIdLength> device_id_bytes{};
  std::memcpy(device_id_bytes.data(), ptr + 14, device_id_bytes.size());

  FrameHeader header;
  header.magic = read_u32_be(ptr);
  header.version = version;
  header.message_type = static_cast<MessageType>(message_type);
  header.header_size = header_size;
  header.payload_size = payload_size;
  header.device_id = trim_device_id(device_id_bytes);
  header.sequence = read_u64_be(ptr + 30);
  header.timestamp_us = read_u64_be(ptr + 38);
  header.channel_count = read_u16_be(ptr + 46);
  header.samples_per_channel = read_u16_be(ptr + 48);
  header.sample_format = static_cast<SampleFormat>(read_u16_be(ptr + 50));
  header.reserved = read_u32_be(ptr + 52);
  header.crc32 = read_u32_be(ptr + 56);

  if (!is_ascii_device_id(header.device_id)) {
    push_error("invalid device_id");
    buffer_.erase(buffer_.begin(), buffer_.begin() + total_size);
    return false;
  }

  const auto payload_begin = ptr + kHeaderSize;
  const std::vector<std::uint8_t> payload(payload_begin, payload_begin + payload_size);
  if (crc32(payload) != header.crc32) {
    push_error("crc32 mismatch");
    buffer_.erase(buffer_.begin(), buffer_.begin() + total_size);
    return false;
  }

  std::vector<std::int16_t> samples;
  if (header.message_type == MessageType::Data) {
    const auto expected_size = static_cast<std::size_t>(header.channel_count) *
                               static_cast<std::size_t>(header.samples_per_channel) *
                               sizeof(std::int16_t);
    if (payload_size != expected_size) {
      push_error("payload_size does not match channel/sample dimensions");
      buffer_.erase(buffer_.begin(), buffer_.begin() + total_size);
      return false;
    }

    samples.reserve(payload_size / sizeof(std::int16_t));
    for (std::size_t index = 0; index < payload.size(); index += 2) {
      const auto raw = static_cast<std::uint16_t>(
          (payload[index] << 8U) | payload[index + 1]);
      samples.push_back(static_cast<std::int16_t>(raw));
    }
  }

  frame.header = std::move(header);
  frame.samples = std::move(samples);
  buffer_.erase(buffer_.begin(), buffer_.begin() + total_size);
  return true;
}

void StreamDecoder::push_error(std::string message) {
  errors_.push_back(std::move(message));
}

}  // namespace dofs::protocol
