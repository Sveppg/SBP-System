# SBP-System – C++ Port für ESP32-S3 (ESP-IDF)

**Status: vollständiger Firmware- und Host-Port als Ausgangsbasis, NICHT auf
realer ESP32-S3-Hardware kompiliert oder gemessen.** Die Python-Protokolltests
und die portable C++-Hash-/Little-Endian-Testdatei wurden ausgeführt.

## Inhalt

- `main/sensors/Microphone.*`: SPH0645, I²S Standard, Stereo 32-bit Slots,
  linker Kanal, 32.000 Samples/s, DMA über ESP-IDF.
- `main/sensors/VibrationSensor.*`: ESP32-S3 ADC1/GPIO4, **Hardware Continuous
  Mode**, 8.000 Samples/s konfiguriert, DMA-Pool, 256 Samples/Block.
- `main/sensors/TemperatureSensor.*`: BMP280 (ID 0x58) / BME280 (ID 0x60),
  automatische Adresse 0x76/0x77, kompensierte Temperatur in °C.
- `main/display/OledDisplay.*`: SSD1306 128x64, I²C an GPIO8/9,
  Status-/Temperaturanzeige einschließlich `>80 °C`.
- `main/logging/UsbLogger.*`: Native USB Serial/JTAG, Startkommando `S`,
  Binärpakete mit FNV-1a-Prüfsumme.
- `main/main.cpp`: Aufgabenaufteilung auf FreeRTOS-Kerne:
  Audio- und ADC-Erfassung auf Core 1, USB auf Core 0, OLED/Temperatur im Haupttask.
- `tools/record_usb.py`: WAV (32-bit PCM), CSV (ADC-Rohwerte) und JSON-Metadaten.
- `tools/test_protocol.py`: Paketfragmentierung/Resynchronisation/Prüfsumme.
- `tools/analyze_vibration.m`: FFT/STFT der ADC-CSV ohne MATLAB Toolbox.

## Voraussetzung

ESP-IDF **5.4 oder 5.5**, ESP32-S3 mit freiem internen USB Serial/JTAG.
Die C++-Firmware verwendet keine Arduino-Framework-Abhängigkeiten.

Falls du eine neuere ESP-IDF-Version installiert hast, können insbesondere
Treiberoptionen geringfügig abweichen; überprüfe in dem Fall die Buildmeldungen.

## Anschluss (bisherige SBP-Pinbelegung)

| Modul | Pin am ESP32-S3 |
|---|---|
| SPH0645 BCLK | GPIO5 |
| SPH0645 WS/LRCLK | GPIO6 |
| SPH0645 DOUT | GPIO7 |
| SPH0645 SEL | GND (linker Slot) |
| SSD1306 SDA | GPIO8 |
| SSD1306 SCL | GPIO9 |
| BME280/BMP280 SDA | GPIO8 (gemeinsamer I²C-Bus) |
| BME280/BMP280 SCL | GPIO9 |
| SEN-VIB01 (nach Analogaufbereitung!) | GPIO4 ADC1_CH3 |
| Native USB Serial/JTAG | GPIO19 D−, GPIO20 D+ (Board-Port) |

Alle I²C-Module zunächst mit **3,3 V** versorgen. Ein roher Piezo kann
negative und hohe Spannungsspitzen erzeugen. **Nie ohne geprüfte
Schutz-/Bias-Schaltung direkt an GPIO4 anschließen.** Für eine FFT-taugliche
Messung ist ein analoger Anti-Aliasing-Tiefpass nötig (bei 8 kHz Nyquist 4 kHz).

BME/BMP280 überwacht nur die **Sensorumgebung**, ist bis **85 °C** spezifiziert
und ist kein zuverlässiger Zylinderkopftemperaturfühler.

## Build

In einer eingerichteten ESP-IDF-Shell:

```bash
cd sbp-espidf-cpp
idf.py set-target esp32s3
idf.py build
idf.py -p /dev/ttyACM0 flash
```

Der Port muss zum Flashen auf deinem Board passen. Bei zwei USB-Anschlüssen
nicht den CH343-UART-Port mit der nativen USB Serial/JTAG-Verbindung verwechseln.
Prüfe ggf. `python3 -m serial.tools.list_ports -v` und den USB-Port mit
VID:PID **303A:1001**. UART0-Debugausgaben gehen nicht auf den Binärdatenport.

Zum Python-Host:

```bash
python3 -m pip install pyserial
python3 tools/test_protocol.py
python3 tools/record_usb.py --port /dev/ttyACM0 \
    --out data/run01.wav --rpm 2000 --state in_spec --cylinder horizontal
```

Nach dem Start wartet das Display auf das Zeichen `S` des Python-Hosts;
dann läuft die Messung 20 s. Es entstehen:

```
data/run01.wav
data/run01_vibration.csv
data/run01.json
```

**Wichtig: verwende `tools/record_usb.py` AUS DIESEM C++-Projekt.**
Der bisherige Rust-Hostparser akzeptiert nur `SBV1`, das neue Format heißt
`SBV2` und darf nicht als ungleichmäßiger Burst interpretiert werden.

## Datenprotokoll

Alle Felder little-endian. FNV-1a32 über jeweilige Nutzdaten:

| Typ | Header | Nutzdaten |
|---|---|---|
| `SBP1` (unverändert) | `<4sIIHHI>`: Magic, Seq, Rate=32000, Count=512, Flags, FNV | 512 × `int32` Mikrofon links |
| `SBV2` (neu) | `<4sIIQHHI>`: Magic, Seq, Rate=8000, FirstSampleIndex, Count, Flags, FNV | Count × `uint16` ADC1 |
| `SBE2` (neu) | `<4sIIIIQQI>`: Magic, AudioQueueDrops, VibQueueDrops, AdcErrors, I2sErrors, AudioStartUs, AdcStartUs, FNV | Keine; FNV deckt 32 Status-Bytes ab |

Die letzten beiden Startzeitstempel sind **ungefähre** Startzeitpunkte
zweier unabhängiger Hardware-Peripherien. Sie erlauben keine
samplegenaue Audio-Vibrations-Synchronisation. Für ein validiertes
Sensor-Fusion-Modell muss die zeitliche Synchronisierung geprüft werden.

Die CSV verwendet `sample_index,time_s_nominal,adc_raw`. Die Zeitachse
ist aus der **konfigurierten** Abtastrate berechnet, nicht aus gemessenen
Einzelzeitstempeln. ADC1-Rohwerte sind keine kalibrierten Beschleunigungen.

## Qualitätskriterien vor wissenschaftlicher FFT

- `audio_blocks == 1250`, `vibration_samples == 160000`.
- `firmware_end_received: true`.
- Keine Sequenzlücken, keine beschädigten Prüfsummen, keine Queue-Drops.
- `adc_errors == 0`, `i2s_errors == 0`.
- Abtastfrequenz mit bekanntem Testsignal prüfen. Die API-Konfiguration
  allein beweist weder exakten Takt noch Fehlerfreiheit.
- Mikrofon-Slot und Amplitudenskalierung mit einem bekannten Signal prüfen.
- Analoge Aufbereitung, Begrenzung, Bias, Anti-Aliasing und Sensorankopplung
  dokumentieren.
- **Nicht** ein FFT-Spektrum als Ventilspiel-Diagnose deklarieren, bevor
  Zustandslabels und Vergleichsbedingungen kontrolliert wurden.

## Grenzen dieser Portierung

- ESP-IDF-Target-Build/Flash nicht in dieser Umgebung ausführbar.
- RAM-Queue-Größen und Task-Prioritäten sind Startwerte, keine
  nachgewiesenen Echtzeiteigenschaften.
- USB-Engpässe können Queue-Überläufe verursachen; sie werden gezählt.
- Bei ADC-Pool-Overflow ist die Anzahl verlorener Samples unbekannt und
  die gesamte betroffene Vibrationsmessung ist für lückenlose FFT
  **nicht freizugeben**.
- Temperatur wird auf dem OLED angezeigt, nicht im Binärstream geloggt.
- FFT/ML-Klassifikation auf dem ESP32-S3 sind noch nicht Bestandteil
  des alten Rust-Projekts und daher auch nicht in diesem Port enthalten.
- Das SSD1306-Modul muss tatsächlich 128x64 mit Adresse 0x3C sein.

## Quellen

- ESP-IDF ADC continuous:
  https://docs.espressif.com/projects/esp-idf/en/release-v5.4/esp32s3/api-reference/peripherals/adc_continuous.html
- ESP-IDF I²S standard:
  https://docs.espressif.com/projects/esp-idf/en/v5.4.3/esp32s3/api-reference/peripherals/i2s.html
- ESP-IDF I²C master:
  https://docs.espressif.com/projects/esp-idf/en/v5.4/esp32s3/api-reference/peripherals/i2c.html
- ESP-IDF USB Serial/JTAG API:
  https://github.com/espressif/esp-idf/blob/master/components/esp_driver_usb_serial_jtag/include/driver/usb_serial_jtag.h
