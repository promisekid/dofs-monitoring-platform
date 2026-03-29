#include <iostream>
#include <string>

#include "desktop_app.h"
#include "utf8_console.h"
#include "winsock_utils.h"

int main(int argc, char** argv) {
  dofs::common::initialize_utf8_console();
  dofs::common::WinsockRuntime winsock;
  if (!winsock.initialized()) {
    std::cerr << "Winsock initialization failed\n";
    return 1;
  }

  dofs::app_desktop::DesktopOptions options;
  for (int index = 1; index < argc; ++index) {
    const std::string arg = argv[index];
    if (arg == "--host" && index + 1 < argc) {
      options.host = argv[++index];
    } else if (arg == "--port" && index + 1 < argc) {
      options.port = static_cast<std::uint16_t>(std::stoi(argv[++index]));
    } else if (arg == "--rounds" && index + 1 < argc) {
      options.refresh_rounds = std::stoi(argv[++index]);
    }
  }

  dofs::app_desktop::DesktopApp app(options);
  return app.run();
}
