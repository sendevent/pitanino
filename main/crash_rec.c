// The last crash, kept across the reset (see crash_rec.h). esp_panic_handler is wrapped
// at link time (main/CMakeLists.txt): the record is made first, then IDF's handler runs
// as usual (its report on the serial port, the reset).
#include <string.h>

#include "esp_attr.h"
#include "esp_cpu.h"
#include "esp_cpu_utils.h"
#include "esp_debug_helpers.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_private/panic_internal.h"
#include "esp_system.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "xtensa_context.h"

#include "crash_rec.h"

#define MAGIC   0x43525348u            // "CRSH"
#define BT_MAX  16

typedef struct {
    uint32_t magic;
    uint32_t pc, exccause, excvaddr;
    uint32_t bt[BT_MAX];
    uint8_t n_bt;
    uint32_t int_free, int_min;        // internal RAM free at the crash, lowest since boot
    char reason[64];
    char task[16];
} crash_t;

static RTC_NOINIT_ATTR crash_t s_crash;
static const char *TAG = "CRASH";

extern char *g_panic_abort_details;
void __real_esp_panic_handler(panic_info_t *info);

// Copies without the C library (the panic may have come from inside it)
static void copy(char *dst, size_t len, const char *src)
{
    size_t i = 0;
    if (src) {
        for (; i + 1 < len && src[i]; i++) dst[i] = src[i];
    }
    dst[i] = '\0';
}

void __wrap_esp_panic_handler(panic_info_t *info)
{
    s_crash.magic = 0;
    const XtExcFrame *f = (const XtExcFrame *)info->frame;
    s_crash.pc = f ? f->pc : 0;
    s_crash.exccause = f ? f->exccause : 0;
    s_crash.excvaddr = f ? f->excvaddr : 0;
    // abort() (a stack overflow, a failed assert...) says what in its details
    copy(s_crash.reason, sizeof(s_crash.reason),
         g_panic_abort_details ? g_panic_abort_details : info->reason);
    TaskHandle_t t = xTaskGetCurrentTaskHandleForCore(info->core);
    copy(s_crash.task, sizeof(s_crash.task), t ? pcTaskGetName(t) : "?");
    s_crash.int_free = heap_caps_get_free_size(MALLOC_CAP_INTERNAL);
    s_crash.int_min = heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL);
    s_crash.n_bt = 0;
    if (f) {
        esp_backtrace_frame_t fr = {.pc = f->pc, .sp = f->a1, .next_pc = f->a0, .exc_frame = f};
        s_crash.bt[s_crash.n_bt++] = esp_cpu_process_stack_pc(fr.pc);
        while (s_crash.n_bt < BT_MAX && fr.next_pc && esp_backtrace_get_next_frame(&fr)) {
            s_crash.bt[s_crash.n_bt++] = esp_cpu_process_stack_pc(fr.pc);
        }
    }
    s_crash.magic = MAGIC;
    __real_esp_panic_handler(info);
}

void crash_rec_report(void)
{
    esp_reset_reason_t why = esp_reset_reason();
    if (s_crash.magic != MAGIC || why == ESP_RST_POWERON || why == ESP_RST_BROWNOUT) {
        s_crash.magic = 0;                 // (power lost: RTC memory holds nothing useful)
        return;
    }
    s_crash.reason[sizeof(s_crash.reason) - 1] = '\0';
    s_crash.task[sizeof(s_crash.task) - 1] = '\0';
    if (s_crash.n_bt > BT_MAX) s_crash.n_bt = BT_MAX;
    ESP_LOGE(TAG, "last run crashed in task '%s': %s (PC 0x%08lx, EXCCAUSE %lu, EXCVADDR 0x%08lx)",
             s_crash.task, s_crash.reason, (unsigned long)s_crash.pc, (unsigned long)s_crash.exccause,
             (unsigned long)s_crash.excvaddr);
    char line[BT_MAX * 11 + 1];
    size_t o = 0;
    for (int i = 0; i < s_crash.n_bt; i++) {
        o += (size_t)snprintf(line + o, sizeof(line) - o, " 0x%08lx", (unsigned long)s_crash.bt[i]);
    }
    line[o] = '\0';
    ESP_LOGE(TAG, "backtrace:%s", line);
    ESP_LOGE(TAG, "internal RAM then: %lu bytes free, lowest %lu", (unsigned long)s_crash.int_free,
             (unsigned long)s_crash.int_min);
    s_crash.magic = 0;
}
