// Shared styles (see theme.h).

#include "theme.h"

lv_color_t theme_mode_color(int mode)
{
    switch (mode) {
    case 0: return COL_TEAL;
    case 1: return COL_BLUE;
    case 2: return COL_AMBER;
    default: return COL_PINK;
    }
}

lv_obj_t *theme_box(lv_obj_t *parent)
{
    lv_obj_t *o = lv_obj_create(parent);
    lv_obj_remove_style_all(o);
    lv_obj_remove_flag(o, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);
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
    lv_obj_set_style_outline_color(b, COL_BLUE, LV_STATE_FOCUSED);
    lv_obj_set_style_outline_width(b, 2, LV_STATE_FOCUSED);
    lv_obj_set_style_outline_pad(b, 1, LV_STATE_FOCUSED);
    lv_obj_set_style_bg_color(b, COL_CARD_HI, LV_STATE_PRESSED);
    lv_group_t *g = lv_group_get_default();
    if (g) lv_group_add_obj(g, b);
    return b;
}
