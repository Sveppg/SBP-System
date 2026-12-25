#pragma once
#include <cstddef>
#include <cstdint>

namespace sbp {
inline constexpr uint32_t kAudioRate = 32000;
inline constexpr size_t kAudioFrames = 512;
inline constexpr uint32_t kVibrationRate = 8000;
inline constexpr size_t kVibrationFrames = 256;
inline constexpr uint32_t kRecordingSeconds = 20;
inline constexpr size_t kAudioQueueBlocks = 16;
inline constexpr size_t kVibrationQueueBlocks = 16;
inline constexpr float kTemperatureAlertC = 80.0F;

struct AudioBlock {
    uint32_t sequence = 0;
    int32_t pcm[kAudioFrames]{}; // Little-endian on ESP32-S3
};

struct VibrationBlock {
    uint32_t sequence = 0;
    uint64_t first_sample_index = 0;
    uint16_t count = 0;
    uint16_t raw[kVibrationFrames]{};
};

struct SessionStats {
    uint32_t audio_queue_drops = 0;
    uint32_t vibration_queue_drops = 0;
    uint32_t adc_errors = 0;
    uint32_t i2s_errors = 0;
    uint64_t audio_start_us = 0;
    uint64_t adc_start_us = 0;
};
}
