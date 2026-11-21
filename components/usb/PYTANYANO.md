# Patched copy of the `espressif/usb` 1.6.1 component (USB Host library)

Since ESP-IDF v6 the USB Host library is no longer part of IDF; it is the registry
component `espressif/usb` (https://components.espressif.com/components/espressif/usb).
This is its 1.6.1 release unchanged except `src/enum.c` (search for
`PYTANYANO PATCH`):

1. `GET_SHORT_CONFIG_DESC` requests 9 bytes (the full config descriptor header)
   instead of 8. The M-Audio Keystation 49 MK3 (USB 1.1, bMaxPacketSize0 = 8)
   returns the 8 bytes but then NAKs the status stage forever, so enumeration
   hung. Linux and Windows ask for 9 bytes and never hit this.
2. `GET_SHORT_DEV_DESC` asks for 64 bytes like Linux (the device still returns
   one 8-byte packet). Harmless; kept because the working combination was tested
   with it.

Found with a usbmon capture of Linux enumerating the keyboard and a dump of the
ESP32-S3 OTG host channel registers while enumeration was stuck.
When updating, download the new `espressif/usb` release, replace this directory
with it and re-apply the patch (keep this file). Earlier the copy came from
ESP-IDF v5.5.1's `components/usb` (until 2026-11).
