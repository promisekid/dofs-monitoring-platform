#pragma once

#include <atomic>
#include <cstdint>
#include <functional>
#include <string>
#include <thread>
#include <utility>

namespace dofs::http_api {

struct Callbacks {
  std::function<std::string()> on_health;
  std::function<std::string()> on_metrics;
  std::function<std::string()> on_devices;
  std::function<std::string()> on_events;
  std::function<std::string()> on_alarms;
  std::function<std::pair<int, std::string>(const std::string& query)> on_waveform;
  std::function<std::pair<int, std::string>(const std::string& body)> on_update_config;
};

class HttpServer {
 public:
  HttpServer(std::uint16_t port, Callbacks callbacks);
  ~HttpServer();

  bool start();
  void stop();

 private:
  void accept_loop();
  void handle_client(unsigned long long socket_value);

  std::uint16_t port_;
  Callbacks callbacks_;
  std::atomic<bool> running_{false};
  unsigned long long listen_socket_ = ~0ULL;
  std::thread accept_thread_;
};

}  // namespace dofs::http_api
