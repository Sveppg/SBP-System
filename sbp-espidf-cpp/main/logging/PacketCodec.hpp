#pragma once
#include <cstddef>
#include <cstdint>

namespace sbp {
inline uint32_t fnv1a32(const uint8_t* data, size_t count) {
    uint32_t hash = 0x811C9DC5u;
    for (size_t i = 0; i < count; ++i) {
        hash ^= data[i];
        hash *= 0x01000193u; // unsigned overflow is defined
    }
    return hash;
}
inline void put16(uint8_t* p, uint16_t x) {
    p[0] = uint8_t(x);
    p[1] = uint8_t(x >> 8);
}
inline void put32(uint8_t* p, uint32_t x) {
    for (int n = 0; n < 4; ++n) p[n] = uint8_t(x >> (8 * n));
}
inline void put64(uint8_t* p, uint64_t x) {
    for (int n = 0; n < 8; ++n) p[n] = uint8_t(x >> (8 * n));
}
}
