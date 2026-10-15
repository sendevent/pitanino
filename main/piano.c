// Sample bank access for the sampled grand piano (see piano.h, tools/piano/convert.py).

#include <string.h>
#include "esp_log.h"
#include "esp_partition.h"

#include "piano.h"

static const char *TAG = "PIANO";

typedef struct __attribute__((packed)) {
    char magic[4];
    uint32_t version, sample_rate, n_zones, zones_off, data_off, data_bytes;
    uint8_t reserved[36];
} bank_header_t;

static const bank_header_t *s_hdr;
static const piano_zone_t *s_zones;
static const int16_t *s_data;

bool piano_init(void)
{
    const esp_partition_t *part = esp_partition_find_first(ESP_PARTITION_TYPE_DATA, 0x40, "piano");
    if (part == NULL) {
        ESP_LOGW(TAG, "no piano partition");
        return false;
    }
    const void *map;
    esp_partition_mmap_handle_t handle;
    if (esp_partition_mmap(part, 0, part->size, ESP_PARTITION_MMAP_DATA, &map, &handle) != ESP_OK) {
        ESP_LOGE(TAG, "mmap failed");
        return false;
    }
    const bank_header_t *h = map;
    // 64-bit sums: a corrupt header must not wrap around and pass the checks
    if (memcmp(h->magic, "PNO1", 4) != 0 || h->version != 1 || h->n_zones == 0 || h->n_zones > 4096 ||
        h->sample_rate < 8000 || h->sample_rate > 96000 ||
        (uint64_t)h->zones_off + (uint64_t)h->n_zones * sizeof(piano_zone_t) > part->size ||
        (uint64_t)h->data_off + h->data_bytes > part->size || (h->data_off & 1)) {
        ESP_LOGW(TAG, "no valid sample bank flashed");
        esp_partition_munmap(handle);
        return false;
    }
    const piano_zone_t *zones = (const piano_zone_t *)((const uint8_t *)map + h->zones_off);
    uint32_t n_samples = h->data_bytes / 2;
    for (uint32_t i = 0; i < h->n_zones; i++) {
        // The player reads data[pos - 1 .. pos + 2] with start + 1 <= pos < loop_end
        const piano_zone_t *z = &zones[i];
        if ((uint64_t)z->start + 1 > z->loop_start || z->loop_start >= z->loop_end ||
            (uint64_t)z->loop_end + 3 >= n_samples || z->decay_tau <= 0.0f || z->lo_note > z->hi_note ||
            z->lo_vel > z->hi_vel) {
            ESP_LOGW(TAG, "sample bank zone %lu is invalid", i);
            esp_partition_munmap(handle);
            return false;
        }
    }
    s_hdr = h;
    s_zones = zones;
    s_data = (const int16_t *)((const uint8_t *)map + h->data_off);
    ESP_LOGI(TAG, "bank: %lu zones, %lu Hz, %lu KB of samples", h->n_zones, h->sample_rate,
             h->data_bytes / 1024);
    return true;
}

bool piano_available(void) { return s_hdr != NULL; }
int piano_sample_rate(void) { return s_hdr ? (int)s_hdr->sample_rate : 0; }
const int16_t *piano_data(void) { return s_data; }

const piano_zone_t *piano_find_zone(uint8_t note, uint8_t vel)
{
    if (!s_hdr) return NULL;
    if (vel == 0) vel = 1;
    for (uint32_t i = 0; i < s_hdr->n_zones; i++) {
        const piano_zone_t *z = &s_zones[i];
        if (note >= z->lo_note && note <= z->hi_note && vel >= z->lo_vel && vel <= z->hi_vel) return z;
    }
    return NULL;
}
