
#![no_std]
#![no_main]

use esp_backtrace as _;

use esp_hal::{
    i2c::master::{Config as I2cConfig, I2c},
    main,
    time::Rate,
    usb::usb_serial_jtag::UsbSerialJtag,
};

use rust_s3::display::OledDisplay;

esp_bootloader_esp_idf::esp_app_desc!();

#[main]
fn main() -> ! {
    let peripherals =
        esp_hal::init(esp_hal::Config::default());

    // OLED initialisieren
    let i2c = I2c::new(
        peripherals.I2C0,
        I2cConfig::default()
            .with_frequency(Rate::from_khz(100)),
    )
    .unwrap()
    .with_sda(peripherals.GPIO8)
    .with_scl(peripherals.GPIO9);

    let mut display = OledDisplay::new(i2c);

    display.show_recorder_status("WAIT FOR S");

    // USB initialisieren
    let mut usb = UsbSerialJtag::new(
        peripherals.USB_DEVICE
    );  

    loop {
        match usb.read_byte() {
            Ok(b'S') => {
                // Beweist, dass USB-RX funktioniert
                display.show_recorder_status("S RECEIVED");

                // Antwort an Python senden
                usb.write(b"SBP-USB-OK\n").unwrap();
                usb.flush_tx().unwrap();

                display.show_recorder_status("REPLY SENT");
            }

            Ok(_) => {}

            Err(_) => {
                core::hint::spin_loop();
            }
        }
    }
}
//cargo run --bin usb_probe
