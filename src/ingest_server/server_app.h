#pragma once

#include <atomic>
#include <cstdint>
#include <memory>
#include <thread>

#include "blocking_queue.h"
#include "frame.h"
#include "http_server.h"
#include "result_store.h"
#include "signal_pipeline.h"
#include "store_factory.h"

namespace dofs::ingest_server {

struct ServerOptions {
  std::uint16_t tcp_port = 19001;
  std::uint16_t http_port = 18080;
  std::uint64_t offline_after_ms = 3000;
  storage::StoreOptions store;
};

class ServerApp {
 public:
  explicit ServerApp(ServerOptions options = {});
  ~ServerApp();

  bool start();
  void stop();
  bool running() const;

 private:
  struct PublishedResult {
    std::string device_id;
    std::uint16_t channel_count = 0;
    std::uint64_t sequence = 0;
    std::uint64_t seen_at = 0;
    signal_processor::SignalBatch batch;
    signal_processor::ProcessingSnapshot snapshot;
  };

  void accept_loop();
  void session_loop(unsigned long long socket_value);
  void processing_loop();
  void publish_loop();
  std::pair<int, std::string> update_processing_config(const std::string& body);
  std::pair<int, std::string> get_waveform(const std::string& query) const;

  static signal_processor::SignalBatch make_signal_batch(
      const protocol::DecodedFrame& frame,
      const signal_processor::ProcessingConfig& config);

  ServerOptions options_;
  std::atomic<bool> running_{false};
  unsigned long long listen_socket_ = ~0ULL;
  std::thread accept_thread_;
  std::thread processing_thread_;
  std::thread publish_thread_;
  common::BlockingQueue<protocol::DecodedFrame> processing_queue_;
  common::BlockingQueue<PublishedResult> publish_queue_;
  storage::ResultStorePtr store_;
  signal_processor::SignalPipeline pipeline_;
  std::unique_ptr<http_api::HttpServer> http_server_;
};

}  // namespace dofs::ingest_server
