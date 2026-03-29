#include "store_factory.h"

#include "in_memory_result_store.h"
#include "log.h"
#include "mysql_result_store.h"

namespace dofs::storage {

ResultStorePtr create_result_store(const StoreOptions& options) {
  if (options.backend == StoreBackend::MySql) {
    common::log(common::LogLevel::Info,
                "storage",
                "creating MySQL result store backend");
    return std::make_unique<MySqlResultStore>(options);
  }

  return std::make_unique<InMemoryResultStore>();
}

}  // namespace dofs::storage
