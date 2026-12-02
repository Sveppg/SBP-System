//! Timestamped ADC bursts for SEN-VIB01 (prototype only).
//!
//! This is NOT a continuous, uniformly sampled vibration stream.
//! Each read is timestamped using the ESP32-S3 system timer.
//! For a vibration FFT, use a hardware-timed ADC / DMA solution or an
//! external high-bandwidth SPI accelerometer.

use esp_hal::time::Instant;

pub const SAMPLES_PER_BURST: usize = 16;

#[derive(Clone, Copy, Default)]
pub struct VibrationSample {
    /// Microseconds since ESP32 boot (not wall-clock time).
    pub timestamp_us: u64,
    /// Raw ADC1 code. Uncalibrated; not acceleration in g or m/s^2.
    pub adc_raw: u16,
}

pub struct VibrationBurst {
    pub samples: [VibrationSample; SAMPLES_PER_BURST],
}

/// Acquire a small set of ADC readings and timestamp every conversion.
/// The function accepts an ADC-reader closure so its processing remains
/// separate from the hardware driver. Samples are deliberately NOT
/// assigned a nominal fixed sample rate.
pub fn capture_burst(mut read_adc: impl FnMut() -> u16) -> VibrationBurst {
    let mut samples = [VibrationSample::default(); SAMPLES_PER_BURST];

    for sample in samples.iter_mut() {
        let timestamp_us = Instant::now().duration_since_epoch().as_micros();
        let adc_raw = read_adc();
        *sample = VibrationSample {
            timestamp_us,
            adc_raw,
        };
    }

    VibrationBurst { samples }
}