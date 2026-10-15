// Add songs: how to upload from a phone or computer (QR code of the web page), and
// how much room is left.

#include <stdio.h>
#include <string.h>

#include "app_state.h"
#include "library.h"
#include "gui_internal.h"
#include "theme.h"
#include "views.h"
#include "widgets.h"

static void back_clicked(lv_event_t *e)
{
    gui_show(SCR_SONGS);
}

static void step(lv_obj_t *parent, int y, int n, const char *title, const char *sub, lv_color_t sub_color,
                 const lv_font_t *sub_font)
{
    lv_obj_t *d = theme_rect(parent, 124, y + 1, 20, 20, COL_SKY, LV_RADIUS_CIRCLE);
    char num[4];
    snprintf(num, sizeof(num), "%d", n);
    lv_obj_center(theme_label(d, FONT_12, COL_BG, num));
    lv_obj_t *t = theme_label(parent, FONT_12, COL_TEXT, title);
    lv_obj_set_pos(t, 150, y);
    lv_obj_set_width(t, 166);
    lv_label_set_long_mode(t, LV_LABEL_LONG_DOT);
    lv_obj_t *s = theme_label(parent, sub_font, sub_color, sub);
    lv_obj_set_pos(s, 150, y + 15);
    lv_obj_set_width(s, 166);
    lv_label_set_long_mode(s, LV_LABEL_LONG_DOT);
}

static void create(lv_obj_t *scr)
{
    lv_obj_t *hdr = header_create(scr, tr(S_ADD_SONGS), back_clicked, NULL);
    const char *ssid = g_state.wifi_ssid;
    bool up = g_state.wifi_state == WIFI_STATE_UP;
    lv_obj_t *net = theme_label(hdr, FONT_12, COL_DIM, ssid[0] ? ssid : tr(S_NO_WIFI_SET));
    lv_obj_set_width(net, LV_MIN(view_text_width(lv_label_get_text(net), FONT_12) + 2, 110));
    lv_label_set_long_mode(net, LV_LABEL_LONG_DOT);     // a long network name stays off the title
    lv_obj_align(net, LV_ALIGN_RIGHT_MID, -8, 0);
    lv_obj_t *wi = theme_label(hdr, FONT_12, wifi_color(), LV_SYMBOL_WIFI);
    lv_obj_align_to(wi, net, LV_ALIGN_OUT_LEFT_MID, -6, 0);

    // QR code of the page on paper (dark modules on light, like any printed code)
    lv_obj_t *card = theme_rect(scr, 12, 36, 100, 100, COL_PAPER, 8);
    char url[40];
    snprintf(url, sizeof(url), "http://%s/", g_state.wifi_ip);
    if (up) {
        lv_obj_t *qr = lv_qrcode_create(card);
        lv_qrcode_set_size(qr, 84);
        lv_qrcode_set_dark_color(qr, COL_INK);
        lv_qrcode_set_light_color(qr, COL_PAPER);
        lv_qrcode_update(qr, url, strlen(url));
        lv_obj_center(qr);
    } else {
        lv_obj_t *l = theme_label(card, FONT_12, COL_INK, "");
        lv_label_set_text_fmt(l, LV_SYMBOL_WIFI "\n%s", tr(S_WIFI_IS_OFF));
        lv_obj_set_style_text_align(l, LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_center(l);
    }

    step(scr, 38, 1, tr(S_SAME_WIFI), ssid[0] ? ssid : tr(S_SET_IN_SETTINGS), COL_DIM, FONT_10);
    step(scr, 72, 2, tr(S_SCAN_OR_OPEN), up ? g_state.wifi_ip : "-", COL_SKY, FONT_14);
    step(scr, 108, 3, tr(S_DROP_FILES), tr(S_SHOW_UP_IN_SONGS), COL_DIM, FONT_10);

    // Storage
    size_t total, used;
    bool fs = library_storage_info(&total, &used);
    char buf[64];
    snprintf(buf, sizeof(buf), trn(S_N_SONGS_ON_DEVICE, library_count()), (long)library_count());
    lv_obj_set_pos(theme_label(scr, FONT_10, COL_DIM, buf), 12, 146);
    if (fs) snprintf(buf, sizeof(buf), tr(S_MB_FREE), (double)(total - used) / (1024.0 * 1024.0));
    else snprintf(buf, sizeof(buf), "%s", tr(S_NO_STORAGE));
    lv_obj_t *fl = theme_label(scr, FONT_10, COL_DIM, buf);
    lv_obj_align(fl, LV_ALIGN_TOP_RIGHT, -12, 146);
    theme_rect(scr, 12, 162, 296, 5, COL_LINE, 3);
    if (fs && total) {
        int w = (int)((uint64_t)296 * used / total);
        if (w < 5) w = 5;
        theme_rect(scr, 12, 162, w, 5, COL_SKY, 3);
    }

    lv_obj_t *btn = theme_button(scr, COL_TEAL);
    lv_obj_set_pos(btn, 10, 186);
    lv_obj_set_size(btn, 300, 40);
    lv_obj_set_style_radius(btn, 20, 0);
    lv_obj_t *bt = theme_label(btn, FONT_16, COL_BG, "");
    lv_label_set_text_fmt(bt, LV_SYMBOL_LIST "  %s", tr(S_BACK_TO_SONGS));
    lv_obj_center(bt);
    lv_obj_add_event_cb(btn, back_clicked, LV_EVENT_CLICKED, NULL);
    lv_group_focus_obj(btn);
}

static bool key(uint32_t k)
{
    if (k != LV_KEY_ESC) return false;
    gui_show(SCR_SONGS);
    return true;
}

const gui_screen_t scr_add_songs = {.create = create, .key = key};
