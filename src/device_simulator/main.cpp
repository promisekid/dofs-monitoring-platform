#include <iostream>
#include <string>

#include "simulator_app.h"
#include "utf8_console.h"
#include "winsock_utils.h"

int main(int argc, char** argv) {
  dofs::common::initialize_utf8_console();
  dofs::common::WinsockRuntime winsock;
  if (!winsock.initialized()) {
    std::cerr << "Winsock initialization failed\n";
    return 1;
  }

  dofs::device_simulator::SimulatorOptions options;
  for (int index = 1; index < argc; ++index) {
    const std::string arg = argv[index];
    if (arg == "--host" && index + 1 < argc) {
      options.host = argv[++index];
    } else if (arg == "--port" && index + 1 < argc) {
      options.port = static_cast<std::uint16_t>(std::stoi(argv[++index]));
    } else if (arg == "--device-id" && index + 1 < argc) {
      options.device_id = argv[++index];
    } else if (arg == "--frames" && index + 1 < argc) {
      options.frame_count = static_cast<std::uint32_t>(std::stoul(argv[++index]));
    } else if (arg == "--csv" && index + 1 < argc) {
      options.csv_path = argv[++index];
    }
  }

  dofs::device_simulator::SimulatorApp app(options);
  return app.run();
}
