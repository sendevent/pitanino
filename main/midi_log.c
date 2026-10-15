// A diagnostic (MIDI_LOG builds only): every USB-MIDI packet the keyboard sends, raw,
// into /fs/midilog.txt, from boot on. Each boot adds to it after a "boot" line (a boot
// on the laptop's cable must not wipe the run before it is read). Read it with the board in
// download mode: tools/read_midilog.py. The USB task only puts packets in a ring; a
// small task writes them out.
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/semphr.h"
#include "esp_log.h"
#include "esp_timer.h"

#include "midi_log.h"

#if MIDI_LOG

#define LOG_FILE  "/fs/midilog.txt"
#define RING      1024
#define MAX_BYTES (256 * 1024)          // the file stops growing here (the storage is shared)

typedef struct {
    uint32_t ms;
    uint8_t p[4];
} entry_t;

static entry_t s_ring[RING];
static volatile uint32_t s_head, s_tail, s_lost;
static portMUX_TYPE s_lock = portMUX_INITIALIZER_UNLOCKED;
static char s_note[RING][48];           // text events (connect, disconnect) by ring slot

static void push(const uint8_t *p, const char *note)
{
    taskENTER_CRITICAL(&s_lock);
    if (s_head - s_tail >= RING) {
        s_lost++;
    } else {
        entry_t *e = &s_ring[s_head % RING];
        e->ms = (uint32_t)(esp_timer_get_time() / 1000);
        if (p) memcpy(e->p, p, 4);
        else memset(e->p, 0, 4);
        if (note) strlcpy(s_note[s_head % RING], note, sizeof(s_note[0]));
        else s_note[s_head % RING][0] = '\0';
        s_head++;
    }
    taskEXIT_CRITICAL(&s_lock);
}

void midi_log_packet(const uint8_t *p)
{
    push(p, NULL);
}

void midi_log_note(const char *text)
{
    push(NULL, text);
}

uint32_t midi_log_count(void)
{
    return s_head;
}

static FILE *s_file;
static long s_size;
static SemaphoreHandle_t s_mx;           // the file between the writer and midi_log_sync

static void writer(void *arg)
{
    FILE *f = s_file;
    long size = s_size;
    uint32_t lost_seen = 0;
    for (;;) {
        vTaskDelay(pdMS_TO_TICKS(500));
        xSemaphoreTake(s_mx, portMAX_DELAY);
        size = s_size;
        bool wrote = false;
        while (s_tail != s_head && size < MAX_BYTES) {
            entry_t e = s_ring[s_tail % RING];
            char note[48];
            strlcpy(note, s_note[s_tail % RING], sizeof(note));
            s_tail++;
            int n = note[0] ? fprintf(f, "%8lu  # %s\n", (unsigned long)e.ms, note)
                            : fprintf(f, "%8lu  %02X  %02X %02X %02X\n", (unsigned long)e.ms, e.p[0], e.p[1], e.p[2], e.p[3]);
            if (n > 0) size += n;
            wrote = true;
        }
        if (s_lost != lost_seen) {
            lost_seen = s_lost;
            size += fprintf(f, "# lost so far: %lu\n", (unsigned long)lost_seen);
            wrote = true;
        }
        if (wrote) {
            fflush(f);
            fsync(fileno(f));
        }
        s_size = size;
        xSemaphoreGive(s_mx);
    }
}

void midi_log_sync(const char *text)
{
    if (!s_file) return;
    xSemaphoreTake(s_mx, portMAX_DELAY);
    int n = fprintf(s_file, "%8lu  # %s\n", (unsigned long)(esp_timer_get_time() / 1000), text);
    fflush(s_file);
    fsync(fileno(s_file));                  // in flash now: a reset right after keeps it
    if (n > 0) s_size += n;
    xSemaphoreGive(s_mx);
}

void midi_log_start(const char *boot_note)
{
    // Opened to add (never cleared); this boot's line is in flash before anything that
    // could reset the board (Wi-Fi's start) runs
    FILE *f = fopen(LOG_FILE, "a");
    if (!f) {
        ESP_LOGE("MIDILOG", "can't open " LOG_FILE);
        return;
    }
    fseek(f, 0, SEEK_END);
    if (ftell(f) == 0) fprintf(f, "# ms  cable/CIN  status d1 d2   (raw USB-MIDI packets)\n");
    fprintf(f, "%8lu  # boot, %s\n", (unsigned long)(esp_timer_get_time() / 1000), boot_note ? boot_note : "");
    fflush(f);
    fsync(fileno(f));
    s_mx = xSemaphoreCreateMutex();
    s_file = f;
    s_size = ftell(f);
    xTaskCreatePinnedToCore(writer, "midilog", 4096, NULL, 2, NULL, 0);
}

#endif
