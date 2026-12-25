#pragma once
#include "Config.hpp"
#include "esp_adc/adc_continuous.h"
#include "esp_err.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include <atomic>

namespace sbp {
class VibrationSensor {
public:
    esp_err_t init();
    void capture(QueueHandle_t queue, std::atomic<bool>& finished,
                 std::atomic<uint32_t>& dropped,
                 std::atomic<uint32_t>& errors,
                 std::atomic<uint64_t>& start_us);
    ~VibrationSensor();
private:
    adc_continuous_handle_t handle_ = nullptr;
};
}
