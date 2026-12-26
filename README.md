# SBP-System

**Schallbasiertes System zur vorausschauenden Instandhaltung (Sound-Based Predictive Maintenance System)**  
**Eingebettete akustische und schwingungsbasierte Zustandsüberwachung mit C++ und ESP-IDF**

## Projektstatus

Die Firmware wurde von Bare-Metal-Rust auf **C++ mit Espressif ESP-IDF** migriert. Die vorherige Rust-Implementierung bleibt als Referenz in der Git-Historie erhalten.

**Implementiert und Berichten zufolge auf dem ESP32-S3 funktionsfähig:**

- Gleichzeitige 20-sekündige Erfassung von Audiodaten über I²S/DMA und Schwingungsdaten über den kontinuierlichen ADC-Treiber des ESP32-S3.
- Audioerfassung mit **32 kHz**, Mono, 32-Bit-PCM; Schwingungserfassung mit **8 kHz**.
- Binäre Datenübertragung über die native USB-Serial/JTAG-Schnittstelle und Speicherung auf dem Host als WAV-, CSV- und JSON-Dateien.
- Temperaturüberwachung mittels BME280/BMP280 und Statusanzeige auf einem SSD1306-OLED; Warnung bei über **80 °C**.

**Offene Validierungsaufgaben:**

- Überprüfung der Abtastwertanzahl, Paketkontinuität, Warteschlangenüberläufe und I²S-/ADC-Fehlerzähler über mehrere Aufzeichnungen hinweg.
- Überprüfung der effektiven ADC-Abtastfrequenz mithilfe eines bekannten Testsignals.
- Quantifizierung des relativen Zeitversatzes und der Synchronisationsgenauigkeit zwischen den beiden unabhängigen Erfassungspfaden.
- Validierung der analogen Signalaufbereitung des Piezoelements, der Sensormontage und des Anti-Aliasing-Verhaltens.
- Entwicklung und Bewertung von Signalmerkmalen sowie eines Modells zur Fehler- und Anomalieerkennung.

Eine erfolgreiche 20-sekündige Aufzeichnung ist **für sich genommen kein Nachweis** für eine abtastwertgenaue Synchronisation oder diagnostische Genauigkeit.

## Projektübersicht

Das SBP-System ist ein Forschungsprojekt zur eingebetteten Zustandsüberwachung, das im Rahmen einer Bachelorarbeit im Studiengang Technische Informatik mit Schwerpunkt Embedded Systems entwickelt wird.

Die zentrale Forschungsfrage lautet, ob akustische Messungen, mechanische Schwingungsmessungen oder deren Kombination Veränderungen des Ventilspiels erkennen lassen.

Als vorgesehene Testplattform dient eine **Ducati Monster S2R 800** mit einem 803-cm³-Viertaktmotor in 90°-V2-Bauweise und desmodromischer Ventilsteuerung. Die langfristige Vision ist eine tragbare Diagnosehilfe für den Werkstatteinsatz. Die aktuelle Implementierung ist ein Forschungsprototyp zum Machbarkeitsnachweis und kein zertifiziertes Diagnoseinstrument.

## Hardware

![Hardwareaufbau des SBP-Systems](https://github.com/user-attachments/assets/7f5a8c9c-d72a-4f78-acf3-432ffadb845d)

| Komponente | Zweck | Anschluss |
| --- | --- | --- |
| ESP32-S3-N16R8 | Mikrocontroller, 16 MB Flash / 8 MB PSRAM | Entwicklungsboard |
| SPH0645 | Digitales Mono-I²S-MEMS-Mikrofon (Modulidentifikation noch zu überprüfen) | BCLK GPIO5, WS GPIO6, DOUT GPIO7, SEL GND |
| SEN-VIB01 | Passiver piezoelektrischer Schwingungssensor | Aufbereitetes Analogsignal an GPIO4 / ADC1_CH3 |
| BMP280 oder BME280 | Temperatur am Sensorstandort | I²C SDA GPIO8, SCL GPIO9 |
| VMA438 / SSD1306 | 128 × 64 OLED-Statusanzeige | I²C SDA GPIO8, SCL GPIO9; Adresse `0x3C` |
| USB Serial/JTAG | Binäre Messdatenübertragung | Nativer USB-Anschluss des ESP32-S3 (D− GPIO19 / D+ GPIO20) |

Das OLED und der Temperatursensor nutzen denselben I²C-Bus. Je nach angeschlossenem Modul wird der Temperatursensor unter der Adresse `0x76` oder `0x77` erkannt.

**Elektrische Sicherheit:** Ein piezoelektrisches Element sollte in der Regel nicht direkt an einen GPIO-Pin eines Mikrocontrollers angeschlossen werden. Für den Einsatz des SEN-VIB01 in diesem Aufbau habe ich mich an den Referenzen von Adafruit und Arduino orientiert. Laut der zugrunde gelegten Beschreibung sollte dies unproblematisch sein, da der Sensor selbst über integrierte Schutzfilter verfügt.

**Temperaturgrenze:** BMP280 und BME280 sind nur für Temperaturen bis ungefähr 85 °C spezifiziert. Die Warnung bei `>80 °C` bezieht sich auf die **Temperatur des Sensors selbst**, nicht zwangsläufig auf die Temperatur des Motorzylinderkopfs.

### Unterscheidung der USB-Anschlüsse

Das Programm zur binären Datenerfassung verwendet die **native USB-Serial/JTAG-Schnittstelle**, nicht die USB-zu-UART-Brücke CH343. Bei Entwicklungsboards mit zwei USB-Anschlüssen ist für das Host-Aufzeichnungsskript der native USB-Anschluss zu verwenden. Der UART-/COM-Anschluss kann je nach Board-Verdrahtung zum Flashen und für separate ESP-IDF-Debugausgaben verwendet werden. Textbasierte Debugausgaben dürfen nicht in den binären Messdatenstrom gelangen.

## Softwareanforderungen

### Firmware / Entwicklungsrechner

- **C++**-Anwendung mit **ESP-IDF 5.5** als vorgesehener Framework-Version (tatsächlich installierte Version mit `idf.py --version` überprüfen).
- ESP32-S3 als Zielplattform und die von ESP-IDF bereitgestellte Xtensa-Toolchain.
- **CMake und Ninja**, aufgerufen über das ESP-IDF-Frontend `idf.py`.
- Python und die im Rahmen der ESP-IDF-Einrichtung installierte Tool-Umgebung.
- Git zur Versionsverwaltung.
- ESP-IDF-Treiber und -Komponenten: I²S, kontinuierlicher ADC, I²C-Master, USB Serial/JTAG, ESP-Timer und FreeRTOS.

Die eingebettete Firmware verwendet **ESP-IDF anstelle von Arduino**. Zum Kompilieren der aktuellen C++-Firmware sind weder eine Rust-Toolchain noch `esp-hal` oder Cargo erforderlich.

### Datenerfassung am PC

- Python 3 (mit `pyserial` für die USB-Kommunikation).
- Module der Python-Standardbibliothek zur Ausgabe von WAV-, CSV- und JSON-Dateien.

### Offline-Signalanalyse

- MATLAB mit grundlegenden integrierten Funktionen (`fft`, Diagrammerstellung, Dateiein- und -ausgabe); das mitgelieferte Skript `tools/analyze_vibration.m` benötigt **keine** Signal Processing Toolbox.
- Python mit NumPy/SciPy/Matplotlib kann für weiterführende Untersuchungen und die Modellentwicklung verwendet werden, ist jedoch für die Ausführung von `record_usb.py` nicht erforderlich.
- ESP-DSP und eingebettete ML-Inferenz sind mögliche zukünftige Abhängigkeiten, **aber derzeit nicht in die Firmware integriert**.

## Repository-Struktur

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

Diese Struktur setzt voraus, dass sich das ESP-IDF-CMake-Projekt im Stammverzeichnis des Repositorys befindet. Falls es in einem Unterverzeichnis `firmware/` liegt, müssen die Befehle entsprechend angepasst werden.

## Einrichtung und Build

Eine vorhandene ESP-IDF-Umgebung im Terminal aktivieren (Beispiel für Bash/Zsh):

```bash
source ~/esp/esp-idf/export.sh
idf.py --version
```

Die Anwendung konfigurieren und kompilieren:

```bash
cd /path/to/SBP-System
idf.py set-target esp32s3  # required when configuring the target for the first time
idf.py build
```

Die Firmware über den entsprechenden Board-Anschluss flashen (nur als Beispiel):

```bash
idf.py -p /dev/ttyUSB0 flash
```

Hierbei ist der tatsächlich vom Board bereitgestellte Port zu verwenden. `idf.py` steuert den zugrunde liegenden CMake-/Ninja-Build-Prozess. Die Dateiendung `.py` bedeutet nicht, dass die Firmware in Python geschrieben ist.

**Hinweis zur I²S-Portierung:** Die Funktion `i2s_channel_read()` erwartet ihren Timeout-Parameter in **Millisekunden**. Für einen Timeout von 200 ms ist `200` zu übergeben, **nicht** `pdMS_TO_TICKS(200)`. Bei einer früheren Portierung wurde die falsche Einheit verwendet, wodurch die Audioaufzeichnung vorzeitig beendet wurde.

## Aufzeichnung von Messdaten

Optional eine isolierte Python-Umgebung erstellen:

```bash
python3 -m venv .venv
source .venv/bin/activate
python -m pip install pyserial
```

Die mitgelieferten Protokolltests ausführen:

```bash
python tools/test_protocol.py
```

Den nativen USB-Serial/JTAG-Anschluss des ESP32-S3 verbinden und eine 20-sekündige Aufzeichnung starten:

```bash
python tools/record_usb.py \
    --port /dev/ttyACM0 \
    --out data/run01.wav \
    --rpm 2000 \
    --state in_spec \
    --cylinder horizontal
```

Das Python-Programm sendet den Startbefehl `S`. Die Firmware zeichnet Audio- und Schwingungsdaten auf und der Host erstellt folgende Dateien:

```text
data/run01.wav
data/run01_vibration.csv
data/run01.json
```

Die WAV-Datei enthält 32-Bit-Mono-PCM-Daten. Die CSV-Datei mit den Schwingungsdaten enthält die Spalten `sample_index,time_s_nominal,adc_raw`. Die JSON-Datei dokumentiert Erfassungsmetadaten, Paketanzahlen und von der Firmware gemeldete Fehler. Die dem Host übergebenen Werte für Drehzahl, Zylinder und Zustand sind **Versuchsmetadaten** und keine automatisch gemessenen Werte.

**Das mit der C++-Version ausgelieferte Host-Skript verwenden.** Die frühere Rust-Host-Anwendung erwartet `SBV1`-Burst-Pakete; die aktuelle C++-Firmware überträgt `SBV2`-Pakete des kontinuierlichen ADC.

## Datenerfassung und -übertragung

| Datenstrom | Konfigurierte Abtastrate | Blockformat | Erwartete Daten in 20 s |
| --- | ---: | --- | ---: |
| Audio | 32.000 Samples/s | 512 Abtastwerte, vorzeichenbehaftet, 32 Bit | 1.250 Blöcke / 640.000 Abtastwerte |
| Schwingung | 8.000 Samples/s | Bis zu 256 Abtastwerte, vorzeichenlose 16-Bit-ADC-Rohwerte | 160.000 Abtastwerte |
| Temperatur | Ungefähr einmal pro Sekunde während der Aufzeichnung | OLED-Statusanzeige | Noch nicht in den Messdateien gespeichert |

Die Erfassungs- und Schreibpfade verwenden separate FreeRTOS-Tasks und Warteschlangen. Die Audiodaten werden über I²S-DMA erfasst, die Schwingungsdaten über den kontinuierlichen ADC-Treiber von ESP-IDF und dessen DMA-gestützten Datenpuffer.

### Binäres USB-Protokoll

Alle mehrbyteigen Felder sind im Little-Endian-Format codiert. Die Integrität der Nutzdaten wird mit dem nicht kryptografischen **32-Bit-Hash FNV-1a** überprüft.

- `SBP1`: Audioblock mit Sequenznummer, konfigurierter Audio-Abtastrate, Abtastwertanzahl, Flags, Prüfsumme und vorzeichenbehafteten 32-Bit-Abtastwerten.
- `SBV2`: Schwingungsblock mit Sequenznummer, konfigurierter ADC-Abtastrate, Index des ersten Abtastwerts, Abtastwertanzahl, Flags, Prüfsumme und vorzeichenlosen 16-Bit-ADC-Abtastwerten.
- `SBE2`: Informationen zum Sitzungsende, einschließlich Erfassungsfehlerzählern, verworfenen Warteschlangenblöcken und ungefähren Zeitstempeln des Erfassungsbeginns.

Die native USB-Serial/JTAG-Schnittstelle dient zur Übertragung der Messdaten. UART/COM bleibt, sofern verfügbar, dem Flashen und/oder separaten Debugausgaben vorbehalten.

### Einschränkungen hinsichtlich Zeitverhalten und Synchronisation

Die Audio- und ADC-Erfassung arbeiten mit **unabhängigen Takten**. Startzeitstempel und nominelle Abtastwertindizes eignen sich für eine erste zeitliche Ausrichtung der Datenströme, weisen jedoch keine abtastwertgenaue Synchronisation nach. Die Zeitachse der Schwingungs-CSV wird als `sample_index / 8000` berechnet. Die tatsächliche ADC-Abtastfrequenz sowie die relative Sensorverzögerung müssen experimentell überprüft werden.

ADC-Rohwerte sind keine kalibrierten Beschleunigungsmesswerte. Ein passives Piezoelement und ein Beschleunigungssensor messen unterschiedliche Größen und dürfen nicht als austauschbar betrachtet werden.

## Forschungsziele

1. Reproduzierbare akustische und mechanische Schwingungssignale auf einer ressourcenbeschränkten ESP32-S3-Plattform erfassen.
2. Die Kontinuität der Abtastwerte, die Übertragungsintegrität, die effektiven Abtastraten und die zeitliche Genauigkeit überprüfen.
3. Effektivwert (RMS), FFT/STFT, Frequenzbandenergie, Scheitelfaktor (Crest Factor), Kurtosis und Merkmale transienter Ereignisse untersuchen.
4. Messungen bei dokumentiertem ordnungsgemäßem und abweichendem Ventilspiel unter vergleichbaren Betriebsbedingungen gegenüberstellen.
5. Untersuchen, ob Audiomerkmale, Schwingungsmerkmale oder deren Kombination die untersuchten Zustände am besten voneinander unterscheiden.
6. Inferenzlatenz, CPU-Auslastung, RAM-/Flash-Speicherbedarf und Robustheit des zukünftigen eingebetteten Modells bewerten.

Das unmittelbare Ziel ist die **Zustandsüberwachung und Fehler-/Anomalieerkennung**, nicht eine nachgewiesene Vorhersage der verbleibenden Nutzungsdauer (Remaining Useful Life, RUL).

## Experimentelle Validierung

Mehrere unabhängige Messsitzungen mit dokumentierter Motordrehzahl, Sensorposition, Befestigungskraft, Umgebungs- und Sensortemperatur sowie überprüftem mechanischem Referenzzustand aufzeichnen. Unabhängige Messsitzungen müssen getrennt den Trainings- und Testdatensätzen zugeordnet werden, um eine unzulässige Informationsübertragung zwischen Datensätzen (Data Leakage) zu vermeiden.

Bevor eine 20-sekündige Aufzeichnung für eine quantitative Spektralanalyse verwendet wird, sind folgende Bedingungen zu überprüfen:

- `audio_blocks == 1250` und `audio_missing_blocks == 0`.
- `vibration_samples == 160000` und `vibration_missing_samples == 0`.
- `firmware_end_received == true` und `bad_checksums == 0`.
- `firmware_stats.i2s_errors == 0` und `firmware_stats.adc_errors == 0`.
- Keine gemeldeten Verluste von Audio- oder Schwingungsblöcken in den Warteschlangen.
- Testsignale mit bekannten Frequenzen bestätigen die effektive Abtastrate und die nutzbare analoge Bandbreite.

Diese Prüfungen sind erforderlich, weisen jedoch weder eine perfekte zeitliche Genauigkeit noch die Abwesenheit sämtlicher Hardwarefehler nach.

**Referenzdatensätze:** Die [MAFAULDA – Machinery Fault Database](https://www02.smt.ufrj.br/~offshore/mfs/page_01.html) eignet sich zur Entwicklung allgemeiner Methoden zur Audio- und Schwingungssignalverarbeitung. Ihre Fehlerklassen stellen jedoch keinen Ersatz für gelabelte Messungen des Ducati-Ventilspiels dar.

## Aktuelle Einschränkungen und Roadmap

- [x] Eingebettete Firmware von Rust auf C++ mit ESP-IDF portieren.
- [x] I²S-Audioerfassung und kontinuierliche ADC-Schwingungserfassung implementieren.
- [x] Parallele 20-sekündige Datenerfassung auf dem ESP32-S3 demonstrieren.
- [x] OLED-Temperaturwarnung und Python-Aufzeichnung/-Export hinzufügen.
- [ ] Tatsächliche Abtastraten, ADC-Signalaufbereitung und Wiederholbarkeit validieren.
- [ ] Synchronisation zwischen Audio- und Schwingungssignalen charakterisieren und verbessern.
- [ ] Ducati-Messungen bei ordnungsgemäßem und abweichendem Ventilspiel an vergleichbaren Betriebspunkten gegenüberstellen.
- [ ] Eingebettete FFT und Merkmalsextraktion in C++ implementieren und mittels Benchmarks bewerten.
- [ ] Ein Anomalieerkennungsmodell mit unabhängigen Testsitzungen trainieren und evaluieren.
- [ ] Inferenz direkt auf dem Gerät sowie Diagnoseanzeige integrieren und deren Leistungsfähigkeit mittels Benchmarks bewerten.

## Projektumfang

Das System ist ein Forschungsprototyp zum Machbarkeitsnachweis. Es ist kein zertifiziertes Kfz-Diagnosegerät und ersetzt nicht die vorgeschriebenen mechanischen Ventilspielkontrollen. Für einen zuverlässigen kommerziellen Einsatz wäre eine wesentlich umfangreichere Validierung über verschiedene Motoren, Betriebsbedingungen, Sensorpositionen und Fehlerarten hinweg erforderlich.

## Referenzen

- [ESP-IDF 5.5: Build und `idf.py`](https://docs.espressif.com/projects/esp-idf/en/v5.5/esp32s3/api-guides/tools/idf-py.html)
- [ESP-IDF: Kontinuierlicher ADC](https://docs.espressif.com/projects/esp-idf/en/latest/esp32s3/api-reference/peripherals/adc/adc_continuous.html)
- [ESP-IDF: Einrichtung des ESP32-S3](https://docs.espressif.com/projects/esp-idf/en/v5.5/esp32s3/get-started/linux-macos-start-project.html)
- [MAFAULDA-Datensatz](https://www02.smt.ufrj.br/~offshore/mfs/page_01.html)
