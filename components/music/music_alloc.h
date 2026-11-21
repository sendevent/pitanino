// Memory for songs, parser state and practice runs: PSRAM on the board (internal RAM is
// scarce: a 1000-note song and its run would take ~24 KB of it), internal RAM only when
// PSRAM is full; the C library's heap in the host tests. Free with free().
#pragma once

#include <stddef.h>
#include <stdlib.h>

#ifdef ESP_PLATFORM
#include "esp_heap_caps.h"

#define MUSIC_CAPS (MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT)

static inline void *music_malloc(size_t size)
{
    void *p = heap_caps_malloc(size, MUSIC_CAPS);
    return p ? p : malloc(size);
}

static inline void *music_calloc(size_t n, size_t size)
{
    void *p = heap_caps_calloc(n, size, MUSIC_CAPS);
    return p ? p : calloc(n, size);
}

// realloc(p, 0) is never used here; on failure p stays valid, as with realloc
static inline void *music_realloc(void *p, size_t size)
{
    void *q = heap_caps_realloc(p, size, MUSIC_CAPS);
    return q ? q : realloc(p, size);
}
#else
#define music_malloc  malloc
#define music_calloc  calloc
#define music_realloc realloc
#endif
