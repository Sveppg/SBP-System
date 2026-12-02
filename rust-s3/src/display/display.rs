
use core::fmt::Write;

use embedded_hal::i2c::I2c as I2cBus;

use embedded_graphics::{
    mono_font::{ascii::FONT_6X10, MonoTextStyle},
    pixelcolor::BinaryColor,
    prelude::*,
    text::{Baseline, Text},
};

use heapless::String;

use ssd1306::{
    mode::BufferedGraphicsMode,
    prelude::*,
    I2CDisplayInterface,
    Ssd1306,
};

// generic display driver

type OledDriver<I2C> = Ssd1306<
    I2CInterface<I2C>,
    DisplaySize128x64,
    BufferedGraphicsMode<DisplaySize128x64>,
>;

// accept every i2c
pub struct OledDisplay<I2C: I2cBus> {
    inner: OledDriver<I2C>,
}

impl<I2C: I2cBus> OledDisplay<I2C> {
    pub fn new(i2c: I2C) -> Self {
        let interface =
            I2CDisplayInterface::new_custom_address(
                i2c,
                0x3C,
            );

        let mut inner = Ssd1306::new(
            interface,
            DisplaySize128x64,
            DisplayRotation::Rotate0,
        )
        .into_buffered_graphics_mode();

        inner.init().unwrap();

        Self { inner }
    }


    fn draw_line(&mut self, text: &str, y: i32) {
        let style = MonoTextStyle::new(
            &FONT_6X10,
            BinaryColor::On,
        );

        Text::with_baseline(
            text,
            Point::new(0, y),
            style,
            Baseline::Top,
        )
        .draw(&mut self.inner)
        .unwrap();
    }

    pub fn show_startup(&mut self) {
        self.inner.clear_buffer();

        self.draw_line("Predictive Maint.", 0);
        self.draw_line("ESP32-S3 / Rust", 20);
        self.draw_line("MIC: STARTING", 40);

        self.inner.flush().unwrap();
    }

    pub fn show_rms(
        &mut self,
        rms_left: f32,
        rms_right: f32,
    ) {
        let mut left: String<32> = String::new();
        let mut right: String<32> = String::new();

        write!(&mut left, "RMS L: {:.5}", rms_left)
            .unwrap();

        write!(&mut right, "RMS R: {:.5}", rms_right)
            .unwrap();

        self.inner.clear_buffer();

        self.draw_line("Predictive Maint.", 0);
        self.draw_line("MIC: ACTIVE", 13);
        self.draw_line(left.as_str(), 27);
        self.draw_line(right.as_str(), 40);
        self.draw_line("SAMPLE: 16 kHz", 53);

        // I2C-Fehler nicht zur gesamten
        // Firmware-Panic eskalieren lassen.
        
        if self.inner.flush().is_err() {
            esp_println::println!(
                "OLED: Update fehlgeschlagen"
            );
        }
    }

    pub fn show_measurements(&mut self,mic_rms: f32,vib_rms: f32,vib_pp: u16,) {
        let mut mic: String<32> = String::new();
        let mut vib: String<32> = String::new();
        let mut peak: String<32> = String::new();

        write!(&mut mic, "MIC: {:.5}", mic_rms)
            .unwrap();

        write!(&mut vib, "VIB: {:.2}", vib_rms)
            .unwrap();

        write!(&mut peak, "PEAK: {}", vib_pp)
            .unwrap();

        self.inner.clear_buffer();

        self.draw_line("Predictive Maint.", 0);
        self.draw_line("Sensors: ACTIVE", 12);
        self.draw_line(mic.as_str(), 24);
        self.draw_line(vib.as_str(), 36);
        self.draw_line(peak.as_str(), 48);

        if self.inner.flush().is_err() {
            esp_println::println!(
                "OLED Update fehlgeschlagen"
            );
        }
    }
    pub fn show_recorder_status(&mut self, status: &str) {
        self.inner.clear_buffer();

        self.draw_line("Predictive Maint.", 0);
        self.draw_line("USB Audio / 32 kHz", 16);
        self.draw_line(status, 40);

        let _ = self.inner.flush();
    }

    pub fn show_temperature(&mut self, temp: Option<f32>, status: &str) {
        self.inner.clear_buffer();
        self.draw_line("SBP MONITOR:", 0);
        self.draw_line(status, 13);
        let mut line: String<32> = String::new();
        match temp {
            Some(t) if t.is_finite() => {
                let _ = write!(&mut line, "SENSOR: {:.1} C", t);
                self.draw_line(line.as_str(), 29);
                if t > 80.0 {
                    self.draw_line("WARNUNG: > 80 C", 47);
                } else if t < -40.0 {
                    self.draw_line("SENSOR OUT OF RANGE", 47);
                } else {
                    self.draw_line("TEMP OK", 47);
                }
            }
            _ => {
                self.draw_line("SENSOR: --.- C", 29);
                self.draw_line("TEMP SENSOR ERROR", 47);
            }
        }
        // Never log via the same USB port during binary capture.
        let _ = self.inner.flush();
    }


}

