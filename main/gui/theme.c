// Shared styles (see theme.h).

#include <string.h>

#include "theme.h"
#include "library.h"
#include "notation.h"
#include "synth.h"

lv_color_t theme_mode_color(int mode)
{
    switch (mode) {
    case 0: return COL_TEAL;
    case 1: return COL_SKY;
    case 2: return COL_SUN;
    case 4: return COL_LILAC;            // Beetles
    case 5: return COL_CORAL;            // the course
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

bool theme_solfege(void)
{
    uint8_t m = library_note_names();
    return m == LIBRARY_NOTES_SOLFEGE || (m == LIBRARY_NOTES_AUTO && i18n_lang() == LANG_RU);
}

const char *theme_note_letter(int pitch)
{
    return i18n_pc_name(pitch, theme_solfege(), true);
}

void theme_note_name(uint8_t pitch, int8_t key_fifths, bool with_octave, bool short_form, char *out, size_t len)
{
    char spelled[8];
    notation_name(pitch, key_fifths, spelled, sizeof(spelled));
    i18n_note_name(spelled, theme_solfege(), with_octave, short_form, out, len);
}

const char *theme_mode_caps(int mode)
{
    static const i18n_str_t ids[5] = {S_MODE_FREE_CAPS, S_MODE_FOLLOW_CAPS, S_MODE_TRAIN_CAPS, S_MODE_GAME_CAPS,
                                      S_MODE_BEETLES_CAPS};
    return tr(ids[(unsigned)mode < 5 ? mode : 0]);
}

const char *theme_patch_name(int idx)
{
    static const i18n_str_t ids[] = {S_PATCH_GRAND, S_PATCH_FM_PIANO, S_PATCH_ORGAN, S_PATCH_BELLS,
                                     S_PATCH_FLUTE, S_PATCH_CHIP, S_PATCH_STRINGS};
    int id = synth_patch_id(idx);   // the available list skips the piano without its samples
    if (id >= 0 && id < (int)(sizeof(ids) / sizeof(ids[0]))) return tr(ids[id]);
    return synth_patch_name(idx);
}

const char *theme_mode_name(int mode)
{
    static const i18n_str_t ids[5] = {S_MODE_FREE, S_MODE_FOLLOW, S_MODE_TRAIN, S_MODE_GAME, S_MODE_BEETLES};
    return tr(ids[(unsigned)mode < 5 ? mode : 0]);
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
