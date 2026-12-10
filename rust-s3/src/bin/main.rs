
#![no_std]
#![no_main]

use core::cell::RefCell;
use esp_backtrace as _;
use embedded_hal_bus::i2c::RefCellDevice;
use esp_hal::{
    analog::adc::{Adc, AdcConfig, Attenuation},
    delay::Delay,
    i2c::master::{Config as I2cConfig, I2c},
    i2s::master::{Channels, DataFormat, I2s, TdmConfig},
    main,
    time::{Duration, Instant, Rate},
    usb::usb_serial_jtag::UsbSerialJtag,
};
use rust_s3::{
    display::OledDisplay,
    logging::recorder::UsbPcmLogger,
    sensors::{microphone, temperature, vibration},
};
use temperature::TemperatureSensor;

esp_bootloader_esp_idf::esp_app_desc!();
const RECORD_SECONDS: u32 = 20;

#[main]
fn main() -> ! {
    let peripherals = esp_hal::init(esp_hal::Config::default());

    // OLED and temperature sensor share the same I2C controller, GPIO 8/9.
    let i2c = I2c::new(
        peripherals.I2C0,
        I2cConfig::default().with_frequency(Rate::from_khz(400)),
    )
    .unwrap()
    .with_sda(peripherals.GPIO8)
    .with_scl(peripherals.GPIO9);
    let shared_i2c = RefCell::new(i2c);
    let mut display = OledDisplay::new(RefCellDevice::new(&shared_i2c));
    let mut delay = Delay::new();

    let detected = {
        let mut bus = RefCellDevice::new(&shared_i2c);
        temperature::detect(&mut bus)
    };
    let mut temperature = detected.and_then(|(address, _chip)| {
        let mut sensor = TemperatureSensor::new(RefCellDevice::new(&shared_i2c), address);
        if sensor.init(&mut delay).is_ok() { Some(sensor) } else { None }
    });
    let first = temperature.as_mut().and_then(|s| s.read_celsius(&mut delay).ok());
    display.show_temperature(first, "WAIT FOR S");

    // Existing vibration ADC. Use a verified piezo protection / bias circuit.
    let mut adc_config = AdcConfig::new();
    let mut vib_pin = adc_config.enable_pin(peripherals.GPIO4, Attenuation::_11dB);
    let mut adc = Adc::new(peripherals.ADC1, adc_config);

    // Existing 32-kHz left-channel audio logger.
    let config = TdmConfig::new_tdm_philips()
        .with_sample_rate(Rate::from_hz(microphone::SAMPLE_RATE))
        .with_data_format(DataFormat::Data32Channel32)
        .with_channels(Channels::STEREO);
    let i2s = I2s::new(peripherals.I2S0, peripherals.DMA_CH0, config).unwrap();
    let i2s_rx = i2s.i2s_rx
        .with_bclk(peripherals.GPIO5)
        .with_ws(peripherals.GPIO6)
        .with_din(peripherals.GPIO7)
        .build();

    let usb = UsbSerialJtag::new(peripherals.USB_DEVICE);
    let mut logger = UsbPcmLogger::new(usb);
    let mut last_update = Instant::now();

    // Nonblocking USB start poll: keep monitoring temperature while idle.
    loop {
        if logger.start_requested() { break; }
        if last_update.elapsed() >= Duration::from_secs(1) {
            last_update = Instant::now();
            let t = temperature.as_mut().and_then(|s| s.read_celsius(&mut delay).ok());
            display.show_temperature(t, "WAIT FOR S");
        }
        core::hint::spin_loop();
    }

    display.show_recorder_status("RECORDING A+V");
    last_update = Instant::now();

    let summary = microphone::capture(i2s_rx, RECORD_SECONDS, |mono_pcm, _rms, near_full| {
        let seq = logger.send_block(mono_pcm, near_full);
        let vib = vibration::capture_burst(|| adc.read_blocking(&mut vib_pin));
        logger.send_vibration(seq, &vib);

        // The I2C sensor & OLED operations are blocking: check DMA warnings.
        if last_update.elapsed() >= Duration::from_secs(1) {
            last_update = Instant::now();
            let t = temperature.as_mut().and_then(|s| s.read_celsius(&mut delay).ok());
            display.show_temperature(t, "RECORDING");
        }
    });

    logger.finish();
    if summary.high_water_events > 0 {
        display.show_recorder_status("CHECK DMA BUFFER");
    } else {
        display.show_recorder_status("RECORD DONE");
    }

    // Temperature monitoring remains active after the 20-second capture.
    last_update = Instant::now();
    loop {
        if last_update.elapsed() >= Duration::from_secs(1) {
            last_update = Instant::now();
            let t = temperature.as_mut().and_then(|s| s.read_celsius(&mut delay).ok());
            display.show_temperature(t, if summary.high_water_events > 0 { "DMA WARN" } else { "RECORD DONE" });
        }
        core::hint::spin_loop();
    }
}