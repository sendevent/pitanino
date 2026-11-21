# Built-in demo songs: every file in assets/songs becomes a byte array in the firmware
# (g_builtin_songs in a generated builtin_songs.c, used by library.c). Skipped in IDF's
# early "requirements" pass, which runs this file in script mode.
set(SONGS_C "${CMAKE_CURRENT_BINARY_DIR}/builtin_songs.c")
if(NOT CMAKE_BUILD_EARLY_EXPANSION)
file(GLOB SONG_FILES CONFIGURE_DEPENDS "${CMAKE_CURRENT_LIST_DIR}/../assets/songs/*.abc"
                                       "${CMAKE_CURRENT_LIST_DIR}/../assets/songs/*.mid")
list(SORT SONG_FILES)
set(body "// Generated from assets/songs by main/CMakeLists.txt. Do not edit.\n#include <stddef.h>\n#include <stdint.h>\n\n")
set(table "")
set(i 0)
foreach(f ${SONG_FILES})
    get_filename_component(name "${f}" NAME)
    file(READ "${f}" hex HEX)
    string(REGEX REPLACE "([0-9a-f][0-9a-f])" "0x\\1," bytes "${hex}")
    string(LENGTH "${hex}" hexlen)
    math(EXPR len "${hexlen} / 2")
    string(APPEND body "static const uint8_t song_${i}[] = {${bytes}};\n")
    string(APPEND table "    {\"${name}\", song_${i}, ${len}},\n")
    math(EXPR i "${i} + 1")
endforeach()
string(APPEND body "\ntypedef struct { const char *name; const uint8_t *data; size_t len; } builtin_song_t;\n")
string(APPEND body "const builtin_song_t g_builtin_songs[] = {\n${table}    {0, 0, 0}\n};\nconst int g_builtin_song_count = ${i};\n")
file(WRITE "${SONGS_C}.new" "${body}")
execute_process(COMMAND ${CMAKE_COMMAND} -E copy_if_different "${SONGS_C}.new" "${SONGS_C}")
endif()

idf_component_register(
    SRCS "main.c" "usb_midi_host.c" "synth.c" "audio_out.c" "lcd.c" "touch.c" "net_log.c" "crash_rec.c" "bench.c" "midi_log.c" "diag.c"
         "piano.c" "library.c" "web.c" "web_page.c" "${SONGS_C}"
         "gui/gui.c" "gui/theme.c" "gui/widgets.c" "gui/glyphs.c" "gui/staff.c" "gui/roll.c" "gui/game.c"
         "gui/scr_home.c" "gui/scr_songs.c" "gui/scr_play.c" "gui/scr_summary.c" "gui/scr_settings.c" "gui/scr_add_songs.c"
         "gui/scr_touch_cal.c" "gui/scr_name.c" "gui/scr_beetles.c" "gui/scr_splash.c" "gui/scr_course.c" "gui/scr_who.c" "gui/dialogs.c" "gui/lv_mem_psram.c" "gui/runctl.c"
         "gui/fonts/pyt_montserrat_10.c" "gui/fonts/pyt_montserrat_12.c" "gui/fonts/pyt_montserrat_14.c"
         "gui/fonts/pyt_montserrat_16.c" "gui/fonts/pyt_montserrat_20.c"
    INCLUDE_DIRS "." "gui"
    PRIV_REQUIRES usb esp_driver_i2s esp_driver_spi esp_driver_gpio esp_adc
                 esp_wifi esp_netif esp_event nvs_flash lwip esp_http_server app_update esp_timer esp_partition esp_psram
                 music touch_cal i18n netutil pianobank usbmidi uiutil beetles course
    REQUIRES lvgl__lvgl joltwallet__littlefs
)
# crash_rec.c records a panic before IDF's handler reports it (and resets)
target_link_options(${COMPONENT_LIB} INTERFACE "-Wl,--wrap=esp_panic_handler")
# LVGL's allocator (gui/lv_mem_psram.c): only LVGL calls it, so the linker must be told to keep it
foreach(sym lv_mem_init lv_mem_deinit lv_mem_add_pool lv_mem_remove_pool lv_malloc_core lv_realloc_core
            lv_free_core lv_mem_monitor_core lv_mem_test_core)
    target_link_options(${COMPONENT_LIB} INTERFACE "-Wl,--undefined=${sym}")
endforeach()
