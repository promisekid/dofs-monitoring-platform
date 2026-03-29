#pragma once

#include <cstdint>
#include <string>

#include "result_store.h"

namespace dofs::storage {

enum class StoreBackend {
  Memory,
  MySql,
};

struct StoreOptions {
  StoreBackend backend = StoreBackend::Memory;
  std::string mysql_host = "127.0.0.1";
  std::uint16_t mysql_port = 3306;
  std::string mysql_database = "dofs_monitoring";
  std::string mysql_user = "root";
  std::string mysql_password = "change_me";
  std::string mysql_client_dll;
};

ResultStorePtr create_result_store(const StoreOptions& options);

}  // namespace dofs::storage
