# SBP-System

**Sound-Based Predictive Maintenance System**  
**Embedded acoustic and vibration condition monitoring using C++ and ESP-IDF**

## Project Status

The firmware has been migrated from bare-metal Rust to **C++ with Espressif ESP-IDF**. The previous Rust implementation is retained in the Git history as a reference.

**Implemented and reported operational on the ESP32-S3:**

- Simultaneous 20-second acquisition of audio via I²S/DMA and vibration via the ESP32-S3 continuous ADC driver.
- Audio acquisition configured for **32 kHz**, mono, 32-bit PCM; vibration acquisition configured for **8 kHz**.
- Binary data transfer via native USB Serial/JTAG and host-side storage as WAV, CSV, and JSON.
- BME280/BMP280 temperature monitoring and status display on an SSD1306 OLED; warning above **80 °C**.

**Open validation tasks:**

- Verify sample counts, packet continuity, queue overruns, and I²S/ADC error counters across repeated recordings.
- Verify the effective ADC sampling frequency using a known test signal.
- Quantify the relative timing offset and synchronization accuracy between the two independent acquisition paths.
- Validate the analog piezo conditioning circuit, sensor mounting, and anti-aliasing response.
- Develop and evaluate signal features and a fault/anomaly detection model.

A successful 20-second capture does **not** by itself demonstrate sample-accurate synchronization or diagnostic accuracy.

## Project Overview

SBP-System is an embedded condition-monitoring research project developed as part of a Bachelor's thesis in Technical Computer Science, specializing in Embedded Systems.

The central research question is whether acoustic measurements, mechanical vibration measurements, or their combination can reveal changes in valve-clearance condition.

The intended test platform is a **Ducati Monster S2R 800**, using an 803 cc, 90° V-twin, four-stroke engine with desmodromic valve actuation. The longer-term vision is a portable diagnostic aid for workshop use; the current implementation is a research proof of concept, not a certified diagnostic instrument.

## Hardware

![SBP hardware setup](https://github.com/user-attachments/assets/7f5a8c9c-d72a-4f78-acf3-432ffadb845d)

| Component | Purpose | Connection |
| --- | --- | --- |
| ESP32-S3-N16R8 | Microcontroller, 16 MB flash / 8 MB PSRAM | Development board |
| SPH0645 | Digital mono I²S MEMS microphone (module identification to be verified) | BCLK GPIO5, WS GPIO6, DOUT GPIO7, SEL GND |
| SEN-VIB01 | Passive piezoelectric vibration sensor | Conditioned analog output to GPIO4 / ADC1_CH3 |
| BMP280 or BME280 | Temperature at the sensor location | I²C SDA GPIO8, SCL GPIO9 |
| VMA438 / SSD1306 | 128 × 64 OLED status display | I²C SDA GPIO8, SCL GPIO9; address `0x3C` |
| USB Serial/JTAG | Binary measurement transport | Native ESP32-S3 USB port (D− GPIO19 / D+ GPIO20) |

The OLED and temperature sensor share the same I²C bus. The temperature sensor is detected at `0x76` or `0x77` according to the connected module.

**Electrical safety:** Do not connect a bare piezo element directly to GPIO4. Negative voltage excursions and transient peaks require a suitable protection, bias, and signal-conditioning circuit. A defined analog anti-aliasing filter is required for interpretable vibration spectra. Power I²C modules at verified compatible voltage levels (initially 3.3 V).

**Temperature limitation:** BMP280/BME280 are specified only up to approximately 85 °C. The `>80 °C` warning refers to the **sensor's own temperature**, not necessarily to engine cylinder-head temperature.

### USB port distinction

The binary acquisition program uses the **native USB Serial/JTAG interface**, not the CH343 USB-to-UART bridge. On boards with two USB connectors, use the native USB connector for the host recording script. The UART/COM connector can be used for flashing and separate ESP-IDF debug logs, depending on board wiring. Do not route textual debug logs into the binary measurement stream.

## Software Requirements

### Firmware / development host

- **C++** application using **ESP-IDF 5.5** as the intended framework version (check the version actually installed with `idf.py --version`).
- ESP32-S3 target and the ESP-IDF-provided Xtensa toolchain.
- **CMake and Ninja**, invoked through ESP-IDF's `idf.py` frontend.
- Python and the ESP-IDF tool environment installed by the ESP-IDF setup process.
- Git for version control.
- ESP-IDF drivers/components: I²S, continuous ADC, I²C master, USB Serial/JTAG, ESP timer, and FreeRTOS.

The embedded firmware uses **ESP-IDF rather than Arduino**. No Rust toolchain, `esp-hal`, or Cargo is required to build the current C++ firmware.

### Data acquisition on the PC

- Python 3 (with `pyserial` for USB communication).
- Python standard-library modules for WAV, CSV, and JSON output.

### Offline signal analysis

- MATLAB with basic built-in functions (`fft`, plotting, file I/O); the supplied `tools/analyze_vibration.m` does **not** require the Signal Processing Toolbox.
- Python with NumPy/SciPy/Matplotlib may be used for additional research and model development, but is not needed to run `record_usb.py`.
- ESP-DSP and embedded ML inference are possible future dependencies, **not currently integrated into this firmware**.

## Repository Structure

```text
SBP-System/
├── CMakeLists.txt
├── sdkconfig.defaults
├── main/
│   ├── CMakeLists.txt
│   ├── Config.hpp
│   ├── main.cpp
│   ├── sensors/
│   │   ├── Microphone.hpp/.cpp
│   │   ├── VibrationSensor.hpp/.cpp
│   │   └── TemperatureSensor.hpp/.cpp
│   ├── display/
│   │   └── OledDisplay.hpp/.cpp
│   └── logging/
│       ├── UsbLogger.hpp/.cpp
│       └── PacketCodec.hpp
├── tools/
│   ├── record_usb.py
│   ├── test_protocol.py
│   └── analyze_vibration.m
└── docs/
```

This layout assumes the ESP-IDF CMake project is located at the repository root. Adjust the commands if it is stored in a `firmware/` subdirectory.

## Setup and Build

Activate an existing ESP-IDF environment in your terminal (Bash/Zsh example):

```bash
source ~/esp/esp-idf/export.sh
idf.py --version
```

Configure and compile the application:

```bash
cd /path/to/SBP-System
idf.py set-target esp32s3  # required when configuring the target for the first time
idf.py build
```

Flash using the appropriate board port (example only):

```bash
idf.py -p /dev/ttyUSB0 flash
```

Use the port actually provided by your board. `idf.py` orchestrates the underlying CMake/Ninja build; `.py` does not mean the firmware is written in Python.

**I²S porting note:** `i2s_channel_read()` expects its timeout argument in **milliseconds**. For a 200 ms timeout, pass `200`, **not** `pdMS_TO_TICKS(200)`. An earlier port used the wrong unit and terminated the audio acquisition prematurely.

## Recording Measurements

Optionally create an isolated Python environment:

```bash
python3 -m venv .venv
source .venv/bin/activate
python -m pip install pyserial
```

Run the bundled protocol tests:

```bash
python tools/test_protocol.py
```

Connect the native ESP32-S3 USB Serial/JTAG port, then start a 20-second recording:

```bash
python tools/record_usb.py \
    --port /dev/ttyACM0 \
    --out data/run01.wav \
    --rpm 2000 \
    --state in_spec \
    --cylinder horizontal
```

The Python program sends the start command `S`. The firmware records audio and vibration and the host produces:

```text
data/run01.wav
data/run01_vibration.csv
data/run01.json
```

The WAV contains 32-bit mono PCM. The vibration CSV contains `sample_index,time_s_nominal,adc_raw`. The JSON records acquisition metadata, packet counts, and firmware-reported errors. The RPM, cylinder, and state fields supplied to the host are **experiment metadata**, not automatically measured values.

**Use the host script shipped with the C++ version.** The previous Rust host application expects `SBV1` burst packets; the current C++ firmware transmits `SBV2` continuous-ADC packets.

## Data Acquisition and Transport

| Stream | Configured rate | Block format | Expected data in 20 s |
| --- | ---: | --- | ---: |
| Audio | 32,000 samples/s | 512 samples, signed 32-bit | 1,250 blocks / 640,000 samples |
| Vibration | 8,000 samples/s | Up to 256 samples, unsigned 16-bit ADC raw values | 160,000 samples |
| Temperature | Approximately once per second during recording | OLED status display | Not yet persisted in the measurement files |

The acquisition and writer paths use separate FreeRTOS tasks and queues. Audio is captured through I²S DMA, vibration through the ESP-IDF continuous ADC driver and its DMA-backed pool.

### Binary USB protocol

All multi-byte fields are little-endian. Payload integrity is checked with the non-cryptographic **FNV-1a 32-bit** hash.

- `SBP1`: audio block, sequence number, configured audio rate, sample count, flags, checksum, and signed 32-bit samples.
- `SBV2`: vibration block, sequence number, configured ADC rate, first sample index, sample count, flags, checksum, and unsigned 16-bit ADC samples.
- `SBE2`: session-end information including acquisition error counters, dropped queue blocks, and approximate acquisition start timestamps.

Native USB Serial/JTAG is the measurement transport; UART/COM is reserved for flashing and/or separate debugging where available.

### Timing and synchronization limitations

Audio and ADC acquisition operate on **independent clocks**. Start timestamps and nominal sample indices are useful for initial alignment but do not prove sample-level synchronization. The vibration CSV time axis is calculated as `sample_index / 8000`; the actual ADC frequency and relative sensor delay require experimental verification.

ADC raw readings are not calibrated acceleration measurements. A passive piezo and an accelerometer measure different quantities and should not be treated as interchangeable.

## Research Objectives

1. Acquire reproducible acoustic and mechanical vibration signals on a constrained ESP32-S3 platform.
2. Verify sample continuity, transport integrity, effective sampling rates, and timing accuracy.
3. Evaluate RMS, FFT/STFT, band energy, crest factor, kurtosis, and transient-event features.
4. Compare measurements from documented healthy and abnormal valve-clearance conditions under comparable operating conditions.
5. Test whether audio, vibration, or their combined features best separate the investigated conditions.
6. Evaluate inference latency, CPU load, RAM/Flash use, and robustness of the eventual embedded model.

The immediate goal is **condition monitoring and fault/anomaly detection**, not a proven remaining-useful-life prediction.

## Experimental Validation

Record repeated independent sessions with documented engine speed, sensor position, mounting force, ambient/sensor temperature, and verified mechanical reference condition. Separate independent recording sessions between training and test sets to avoid data leakage.

Before accepting a 20-second capture for quantitative spectral analysis, check:

- `audio_blocks == 1250` and `audio_missing_blocks == 0`.
- `vibration_samples == 160000` and `vibration_missing_samples == 0`.
- `firmware_end_received == true` and `bad_checksums == 0`.
- `firmware_stats.i2s_errors == 0` and `firmware_stats.adc_errors == 0`.
- No reported audio/vibration queue drops.
- Known-frequency test signals confirm the effective sampling rate and usable analog bandwidth.

These checks are necessary but do not prove perfect timing or the absence of all hardware faults.

**Reference datasets:** [MAFAULDA – Machinery Fault Database](https://www02.smt.ufrj.br/~offshore/mfs/page_01.html) is useful for developing general audio/vibration processing methods. Its fault classes are not a substitute for labeled Ducati valve-clearance measurements.

## Current Limitations and Roadmap

- [x] Port embedded firmware from Rust to C++ with ESP-IDF.
- [x] Implement I²S audio and continuous ADC vibration acquisition.
- [x] Demonstrate parallel 20-second acquisition on the ESP32-S3.
- [x] Add OLED temperature warning and Python recording/export.
- [ ] Validate actual sampling rates, ADC signal conditioning, and repeatability.
- [ ] Characterize and improve audio-vibration synchronization.
- [ ] Compare healthy and abnormal Ducati recordings at matched operating points.
- [ ] Implement and benchmark embedded FFT/feature extraction in C++.
- [ ] Train and evaluate an anomaly-detection model with independent test sessions.
- [ ] Integrate and benchmark on-device inference and diagnostic display.

## Project Scope

The system is a research proof of concept. It is not a certified automotive diagnostic device and does not replace prescribed mechanical valve-clearance inspections. Reliable commercial use would require considerably broader validation across engines, operating conditions, sensor placements, and fault types.

## References

- [ESP-IDF 5.5: Build and `idf.py`](https://docs.espressif.com/projects/esp-idf/en/v5.5/esp32s3/api-guides/tools/idf-py.html)
- [ESP-IDF: Continuous ADC](https://docs.espressif.com/projects/esp-idf/en/latest/esp32s3/api-reference/peripherals/adc/adc_continuous.html)
- [ESP-IDF: ESP32-S3 setup](https://docs.espressif.com/projects/esp-idf/en/v5.5/esp32s3/get-started/linux-macos-start-project.html)
- [MAFAULDA dataset](https://www02.smt.ufrj.br/~offshore/mfs/page_01.html)
