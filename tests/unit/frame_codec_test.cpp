#include <string>
#include <vector>

#include <gtest/gtest.h>

#include "frame.h"

namespace {

dofs::protocol::FrameHeader make_header() {
  dofs::protocol::FrameHeader header;
  header.device_id = "DEV-001";
  header.sequence = 100;
  header.timestamp_us = 123456;
  header.channel_count = 4;
  header.samples_per_channel = 3;
  header.sample_format = dofs::protocol::SampleFormat::Int16;
  return header;
}

}  // namespace

TEST(FrameCodecTest, EncodeDecodeRoundTripPreservesHeaderAndSamples) {
  auto header = make_header();
  std::vector<std::int16_t> samples = {1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12};

  const auto bytes = dofs::protocol::encode_frame(header, samples);
  dofs::protocol::StreamDecoder decoder;
  decoder.append(bytes);

  auto frames = decoder.extract_frames();
  ASSERT_EQ(frames.size(), 1U);
  EXPECT_EQ(frames[0].header.device_id, "DEV-001");
  EXPECT_EQ(frames[0].header.sequence, 100U);
  EXPECT_EQ(frames[0].header.channel_count, 4);
  EXPECT_EQ(frames[0].samples, samples);
}

TEST(FrameCodecTest, Crc32MatchesCanonicalVector) {
  const std::string payload = "123456789";
  EXPECT_EQ(dofs::protocol::crc32(payload), 0xCBF43926U);
}

TEST(FrameCodecTest, DecoderRejectsBrokenCrc) {
  auto header = make_header();
  std::vector<std::int16_t> samples = {1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12};
  auto bytes = dofs::protocol::encode_frame(header, samples);
  bytes.back() ^= 0xFFU;

  dofs::protocol::StreamDecoder decoder;
  decoder.append(bytes);

  auto frames = decoder.extract_frames();
  EXPECT_TRUE(frames.empty());
  const auto errors = decoder.take_errors();
  ASSERT_EQ(errors.size(), 1U);
  EXPECT_NE(errors[0].find("crc32 mismatch"), std::string::npos);
}

TEST(FrameCodecTest, DecoderCanResynchronizeAfterGarbagePrefix) {
  auto header = make_header();
  std::vector<std::int16_t> samples = {1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12};
  auto bytes = dofs::protocol::encode_frame(header, samples);

  std::vector<std::uint8_t> with_prefix = {0x00, 0x01, 0x02};
  with_prefix.insert(with_prefix.end(), bytes.begin(), bytes.end());

  dofs::protocol::StreamDecoder decoder;
  decoder.append(with_prefix);

  auto frames = decoder.extract_frames();
  ASSERT_EQ(frames.size(), 1U);
  EXPECT_EQ(frames[0].header.device_id, "DEV-001");
  EXPECT_FALSE(decoder.take_errors().empty());
}
