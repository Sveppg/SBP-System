#pragma once
#include "driver/i2c_master.h"
#include "esp_err.h"
#include <cstdint>

namespace sbp {
class TemperatureSensor {
public:
    esp_err_t init(i2c_master_bus_handle_t bus);
    bool read_celsius(float& out_celsius);
    uint8_t chip_id() const { return chip_id_; }
    uint8_t address() const { return address_; }
private:
    bool reg_read(uint8_t reg, uint8_t* out, size_t count);
    bool reg_write(uint8_t reg, uint8_t value);
    i2c_master_dev_handle_t dev_ = nullptr;
    uint8_t chip_id_ = 0;
    uint8_t address_ = 0;
    uint16_t t1_ = 0;
    int16_t t2_ = 0;
    int16_t t3_ = 0;
};
}
