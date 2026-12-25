idf_component_register(
    SRCS "main.cpp"
         "sensors/Microphone.cpp"
         "sensors/VibrationSensor.cpp"
         "sensors/TemperatureSensor.cpp"
         "display/OledDisplay.cpp"
         "logging/UsbLogger.cpp"
    INCLUDE_DIRS "."
    REQUIRES esp_driver_i2s esp_driver_i2c esp_driver_usb_serial_jtag esp_driver_gpio
             esp_adc esp_timer freertos esp_common
)
