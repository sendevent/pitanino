# USB-MIDI parsing of device data; also built on the host for unit tests (test/host).
idf_component_register(
    SRCS "usbmidi.c"
    INCLUDE_DIRS "include"
)
