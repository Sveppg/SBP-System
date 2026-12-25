#include "logging/PacketCodec.hpp"
#include <cassert>
#include <cstdint>
#include <cstring>
int main() {
    const uint8_t test[] = {'h','e','l','l','o'};
    assert(sbp::fnv1a32(test, sizeof(test)) == 0x4f9f2cabu);
    uint8_t b[8]{};
    sbp::put64(b, 0x0807060504030201ULL);
    for (int i = 0; i < 8; ++i) assert(b[i] == uint8_t(i + 1));
}
