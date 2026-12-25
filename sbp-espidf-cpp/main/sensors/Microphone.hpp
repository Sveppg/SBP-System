#pragma once
#include "Config.hpp"
#include "driver/i2s_std.h"
#include "esp_err.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include <atomic>

namespace sbp {
class Microphone {
public:
    esp_err_t init();
    void capture(QueueHandle_t queue, std::atomic<bool>& finished,
                 std::atomic<uint32_t>& dropped,
                 std::atomic<uint32_t>& errors,
                 std::atomic<uint64_t>& start_us);
    ~Microphone();
private:
    i2s_chan_handle_t rx_ = nullptr;
};
}
