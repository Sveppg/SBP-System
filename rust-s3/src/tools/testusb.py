
import serial
import time

PORT = "/dev/ttyACM0"

ser = serial.Serial(
    port=None,
    baudrate=115200,
    timeout=0.2
)

ser.dtr = True
ser.rts = False
ser.port = PORT
ser.open()

print("USB verbunden")

# Dem ESP32 Zeit zum Booten geben.
time.sleep(2)

# Alte Bootloader-Ausgaben verwerfen.
ser.reset_input_buffer()

received = bytearray()

for attempt in range(5):
    print(f"Sende S: Versuch {attempt + 1}")

    ser.write(b"S")
    ser.flush()

    # Eine Sekunde lang alle Daten einlesen.
    end = time.monotonic() + 1.0

    while time.monotonic() < end:
        data = ser.read(256)

        if data:
            received.extend(data)

        if b"SBP-USB-OK" in received:
            print("ESP32 hat geantwortet!")
            print("USB-Kommunikation funktioniert.")
            ser.close()
            raise SystemExit(0)

    print(f"Bisher empfangen: {len(received)} Bytes")

print("Keine Antwort der Rust-Anwendung.")
print("Letzte Daten:")
print(repr(received[-300:]))

ser.close()

