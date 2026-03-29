#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include "mysql_result_store.h"

#include <cstdlib>
#include <sstream>
#include <stdexcept>
#include <string_view>
#include <vector>

#include "log.h"

namespace dofs::storage {

namespace {

struct st_mysql;
using MYSQL = st_mysql;

using MysqlInitFn = MYSQL*(__cdecl*)(MYSQL*);
using MysqlRealConnectFn =
    MYSQL*(__cdecl*)(MYSQL*, const char*, const char*, const char*, const char*, unsigned int,
                     const char*, unsigned long);
using MysqlCloseFn = void(__cdecl*)(MYSQL*);
using MysqlQueryFn = int(__cdecl*)(MYSQL*, const char*);
using MysqlErrorFn = const char*(__cdecl*)(MYSQL*);
using MysqlSelectDbFn = int(__cdecl*)(MYSQL*, const char*);
using MysqlRealEscapeStringFn =
    unsigned long(__cdecl*)(MYSQL*, char*, const char*, unsigned long);

template <typename ProcT>
ProcT load_symbol(HMODULE module, const char* name) {
  const auto proc = GetProcAddress(module, name);
  if (proc == nullptr) {
    throw std::runtime_error(std::string("missing MySQL symbol: ") + name);
  }
  return reinterpret_cast<ProcT>(proc);
}

std::vector<std::string> build_library_candidates(const StoreOptions& options) {
  std::vector<std::string> candidates;
  if (!options.mysql_client_dll.empty()) {
    candidates.push_back(options.mysql_client_dll);
  }

  char* env_value = nullptr;
  std::size_t env_length = 0;
  if (_dupenv_s(&env_value, &env_length, "DOFS_MYSQL_CLIENT_DLL") == 0 &&
      env_value != nullptr && env_length > 1) {
    candidates.emplace_back(env_value);
  }
  if (env_value != nullptr) {
    std::free(env_value);
  }

  candidates.emplace_back("libmysql.dll");
  candidates.emplace_back("libmariadb.dll");
  return candidates;
}

HMODULE load_mysql_library(const StoreOptions& options, std::string& loaded_path) {
  for (const auto& candidate : build_library_candidates(options)) {
    const auto module = LoadLibraryA(candidate.c_str());
    if (module != nullptr) {
      loaded_path = candidate;
      return module;
    }
  }

  throw std::runtime_error(
      "unable to load MySQL client library, set DOFS_MYSQL_CLIENT_DLL or --mysql-client-dll");
}

std::string safe_identifier(const std::string& identifier) {
  if (identifier.empty()) {
    throw std::runtime_error("MySQL identifier must not be empty");
  }

  for (const auto ch : identifier) {
    const auto valid = (ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') ||
                       (ch >= '0' && ch <= '9') || ch == '_';
    if (!valid) {
      throw std::runtime_error("MySQL identifier contains unsupported character");
    }
  }

  return "`" + identifier + "`";
}

}  // namespace

struct MySqlRuntime {
  HMODULE module = nullptr;
  MYSQL* connection = nullptr;
  MysqlInitFn mysql_init = nullptr;
  MysqlRealConnectFn mysql_real_connect = nullptr;
  MysqlCloseFn mysql_close = nullptr;
  MysqlQueryFn mysql_query = nullptr;
  MysqlErrorFn mysql_error = nullptr;
  MysqlSelectDbFn mysql_select_db = nullptr;
  MysqlRealEscapeStringFn mysql_real_escape_string = nullptr;
};

namespace {

void execute_query(MySqlRuntime& runtime, const std::string& sql) {
  if (runtime.mysql_query(runtime.connection, sql.c_str()) != 0) {
    throw std::runtime_error(runtime.mysql_error(runtime.connection));
  }
}

std::string sql_quote(MySqlRuntime& runtime, const std::string& value) {
  std::string escaped(value.size() * 2 + 1, '\0');
  const auto length = runtime.mysql_real_escape_string(runtime.connection,
                                                       escaped.data(),
                                                       value.c_str(),
                                                       static_cast<unsigned long>(value.size()));
  escaped.resize(length);
  return "'" + escaped + "'";
}

std::string upsert_device_sql(MySqlRuntime& runtime,
                              const DeviceState& device) {
  std::ostringstream sql;
  sql << "INSERT INTO devices (device_code, status, channel_count, last_sequence, last_seen_at) "
         "VALUES ("
      << sql_quote(runtime, device.device_id) << ","
      << sql_quote(runtime, device.online ? "online" : "offline") << ","
      << device.channel_count << ","
      << device.last_sequence << ","
      << device.last_seen_at << ") "
      << "ON DUPLICATE KEY UPDATE "
      << "status=VALUES(status), "
      << "channel_count=VALUES(channel_count), "
      << "last_sequence=VALUES(last_sequence), "
      << "last_seen_at=VALUES(last_seen_at)";
  return sql.str();
}

std::string insert_event_sql(MySqlRuntime& runtime,
                             const signal_processor::SignalEvent& event) {
  std::ostringstream sql;
  sql << "INSERT INTO signal_events ("
         "device_code, sequence_start, sequence_end, channel_no, event_type, severity, "
         "started_at, ended_at, duration_ms, peak_value, rms_value, energy_value) VALUES ("
      << sql_quote(runtime, event.device_id) << ","
      << event.sequence_range.first << ","
      << event.sequence_range.second << ","
      << event.channel_no << ","
      << sql_quote(runtime, signal_processor::to_string(event.event_type)) << ","
      << sql_quote(runtime, signal_processor::to_string(event.severity)) << ","
      << event.started_at << ","
      << event.ended_at << ","
      << event.duration_ms << ","
      << event.peak_value << ","
      << event.rms_value << ","
      << event.energy_value << ")";
  return sql.str();
}

std::string insert_alarm_sql(MySqlRuntime& runtime,
                             const signal_processor::AlarmRecord& alarm) {
  std::ostringstream sql;
  sql << "INSERT INTO alarms ("
         "alarm_key, device_code, channel_no, event_type, severity, status, changed_at, "
         "started_at, ended_at) VALUES ("
      << sql_quote(runtime, alarm.alarm_key) << ","
      << sql_quote(runtime, alarm.device_id) << ","
      << alarm.channel_no << ","
      << sql_quote(runtime, signal_processor::to_string(alarm.event_type)) << ","
      << sql_quote(runtime, signal_processor::to_string(alarm.severity)) << ","
      << sql_quote(runtime, signal_processor::to_string(alarm.status)) << ","
      << alarm.changed_at << ","
      << alarm.started_at << ","
      << alarm.ended_at << ")";
  return sql.str();
}

std::string insert_config_change_sql(MySqlRuntime& runtime,
                                     const ConfigChangeRecord& change) {
  std::ostringstream sql;
  sql << "INSERT INTO config_changes (operator_name, change_type, payload_json, created_at) "
         "VALUES ("
      << sql_quote(runtime, change.operator_name) << ","
      << sql_quote(runtime, change.change_type) << ","
      << sql_quote(runtime, change.payload_json) << ","
      << change.created_at << ")";
  return sql.str();
}

}  // namespace

MySqlResultStore::MySqlResultStore(StoreOptions options) : options_(std::move(options)) {
  runtime_ = std::make_unique<MySqlRuntime>();

  std::string loaded_path;
  runtime_->module = load_mysql_library(options_, loaded_path);
  runtime_->mysql_init = load_symbol<MysqlInitFn>(runtime_->module, "mysql_init");
  runtime_->mysql_real_connect =
      load_symbol<MysqlRealConnectFn>(runtime_->module, "mysql_real_connect");
  runtime_->mysql_close = load_symbol<MysqlCloseFn>(runtime_->module, "mysql_close");
  runtime_->mysql_query = load_symbol<MysqlQueryFn>(runtime_->module, "mysql_query");
  runtime_->mysql_error = load_symbol<MysqlErrorFn>(runtime_->module, "mysql_error");
  runtime_->mysql_select_db =
      load_symbol<MysqlSelectDbFn>(runtime_->module, "mysql_select_db");
  runtime_->mysql_real_escape_string =
      load_symbol<MysqlRealEscapeStringFn>(runtime_->module, "mysql_real_escape_string");

  runtime_->connection = runtime_->mysql_init(nullptr);
  if (runtime_->connection == nullptr) {
    throw std::runtime_error("mysql_init returned null");
  }

  if (runtime_->mysql_real_connect(runtime_->connection,
                                   options_.mysql_host.c_str(),
                                   options_.mysql_user.c_str(),
                                   options_.mysql_password.c_str(),
                                   nullptr,
                                   options_.mysql_port,
                                   nullptr,
                                   0) == nullptr) {
    throw std::runtime_error(runtime_->mysql_error(runtime_->connection));
  }

  const auto database = safe_identifier(options_.mysql_database);
  execute_query(*runtime_, "SET NAMES utf8mb4");
  execute_query(*runtime_,
                "CREATE DATABASE IF NOT EXISTS " + database +
                    " CHARACTER SET utf8mb4 COLLATE utf8mb4_unicode_ci");
  if (runtime_->mysql_select_db(runtime_->connection, options_.mysql_database.c_str()) != 0) {
    throw std::runtime_error(runtime_->mysql_error(runtime_->connection));
  }

  execute_query(
      *runtime_,
      "CREATE TABLE IF NOT EXISTS devices ("
      "device_code VARCHAR(32) PRIMARY KEY,"
      "status VARCHAR(16) NOT NULL,"
      "channel_count INT NOT NULL,"
      "last_sequence BIGINT UNSIGNED NOT NULL,"
      "last_seen_at BIGINT UNSIGNED NOT NULL,"
      "updated_at TIMESTAMP NOT NULL DEFAULT CURRENT_TIMESTAMP "
      "ON UPDATE CURRENT_TIMESTAMP)");
  execute_query(
      *runtime_,
      "CREATE TABLE IF NOT EXISTS signal_events ("
      "id BIGINT PRIMARY KEY AUTO_INCREMENT,"
      "device_code VARCHAR(32) NOT NULL,"
      "sequence_start BIGINT UNSIGNED NOT NULL,"
      "sequence_end BIGINT UNSIGNED NOT NULL,"
      "channel_no INT NOT NULL,"
      "event_type VARCHAR(16) NOT NULL,"
      "severity VARCHAR(16) NOT NULL,"
      "started_at BIGINT UNSIGNED NOT NULL,"
      "ended_at BIGINT UNSIGNED NOT NULL,"
      "duration_ms BIGINT UNSIGNED NOT NULL,"
      "peak_value DOUBLE NOT NULL,"
      "rms_value DOUBLE NOT NULL,"
      "energy_value DOUBLE NOT NULL,"
      "created_at TIMESTAMP NOT NULL DEFAULT CURRENT_TIMESTAMP,"
      "INDEX idx_signal_events_device_time (device_code, started_at))");
  execute_query(
      *runtime_,
      "CREATE TABLE IF NOT EXISTS alarms ("
      "id BIGINT PRIMARY KEY AUTO_INCREMENT,"
      "alarm_key VARCHAR(128) NOT NULL,"
      "device_code VARCHAR(32) NOT NULL,"
      "channel_no INT NOT NULL,"
      "event_type VARCHAR(16) NOT NULL,"
      "severity VARCHAR(16) NOT NULL,"
      "status VARCHAR(16) NOT NULL,"
      "changed_at BIGINT UNSIGNED NOT NULL,"
      "started_at BIGINT UNSIGNED NOT NULL,"
      "ended_at BIGINT UNSIGNED NOT NULL,"
      "created_at TIMESTAMP NOT NULL DEFAULT CURRENT_TIMESTAMP,"
      "INDEX idx_alarms_key_time (alarm_key, changed_at))");
  execute_query(
      *runtime_,
      "CREATE TABLE IF NOT EXISTS config_changes ("
      "id BIGINT PRIMARY KEY AUTO_INCREMENT,"
      "operator_name VARCHAR(64) NOT NULL,"
      "change_type VARCHAR(32) NOT NULL,"
      "payload_json JSON NOT NULL,"
      "created_at BIGINT UNSIGNED NOT NULL,"
      "created_at_ts TIMESTAMP NOT NULL DEFAULT CURRENT_TIMESTAMP)");

  common::log(common::LogLevel::Info,
              "storage",
              "MySQL result store connected via " + loaded_path + " host=" +
                  options_.mysql_host + ":" + std::to_string(options_.mysql_port));
}

MySqlResultStore::~MySqlResultStore() {
  if (runtime_ == nullptr) {
    return;
  }

  if (runtime_->connection != nullptr && runtime_->mysql_close != nullptr) {
    runtime_->mysql_close(runtime_->connection);
    runtime_->connection = nullptr;
  }

  if (runtime_->module != nullptr) {
    FreeLibrary(runtime_->module);
    runtime_->module = nullptr;
  }
}

void MySqlResultStore::mark_device_seen(const std::string& device_id,
                                        std::uint16_t channel_count,
                                        std::uint64_t last_sequence,
                                        std::uint64_t seen_at) {
  cache_.mark_device_seen(device_id, channel_count, last_sequence, seen_at);
  execute_safely("mark_device_seen", [this, device_id] {
    std::lock_guard lock(mysql_mutex_);
    const auto snapshot = cache_.snapshot();
    for (const auto& device : snapshot.devices) {
      if (device.device_id == device_id) {
        execute_query(*runtime_, upsert_device_sql(*runtime_, device));
        break;
      }
    }
  });
}

void MySqlResultStore::refresh_device_states(std::uint64_t now_us,
                                             std::uint64_t offline_after_ms) {
  cache_.refresh_device_states(now_us, offline_after_ms);
  execute_safely("refresh_device_states", [this] {
    const auto snapshot = cache_.snapshot();
    std::lock_guard lock(mysql_mutex_);
    for (const auto& device : snapshot.devices) {
      execute_query(*runtime_, upsert_device_sql(*runtime_, device));
    }
  });
}

void MySqlResultStore::record_signal_batch(const signal_processor::SignalBatch& batch) {
  cache_.record_signal_batch(batch);
}

void MySqlResultStore::record_processing_snapshot(
    const signal_processor::ProcessingSnapshot& snapshot) {
  cache_.record_processing_snapshot(snapshot);
  execute_safely("record_processing_snapshot", [this, snapshot] {
    std::lock_guard lock(mysql_mutex_);
    for (const auto& event : snapshot.events) {
      execute_query(*runtime_, insert_event_sql(*runtime_, event));
    }
    for (const auto& alarm : snapshot.alarm_changes) {
      execute_query(*runtime_, insert_alarm_sql(*runtime_, alarm));
    }
  });
}

void MySqlResultStore::record_config_change(const ConfigChangeRecord& change) {
  cache_.record_config_change(change);
  execute_safely("record_config_change", [this, change] {
    std::lock_guard lock(mysql_mutex_);
    execute_query(*runtime_, insert_config_change_sql(*runtime_, change));
  });
}

void MySqlResultStore::increment_received_frames() {
  cache_.increment_received_frames();
}

void MySqlResultStore::increment_invalid_frames() {
  cache_.increment_invalid_frames();
}

void MySqlResultStore::increment_processed_frames() {
  cache_.increment_processed_frames();
}

StoreSnapshot MySqlResultStore::snapshot() const {
  return cache_.snapshot();
}

std::optional<WaveformWindow> MySqlResultStore::read_waveform(
    std::string_view device_id, std::uint16_t channel_no, std::size_t limit) const {
  return cache_.read_waveform(device_id, channel_no, limit);
}

void MySqlResultStore::execute_safely(std::string_view action,
                                      const std::function<void()>& callback) noexcept {
  try {
    callback();
  } catch (const std::exception& ex) {
    common::log(common::LogLevel::Error,
                "storage",
                std::string("mysql ") + std::string(action) + " failed: " + ex.what());
  }
}

}  // namespace dofs::storage
