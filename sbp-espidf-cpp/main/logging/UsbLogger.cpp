#include "logging/UsbLogger.hpp"
#include "logging/PacketCodec.hpp"
#include "driver/usb_serial_jtag.h"
#include "freertos/FreeRTOS.h"
#include <cstring>

namespace sbp {
esp_err_t UsbLogger::init() {
    usb_serial_jtag_driver_config_t cfg{};
    cfg.rx_buffer_size = 512;
    cfg.tx_buffer_size = 16 * 1024;
    return usb_serial_jtag_driver_install(&cfg);
}

bool UsbLogger::start_requested() {
    uint8_t commands[32]{};
    const int count = usb_serial_jtag_read_bytes(commands, sizeof(commands), 0);
    for (int i = 0; i < count; ++i)
        if (commands[i] == 'S') return true;
    return false;
}

bool UsbLogger::write_all(const void* data, size_t count) {
    const auto* p = reinterpret_cast<const uint8_t*>(data);
    while (count != 0) {
        const int n = usb_serial_jtag_write_bytes(p, count, pdMS_TO_TICKS(500));
        if (n <= 0) return false;
        p += n;
        count -= static_cast<size_t>(n);
    }
    return true;
}

bool UsbLogger::send_audio(const AudioBlock& block) {
    // Identical packet format to legacy SBP1: 20-byte header + 512 x i32.
    uint8_t h[20]{};
    std::memcpy(&h[0], "SBP1", 4);
    put32(h + 4, block.sequence);
    put32(h + 8, kAudioRate);
    put16(h + 12, static_cast<uint16_t>(kAudioFrames));
    put16(h + 14, 0); // Flag 1 was old Rust DMA high-water; not measured here.
    const auto* payload = reinterpret_cast<const uint8_t*>(block.pcm);
    put32(h + 16, fnv1a32(payload, sizeof(block.pcm)));
    return write_all(h, sizeof(h)) && write_all(payload, sizeof(block.pcm));
}

bool UsbLogger::send_vibration(const VibrationBlock& block) {
    // NEW: SBV2 = magic,seq,rate,first_index,count,flags,fnv(payload)
    // Fixed 28-byte header; payload = count little-endian u16 ADC samples.
    uint8_t h[28]{};
    std::memcpy(&h[0], "SBV2", 4);
    put32(h + 4, block.sequence);
    put32(h + 8, kVibrationRate);
    put64(h + 12, block.first_sample_index);
    put16(h + 20, block.count);
    put16(h + 22, 0);
    const size_t bytes = block.count * sizeof(uint16_t);
    const auto* payload = reinterpret_cast<const uint8_t*>(block.raw);
    put32(h + 24, fnv1a32(payload, bytes));
    return write_all(h, sizeof(h)) && write_all(payload, bytes);
}

bool UsbLogger::send_end(const SessionStats& stats) {
    // SBE2 40 bytes: magic, 4 x u32 status, 2 x u64 start timestamps, FNV.
    uint8_t h[40]{};
    std::memcpy(&h[0], "SBE2", 4);
    put32(h + 4, stats.audio_queue_drops);
    put32(h + 8, stats.vibration_queue_drops);
    put32(h + 12, stats.adc_errors);
    put32(h + 16, stats.i2s_errors);
    put64(h + 20, stats.audio_start_us);
    put64(h + 28, stats.adc_start_us);
    put32(h + 36, fnv1a32(h + 4, 32));
    return write_all(h, sizeof(h));
}

bool UsbLogger::flush() {
    return usb_serial_jtag_wait_tx_done(pdMS_TO_TICKS(5000)) == ESP_OK;
}
}
