import json

with open("data/run01.json") as f:
    data = json.load(f)

print("Audiopakete:", data.get("audio_blocks"))
print("Fehlende Audioblöcke:", data.get("audio_missing_blocks"))
print("Prüfsummenfehler:", data.get("bad_checksums"))
print("Firmware-Ende empfangen:", data.get("firmware_end_received"))

stats = data.get("firmware_stats") or {}

print("I2S-Fehler:", stats.get("i2s_errors"))
print("Audio-Queue-Drops:", stats.get("audio_queue_drops"))
print("ADC-Fehler:", stats.get("adc_errors"))
print("Vibrations-Queue-Drops:", stats.get("vibration_queue_drops"))
