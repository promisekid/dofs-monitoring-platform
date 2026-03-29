#include "server_app.h"

#include <algorithm>
#include <cctype>
#include <charconv>
#include <map>
#include <optional>
#include <string>
#include <thread>

#include <winsock2.h>
#include <ws2tcpip.h>

#include "log.h"
#include "store_json.h"
#include "time_utils.h"
#include "winsock_utils.h"

namespace dofs::ingest_server {

namespace {

constexpr unsigned long long kInvalidSocket = ~0ULL;

std::string trim(std::string value) {
  auto not_space = [](unsigned char ch) { return !std::isspace(ch); };
  value.erase(value.begin(),
              std::find_if(value.begin(), value.end(), not_space));
  value.erase(std::find_if(value.rbegin(), value.rend(), not_space).base(),
              value.end());
  return value;
}

bool extract_number(const std::string& body,
                    const std::string& key,
                    double& out_value) {
  const auto key_position = body.find("\"" + key + "\"");
  if (key_position == std::string::npos) {
    return false;
  }

  const auto colon = body.find(':', key_position);
  if (colon == std::string::npos) {
    return false;
  }

  std::size_t end = colon + 1;
  while (end < body.size() &&
         (std::isdigit(static_cast<unsigned char>(body[end])) || body[end] == '.' ||
          body[end] == '-' || std::isspace(static_cast<unsigned char>(body[end])))) {
    ++end;
  }

  const auto value_text = trim(body.substr(colon + 1, end - colon - 1));
  if (value_text.empty()) {
    return false;
  }

  out_value = std::stod(value_text);
  return true;
}

std::string url_decode(const std::string& encoded) {
  std::string decoded;
  decoded.reserve(encoded.size());

  for (std::size_t index = 0; index < encoded.size(); ++index) {
    if (encoded[index] == '+' ) {
      decoded.push_back(' ');
      continue;
    }

    if (encoded[index] == '%' && index + 2 < encoded.size()) {
      const auto high = encoded[index + 1];
      const auto low = encoded[index + 2];
      int value = 0;

      auto hex_value = [](char ch) -> int {
        if (ch >= '0' && ch <= '9') {
          return ch - '0';
        }
        if (ch >= 'a' && ch <= 'f') {
          return 10 + (ch - 'a');
        }
        if (ch >= 'A' && ch <= 'F') {
          return 10 + (ch - 'A');
        }
        return -1;
      };

      const auto high_value = hex_value(high);
      const auto low_value = hex_value(low);
      if (high_value >= 0 && low_value >= 0) {
        value = high_value * 16 + low_value;
        decoded.push_back(static_cast<char>(value));
        index += 2;
        continue;
      }
    }

    decoded.push_back(encoded[index]);
  }

  return decoded;
}

std::map<std::string, std::string> parse_query_params(const std::string& query) {
  std::map<std::string, std::string> params;
  std::size_t start = 0;
  while (start < query.size()) {
    const auto end = query.find('&', start);
    const auto token = query.substr(start, end == std::string::npos ? std::string::npos
                                                                     : end - start);
    if (!token.empty()) {
      const auto equal = token.find('=');
      if (equal == std::string::npos) {
        params[url_decode(token)] = "";
      } else {
        params[url_decode(token.substr(0, equal))] = url_decode(token.substr(equal + 1));
      }
    }
    if (end == std::string::npos) {
      break;
    }
    start = end + 1;
  }
  return params;
}

template <typename T>
std::optional<T> parse_integer(const std::string& text) {
  T value{};
  const auto* begin = text.data();
  const auto* end = text.data() + text.size();
  const auto [ptr, ec] = std::from_chars(begin, end, value);
  if (ec != std::errc() || ptr != end) {
    return std::nullopt;
  }
  return value;
}

}  // namespace

ServerApp::ServerApp(ServerOptions options)
    : options_(std::move(options)), store_(storage::create_result_store(options_.store)) {}

ServerApp::~ServerApp() {
  stop();
}

bool ServerApp::start() {
  if (running_.exchange(true)) {
    return true;
  }

  SOCKET socket = ::socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
  if (socket == INVALID_SOCKET) {
    running_ = false;
    return false;
  }

  sockaddr_in address{};
  address.sin_family = AF_INET;
  address.sin_addr.s_addr = htonl(INADDR_ANY);
  address.sin_port = htons(options_.tcp_port);

  int opt = 1;
  setsockopt(socket, SOL_SOCKET, SO_REUSEADDR,
             reinterpret_cast<const char*>(&opt), sizeof(opt));

  if (bind(socket, reinterpret_cast<sockaddr*>(&address), sizeof(address)) != 0 ||
      listen(socket, SOMAXCONN) != 0) {
    common::close_socket(socket);
    running_ = false;
    return false;
  }

  listen_socket_ = static_cast<unsigned long long>(socket);

  http_api::Callbacks callbacks;
  callbacks.on_health = [this] {
    store_->refresh_device_states(common::now_unix_us(), options_.offline_after_ms);
    return storage::health_json(store_->snapshot());
  };
  callbacks.on_metrics = [this] { return storage::metrics_json(store_->snapshot()); };
  callbacks.on_devices = [this] {
    store_->refresh_device_states(common::now_unix_us(), options_.offline_after_ms);
    return storage::devices_json(store_->snapshot());
  };
  callbacks.on_events = [this] { return storage::events_json(store_->snapshot()); };
  callbacks.on_alarms = [this] { return storage::alarms_json(store_->snapshot()); };
  callbacks.on_waveform = [this](const std::string& query) { return get_waveform(query); };
  callbacks.on_update_config = [this](const std::string& body) {
    return update_processing_config(body);
  };

  http_server_ = std::make_unique<http_api::HttpServer>(options_.http_port, callbacks);
  if (!http_server_->start()) {
    running_ = false;
    common::close_socket(socket);
    listen_socket_ = kInvalidSocket;
    return false;
  }

  processing_thread_ = std::thread(&ServerApp::processing_loop, this);
  publish_thread_ = std::thread(&ServerApp::publish_loop, this);
  accept_thread_ = std::thread(&ServerApp::accept_loop, this);

  common::log(common::LogLevel::Info,
              "ingest_server",
              "server started on tcp=" + std::to_string(options_.tcp_port) +
                  " http=" + std::to_string(options_.http_port));
  return true;
}

void ServerApp::stop() {
  if (!running_.exchange(false)) {
    return;
  }

  const auto socket = static_cast<SOCKET>(listen_socket_);
  common::close_socket(socket);
  listen_socket_ = kInvalidSocket;
  processing_queue_.close();
  publish_queue_.close();

  if (http_server_ != nullptr) {
    http_server_->stop();
  }
  if (accept_thread_.joinable()) {
    accept_thread_.join();
  }
  if (processing_thread_.joinable()) {
    processing_thread_.join();
  }
  if (publish_thread_.joinable()) {
    publish_thread_.join();
  }
}

bool ServerApp::running() const {
  return running_;
}

void ServerApp::accept_loop() {
  const auto socket = static_cast<SOCKET>(listen_socket_);
  while (running_) {
    sockaddr_in client_addr{};
    int client_len = sizeof(client_addr);
    const auto client_socket =
        accept(socket, reinterpret_cast<sockaddr*>(&client_addr), &client_len);
    if (client_socket == INVALID_SOCKET) {
      if (running_) {
        common::log(common::LogLevel::Warn,
                    "ingest_server",
                    "accept failed: " + common::last_socket_error_message());
      }
      continue;
    }

    session_loop(static_cast<unsigned long long>(client_socket));
  }
}

void ServerApp::session_loop(unsigned long long socket_value) {
  const auto socket = static_cast<SOCKET>(socket_value);
  protocol::StreamDecoder decoder;
  std::vector<std::uint8_t> recv_buffer(4096);

  while (running_) {
    const auto received = recv(
        socket, reinterpret_cast<char*>(recv_buffer.data()),
        static_cast<int>(recv_buffer.size()), 0);
    if (received == 0) {
      break;
    }
    if (received < 0) {
      common::log(common::LogLevel::Warn,
                  "ingest_server",
                  "recv failed: " + common::last_socket_error_message());
      break;
    }

    decoder.append(recv_buffer.data(), static_cast<std::size_t>(received));
    auto frames = decoder.extract_frames();
    for (const auto& error : decoder.take_errors()) {
      store_->increment_invalid_frames();
      common::log(common::LogLevel::Warn, "ingest_server", error);
    }

    for (auto& frame : frames) {
      store_->mark_device_seen(frame.header.device_id,
                               frame.header.channel_count,
                               frame.header.sequence,
                               frame.header.timestamp_us);

      if (frame.header.message_type == protocol::MessageType::Heartbeat) {
        common::log(common::LogLevel::Debug,
                    "ingest_server",
                    "heartbeat received",
                    frame.header.device_id,
                    frame.header.sequence);
        continue;
      }

      store_->increment_received_frames();
      processing_queue_.push(std::move(frame));
    }
  }

  common::close_socket(socket);
}

void ServerApp::processing_loop() {
  protocol::DecodedFrame frame;
  while (processing_queue_.pop(frame)) {
    try {
      const auto batch = make_signal_batch(frame, pipeline_.config());
      auto snapshot = pipeline_.process(batch);

      PublishedResult result;
      result.device_id = frame.header.device_id;
      result.channel_count = frame.header.channel_count;
      result.sequence = frame.header.sequence;
      result.seen_at = frame.header.timestamp_us;
      result.batch = std::move(batch);
      result.snapshot = std::move(snapshot);

      publish_queue_.push(std::move(result));
      store_->increment_processed_frames();
    } catch (const std::exception& ex) {
      store_->increment_invalid_frames();
      common::log(common::LogLevel::Error,
                  "ingest_server",
                  ex.what(),
                  frame.header.device_id,
                  frame.header.sequence);
    }
  }
}

void ServerApp::publish_loop() {
  PublishedResult result;
  while (publish_queue_.pop(result)) {
    store_->mark_device_seen(
        result.device_id, result.channel_count, result.sequence, result.seen_at);
    store_->record_signal_batch(result.batch);
    store_->record_processing_snapshot(result.snapshot);

    for (const auto& alarm : result.snapshot.alarm_changes) {
      common::log(common::LogLevel::Info,
                  "ingest_server",
                  std::string("alarm ") + signal_processor::to_string(alarm.status) +
                      " type=" + signal_processor::to_string(alarm.event_type) +
                      " severity=" + signal_processor::to_string(alarm.severity),
                  alarm.device_id,
                  result.sequence);
    }
  }
}

std::pair<int, std::string> ServerApp::update_processing_config(
    const std::string& body) {
  auto config = pipeline_.config();

  double value = 0.0;
  if (extract_number(body, "vibration_warning", value)) {
    config.vibration_warning = value;
  }
  if (extract_number(body, "vibration_critical", value)) {
    config.vibration_critical = value;
  }
  if (extract_number(body, "energy_warning", value)) {
    config.energy_warning = value;
  }
  if (extract_number(body, "energy_critical", value)) {
    config.energy_critical = value;
  }
  if (extract_number(body, "cooldown_ms", value)) {
    config.cooldown_ms = static_cast<std::uint64_t>(value);
  }

  if (config.vibration_warning <= 0.0 || config.vibration_critical <= 0.0 ||
      config.energy_warning <= 0.0 || config.energy_critical <= 0.0 ||
      config.vibration_warning >= config.vibration_critical ||
      config.energy_warning >= config.energy_critical) {
    return {400, "{\"status\":\"error\",\"message\":\"invalid thresholds\"}"};
  }

  pipeline_.update_config(config);
  store_->record_config_change({
      .operator_name = "http_api",
      .change_type = "processing_config_update",
      .payload_json = body,
      .created_at = common::now_unix_us(),
  });
  common::log(common::LogLevel::Info,
              "ingest_server",
              "processing config updated");
  return {200, "{\"status\":\"ok\"}"};
}

std::pair<int, std::string> ServerApp::get_waveform(const std::string& query) const {
  const auto params = parse_query_params(query);

  std::string device_id;
  if (const auto it = params.find("device_id"); it != params.end()) {
    device_id = it->second;
  } else {
    const auto snapshot = store_->snapshot();
    if (!snapshot.devices.empty()) {
      device_id = snapshot.devices.front().device_id;
    }
  }

  if (device_id.empty()) {
    return {404, "{\"status\":\"error\",\"message\":\"device not found\"}"};
  }

  std::uint16_t channel_no = 0;
  if (const auto it = params.find("channel"); it != params.end()) {
    const auto parsed = parse_integer<unsigned int>(it->second);
    if (!parsed.has_value() || *parsed > 65535U) {
      return {400, "{\"status\":\"error\",\"message\":\"invalid channel\"}"};
    }
    channel_no = static_cast<std::uint16_t>(*parsed);
  }

  std::size_t limit = 256;
  if (const auto it = params.find("limit"); it != params.end()) {
    const auto parsed = parse_integer<std::size_t>(it->second);
    if (!parsed.has_value() || *parsed == 0) {
      return {400, "{\"status\":\"error\",\"message\":\"invalid limit\"}"};
    }
    limit = std::clamp<std::size_t>(*parsed, 32, 4096);
  }

  const auto waveform = store_->read_waveform(device_id, channel_no, limit);
  if (!waveform.has_value()) {
    return {404, "{\"status\":\"error\",\"message\":\"waveform not found\"}"};
  }

  return {200, storage::waveform_json(waveform)};
}

signal_processor::SignalBatch ServerApp::make_signal_batch(
    const protocol::DecodedFrame& frame,
    const signal_processor::ProcessingConfig& config) {
  signal_processor::SignalBatch batch;
  batch.device_id = frame.header.device_id;
  batch.first_sequence = frame.header.sequence;
  batch.last_sequence = frame.header.sequence +
                        static_cast<std::uint64_t>(frame.header.samples_per_channel) - 1;
  batch.timestamp_us = frame.header.timestamp_us;
  batch.channels = signal_processor::SignalPipeline::normalize_channel_major(
      frame.samples,
      frame.header.channel_count,
      frame.header.samples_per_channel,
      config.normalization_scale);
  return batch;
}

}  // namespace dofs::ingest_server
