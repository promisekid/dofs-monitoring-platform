#include "http_server.h"

#include <algorithm>
#include <cctype>
#include <sstream>
#include <string>
#include <thread>

#include <winsock2.h>
#include <ws2tcpip.h>

#include "log.h"
#include "winsock_utils.h"

namespace dofs::http_api {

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

std::pair<std::string, std::string> parse_request_line(const std::string& raw) {
  const auto line_end = raw.find("\r\n");
  if (line_end == std::string::npos) {
    return {"", ""};
  }

  std::istringstream line_stream(raw.substr(0, line_end));
  std::string method;
  std::string path;
  line_stream >> method >> path;
  return {method, path};
}

std::pair<std::string, std::string> split_path_and_query(const std::string& raw_path) {
  const auto query_pos = raw_path.find('?');
  if (query_pos == std::string::npos) {
    return {raw_path, ""};
  }
  return {raw_path.substr(0, query_pos), raw_path.substr(query_pos + 1)};
}

std::size_t content_length(const std::string& request) {
  constexpr std::string_view key = "Content-Length:";
  const auto position = request.find(key);
  if (position == std::string::npos) {
    return 0;
  }
  const auto line_end = request.find("\r\n", position);
  if (line_end == std::string::npos) {
    return 0;
  }
  return static_cast<std::size_t>(
      std::stoul(trim(request.substr(position + key.size(),
                                     line_end - position - key.size()))));
}

std::string make_http_response(int status,
                               const std::string& body,
                               const std::string& content_type =
                                   "application/json; charset=utf-8") {
  std::ostringstream response;
  const char* reason = "OK";
  if (status == 400) {
    reason = "Bad Request";
  } else if (status == 404) {
    reason = "Not Found";
  } else if (status == 500) {
    reason = "Internal Server Error";
  }

  response << "HTTP/1.1 " << status << " " << reason << "\r\n"
           << "Content-Type: " << content_type << "\r\n"
           << "Content-Length: " << body.size() << "\r\n"
           << "Connection: close\r\n\r\n"
           << body;
  return response.str();
}

std::string read_request(SOCKET socket) {
  std::string request;
  char buffer[2048];
  std::size_t expected_body_size = 0;

  while (true) {
    const auto received = recv(socket, buffer, sizeof(buffer), 0);
    if (received <= 0) {
      break;
    }
    request.append(buffer, buffer + received);
    const auto header_end = request.find("\r\n\r\n");
    if (header_end != std::string::npos) {
      expected_body_size = content_length(request);
      const auto current_body_size = request.size() - (header_end + 4);
      if (current_body_size >= expected_body_size) {
        break;
      }
    }
  }

  return request;
}

}  // namespace

HttpServer::HttpServer(std::uint16_t port, Callbacks callbacks)
    : port_(port), callbacks_(std::move(callbacks)) {}

HttpServer::~HttpServer() {
  stop();
}

bool HttpServer::start() {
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
  address.sin_port = htons(port_);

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
  accept_thread_ = std::thread(&HttpServer::accept_loop, this);
  return true;
}

void HttpServer::stop() {
  if (!running_.exchange(false)) {
    return;
  }

  const auto socket = static_cast<SOCKET>(listen_socket_);
  common::close_socket(socket);
  listen_socket_ = kInvalidSocket;

  if (accept_thread_.joinable()) {
    accept_thread_.join();
  }
}

void HttpServer::accept_loop() {
  const auto socket = static_cast<SOCKET>(listen_socket_);
  while (running_) {
    sockaddr_in client_addr{};
    int client_len = sizeof(client_addr);
    const auto client_socket =
        accept(socket, reinterpret_cast<sockaddr*>(&client_addr), &client_len);
    if (client_socket == INVALID_SOCKET) {
      if (running_) {
        common::log(common::LogLevel::Warn,
                    "http_api",
                    "accept failed: " + common::last_socket_error_message());
      }
      continue;
    }

    handle_client(static_cast<unsigned long long>(client_socket));
  }
}

void HttpServer::handle_client(unsigned long long socket_value) {
  const auto client_socket = static_cast<SOCKET>(socket_value);
  const auto request = read_request(client_socket);
  const auto [method, raw_path] = parse_request_line(request);
  const auto [path, query] = split_path_and_query(raw_path);

  const auto header_end = request.find("\r\n\r\n");
  const auto body =
      header_end == std::string::npos ? std::string() : request.substr(header_end + 4);

  std::string response_body = "{\"error\":\"not found\"}";
  int status = 404;

  if (method == "GET" && path == "/health" && callbacks_.on_health) {
    status = 200;
    response_body = callbacks_.on_health();
  } else if (method == "GET" && path == "/metrics" && callbacks_.on_metrics) {
    status = 200;
    response_body = callbacks_.on_metrics();
  } else if (method == "GET" && path == "/devices" && callbacks_.on_devices) {
    status = 200;
    response_body = callbacks_.on_devices();
  } else if (method == "GET" && path == "/events" && callbacks_.on_events) {
    status = 200;
    response_body = callbacks_.on_events();
  } else if (method == "GET" && path == "/alarms" && callbacks_.on_alarms) {
    status = 200;
    response_body = callbacks_.on_alarms();
  } else if (method == "GET" && path == "/waveform" && callbacks_.on_waveform) {
    const auto result = callbacks_.on_waveform(query);
    status = result.first;
    response_body = result.second;
  } else if (method == "POST" && path == "/config" &&
             callbacks_.on_update_config) {
    const auto result = callbacks_.on_update_config(body);
    status = result.first;
    response_body = result.second;
  }

  const auto response = make_http_response(status, response_body);
  common::send_all(client_socket,
                   reinterpret_cast<const std::uint8_t*>(response.data()),
                   response.size());
  common::close_socket(client_socket);
}

}  // namespace dofs::http_api
