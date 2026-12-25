#pragma once
#include "Config.hpp"
#include "esp_err.h"
#include <cstddef>
#include <cstdint>

namespace sbp {
class UsbLogger {
public:
    esp_err_t init();
    bool start_requested();
    bool send_audio(const AudioBlock& block);
    bool send_vibration(const VibrationBlock& block);
    bool send_end(const SessionStats& stats);
    bool flush();
private:
    bool write_all(const void* data, size_t size);
};
}
