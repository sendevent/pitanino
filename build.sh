#!/bin/bash
# Pytanyano build helper.
#
#   ./build.sh build [main|spare]   build firmware (main board or spare test bench)
#   ./build.sh test                 run the host unit tests
#   ./build.sh flash-usb [main|spare] [--with-piano]
#                                   flash through the native "USB" port in download mode
#                                   (hold BOOT, tap RST first; main board: adapter OFF)
#   ./build.sh ota <ip> [main|spare]   install over Wi-Fi (board must run Wi-Fi firmware)
#   ./build.sh log <ip>             follow the Wi-Fi log
#   ./build.sh selftest             build and flash the hardware self-test (tools/selftest)
#                                   through the native "USB" port in download mode; its log
#                                   comes out of the same port after RST
#   ./build.sh selftest-log         read back the self-test's own log from flash (all runs,
#                                   also those on the adapter alone), in download mode
set -e
cd "$(dirname "$0")"

# Options may appear anywhere: --with-piano; the rest are positional arguments
WITH_PIANO=0
ARGS=()
for a in "$@"; do
    if [ "$a" = "--with-piano" ]; then WITH_PIANO=1; else ARGS+=("$a"); fi
done
set -- "${ARGS[@]}"

# Token for firmware upload over Wi-Fi (CONFIG_PYT_OTA_TOKEN in sdkconfig.secrets)
ota_token() {
    sed -n 's/^CONFIG_PYT_OTA_TOKEN="\(.*\)"/\1/p' sdkconfig.secrets 2>/dev/null
}

target() {   # main -> build/ + sdkconfig, spare -> build-spare/ + sdkconfig.spare
    if [ "${1:-main}" = "spare" ]; then
        local defaults="sdkconfig.defaults;sdkconfig.defaults.spare"
        [ -f sdkconfig.secrets ] && defaults="$defaults;sdkconfig.secrets"
        IDF_ARGS=(-B build-spare -D SDKCONFIG=sdkconfig.spare "-D" "SDKCONFIG_DEFAULTS=$defaults")
        BUILD_DIR=build-spare
    else
        IDF_ARGS=()
        BUILD_DIR=build
    fi
}

need_idf() {
    if [ -z "$IDF_PATH" ]; then
        echo "ESP-IDF not set up: run  . ~/esp/esp-idf/export.sh" >&2
        exit 1
    fi
}

case "${1:-build}" in
    build)
        need_idf; target "$2"
        idf.py "${IDF_ARGS[@]}" build
        ;;
    test)
        make -C test/host
        ;;
    flash-usb)
        need_idf; target "$2"
        PORT="${PORT:-/dev/ttyACM0}"
        extra=()
        if [ "$WITH_PIANO" = 1 ]; then
            [ -f assets/out/piano.bin ] || { echo "assets/out/piano.bin missing (tools/piano/convert.py)" >&2; exit 1; }
            extra=(0x420000 ../assets/out/piano.bin)
        fi
        (cd "$BUILD_DIR" && python -m esptool --chip esp32s3 -p "$PORT" -b 460800 \
            --before no_reset --after no_reset write_flash "@flash_args" "${extra[@]}")
        echo "Done. Main board: unplug the laptop before switching the adapter on."
        ;;
    ota)
        [ -n "$2" ] || { echo "usage: $0 ota <ip> [main|spare]" >&2; exit 1; }
        target "$3"
        curl --fail -sS -m 120 -H "X-Pyt-Token: $(ota_token)" \
            --data-binary @"$BUILD_DIR/pytanyano.bin" "http://$2:8080/ota"
        ;;
    log)
        [ -n "$2" ] || { echo "usage: $0 log <ip>" >&2; exit 1; }
        python3 tools/netlog.py "$2"
        ;;
    selftest)
        need_idf
        PORT="${PORT:-/dev/ttyACM0}"
        (cd tools/selftest && idf.py build && cd build && python -m esptool --chip esp32s3 -p "$PORT" \
            -b 460800 --before no_reset --after no_reset write_flash "@flash_args")
        echo "Done. Tap RST to start the self-test; reflash the instrument with flash-usb afterwards."
        ;;
    selftest-log)
        # The runs' log the self-test keeps in flash (start of ota_1), read in download mode
        need_idf
        PORT="${PORT:-/dev/ttyACM0}"
        out="tools/selftest/build/selftest-log.bin"
        python -m esptool --chip esp32s3 -p "$PORT" -b 460800 --before no_reset --after no_reset \
            read_flash 0x220000 0x40000 "$out"
        python3 -c "import sys; d=open(sys.argv[1],'rb').read(); e=d.find(b'\xff'); \
sys.stdout.write(d[:e if e >= 0 else len(d)].decode('utf-8','replace'))" "$out"
        ;;
    *)
        sed -n '2,15p' "$0"
        ;;
esac
