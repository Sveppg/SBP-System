#include "sensors/VibrationSensor.hpp"
#include "esp_timer.h"
#include "hal/adc_types.h"
#include "soc/soc_caps.h"
#include <cstring>

namespace sbp {
esp_err_t VibrationSensor::init() {
    adc_continuous_handle_cfg_t handle_cfg{};
    handle_cfg.max_store_buf_size = 16 * 1024;
    handle_cfg.conv_frame_size = 1024; // 256 conversions x 4 bytes
    handle_cfg.flags.flush_pool = 0;   // make pool overflow detectable
    esp_err_t err = adc_continuous_new_handle(&handle_cfg, &handle_);
    if (err != ESP_OK) return err;

    adc_digi_pattern_config_t pattern{};
    pattern.atten = ADC_ATTEN_DB_12;
    pattern.channel = ADC_CHANNEL_3; // ESP32-S3 GPIO4 = ADC1_CH3
    pattern.unit = ADC_UNIT_1;
    pattern.bit_width = ADC_BITWIDTH_12;

    adc_continuous_config_t cfg{};
    cfg.sample_freq_hz = kVibrationRate;
    cfg.conv_mode = ADC_CONV_SINGLE_UNIT_1;
    cfg.format = ADC_DIGI_OUTPUT_FORMAT_TYPE2;
    cfg.pattern_num = 1;
    cfg.adc_pattern = &pattern;
    return adc_continuous_config(handle_, &cfg);
}

void VibrationSensor::capture(QueueHandle_t queue,
                              std::atomic<bool>& finished,
                              std::atomic<uint32_t>& dropped,
                              std::atomic<uint32_t>& errors,
                              std::atomic<uint64_t>& start_us) {
    if (adc_continuous_start(handle_) != ESP_OK) {
        errors.fetch_add(1); finished.store(true); return;
    }
    start_us.store(static_cast<uint64_t>(esp_timer_get_time()));

    alignas(4) uint8_t dma[1024]{};
    VibrationBlock block{};
    uint64_t index = 0;
    uint32_t seq = 0;
    constexpr uint64_t total_samples = uint64_t{kVibrationRate} * kRecordingSeconds;

    bool invalid_sample = false;
    while (index < total_samples && !invalid_sample) {
        uint32_t size = 0;
        esp_err_t err = adc_continuous_read(
            handle_, dma, sizeof(dma), &size, 100);
        if (err == ESP_ERR_TIMEOUT) continue;
        if (err != ESP_OK) {
            // ESP_ERR_INVALID_STATE normally means the ADC driver pool overflowed.
            // Number of lost samples is unknown; NEVER claim continuity after this.
            errors.fetch_add(1);
            break;
        }
        if (size % SOC_ADC_DIGI_RESULT_BYTES != 0) {
            errors.fetch_add(1); break;
        }
        for (uint32_t off = 0; off < size && index < total_samples;
             off += SOC_ADC_DIGI_RESULT_BYTES) {
            adc_digi_output_data_t reading{};
            static_assert(sizeof(reading) == SOC_ADC_DIGI_RESULT_BYTES);
            std::memcpy(&reading, dma + off, sizeof(reading));
            if (reading.type2.unit != 0 || reading.type2.channel != ADC_CHANNEL_3) {
                errors.fetch_add(1); invalid_sample = true; break;
            }
            if (block.count == 0) {
                block.sequence = seq;
                block.first_sample_index = index;
            }
            block.raw[block.count++] = reading.type2.data;
            ++index;
            if (block.count == kVibrationFrames) {
                if (xQueueSend(queue, &block, 0) != pdTRUE) dropped.fetch_add(1);
                ++seq;
                block.count = 0;
            }
        }
    }
    if (block.count) {
        if (xQueueSend(queue, &block, 0) != pdTRUE) dropped.fetch_add(1);
    }
    adc_continuous_stop(handle_);
    finished.store(true);
}

VibrationSensor::~VibrationSensor() {
    if (handle_) adc_continuous_deinit(handle_);
}
}
