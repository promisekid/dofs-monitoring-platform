#include <chrono>
#include <iostream>
#include <string>
#include <thread>

#include "server_app.h"
#include "utf8_console.h"
#include "version.h"
#include "winsock_utils.h"

int main(int argc, char** argv) {
  try {
    dofs::common::initialize_utf8_console();
    dofs::common::WinsockRuntime winsock;
    if (!winsock.initialized()) {
      std::cerr << "Winsock initialization failed\n";
      return 1;
    }

    dofs::ingest_server::ServerOptions options;
    int duration_seconds = -1;

    for (int index = 1; index < argc; ++index) {
      const std::string arg = argv[index];
      if (arg == "--tcp-port" && index + 1 < argc) {
        options.tcp_port = static_cast<std::uint16_t>(std::stoi(argv[++index]));
      } else if (arg == "--http-port" && index + 1 < argc) {
        options.http_port = static_cast<std::uint16_t>(std::stoi(argv[++index]));
      } else if (arg == "--mysql-host" && index + 1 < argc) {
        options.store.mysql_host = argv[++index];
      } else if (arg == "--mysql-port" && index + 1 < argc) {
        options.store.mysql_port = static_cast<std::uint16_t>(std::stoi(argv[++index]));
      } else if (arg == "--mysql-database" && index + 1 < argc) {
        options.store.mysql_database = argv[++index];
      } else if (arg == "--mysql-user" && index + 1 < argc) {
        options.store.mysql_user = argv[++index];
      } else if (arg == "--mysql-password" && index + 1 < argc) {
        options.store.mysql_password = argv[++index];
      } else if (arg == "--mysql-client-dll" && index + 1 < argc) {
        options.store.mysql_client_dll = argv[++index];
      } else if (arg == "--store-backend" && index + 1 < argc) {
        const std::string backend = argv[++index];
        if (backend == "mysql") {
          options.store.backend = dofs::storage::StoreBackend::MySql;
        } else {
          options.store.backend = dofs::storage::StoreBackend::Memory;
        }
      } else if (arg == "--duration-seconds" && index + 1 < argc) {
        duration_seconds = std::stoi(argv[++index]);
      }
    }

    dofs::ingest_server::ServerApp app(options);
    if (!app.start()) {
      std::cerr << "failed to start ingest server\n";
      return 1;
    }

    std::cout << "DOFS ingest server started, version="
              << dofs::common::version() << "\n";

    if (duration_seconds > 0) {
      std::this_thread::sleep_for(std::chrono::seconds(duration_seconds));
    } else {
      std::cout << "Press Enter to stop the server...\n";
      std::string line;
      std::getline(std::cin, line);
    }

    app.stop();
    return 0;
  } catch (const std::exception& ex) {
    std::cerr << "failed to start ingest server: " << ex.what() << "\n";
    return 1;
  }
}
