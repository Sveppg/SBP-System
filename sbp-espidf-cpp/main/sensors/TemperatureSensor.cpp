#include "sensors/TemperatureSensor.hpp"
#include <cmath>

#include <initializer_list>
namespace sbp {
namespace {
uint16_t le16(const uint8_t* p) {
    return uint16_t(p[0]) | (uint16_t(p[1]) << 8);
}
}

bool TemperatureSensor::reg_read(uint8_t reg, uint8_t* out, size_t count) {
    return dev_ && i2c_master_transmit_receive(
        dev_, &reg, 1, out, count, 100) == ESP_OK;
}

bool TemperatureSensor::reg_write(uint8_t reg, uint8_t value) {
    const uint8_t bytes[2] = {reg, value};
    return dev_ && i2c_master_transmit(dev_, bytes, 2, 100) == ESP_OK;
}

esp_err_t TemperatureSensor::init(i2c_master_bus_handle_t bus) {
    // BMP280: 0x58, BME280: 0x60; check both strapped I2C addresses.
    for (uint8_t candidate : {uint8_t{0x76}, uint8_t{0x77}}) {
        i2c_device_config_t cfg{};
        cfg.dev_addr_length = I2C_ADDR_BIT_LEN_7;
        cfg.device_address = candidate;
        cfg.scl_speed_hz = 100000;
        i2c_master_dev_handle_t probe = nullptr;
        if (i2c_master_bus_add_device(bus, &cfg, &probe) != ESP_OK) continue;
        dev_ = probe;
        uint8_t id = 0;
        if (reg_read(0xD0, &id, 1) && (id == 0x58 || id == 0x60)) {
            chip_id_ = id;
            address_ = candidate;
            break;
        }
        i2c_master_bus_rm_device(probe);
        dev_ = nullptr;
    }
    if (!dev_) return ESP_ERR_NOT_FOUND;

    uint8_t calib[6]{};
    if (!reg_read(0x88, calib, sizeof(calib))) return ESP_FAIL;
    t1_ = le16(&calib[0]);
    t2_ = static_cast<int16_t>(le16(&calib[2]));
    t3_ = static_cast<int16_t>(le16(&calib[4]));
    if (t1_ == 0 || t1_ == 0xFFFF) return ESP_FAIL;

    // Temperature oversampling x1, pressure skipped, normal mode.
    // On BME280 humidity is left disabled.
    if (chip_id_ == 0x60 && !reg_write(0xF2, 0x00)) return ESP_FAIL;
    if (!reg_write(0xF5, 0x00)) return ESP_FAIL;
    if (!reg_write(0xF4, 0x23)) return ESP_FAIL;
    return ESP_OK;
}

bool TemperatureSensor::read_celsius(float& out_celsius) {
    uint8_t data[3]{};
    if (!reg_read(0xFA, data, sizeof(data))) return false;
    const int32_t adc_t = (int32_t(data[0]) << 12)
                        | (int32_t(data[1]) << 4)
                        | (int32_t(data[2]) >> 4);
    if (adc_t == 0x80000) return false;

    // Bosch BMP280/BME280 integer temperature compensation.
    const int32_t var1 = static_cast<int32_t>((
        (int64_t(adc_t >> 3) - (int64_t(t1_) << 1)) * int64_t(t2_)) >> 11);
    const int32_t delta = (adc_t >> 4) - int32_t(t1_);
    const int32_t var2 = static_cast<int32_t>((((int64_t(delta) * delta) >> 12)
                               * int64_t(t3_)) >> 14);
    const int32_t t_fine = var1 + var2;
    const int32_t c_x100 = (t_fine * 5 + 128) >> 8;
    const float temp = static_cast<float>(c_x100) / 100.0F;
    if (!std::isfinite(temp) || temp < -40.0F || temp > 85.0F) return false;
    out_celsius = temp;
    return true;
}
}
