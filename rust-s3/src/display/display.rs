//! SSD1306 driver generic over blocking embedded-hal I2C.
//! Supports sharing GPIO8/GPIO9 with BMP/BME280.
use core::fmt::Write;
use embedded_graphics::{
    mono_font::{ascii::FONT_6X10, MonoTextStyle},
    pixelcolor::BinaryColor,
    prelude::*,
    text::{Baseline, Text},
};
use embedded_hal::i2c::I2c;
use heapless::String;
use ssd1306::{mode::BufferedGraphicsMode, prelude::*, I2CDisplayInterface, Ssd1306};

// A generic I2C type is needed: the shared bus wrapper replaces I2c<'d, Blocking>.
type Driver<I2C> = Ssd1306<
    I2CInterface<I2C>, DisplaySize128x64, BufferedGraphicsMode<DisplaySize128x64>,
>;

pub struct OledDisplay<I2C: I2c> { inner: Driver<I2C> }

impl<I2C: I2c> OledDisplay<I2C> {
    pub fn new(i2c: I2C) -> Self {
        let interface = I2CDisplayInterface::new_custom_address(i2c, 0x3C);
        let mut inner = Ssd1306::new(interface, DisplaySize128x64, DisplayRotation::Rotate0)
            .into_buffered_graphics_mode();
        inner.init().unwrap();
        Self { inner }
    }

    fn draw_line(&mut self, text: &str, y: i32) {
        let style = MonoTextStyle::new(&FONT_6X10, BinaryColor::On);
        Text::with_baseline(text, Point::new(0, y), style, Baseline::Top)
            .draw(&mut self.inner).unwrap();
    }

    pub fn show_startup(&mut self) {
        self.show_recorder_status("SYSTEM READY");
    }

    pub fn show_recorder_status(&mut self, status: &str) {
        self.inner.clear_buffer();
        self.draw_line("SBP-System", 0);
        self.draw_line("ESP32-S3 / Rust", 16);
        self.draw_line(status, 38);
        let _ = self.inner.flush();
    }

    pub fn show_temperature(&mut self, temp: Option<f32>, status: &str) {
        self.inner.clear_buffer();
        self.draw_line("SBP TEMP MONITOR", 0);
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

    // Keep existing public methods so older demos continue to compile.
    pub fn show_rms(&mut self, left: f32, right: f32) {
        let mut l: String<32> = String::new();
        let mut r: String<32> = String::new();
        let _ = write!(&mut l, "RMS L: {:.5}", left);
        let _ = write!(&mut r, "RMS R: {:.5}", right);
        self.inner.clear_buffer();
        self.draw_line("Predictive Maint.", 0);
        self.draw_line(l.as_str(), 24);
        self.draw_line(r.as_str(), 40);
        let _ = self.inner.flush();
    }

    pub fn show_measurements(&mut self, mic: f32, vib: f32, peak: u16) {
        let mut a: String<32> = String::new();
        let mut b: String<32> = String::new();
        let mut c: String<32> = String::new();
        let _ = write!(&mut a, "MIC: {:.5}", mic);
        let _ = write!(&mut b, "VIB: {:.2}", vib);
        let _ = write!(&mut c, "PEAK: {}", peak);
        self.inner.clear_buffer();
        self.draw_line("Predictive Maint.", 0);
        self.draw_line(a.as_str(), 20);
        self.draw_line(b.as_str(), 32);
        self.draw_line(c.as_str(), 44);
        let _ = self.inner.flush();
    }
}