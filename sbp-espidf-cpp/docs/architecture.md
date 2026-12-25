# Softwarearchitektur (Entwurf des ESP-IDF-C++-Ports)

```mermaid
flowchart TB
  SPH[SPH0645 GPIO5/6/7] --> I2S[I2S RX + DMA · 32 kHz]
  PIEZO[SEN-VIB01 + sichere Analogaufbereitung · GPIO4] --> ADC[ADC1 Continuous + DMA · 8 kHz]
  I2S --> AT[AudioTask · Core 1]
  ADC --> VT[AdcTask · Core 1]
  AT --> AQ[AudioQueue · 16 Blöcke]
  VT --> VQ[VibrationQueue · 16 Blöcke]
  AQ --> UT[UsbTask · Core 0]
  VQ --> UT
  UT --> USB[Native USB Serial/JTAG · SBP1/SBV2/SBE2]
  USB --> PY[record_usb.py · WAV/CSV/JSON]
  TEM[BMP280/BME280] --> I2C[I2C GPIO8/9]
  OLED[SSD1306 OLED] --- I2C
  I2C --> APP[main.cpp · Temperatur/Anzeige]
```

**Hinweis:** Die Diagramm-Pfeile beschreiben die Software-Datenrichtung, nicht die
physische Verdrahtung. Die tatsächlichen Hardware-Taktquellen sind unabhängig.

Die Erfassung besitzt getrennte Queues, weil der USB-Transfer blockieren kann.
Bei Überläufen wird eine Messung ausdrücklich als potenziell unvollständig markiert.
