CREATE DATABASE IF NOT EXISTS dofs_monitoring
  CHARACTER SET utf8mb4
  COLLATE utf8mb4_unicode_ci;

USE dofs_monitoring;

CREATE TABLE IF NOT EXISTS devices (
  device_code VARCHAR(32) PRIMARY KEY,
  status VARCHAR(16) NOT NULL,
  channel_count INT NOT NULL,
  last_sequence BIGINT UNSIGNED NOT NULL,
  last_seen_at BIGINT UNSIGNED NOT NULL,
  updated_at TIMESTAMP NOT NULL DEFAULT CURRENT_TIMESTAMP
    ON UPDATE CURRENT_TIMESTAMP
);

CREATE TABLE IF NOT EXISTS signal_events (
  id BIGINT PRIMARY KEY AUTO_INCREMENT,
  device_code VARCHAR(32) NOT NULL,
  sequence_start BIGINT UNSIGNED NOT NULL,
  sequence_end BIGINT UNSIGNED NOT NULL,
  channel_no INT NOT NULL,
  event_type VARCHAR(16) NOT NULL,
  severity VARCHAR(16) NOT NULL,
  started_at BIGINT UNSIGNED NOT NULL,
  ended_at BIGINT UNSIGNED NOT NULL,
  duration_ms BIGINT UNSIGNED NOT NULL,
  peak_value DOUBLE NOT NULL,
  rms_value DOUBLE NOT NULL,
  energy_value DOUBLE NOT NULL,
  created_at TIMESTAMP NOT NULL DEFAULT CURRENT_TIMESTAMP,
  INDEX idx_signal_events_device_time (device_code, started_at)
);

CREATE TABLE IF NOT EXISTS alarms (
  id BIGINT PRIMARY KEY AUTO_INCREMENT,
  alarm_key VARCHAR(128) NOT NULL,
  device_code VARCHAR(32) NOT NULL,
  channel_no INT NOT NULL,
  event_type VARCHAR(16) NOT NULL,
  severity VARCHAR(16) NOT NULL,
  status VARCHAR(16) NOT NULL,
  changed_at BIGINT UNSIGNED NOT NULL,
  started_at BIGINT UNSIGNED NOT NULL,
  ended_at BIGINT UNSIGNED NOT NULL,
  created_at TIMESTAMP NOT NULL DEFAULT CURRENT_TIMESTAMP,
  INDEX idx_alarms_key_time (alarm_key, changed_at)
);

CREATE TABLE IF NOT EXISTS config_changes (
  id BIGINT PRIMARY KEY AUTO_INCREMENT,
  operator_name VARCHAR(64) NOT NULL,
  change_type VARCHAR(32) NOT NULL,
  payload_json JSON NOT NULL,
  created_at BIGINT UNSIGNED NOT NULL,
  created_at_ts TIMESTAMP NOT NULL DEFAULT CURRENT_TIMESTAMP
);
