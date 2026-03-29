#pragma once

#include <optional>
#include <string>

#include "store_types.h"

namespace dofs::storage {

std::string health_json(const StoreSnapshot& snapshot);
std::string metrics_json(const StoreSnapshot& snapshot);
std::string devices_json(const StoreSnapshot& snapshot);
std::string events_json(const StoreSnapshot& snapshot);
std::string alarms_json(const StoreSnapshot& snapshot);
std::string waveform_json(const std::optional<WaveformWindow>& waveform);

}  // namespace dofs::storage
