// Sample bank access for the sampled grand piano (see piano.h, tools/piano/convert.py).

#include <string.h>
#include "esp_log.h"
#include "esp_partition.h"

#include "piano.h"

static const char *TAG = "PIANO";

static uint32_t s_n_zones, s_rate;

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
    if (!piano_bank_validate(map, part->size, &s_zones, &s_data, &s_n_zones, &s_rate)) {
        ESP_LOGW(TAG, "no valid sample bank flashed");
        esp_partition_munmap(handle);
        s_zones = NULL;
        s_data = NULL;
        return false;
    }
    ESP_LOGI(TAG, "bank: %lu zones, %lu Hz", (unsigned long)s_n_zones, (unsigned long)s_rate);
    return true;
}

bool piano_available(void) { return s_zones != NULL; }
int piano_sample_rate(void) { return s_zones ? (int)s_rate : 0; }
const int16_t *piano_data(void) { return s_data; }

const piano_zone_t *piano_find_zone(uint8_t note, uint8_t vel)
{
    if (!s_zones) return NULL;
    if (vel == 0) vel = 1;
    for (uint32_t i = 0; i < s_n_zones; i++) {
        const piano_zone_t *z = &s_zones[i];
        if (note >= z->lo_note && note <= z->hi_note && vel >= z->lo_vel && vel <= z->hi_vel) return z;
    }
    return NULL;
}
