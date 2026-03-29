#include <gtest/gtest.h>

#include "in_memory_result_store.h"
#include "store_factory.h"
#include "store_json.h"

TEST(StorageResultStoreTest, FactoryReturnsMemoryStoreByDefault) {
  const dofs::storage::StoreOptions options;
  auto store = dofs::storage::create_result_store(options);
  ASSERT_NE(store, nullptr);
}

TEST(StorageResultStoreTest, InMemoryStoreTracksDeviceAndMetrics) {
  dofs::storage::InMemoryResultStore store;
  store.mark_device_seen("DEV-001", 4, 128, 1000);
  store.increment_received_frames();
  store.increment_processed_frames();

  const auto snapshot = store.snapshot();
  ASSERT_EQ(snapshot.devices.size(), 1U);
  EXPECT_EQ(snapshot.devices[0].device_id, "DEV-001");
  EXPECT_EQ(snapshot.metrics.frames_received, 1U);
  EXPECT_EQ(snapshot.metrics.frames_processed, 1U);
}

TEST(StorageResultStoreTest, JsonRenderIncludesKnownFields) {
  dofs::storage::InMemoryResultStore store;
  store.mark_device_seen("DEV-001", 4, 128, 1000);
  const auto json = dofs::storage::devices_json(store.snapshot());
  EXPECT_NE(json.find("\"device_id\":\"DEV-001\""), std::string::npos);
  EXPECT_NE(json.find("\"channel_count\":4"), std::string::npos);
}

TEST(StorageResultStoreTest, RecordsConfigChangesAndMetricsJson) {
  dofs::storage::InMemoryResultStore store;
  store.increment_received_frames();
  store.increment_processed_frames();
  store.record_config_change({
      .operator_name = "http_api",
      .change_type = "processing_config_update",
      .payload_json = "{\"vibration_warning\":0.5}",
      .created_at = 1000,
  });

  const auto snapshot = store.snapshot();
  ASSERT_EQ(snapshot.recent_config_changes.size(), 1U);
  EXPECT_EQ(snapshot.recent_config_changes[0].change_type,
            "processing_config_update");

  const auto json = dofs::storage::metrics_json(snapshot);
  EXPECT_NE(json.find("\"frames_received\":1"), std::string::npos);
  EXPECT_NE(json.find("\"recent_config_changes\":1"), std::string::npos);
}

TEST(StorageResultStoreTest, ReadWaveformReturnsLatestSamples) {
  dofs::storage::InMemoryResultStore store;
  dofs::signal_processor::SignalBatch batch;
  batch.device_id = "DEV-001";
  batch.first_sequence = 100;
  batch.last_sequence = 103;
  batch.timestamp_us = 5000;
  batch.channels = {
      {0.10F, 0.20F, 0.30F, 0.40F},
      {0.90F, 0.80F, 0.70F, 0.60F},
  };

  store.record_signal_batch(batch);
  const auto waveform = store.read_waveform("DEV-001", 0, 2);

  ASSERT_TRUE(waveform.has_value());
  EXPECT_EQ(waveform->device_id, "DEV-001");
  EXPECT_EQ(waveform->channel_no, 0);
  EXPECT_EQ(waveform->first_sequence, 102U);
  EXPECT_EQ(waveform->last_sequence, 103U);
  ASSERT_EQ(waveform->samples.size(), 2U);
  EXPECT_FLOAT_EQ(waveform->samples[0], 0.30F);
  EXPECT_FLOAT_EQ(waveform->samples[1], 0.40F);

  const auto json = dofs::storage::waveform_json(waveform);
  EXPECT_NE(json.find("\"status\":\"ok\""), std::string::npos);
  EXPECT_NE(json.find("\"channel_no\":0"), std::string::npos);
}
