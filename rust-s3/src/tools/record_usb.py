#!/usr/bin/env python3
"""SBP1 audio + SBV1 timestamped ADC bursts -> WAV + CSV + JSON.

Example:
 python3 tools/record_usb.py --port /dev/ttyACM0 --out data/run01.wav \
   --rpm 2000 --state too_large --cylinder horizontal

NOTE: Vibration records are timestamped, nonuniform ADC bursts. They are NOT
suitable for a normal uniformly sampled FFT. The audio and ADC acquisition
are only approximately correlated, not hardware-synchronized.
"""

import argparse
import csv
import json
from pathlib import Path
import struct
import time
import wave

AUDIO_MAGIC = b"SBP1"
VIB_MAGIC = b"SBV1"
AUDIO_HEADER = struct.Struct("<4sIIHHI")  # 20 bytes
VIB_HEADER = struct.Struct("<4sIHHI")     # 16 bytes
ADC_ENTRY = struct.Struct("<QH")          # timestamp_us, adc_raw
AUDIO_RATE = 32_000
AUDIO_COUNT = 512
VIB_COUNT = 16
DURATION_S = 20
EXPECTED_AUDIO_PACKETS = AUDIO_RATE * DURATION_S // AUDIO_COUNT


def fnv1a32(data: bytes) -> int:
    value = 0x811C9DC5
    for byte in data:
        value = ((value ^ byte) * 0x01000193) & 0xFFFFFFFF
    return value


def take_packet(buf: bytearray, counters: dict):
    """Return (magic, sequence, flags, payload), or None if incomplete.

    Search for both magic values, permitting arbitrarily fragmented USB reads
    and resync after bootloader messages/corruption.
    """
    while True:
        candidates = [i for magic in (AUDIO_MAGIC, VIB_MAGIC)
                      if (i := buf.find(magic)) >= 0]
        if not candidates:
            if len(buf) > 3:
                counters["ignored_bytes"] += len(buf) - 3
                del buf[:-3]
            return None

        start = min(candidates)
        if start:
            counters["ignored_bytes"] += start
            del buf[:start]
        magic = bytes(buf[:4])

        if magic == AUDIO_MAGIC:
            if len(buf) < AUDIO_HEADER.size:
                return None
            _, seq, rate, count, flags, checksum = AUDIO_HEADER.unpack_from(buf)
            if rate != AUDIO_RATE or count != AUDIO_COUNT:
                counters["bad_headers"] += 1
                del buf[0]
                continue
            payload_length = count * 4
            header_length = AUDIO_HEADER.size
        else:
            if len(buf) < VIB_HEADER.size:
                return None
            _, seq, count, flags, checksum = VIB_HEADER.unpack_from(buf)
            if count != VIB_COUNT:
                counters["bad_headers"] += 1
                del buf[0]
                continue
            payload_length = count * ADC_ENTRY.size
            header_length = VIB_HEADER.size

        full_length = header_length + payload_length
        if len(buf) < full_length:
            return None

        payload = bytes(buf[header_length:full_length])
        if fnv1a32(payload) != checksum:
            counters["bad_checksums"] += 1
            del buf[0]
            continue

        del buf[:full_length]
        return magic, seq, flags, payload


def main():
    try:
        import serial
    except ImportError as exc:
        raise SystemExit("pyserial fehlt: source .venv/bin/activate && pip install pyserial") from exc

    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument("--port", required=True)
    cli.add_argument("--out", type=Path, required=True)
    cli.add_argument("--rpm", type=int, default=None)
    cli.add_argument("--state", choices=["too_large", "in_spec", "unknown"], default="unknown")
    cli.add_argument("--cylinder", choices=["horizontal", "vertical"], default="horizontal")
    cli.add_argument("--engine-temp-c", type=float, default=None)
    args = cli.parse_args()

    args.out.parent.mkdir(parents=True, exist_ok=True)
    csv_path = args.out.with_name(args.out.stem + "_vibration.csv")
    metadata_path = args.out.with_suffix(".json")

    counters = dict(
        ignored_bytes=0,
        bad_headers=0,
        bad_checksums=0,
        audio_lost_packets=0,
        audio_high_water_events=0,
        valid_audio_packets=0,
        valid_vibration_packets=0,
        duplicate_vibration_packets=0,
        vibration_samples=0,
    )
    buf = bytearray()
    next_audio_seq = 0
    vib_seen = set()
    vib_time_min = None
    vib_time_max = None
    prev_ts = None
    min_adc_interval_us = None
    max_adc_interval_us = None
    t_begin = time.monotonic()
    last_recv = t_begin
    completed = False

    # Configure control lines before opening the native USB port.
    port = serial.Serial(
        port=None, baudrate=115200, timeout=0.2,
        write_timeout=2, rtscts=False, dsrdtr=False,
    )
    port.dtr = False
    port.rts = False
    port.port = args.port
    port.open()
    try:
        time.sleep(0.7)
        port.reset_input_buffer()

        with wave.open(str(args.out), "wb") as wav, csv_path.open("w", newline="", encoding="utf-8") as csv_file:
            wav.setnchannels(1)
            wav.setsampwidth(4)
            wav.setframerate(AUDIO_RATE)
            writer = csv.writer(csv_file)
            writer.writerow(["audio_packet_seq", "device_time_us", "adc_raw"])

            port.write(b"S")
            port.flush()
            last_start = time.monotonic()
            print(f"Aufnahme: {DURATION_S}s Audio + ADC-Bursts über {args.port}")

            while time.monotonic() - t_begin < DURATION_S + 15:
                if next_audio_seq == 0 and time.monotonic() - last_start >= 1.0:
                    port.write(b"S")
                    port.flush()
                    last_start = time.monotonic()

                chunk = port.read(8192)
                if chunk:
                    last_recv = time.monotonic()
                    buf.extend(chunk)

                while True:
                    packet = take_packet(buf, counters)
                    if packet is None:
                        break
                    magic, seq, flags, payload = packet
                    if seq >= EXPECTED_AUDIO_PACKETS:
                        raise RuntimeError(f"Paketindex außerhalb der Aufnahme: {seq}")

                    if magic == AUDIO_MAGIC:
                        if seq < next_audio_seq:
                            raise RuntimeError(f"Audio-Paket doppelt oder Reset: {seq} < {next_audio_seq}")
                        gap = seq - next_audio_seq
                        if gap:
                            counters["audio_lost_packets"] += gap
                            wav.writeframesraw(bytes(gap * AUDIO_COUNT * 4))
                        wav.writeframesraw(payload)
                        next_audio_seq = seq + 1
                        counters["valid_audio_packets"] += 1
                        if flags & 1:
                            counters["audio_high_water_events"] += 1
                    else:
                        if seq in vib_seen:
                            counters["duplicate_vibration_packets"] += 1
                            continue
                        vib_seen.add(seq)
                        counters["valid_vibration_packets"] += 1
                        for index in range(VIB_COUNT):
                            stamp, raw = ADC_ENTRY.unpack_from(payload, index * ADC_ENTRY.size)
                            writer.writerow([seq, stamp, raw])
                            counters["vibration_samples"] += 1
                            vib_time_min = stamp if vib_time_min is None else min(vib_time_min, stamp)
                            vib_time_max = stamp if vib_time_max is None else max(vib_time_max, stamp)
                            if prev_ts is not None and stamp >= prev_ts:
                                delta = stamp - prev_ts
                                min_adc_interval_us = delta if min_adc_interval_us is None else min(min_adc_interval_us, delta)
                                max_adc_interval_us = delta if max_adc_interval_us is None else max(max_adc_interval_us, delta)
                            prev_ts = stamp

                if next_audio_seq == EXPECTED_AUDIO_PACKETS and len(vib_seen) == EXPECTED_AUDIO_PACKETS:
                    completed = True
                    break
                if time.monotonic() - last_recv > 7:
                    print("WARNUNG: Seit 7 Sekunden keine USB-Daten")
                    break
    finally:
        port.close()

    missing_vib = EXPECTED_AUDIO_PACKETS - len(vib_seen)
    info = {
        "created_local": time.strftime("%Y-%m-%dT%H:%M:%S%z"),
        "audio_file": str(args.out),
        "vibration_file": str(csv_path),
        "audio_sample_rate_hz": AUDIO_RATE,
        "audio_format": "PCM 32-bit mono little-endian; SPH0645 left channel",
        "vibration_format": "ADC1 GPIO4 raw u16, each sample individually timestamped since boot",
        "vibration_sampling": "nonuniform bursts, NOT a constant-rate signal",
        "vibration_samples_per_audio_packet": VIB_COUNT,
        "audio_and_vibration_sample_aligned": False,
        "duration_target_s": DURATION_S,
        "rpm_observed": args.rpm,
        "valve_state": args.state,
        "cylinder": args.cylinder,
        "engine_temperature_c": args.engine_temp_c,
        "expected_audio_packets": EXPECTED_AUDIO_PACKETS,
        "audio_last_sequence_plus_one": next_audio_seq,
        "missing_vibration_packets": missing_vib,
        "vibration_first_timestamp_us": vib_time_min,
        "vibration_last_timestamp_us": vib_time_max,
        "min_observed_adc_interval_us": min_adc_interval_us,
        "max_observed_adc_interval_us": max_adc_interval_us,
        "complete_transport": completed and missing_vib == 0 and counters["audio_lost_packets"] == 0 and counters["bad_checksums"] == 0,
        "dma_sample_loss_verified": False,
        **counters,
    }
    metadata_path.write_text(json.dumps(info, indent=2, ensure_ascii=False), encoding="utf-8")
    print(f"Audio: {args.out}")
    print(f"Vibration: {csv_path}")
    print(f"Metadaten: {metadata_path}")
    print(f"Audio-Pakete: {counters['valid_audio_packets']}/{EXPECTED_AUDIO_PACKETS}; ")
    print(f"Vibrations-Bursts: {counters['valid_vibration_packets']}/{EXPECTED_AUDIO_PACKETS}; ")
    print(f"ADC-Messungen: {counters['vibration_samples']}; fehlende Bursts: {missing_vib}")
    if not info["complete_transport"] or counters["audio_high_water_events"]:
        print("WARNUNG: Übertragungs- oder DMA-Qualität muss geprüft werden.")
    print("HINWEIS: Vibrations-CSV ist nicht gleichmäßig abgetastet und nicht für eine normale FFT geeignet.")


if __name__ == "__main__":
    main()