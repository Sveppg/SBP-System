#pragma once
#include "driver/i2c_master.h"
#include "esp_err.h"
#include <cstdint>
#include <string_view>

namespace sbp {
class OledDisplay {
public:
    esp_err_t init();
    i2c_master_bus_handle_t bus() const { return bus_; }
    void show(const char* status, bool temp_valid, float temp_c);
private:
    esp_err_t command(uint8_t cmd);
    void clear();
    void pixel(int x, int y);
    void draw_text(int x, int y, const char* text);
    esp_err_t flush();
    i2c_master_bus_handle_t bus_ = nullptr;
    i2c_master_dev_handle_t dev_ = nullptr;
    uint8_t pixels_[1024]{};
};
}
