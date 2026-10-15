// Shared styles (see theme.h).

#include <string.h>

#include "theme.h"

lv_color_t theme_mode_color(int mode)
{
    switch (mode) {
    case 0: return COL_TEAL;
    case 1: return COL_SKY;
    case 2: return COL_SUN;
    default: return COL_PINK;
    }
}

lv_color_t theme_note_color(int pitch)
{
    //                                 C        C#       D        D#       E        F
    static const uint32_t pc_col[12] = {0xFF6B6B, 0xFF6B6B, 0xFFA94D, 0xFFA94D, 0xFFD43B, 0x69DB7C,
    //                                 F#       G        G#       A        A#       B
                                        0x69DB7C, 0x4DABF7, 0x4DABF7, 0x9775FA, 0x9775FA, 0xF783AC};
    return lv_color_hex(pc_col[((pitch % 12) + 12) % 12]);
}

const char *theme_note_letter(int pitch)
{
    static const char *const names[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
    return names[((pitch % 12) + 12) % 12];
}

lv_obj_t *theme_box(lv_obj_t *parent)
{
    lv_obj_t *o = lv_obj_create(parent);
    lv_obj_remove_style_all(o);
    lv_obj_remove_flag(o, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);
    return o;
}

lv_obj_t *theme_rect(lv_obj_t *parent, int x, int y, int w, int h, lv_color_t c, int radius)
{
    lv_obj_t *o = theme_box(parent);
    lv_obj_set_pos(o, x, y);
    lv_obj_set_size(o, w, h);
    lv_obj_set_style_bg_color(o, c, 0);
    lv_obj_set_style_bg_opa(o, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(o, radius, 0);
    return o;
}

lv_obj_t *theme_label(lv_obj_t *parent, const lv_font_t *font, lv_color_t color, const char *text)
{
    lv_obj_t *l = lv_label_create(parent);
    lv_obj_set_style_text_font(l, font, 0);
    lv_obj_set_style_text_color(l, color, 0);
    lv_label_set_text(l, text ? text : "");
    return l;
}

lv_obj_t *theme_button(lv_obj_t *parent, lv_color_t bg)
{
    lv_obj_t *b = lv_obj_create(parent);
    lv_obj_remove_style_all(b);
    lv_obj_add_flag(b, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_remove_flag(b, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_bg_color(b, bg, 0);
    lv_obj_set_style_bg_opa(b, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(b, 10, 0);
    lv_obj_set_style_outline_color(b, COL_SUN, LV_STATE_FOCUSED);
    lv_obj_set_style_outline_width(b, 2, LV_STATE_FOCUSED);
    lv_obj_set_style_outline_pad(b, 2, LV_STATE_FOCUSED);
    lv_obj_set_style_bg_color(b, COL_SURFACE2, LV_STATE_PRESSED);
    lv_group_t *g = lv_group_get_default();
    if (g) lv_group_add_obj(g, b);
    return b;
}

void theme_set_text(lv_obj_t *l, const char *t)
{
    if (l && strcmp(lv_label_get_text(l), t) != 0) lv_label_set_text(l, t);
}

void theme_set_color(lv_obj_t *o, lv_color_t c)
{
    if (o && !lv_color_eq(lv_obj_get_style_bg_color(o, 0), c)) lv_obj_set_style_bg_color(o, c, 0);
}

void theme_set_text_color(lv_obj_t *o, lv_color_t c)
{
    if (o && !lv_color_eq(lv_obj_get_style_text_color(o, 0), c)) lv_obj_set_style_text_color(o, c, 0);
}
