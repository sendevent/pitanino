// LVGL's memory (CONFIG_LV_USE_CUSTOM_MALLOC): objects, styles and layers in PSRAM, so the
// screens can't use up the internal RAM. With plain malloc everything under 16 KB went
// there (CONFIG_SPIRAM_MALLOC_ALWAYSINTERNAL); building the play screen left ~10 KB
// free and a Wi-Fi wake-up that needed some crashed the board (2026-11-21). The draw
// buffers stay internal (DMA to the display, gui.c). Internal RAM only when PSRAM is full.
#include <stdlib.h>

#include "esp_heap_caps.h"
#include "lvgl.h"

#define CAPS (MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT)

void lv_mem_init(void)
{
}

void lv_mem_deinit(void)
{
}

lv_mem_pool_t lv_mem_add_pool(void *mem, size_t bytes)
{
    LV_UNUSED(mem);
    LV_UNUSED(bytes);
    return NULL;                        // (not supported)
}

void lv_mem_remove_pool(lv_mem_pool_t pool)
{
    LV_UNUSED(pool);
}

void *lv_malloc_core(size_t size)
{
    void *p = heap_caps_malloc(size, CAPS);
    return p ? p : malloc(size);
}

void *lv_realloc_core(void *p, size_t new_size)
{
    if (new_size == 0) {                // (heap_caps_realloc would free it and return NULL)
        free(p);
        return NULL;
    }
    void *n = heap_caps_realloc(p, new_size, CAPS);   // on failure p stays as it was
    return n ? n : realloc(p, new_size);
}

void lv_free_core(void *p)
{
    free(p);                            // (any heap's block)
}

void lv_mem_monitor_core(lv_mem_monitor_t *mon_p)
{
    LV_UNUSED(mon_p);                   // (not supported)
}

lv_result_t lv_mem_test_core(void)
{
    return LV_RESULT_OK;
}
