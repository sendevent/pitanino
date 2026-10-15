#!/usr/bin/env python3
"""Reads /fs/midilog.txt (a MIDI_LOG build's log of the keyboard's raw USB-MIDI packets)
from a board in download mode (adapter off, laptop in the native "USB" port, BOOT + RST).

    pip install littlefs-python
    . ~/esp/esp-idf/export.sh
    python3 tools/read_midilog.py [/dev/ttyACM0] > midilog.txt   (also: each boot's reset reason, Wi-Fi events)

The storage partition (partitions.csv: 0xE20000, 0x1E0000) is read with esptool and
mounted with the firmware's LittleFS settings."""
import os, subprocess, sys, tempfile
import littlefs

OFFSET, SIZE = 0xE20000, 0x1E0000
port = sys.argv[1] if len(sys.argv) > 1 else "/dev/ttyACM0"
with tempfile.TemporaryDirectory() as d:
    img_path = os.path.join(d, "storage.bin")
    subprocess.run([sys.executable, "-m", "esptool", "--chip", "esp32s3", "-p", port, "-b", "460800",
                    "--before", "no_reset", "--after", "no_reset", "read_flash", hex(OFFSET), hex(SIZE), img_path],
                   check=True, stdout=sys.stderr)
    img = open(img_path, "rb").read()
fs = littlefs.LittleFS(block_size=4096, block_count=len(img) // 4096, read_size=128, prog_size=128,
                       cache_size=512, lookahead_size=128, name_max=255, mount=False)
fs.context.buffer = bytearray(img)
fs.mount()
with fs.open("/midilog.txt", "r") as f:
    sys.stdout.write(f.read())
