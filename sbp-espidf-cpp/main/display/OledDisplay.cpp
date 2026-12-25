#include "display/OledDisplay.hpp"
#include "Config.hpp"
#include <array>
#include <cstdint>
#include <initializer_list>
#include "esp_check.h"
#include <cctype>
#include <cstdio>
#include <cstring>

namespace sbp {
namespace {
using Glyph = std::array<uint8_t, 7>;

// Own compact 5x7 uppercase bitmap font, each row uses five lowest bits.
Glyph glyph(char c) {
    switch (c) {
    case 'A': return {14,17,17,31,17,17,17};
    case 'B': return {30,17,17,30,17,17,30};
    case 'C': return {14,17,16,16,16,17,14};
    case 'D': return {30,17,17,17,17,17,30};
    case 'E': return {31,16,16,30,16,16,31};
    case 'F': return {31,16,16,30,16,16,16};
    case 'G': return {14,17,16,23,17,17,14};
    case 'H': return {17,17,17,31,17,17,17};
    case 'I': return {31,4,4,4,4,4,31};
    case 'J': return {7,2,2,2,18,18,12};
    case 'K': return {17,18,20,24,20,18,17};
    case 'L': return {16,16,16,16,16,16,31};
    case 'M': return {17,27,21,21,17,17,17};
    case 'N': return {17,25,21,19,17,17,17};
    case 'O': return {14,17,17,17,17,17,14};
    case 'P': return {30,17,17,30,16,16,16};
    case 'Q': return {14,17,17,17,21,18,13};
    case 'R': return {30,17,17,30,20,18,17};
    case 'S': return {15,16,16,14,1,1,30};
    case 'T': return {31,4,4,4,4,4,4};
    case 'U': return {17,17,17,17,17,17,14};
    case 'V': return {17,17,17,17,17,10,4};
    case 'W': return {17,17,17,21,21,21,10};
    case 'X': return {17,17,10,4,10,17,17};
    case 'Y': return {17,17,10,4,4,4,4};
    case 'Z': return {31,1,2,4,8,16,31};
    case '0': return {14,17,19,21,25,17,14};
    case '1': return {4,12,4,4,4,4,14};
    case '2': return {14,17,1,2,4,8,31};
    case '3': return {30,1,1,14,1,1,30};
    case '4': return {2,6,10,18,31,2,2};
    case '5': return {31,16,16,30,1,1,30};
    case '6': return {14,16,16,30,17,17,14};
    case '7': return {31,1,2,4,8,8,8};
    case '8': return {14,17,17,14,17,17,14};
    case '9': return {14,17,17,15,1,1,14};
    case ':': return {0,4,4,0,4,4,0};
    case '.': return {0,0,0,0,0,12,12};
    case '-': return {0,0,0,31,0,0,0};
    case '>': return {16,8,4,2,4,8,16};
    case '/': return {1,1,2,4,8,16,16};
    case '!': return {4,4,4,4,4,0,4};
    case '?': return {14,17,1,2,4,0,4};
    default: return {0,0,0,0,0,0,0};
    }
}
}

esp_err_t OledDisplay::init() {
    i2c_master_bus_config_t bus_cfg{};
    bus_cfg.i2c_port = I2C_NUM_0;
    bus_cfg.sda_io_num = GPIO_NUM_8;
    bus_cfg.scl_io_num = GPIO_NUM_9;
    bus_cfg.clk_source = I2C_CLK_SRC_DEFAULT;
    bus_cfg.glitch_ignore_cnt = 7;
    bus_cfg.flags.enable_internal_pullup = true;
    ESP_RETURN_ON_ERROR(i2c_new_master_bus(&bus_cfg, &bus_), "oled", "bus init");

    i2c_device_config_t dev_cfg{};
    dev_cfg.dev_addr_length = I2C_ADDR_BIT_LEN_7;
    dev_cfg.device_address = 0x3C;
    dev_cfg.scl_speed_hz = 100000;
    ESP_RETURN_ON_ERROR(i2c_master_bus_add_device(bus_, &dev_cfg, &dev_), "oled", "device init");
    const uint8_t init_sequence[] = {
        0xAE, 0xD5, 0x80, 0xA8, 0x3F, 0xD3, 0x00, 0x40,
        0x8D, 0x14, 0x20, 0x00, 0xA1, 0xC8, 0xDA, 0x12,
        0x81, 0xCF, 0xD9, 0xF1, 0xDB, 0x40, 0xA4, 0xA6, 0xAF
    };
    for (uint8_t cmd : init_sequence) {
        const esp_err_t err = command(cmd);
        if (err != ESP_OK) return err;
    }
    return flush();
}

esp_err_t OledDisplay::command(uint8_t cmd) {
    const uint8_t bytes[2] = {0x00, cmd};
    return i2c_master_transmit(dev_, bytes, sizeof(bytes), 100);
}
void OledDisplay::clear() { std::memset(pixels_, 0, sizeof(pixels_)); }
void OledDisplay::pixel(int x, int y) {
    if (x >= 0 && x < 128 && y >= 0 && y < 64)
        pixels_[(y / 8) * 128 + x] |= uint8_t(1u << (y % 8));
}
void OledDisplay::draw_text(int x, int y, const char* text) {
    while (*text && x < 123) {
        auto bitmap = glyph(static_cast<char>(std::toupper(static_cast<unsigned char>(*text))));
        for (int row = 0; row < 7; ++row)
            for (int col = 0; col < 5; ++col)
                if (bitmap[row] & (1u << (4 - col))) pixel(x + col, y + row);
        x += 6;
        ++text;
    }
}

esp_err_t OledDisplay::flush() {
    for (uint8_t cmd : {uint8_t{0x21}, uint8_t{0x00}, uint8_t{0x7F},
                        uint8_t{0x22}, uint8_t{0x00}, uint8_t{0x07}}) {
        esp_err_t err = command(cmd);
        if (err != ESP_OK) return err;
    }
    uint8_t buffer[33] = {0x40};
    for (size_t offset = 0; offset < sizeof(pixels_); offset += 32) {
        std::memcpy(&buffer[1], &pixels_[offset], 32);
        const esp_err_t err = i2c_master_transmit(dev_, buffer, sizeof(buffer), 100);
        if (err != ESP_OK) return err;
    }
    return ESP_OK;
}

void OledDisplay::show(const char* status, bool temp_valid, float temp_c) {
    clear();
    draw_text(0, 0, "SBP SYSTEM CXX");
    draw_text(0, 15, status);
    char line[24]{};
    if (temp_valid) std::snprintf(line, sizeof(line), "TEMP: %.1f C", temp_c);
    else std::snprintf(line, sizeof(line), "TEMP: SENSOR ERR");
    draw_text(0, 30, line);
    if (temp_valid && temp_c > kTemperatureAlertC) {
        draw_text(0, 46, "WARNUNG > 80 C");
    } else if (temp_valid) {
        draw_text(0, 46, "TEMP OK");
    } else {
        draw_text(0, 46, "SENSOR ERROR");
    }
    (void)flush();
}
}
