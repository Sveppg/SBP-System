#include "Config.hpp"
#include "display/OledDisplay.hpp"
#include "logging/UsbLogger.hpp"
#include "sensors/Microphone.hpp"
#include "sensors/TemperatureSensor.hpp"
#include "sensors/VibrationSensor.hpp"

#include "esp_check.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"
#include <atomic>

namespace {
using namespace sbp;

Microphone microphone;
VibrationSensor vibration;
OledDisplay display;
TemperatureSensor temperature;
UsbLogger logger;

QueueHandle_t audio_queue = nullptr;
QueueHandle_t vibration_queue = nullptr;
std::atomic<bool> audio_done{false};
std::atomic<bool> vibration_done{false};
std::atomic<bool> writer_done{false};
std::atomic<uint32_t> audio_drop{0};
std::atomic<uint32_t> vibration_drop{0};
std::atomic<uint32_t> adc_errors{0};
std::atomic<uint32_t> i2s_errors{0};
std::atomic<uint64_t> audio_t0{0};
std::atomic<uint64_t> adc_t0{0};
std::atomic<uint32_t> usb_errors{0};

void audio_task(void*) {
    microphone.capture(audio_queue, audio_done, audio_drop, i2s_errors, audio_t0);
    vTaskDelete(nullptr);
}
void vibration_task(void*) {
    vibration.capture(vibration_queue, vibration_done, vibration_drop, adc_errors, adc_t0);
    vTaskDelete(nullptr);
}
void writer_task(void*) {
    // Never print ESP_LOG to USB Serial/JTAG: this is a BINARY channel.
    AudioBlock a{};
    VibrationBlock v{};
    while (true) {
        bool sent = false;
        if (xQueueReceive(audio_queue, &a, pdMS_TO_TICKS(2)) == pdTRUE) {
            if (!logger.send_audio(a)) usb_errors.fetch_add(1);
            sent = true;
        }
        if (xQueueReceive(vibration_queue, &v, 0) == pdTRUE) {
            if (!logger.send_vibration(v)) usb_errors.fetch_add(1);
            sent = true;
        }
        if (audio_done.load() && vibration_done.load()
            && uxQueueMessagesWaiting(audio_queue) == 0
            && uxQueueMessagesWaiting(vibration_queue) == 0) break;
        if (!sent) vTaskDelay(pdMS_TO_TICKS(1));
    }
    SessionStats stats{};
    stats.audio_queue_drops = audio_drop.load();
    stats.vibration_queue_drops = vibration_drop.load();
    stats.adc_errors = adc_errors.load();
    stats.i2s_errors = i2s_errors.load();
    stats.audio_start_us = audio_t0.load();
    stats.adc_start_us = adc_t0.load();
    if (!logger.send_end(stats)) usb_errors.fetch_add(1);
    if (!logger.flush()) usb_errors.fetch_add(1);
    writer_done.store(true);
    vTaskDelete(nullptr);
}

} // namespace

extern "C" void app_main(void) {
    // Logging goes to UART0 bridge (if fitted), not the binary native USB port.
    ESP_ERROR_CHECK(display.init());
    const bool temp_available = temperature.init(display.bus()) == ESP_OK;
    float temp_c = 0;
    bool valid_temp = temp_available && temperature.read_celsius(temp_c);
    display.show("READY USB S", valid_temp, temp_c);

    ESP_ERROR_CHECK(microphone.init());
    ESP_ERROR_CHECK(vibration.init());
    ESP_ERROR_CHECK(logger.init());

    // Continue monitoring sensor temperature while waiting for Python's 'S'.
    unsigned standby_ticks = 0;
    while (!logger.start_requested()) {
        if (++standby_ticks % 10 == 0) {
            valid_temp = temp_available && temperature.read_celsius(temp_c);
            display.show("READY USB S", valid_temp, temp_c);
        }
        vTaskDelay(pdMS_TO_TICKS(100));
    }

    // Queue items are by-value: data from acquisition tasks remain valid
    // after their local blocks are reused. Actual queues can fill: count drops.
    audio_queue = xQueueCreate(kAudioQueueBlocks, sizeof(AudioBlock));
    vibration_queue = xQueueCreate(kVibrationQueueBlocks, sizeof(VibrationBlock));
    configASSERT(audio_queue && vibration_queue);

    BaseType_t a = xTaskCreatePinnedToCore(
        audio_task, "sbp_audio", 8192, nullptr, 10, nullptr, 1);
    BaseType_t v = xTaskCreatePinnedToCore(
        vibration_task, "sbp_adc", 8192, nullptr, 11, nullptr, 1);
    BaseType_t w = xTaskCreatePinnedToCore(
        writer_task, "sbp_usb", 8192, nullptr, 8, nullptr, 0);
    configASSERT(a == pdPASS && v == pdPASS && w == pdPASS);

    while (!writer_done.load()) {
        if (temp_available) valid_temp = temperature.read_celsius(temp_c);
        else valid_temp = false;
        display.show("RECORDING", valid_temp, temp_c);
        vTaskDelay(pdMS_TO_TICKS(1000));
    }
    if (temp_available) valid_temp = temperature.read_celsius(temp_c);
    else valid_temp = false;
    const bool failed = audio_drop.load() || vibration_drop.load()
        || adc_errors.load() || i2s_errors.load() || usb_errors.load();
    display.show(failed ? "CHECK DATA" : "RECORD DONE", valid_temp, temp_c);
    ESP_LOGW("SBP", "end: audio_drop=%lu vib_drop=%lu adc_err=%lu i2s_err=%lu usb_err=%lu",
        static_cast<unsigned long>(audio_drop.load()),
        static_cast<unsigned long>(vibration_drop.load()),
        static_cast<unsigned long>(adc_errors.load()),
        static_cast<unsigned long>(i2s_errors.load()),
        static_cast<unsigned long>(usb_errors.load()));

    // Press RESET for the next measurement.
    while (true) vTaskDelay(pdMS_TO_TICKS(1000));
}
