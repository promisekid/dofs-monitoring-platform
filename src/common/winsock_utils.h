#pragma once

#ifdef _WIN32
#include <winsock2.h>
#endif

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace dofs::common {

class WinsockRuntime {
 public:
  WinsockRuntime();
  ~WinsockRuntime();

  WinsockRuntime(const WinsockRuntime&) = delete;
  WinsockRuntime& operator=(const WinsockRuntime&) = delete;

  [[nodiscard]] bool initialized() const { return initialized_; }

 private:
  bool initialized_ = false;
};

bool send_all(SOCKET socket, const std::vector<std::uint8_t>& bytes);
bool send_all(SOCKET socket, const std::uint8_t* data, std::size_t size);
void close_socket(SOCKET socket);
std::string last_socket_error_message();

}  // namespace dofs::common
