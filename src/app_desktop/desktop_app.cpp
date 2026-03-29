#include "desktop_app.h"

#include <chrono>
#include <iostream>
#include <sstream>
#include <string>
#include <thread>

#include <winsock2.h>
#include <ws2tcpip.h>

#include "winsock_utils.h"

namespace dofs::app_desktop {

DesktopApp::DesktopApp(DesktopOptions options) : options_(std::move(options)) {}

int DesktopApp::run() {
  std::cout << "DOFS desktop shell started\n";
  for (int round = 0; round < options_.refresh_rounds; ++round) {
    std::cout << "\n========== Health ==========\n";
    std::cout << http_get("/health") << '\n';
    std::cout << "========== Metrics ==========\n";
    std::cout << http_get("/metrics") << '\n';
    std::cout << "========== Devices ==========\n";
    std::cout << http_get("/devices") << '\n';
    std::cout << "========== Events ==========\n";
    std::cout << http_get("/events") << '\n';
    std::cout << "========== Alarms ==========\n";
    std::cout << http_get("/alarms") << '\n';

    if (round + 1 < options_.refresh_rounds) {
      std::this_thread::sleep_for(
          std::chrono::milliseconds(options_.refresh_interval_ms));
    }
  }
  return 0;
}

std::string DesktopApp::http_get(const std::string& path) const {
  SOCKET socket = ::socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
  if (socket == INVALID_SOCKET) {
    return "socket create failed";
  }

  sockaddr_in address{};
  address.sin_family = AF_INET;
  address.sin_port = htons(options_.port);
  inet_pton(AF_INET, options_.host.c_str(), &address.sin_addr);

  if (connect(socket, reinterpret_cast<sockaddr*>(&address), sizeof(address)) != 0) {
    common::close_socket(socket);
    return "connect failed";
  }

  std::ostringstream request;
  request << "GET " << path << " HTTP/1.1\r\n"
          << "Host: " << options_.host << "\r\n"
          << "Connection: close\r\n\r\n";
  const auto request_str = request.str();
  common::send_all(socket,
                   reinterpret_cast<const std::uint8_t*>(request_str.data()),
                   request_str.size());

  std::string response;
  char buffer[2048];
  while (true) {
    const auto received = recv(socket, buffer, sizeof(buffer), 0);
    if (received <= 0) {
      break;
    }
    response.append(buffer, buffer + received);
  }
  common::close_socket(socket);

  const auto body_pos = response.find("\r\n\r\n");
  if (body_pos == std::string::npos) {
    return response;
  }
  return response.substr(body_pos + 4);
}

}  // namespace dofs::app_desktop
