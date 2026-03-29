#include "winsock_utils.h"

#include <sstream>

#include <windows.h>

namespace dofs::common {

WinsockRuntime::WinsockRuntime() {
  WSADATA wsa_data{};
  initialized_ = WSAStartup(MAKEWORD(2, 2), &wsa_data) == 0;
}

WinsockRuntime::~WinsockRuntime() {
  if (initialized_) {
    WSACleanup();
  }
}

bool send_all(SOCKET socket, const std::vector<std::uint8_t>& bytes) {
  return send_all(socket, bytes.data(), bytes.size());
}

bool send_all(SOCKET socket, const std::uint8_t* data, std::size_t size) {
  std::size_t offset = 0;
  while (offset < size) {
    const auto sent = send(socket,
                           reinterpret_cast<const char*>(data + offset),
                           static_cast<int>(size - offset),
                           0);
    if (sent <= 0) {
      return false;
    }
    offset += static_cast<std::size_t>(sent);
  }
  return true;
}

void close_socket(SOCKET socket) {
  if (socket != INVALID_SOCKET) {
    closesocket(socket);
  }
}

std::string last_socket_error_message() {
  const auto error = WSAGetLastError();
  LPSTR buffer = nullptr;
  const DWORD size = FormatMessageA(
      FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM |
          FORMAT_MESSAGE_IGNORE_INSERTS,
      nullptr,
      error,
      MAKELANGID(LANG_NEUTRAL, SUBLANG_DEFAULT),
      reinterpret_cast<LPSTR>(&buffer),
      0,
      nullptr);

  std::ostringstream builder;
  builder << "WSAError(" << error << ")";
  if (size != 0 && buffer != nullptr) {
    builder << ": " << buffer;
    LocalFree(buffer);
  }
  return builder.str();
}

}  // namespace dofs::common
