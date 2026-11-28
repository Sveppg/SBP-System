#!/bin/sh


source .venv/bin/activate
python tools/record_usb.py \
  --port /dev/ttyACM0 \
  --out data/test_aufnahme.wav \
  --rpm 2000 \
  --state too_large \
  --cylinder horizontal
# if you want to leave to env -> deactivatee
