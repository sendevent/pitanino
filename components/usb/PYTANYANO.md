# Patched copy of the ESP-IDF v5.5.1 `usb` component

Overrides the IDF component of the same name. Only `enum.c` differs (search for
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
When updating ESP-IDF, re-copy the component and re-apply the patch.
