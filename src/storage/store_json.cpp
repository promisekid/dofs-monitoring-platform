#include "store_json.h"

#include <sstream>

namespace dofs::storage {

namespace {

std::string json_escape(const std::string& input) {
  std::string escaped;
  escaped.reserve(input.size());
  for (const auto ch : input) {
    switch (ch) {
      case '"':
        escaped += "\\\"";
        break;
      case '\\':
        escaped += "\\\\";
        break;
      case '\n':
        escaped += "\\n";
        break;
      case '\r':
        escaped += "\\r";
        break;
      case '\t':
        escaped += "\\t";
        break;
      default:
        escaped.push_back(ch);
        break;
    }
  }
  return escaped;
}

}  // namespace

std::string health_json(const StoreSnapshot& snapshot) {
  std::ostringstream out;
  out << "{"
      << "\"status\":\"ok\","
      << "\"device_count\":" << snapshot.devices.size() << ","
      << "\"frames_received\":" << snapshot.metrics.frames_received << ","
      << "\"frames_processed\":" << snapshot.metrics.frames_processed << ","
      << "\"invalid_frames\":" << snapshot.metrics.invalid_frames << ","
      << "\"active_alarms\":" << snapshot.metrics.active_alarm_count << "}";
  return out.str();
}

std::string metrics_json(const StoreSnapshot& snapshot) {
  std::ostringstream out;
  out << "{"
      << "\"frames_received\":" << snapshot.metrics.frames_received << ","
      << "\"frames_processed\":" << snapshot.metrics.frames_processed << ","
      << "\"invalid_frames\":" << snapshot.metrics.invalid_frames << ","
      << "\"active_alarms\":" << snapshot.metrics.active_alarm_count << ","
      << "\"recent_events\":" << snapshot.recent_events.size() << ","
      << "\"recent_alarms\":" << snapshot.recent_alarms.size() << ","
      << "\"recent_config_changes\":" << snapshot.recent_config_changes.size()
      << "}";
  return out.str();
}

std::string devices_json(const StoreSnapshot& snapshot) {
  std::ostringstream out;
  out << "{\"devices\":[";
  for (std::size_t index = 0; index < snapshot.devices.size(); ++index) {
    const auto& device = snapshot.devices[index];
    if (index > 0) {
      out << ",";
    }
    out << "{"
        << "\"device_id\":\"" << json_escape(device.device_id) << "\","
        << "\"online\":" << (device.online ? "true" : "false") << ","
        << "\"channel_count\":" << device.channel_count << ","
        << "\"last_sequence\":" << device.last_sequence << ","
        << "\"last_seen_at\":" << device.last_seen_at << "}";
  }
  out << "]}";
  return out.str();
}

std::string events_json(const StoreSnapshot& snapshot) {
  std::ostringstream out;
  out << "{\"events\":[";
  for (std::size_t index = 0; index < snapshot.recent_events.size(); ++index) {
    const auto& event = snapshot.recent_events[index];
    if (index > 0) {
      out << ",";
    }
    out << "{"
        << "\"device_id\":\"" << json_escape(event.device_id) << "\","
        << "\"channel_no\":" << event.channel_no << ","
        << "\"event_type\":\"" << signal_processor::to_string(event.event_type) << "\","
        << "\"severity\":\"" << signal_processor::to_string(event.severity) << "\","
        << "\"started_at\":" << event.started_at << ","
        << "\"ended_at\":" << event.ended_at << ","
        << "\"duration_ms\":" << event.duration_ms << ","
        << "\"peak_value\":" << event.peak_value << ","
        << "\"rms_value\":" << event.rms_value << ","
        << "\"energy_value\":" << event.energy_value << "}";
  }
  out << "]}";
  return out.str();
}

std::string alarms_json(const StoreSnapshot& snapshot) {
  std::ostringstream out;
  out << "{\"alarms\":[";
  for (std::size_t index = 0; index < snapshot.recent_alarms.size(); ++index) {
    const auto& alarm = snapshot.recent_alarms[index];
    if (index > 0) {
      out << ",";
    }
    out << "{"
        << "\"alarm_key\":\"" << json_escape(alarm.alarm_key) << "\","
        << "\"device_id\":\"" << json_escape(alarm.device_id) << "\","
        << "\"channel_no\":" << alarm.channel_no << ","
        << "\"event_type\":\"" << signal_processor::to_string(alarm.event_type)
        << "\","
        << "\"severity\":\"" << signal_processor::to_string(alarm.severity) << "\","
        << "\"status\":\"" << signal_processor::to_string(alarm.status) << "\","
        << "\"changed_at\":" << alarm.changed_at << ","
        << "\"started_at\":" << alarm.started_at << ","
        << "\"ended_at\":" << alarm.ended_at << "}";
  }
  out << "]}";
  return out.str();
}

std::string waveform_json(const std::optional<WaveformWindow>& waveform) {
  if (!waveform.has_value()) {
    return "{\"status\":\"error\",\"message\":\"waveform not found\"}";
  }

  std::ostringstream out;
  out << "{"
      << "\"status\":\"ok\","
      << "\"device_id\":\"" << json_escape(waveform->device_id) << "\","
      << "\"channel_no\":" << waveform->channel_no << ","
      << "\"first_sequence\":" << waveform->first_sequence << ","
      << "\"last_sequence\":" << waveform->last_sequence << ","
      << "\"updated_at\":" << waveform->updated_at << ","
      << "\"peak_value\":" << waveform->peak_value << ","
      << "\"rms_value\":" << waveform->rms_value << ","
      << "\"energy_value\":" << waveform->energy_value << ","
      << "\"samples\":[";

  for (std::size_t index = 0; index < waveform->samples.size(); ++index) {
    if (index > 0) {
      out << ",";
    }
    out << waveform->samples[index];
  }

  out << "]}";
  return out.str();
}

}  // namespace dofs::storage
