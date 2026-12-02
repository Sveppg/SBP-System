//! BMP280/BME280 temperature readings via embedded-hal I2C.
//! Measures temperature *at the sensor*, not engine cylinder temperature.
use bme280::{i2c::BME280, Configuration, Error};
use embedded_hal::{delay::DelayNs, i2c::I2c};

pub const WARNING_C: f32 = 80.0;

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Chip {
    Bme280,
    Bmp280,
}

/// Looks for 0x60 (BME280) or 0x58 (BMP280) at 0x76 / 0x77.
pub fn detect<I2C: I2c>(bus: &mut I2C) -> Option<(u8, Chip)> {
    for address in [0x76u8, 0x77u8] {
        let mut id = [0u8; 1];
        if bus.write_read(address, &[0xD0], &mut id).is_ok() {
            match id[0] {
                0x60 => return Some((address, Chip::Bme280)),
                0x58 => return Some((address, Chip::Bmp280)),
                _ => {}
            }
        }
    }
    None
}

pub struct TemperatureSensor<I2C: I2c> {
    inner: BME280<I2C>,
}

impl<I2C: I2c> TemperatureSensor<I2C> {
    pub fn new(bus: I2C, address: u8) -> Self {
        Self { inner: BME280::new(bus, address) }
    }

    pub fn init<D: DelayNs>(&mut self, delay: &mut D) -> Result<(), Error<I2C::Error>> {
        // 1x oversampling / no IIR filter, so temperature reads are short.
        self.inner.init_with_config(delay, Configuration::default())
    }

    pub fn read_celsius<D: DelayNs>(&mut self, delay: &mut D) -> Result<f32, Error<I2C::Error>> {
        self.inner.measure(delay).map(|reading| reading.temperature)
    }
}