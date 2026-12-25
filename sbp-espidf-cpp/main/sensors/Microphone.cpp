#include "sensors/Microphone.hpp"
#include "driver/gpio.h"
#include "esp_timer.h"
#include <cstring>

namespace sbp {
esp_err_t Microphone::init() {
    i2s_chan_config_t chan = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_0, I2S_ROLE_MASTER);
    chan.dma_desc_num = 8;
    chan.dma_frame_num = 512;
    esp_err_t err = i2s_new_channel(&chan, nullptr, &rx_);
    if (err != ESP_OK) return err;

    // SPH0645 SEL=GND -> left channel, Philips I2S, 32-bit stereo slots.
    i2s_std_config_t cfg{};
    cfg.clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(kAudioRate);
    cfg.slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(
        I2S_DATA_BIT_WIDTH_32BIT, I2S_SLOT_MODE_STEREO);
    cfg.slot_cfg.slot_mask = I2S_STD_SLOT_BOTH;
    cfg.gpio_cfg.mclk = I2S_GPIO_UNUSED;
    cfg.gpio_cfg.bclk = GPIO_NUM_5;
    cfg.gpio_cfg.ws = GPIO_NUM_6;
    cfg.gpio_cfg.dout = I2S_GPIO_UNUSED;
    cfg.gpio_cfg.din = GPIO_NUM_7;
    cfg.gpio_cfg.invert_flags.mclk_inv = false;
    cfg.gpio_cfg.invert_flags.bclk_inv = false;
    cfg.gpio_cfg.invert_flags.ws_inv = false;
    return i2s_channel_init_std_mode(rx_, &cfg);
}

void Microphone::capture(QueueHandle_t queue,
                         std::atomic<bool>& finished,
                         std::atomic<uint32_t>& dropped,
                         std::atomic<uint32_t>& errors,
                         std::atomic<uint64_t>& start_us) {
    if (i2s_channel_enable(rx_) != ESP_OK) {
        errors.fetch_add(1); finished.store(true); return;
    }
    start_us.store(static_cast<uint64_t>(esp_timer_get_time()));

    // Read exactly 512 stereo frames (4096 bytes) per block.
    uint32_t stereo[2 * kAudioFrames]{};
    AudioBlock block{};
    constexpr uint32_t total_blocks = kRecordingSeconds * kAudioRate / kAudioFrames;
    for (uint32_t seq = 0; seq < total_blocks; ++seq) {
        size_t have = 0;
        auto* bytes = reinterpret_cast<uint8_t*>(stereo);
        while (have < sizeof(stereo)) {
            size_t received = 0;
           const esp_err_t err = i2s_channel_read(
                    rx_,
                    bytes + have,
                    sizeof(stereo) - have,
                    &received,
                    200  // Millisekunden, keine FreeRTOS-Ticks!
                );
            if (err != ESP_OK || received == 0) {
                errors.fetch_add(1);
                i2s_channel_disable(rx_);
                finished.store(true);
                return;
            }
            have += received;
        }
        block.sequence = seq;
        for (size_t i = 0; i < kAudioFrames; ++i) {
            // Source microphone is physically wired to left slot.
            // Compare against a known recording to verify slot alignment.
            std::memcpy(&block.pcm[i], &stereo[2 * i], sizeof(int32_t));
        }
        if (xQueueSend(queue, &block, 0) != pdTRUE) {
            dropped.fetch_add(1);
        }
    }
    i2s_channel_disable(rx_);
    finished.store(true);
}

Microphone::~Microphone() {
    if (rx_) i2s_del_channel(rx_);
}
}
