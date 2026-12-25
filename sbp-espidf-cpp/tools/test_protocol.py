import struct
import unittest
from record_usb import (fnv1a32, take_packet, AUDIO_HEADER,
                        VIB_HEADER, END_PACKET, AUDIO_COUNT, VIB_BLOCK)


def stats():
    return {'ignored_bytes': 0, 'bad_headers': 0, 'bad_checksums': 0}


def audio(seq=3):
    samples = struct.pack('<' + str(AUDIO_COUNT) + 'i', *range(AUDIO_COUNT))
    return AUDIO_HEADER.pack(b'SBP1', seq, 32000, AUDIO_COUNT, 0,
                             fnv1a32(samples)) + samples


def vib(seq=2, index=512):
    payload = struct.pack('<' + str(VIB_BLOCK) + 'H', *range(VIB_BLOCK))
    return VIB_HEADER.pack(b'SBV2', seq, 8000, index, VIB_BLOCK, 0,
                           fnv1a32(payload)) + payload


def end():
    content = struct.pack('<IIIIQQ', 0, 0, 0, 0, 123456, 123471)
    return b'SBE2' + content + struct.pack('<I', fnv1a32(content))


class ProtocolTests(unittest.TestCase):
    def test_hash_vector(self):
        self.assertEqual(fnv1a32(b'hello'), 0x4F9F2CAB)

    def test_fragmentation(self):
        stream = b'ESP LOG\n' + audio() + vib() + end()
        buf = bytearray()
        result = []
        counter = stats()
        for start in range(0, len(stream), 19):
            buf.extend(stream[start:start+19])
            while (packet := take_packet(buf, counter)) is not None:
                result.append(packet)
        self.assertEqual([x[0] for x in result], [b'SBP1', b'SBV2', b'SBE2'])
        self.assertEqual(result[0][1][0], 3)
        self.assertEqual(result[1][1][1], 512)
        self.assertEqual(result[2][1], (0, 0, 0, 0, 123456, 123471))
        self.assertEqual(counter['bad_checksums'], 0)

    def test_corruption(self):
        broken = bytearray(audio())
        broken[-1] ^= 0x30
        buf = broken + audio(4)
        counter = stats()
        result = take_packet(buf, counter)
        self.assertEqual(result[1][0], 4)
        self.assertEqual(counter['bad_checksums'], 1)


if __name__ == '__main__':
    unittest.main()
