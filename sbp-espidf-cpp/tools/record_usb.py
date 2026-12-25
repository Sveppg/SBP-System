#!/usr/bin/env python3
"""SBP ESP-IDF C++ logger: SBP1 (audio) + SBV2 (continuous ADC) + SBE2.

Requires pyserial. No Signal Processing Toolbox or NumPy required.
Example:
  python3 tools/record_usb.py --port /dev/ttyACM0 --out data/run01.wav \
      --rpm 2000 --state in_spec --cylinder horizontal
"""

import argparse
import csv
import json
from pathlib import Path
import struct
import time
import wave

AUDIO_HEADER = struct.Struct('<4sIIHHI')
VIB_HEADER = struct.Struct('<4sIIQHHI')
END_PACKET = struct.Struct('<4sIIIIQQI')
AUDIO_RATE = 32000
VIB_RATE = 8000
AUDIO_COUNT = 512
VIB_BLOCK = 256
SECONDS = 20
EXPECTED_AUDIO = AUDIO_RATE * SECONDS // AUDIO_COUNT
EXPECTED_VIB = VIB_RATE * SECONDS
MAGICS = (b'SBP1', b'SBV2', b'SBE2')


def fnv1a32(data: bytes) -> int:
    h = 0x811C9DC5
    for b in data:
        h = ((h ^ b) * 0x01000193) & 0xFFFFFFFF
    return h


def take_packet(buf: bytearray, stats: dict):
    """Return (magic, fields, payload) after arbitrary USB fragmentation."""
    while True:
        offsets = [i for magic in MAGICS if (i := buf.find(magic)) >= 0]
        if not offsets:
            if len(buf) > 3:
                stats['ignored_bytes'] += len(buf) - 3
                del buf[:-3]
            return None
        offset = min(offsets)
        if offset:
            stats['ignored_bytes'] += offset
            del buf[:offset]
        magic = bytes(buf[:4])

        if magic == b'SBP1':
            if len(buf) < AUDIO_HEADER.size:
                return None
            _, seq, rate, count, flags, checksum = AUDIO_HEADER.unpack_from(buf)
            if rate != AUDIO_RATE or count != AUDIO_COUNT:
                stats['bad_headers'] += 1
                del buf[0]
                continue
            size = AUDIO_HEADER.size + count * 4
            if len(buf) < size:
                return None
            payload = bytes(buf[AUDIO_HEADER.size:size])
            fields = (seq, flags)
        elif magic == b'SBV2':
            if len(buf) < VIB_HEADER.size:
                return None
            _, seq, rate, index, count, flags, checksum = VIB_HEADER.unpack_from(buf)
            if rate != VIB_RATE or not 1 <= count <= VIB_BLOCK:
                stats['bad_headers'] += 1
                del buf[0]
                continue
            size = VIB_HEADER.size + count * 2
            if len(buf) < size:
                return None
            payload = bytes(buf[VIB_HEADER.size:size])
            fields = (seq, index, count, flags)
        else:
            if len(buf) < END_PACKET.size:
                return None
            values = END_PACKET.unpack_from(buf)
            checksum = values[-1]
            size = END_PACKET.size
            payload = bytes(buf[4:size - 4])
            fields = values[1:-1]

        if fnv1a32(payload) != checksum:
            stats['bad_checksums'] += 1
            del buf[0]
            continue
        del buf[:size]
        return magic, fields, payload


def main():
    try:
        import serial
    except ImportError as exc:
        raise SystemExit('Installiere pyserial: python3 -m pip install pyserial') from exc

    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('--port', required=True)
    p.add_argument('--out', type=Path, required=True)
    p.add_argument('--rpm', type=int, default=None)
    p.add_argument('--state', choices=['in_spec', 'too_large', 'unknown'], default='unknown')
    p.add_argument('--cylinder', choices=['horizontal', 'vertical'], default='horizontal')
    p.add_argument('--engine-temp-c', type=float, default=None)
    args = p.parse_args()

    args.out.parent.mkdir(parents=True, exist_ok=True)
    vib_file = args.out.with_name(args.out.stem + '_vibration.csv')
    json_file = args.out.with_suffix('.json')
    stats = {'ignored_bytes': 0, 'bad_headers': 0, 'bad_checksums': 0,
             'audio_blocks': 0, 'vibration_blocks': 0, 'vibration_samples': 0,
             'audio_missing_blocks': 0, 'vibration_missing_samples': 0,
             'audio_duplicate_blocks': 0, 'vibration_duplicate_blocks': 0}
    expected_audio_seq = 0
    expected_vib_idx = 0
    last_vib_seq = -1
    end_stats = None
    stream = bytearray()

    port = serial.Serial(port=None, baudrate=115200, timeout=0.15,
                         write_timeout=2, rtscts=False, dsrdtr=False)
    port.dtr = False
    port.rts = False
    port.port = args.port
    port.open()
    begin = time.monotonic()
    last_start = 0.0
    last_recv = begin
    try:
        time.sleep(0.7)
        port.reset_input_buffer()
        with wave.open(str(args.out), 'wb') as wav, \
                vib_file.open('w', newline='', encoding='utf-8') as cf:
            wav.setnchannels(1)
            wav.setsampwidth(4)
            wav.setframerate(AUDIO_RATE)
            writer = csv.writer(cf)
            writer.writerow(['sample_index', 'time_s_nominal', 'adc_raw'])

            while time.monotonic() - begin < SECONDS + 30:
                if stats['audio_blocks'] == 0 and time.monotonic() - last_start >= 1.0:
                    port.write(b'S')
                    port.flush()
                    last_start = time.monotonic()
                fragment = port.read(8192)
                if fragment:
                    last_recv = time.monotonic()
                    stream.extend(fragment)
                while True:
                    packet = take_packet(stream, stats)
                    if packet is None:
                        break
                    magic, fields, payload = packet
                    if magic == b'SBP1':
                        seq, flags = fields
                        if seq < expected_audio_seq:
                            stats['audio_duplicate_blocks'] += 1
                            continue
                        if seq > expected_audio_seq:
                            stats['audio_missing_blocks'] += seq - expected_audio_seq
                        expected_audio_seq = seq + 1
                        wav.writeframesraw(payload)
                        stats['audio_blocks'] += 1
                    elif magic == b'SBV2':
                        seq, index, count, flags = fields
                        if seq <= last_vib_seq:
                            stats['vibration_duplicate_blocks'] += 1
                            continue
                        if index > expected_vib_idx:
                            stats['vibration_missing_samples'] += index - expected_vib_idx
                        elif index < expected_vib_idx:
                            stats['vibration_duplicate_blocks'] += 1
                            continue
                        last_vib_seq = seq
                        expected_vib_idx = index + count
                        raw = struct.unpack('<' + str(count) + 'H', payload)
                        writer.writerows((index + n, f'{(index+n)/VIB_RATE:.9f}', value)
                                         for n, value in enumerate(raw))
                        stats['vibration_samples'] += count
                        stats['vibration_blocks'] += 1
                    else:
                        keys = ('audio_queue_drops', 'vibration_queue_drops',
                                'adc_errors', 'i2s_errors', 'audio_start_us', 'adc_start_us')
                        end_stats = dict(zip(keys, fields))
                        break
                if end_stats is not None:
                    break
                if time.monotonic() - last_recv > 7:
                    print('WARNUNG: Seit 7 Sekunden keine USB-Daten')
                    break
    finally:
        port.close()

    # Infer missing trailing blocks only if firmware sent its final packet.
    if end_stats is not None:
        stats['audio_missing_blocks'] += max(0, EXPECTED_AUDIO - expected_audio_seq)
        stats['vibration_missing_samples'] += max(0, EXPECTED_VIB - expected_vib_idx)
    valid = (end_stats is not None and stats['audio_blocks'] == EXPECTED_AUDIO
             and stats['vibration_samples'] == EXPECTED_VIB
             and stats['audio_missing_blocks'] == 0
             and stats['vibration_missing_samples'] == 0
             and stats['bad_checksums'] == 0
             and all(end_stats[k] == 0 for k in (
                 'audio_queue_drops', 'vibration_queue_drops',
                 'adc_errors', 'i2s_errors')))
    meta = {
        'protocol_version': 'SBP1+SBV2+SBE2',
        'audio_file': str(args.out),
        'vibration_file': str(vib_file),
        'audio_sample_rate_hz': AUDIO_RATE,
        'vibration_sample_rate_hz_configured': VIB_RATE,
        'vibration_sampling': 'ESP-IDF hardware ADC continuous mode',
        'vibration_time_axis': 'nominal from sample_index; not individually timestamped',
        'audio_and_vibration_sample_aligned': False,
        'duration_target_s': SECONDS,
        'rpm': args.rpm,
        'valve_state': args.state,
        'cylinder': args.cylinder,
        'engine_temperature_c_manual': args.engine_temp_c,
        'firmware_end_received': end_stats is not None,
        'firmware_stats': end_stats,
        'nominal_complete_and_no_reported_errors': valid,
        'actual_sample_clock_verified_externally': False,
        'adc_analogue_anti_aliasing_verified': False,
        **stats,
    }
    json_file.write_text(json.dumps(meta, indent=2, ensure_ascii=False), encoding='utf-8')
    print('Audio:', args.out)
    print('Vibration:', vib_file)
    print('Metadaten:', json_file)
    print(f"Audio-Pakete: {stats['audio_blocks']}/{EXPECTED_AUDIO}")
    print(f"ADC-Messungen: {stats['vibration_samples']}/{EXPECTED_VIB}")
    print('Firmware-Abschluss:', end_stats)
    print('Vollständig laut Protokoll:', valid)
    if not valid:
        print('WARNUNG: Diese Messung noch nicht als lückenlos FFT-tauglich behandeln!')


if __name__ == '__main__':
    main()
