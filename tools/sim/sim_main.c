// Renders screens on the host: LVGL into memory, PPM files (ppm2png.py makes PNGs)
#include <stdio.h>
#include "lvgl.h"
#include "app_state.h"
#include "i18n.h"
#include "theme.h"
#include "sim.h"

static uint16_t s_fb[320 * 240];
static lv_display_t *s_disp;

static uint32_t tick_cb(void) { return sim_now_ms; }

static void flush_cb(lv_display_t *d, const lv_area_t *a, uint8_t *px)
{
    const uint16_t *p = (const uint16_t *)px;
    for (int y = a->y1; y <= a->y2; y++) {
        for (int x = a->x1; x <= a->x2; x++) s_fb[y * 320 + x] = *p++;
    }
    lv_display_flush_ready(d);
}

void sim_shot(const char *name)
{
    lv_obj_invalidate(lv_screen_active());
    lv_refr_now(s_disp);
    char path[64];
    snprintf(path, sizeof(path), "%s.ppm", name);
    FILE *f = fopen(path, "wb");
    if (!f) return;
    fprintf(f, "P6\n320 240\n255\n");
    for (int i = 0; i < 320 * 240; i++) {
        uint16_t c = s_fb[i];
        uint8_t rgb[3] = {(uint8_t)((c >> 11) << 3), (uint8_t)(((c >> 5) & 63) << 2), (uint8_t)((c & 31) << 3)};
        fwrite(rgb, 1, 3, f);
    }
    fclose(f);
}

int main(void)
{
    lv_init();
    lv_tick_set_cb(tick_cb);
    s_disp = lv_display_create(320, 240);
    static uint8_t buf[320 * 240 * 2];
    lv_display_set_buffers(s_disp, buf, NULL, sizeof(buf), LV_DISPLAY_RENDER_MODE_FULL);
    lv_display_set_flush_cb(s_disp, flush_cb);
    lv_group_set_default(lv_group_create());
    g_state.usb_state = USB_STATE_CONNECTED;
    lv_obj_set_style_bg_color(lv_screen_active(), COL_BG, 0);
    sim_now_ms = 1000;
    static const struct { i18n_lang_t lang; const char *tag; } langs[] = {{LANG_EN, "en"}, {LANG_RU, "ru"}, {LANG_ME, "me"}};
    for (int i = 0; i < 3; i++) {
        i18n_set_lang(langs[i].lang);
        sim_home(langs[i].tag);
        sim_songs(langs[i].tag);
        sim_beetles(langs[i].tag);
        sim_splash(langs[i].tag);
        sim_settings(langs[i].tag);
        sim_course(langs[i].tag);
        sim_fonts(langs[i].tag);
        sim_who(langs[i].tag);
    }
    return 0;
}
