"""Offline protocol tests; require no pyserial, board or ESP toolchain."""
import struct
import unittest
from record_usb import (
    AUDIO_COUNT, AUDIO_HEADER, AUDIO_MAGIC, AUDIO_RATE,
    VIB_COUNT, VIB_HEADER, VIB_MAGIC, ADC_ENTRY,
    fnv1a32, take_packet,
)


class ProtocolTest(unittest.TestCase):
    def setUp(self):
        self.stats = dict(ignored_bytes=0, bad_headers=0, bad_checksums=0)

    def test_fragmented_audio_and_vibration(self):
        audio = bytes(AUDIO_COUNT * 4)
        vib = b"".join(ADC_ENTRY.pack(10_000 + i * 5, 2000 + i) for i in range(VIB_COUNT))
        raw = (
            AUDIO_HEADER.pack(AUDIO_MAGIC, 0, AUDIO_RATE, AUDIO_COUNT, 0, fnv1a32(audio)) + audio
            + VIB_HEADER.pack(VIB_MAGIC, 0, VIB_COUNT, 0, fnv1a32(vib)) + vib
        )
        buffer = bytearray()
        found = []
        for start in range(0, len(raw), 17):
            buffer.extend(raw[start:start + 17])
            while (packet := take_packet(buffer, self.stats)) is not None:
                found.append(packet)
        self.assertEqual(len(found), 2)
        self.assertEqual(found[0][0], AUDIO_MAGIC)
        self.assertEqual(found[1][0], VIB_MAGIC)
        self.assertEqual(found[1][3], vib)

    def test_resynchronization(self):
        audio = bytes(AUDIO_COUNT * 4)
        packet = AUDIO_HEADER.pack(AUDIO_MAGIC, 1, AUDIO_RATE, AUDIO_COUNT, 0, fnv1a32(audio)) + audio
        data = bytearray(b"BOOT LOG\\n" + packet)
        received = take_packet(data, self.stats)
        self.assertEqual(received[1], 1)
        self.assertEqual(self.stats["ignored_bytes"], len(b"BOOT LOG\\n"))

    def test_checksum_rejects_bad_packet(self):
        audio = bytearray(AUDIO_COUNT * 4)
        header = AUDIO_HEADER.pack(AUDIO_MAGIC, 0, AUDIO_RATE, AUDIO_COUNT, 0, fnv1a32(audio))
        audio[-1] = 3
        buffer = bytearray(header + audio)
        self.assertIsNone(take_packet(buffer, self.stats))
        self.assertEqual(self.stats["bad_checksums"], 1)


if __name__ == "__main__":
    unittest.main()