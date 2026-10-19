// Who's playing: the player profiles (library.h), each with its own course place,
// Beetles progress, bests and week. Shown after the start-up check when more than one
// has a name, from Home's status bar (the player's initial) and by the course. A new
// player is named on the name screen. Then on to g_gui.who_next.

#include <stdio.h>
#include <string.h>

#include "course.h"
#include "library.h"
#include "gui_internal.h"
#include "theme.h"
#include "widgets.h"

static void picked(lv_event_t *e)
{
    library_set_profile((int)(intptr_t)lv_event_get_user_data(e));
    gui_show(g_gui.who_next);
}

static void new_clicked(lv_event_t *e)
{
    g_gui.name_for_learner = true;
    gui_show(SCR_NAME);
}

static void back_clicked(lv_event_t *e)
{
    gui_show(SCR_HOME);
}

// A row: the initial in a disc, the name, where they are in the course
static lv_obj_t *row(lv_obj_t *parent, const char *disc, lv_color_t disc_col, const char *title, lv_color_t col,
                     const char *note)
{
    lv_obj_t *r = theme_button(parent, COL_SURFACE);
    lv_obj_set_size(r, 304, 38);
    lv_obj_t *d = theme_rect(r, 6, 5, 28, 28, disc_col, LV_RADIUS_CIRCLE);
    lv_obj_center(theme_label(d, FONT_14, COL_BG, disc));
    lv_obj_t *t = theme_label(r, FONT_16, col, title);
    lv_obj_set_size(t, 170, 20);
    lv_label_set_long_mode(t, LV_LABEL_LONG_DOT);
    lv_obj_align(t, LV_ALIGN_LEFT_MID, 46, 0);
    if (note) lv_obj_align(theme_label(r, FONT_12, COL_DIM, note), LV_ALIGN_RIGHT_MID, -10, 0);
    return r;
}

// A name's first letter (one UTF-8 character)
void who_initial(const char *name, char out[5])
{
    memset(out, 0, 5);
    size_t n = (unsigned char)name[0] >= 0xF0 ? 4 : (unsigned char)name[0] >= 0xE0 ? 3 : (unsigned char)name[0] >= 0xC0 ? 2 : 1;
    if (name[0]) memcpy(out, name, n);
}

static void create(lv_obj_t *scr)
{
    lv_obj_t *back;
    header_create(scr, tr(S_WHO_PLAYS), back_clicked, &back);
    lv_obj_t *box = theme_box(scr);
    lv_obj_set_pos(box, 0, 32);
    lv_obj_set_size(box, 320, 208);
    lv_obj_set_flex_flow(box, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(box, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_row(box, 5, 0);
    lv_obj_set_style_pad_top(box, 4, 0);
    lv_obj_add_flag(box, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_scroll_dir(box, LV_DIR_VER);
    const lv_color_t cols[LIBRARY_LEARNERS] = {COL_SKY, COL_SUN, COL_LILAC, COL_CORAL};
    const library_course_t *c = library_course();
    lv_obj_t *focus = NULL;
    for (int i = 0; i < LIBRARY_LEARNERS; i++) {
        if (!c->l[i].name[0]) continue;
        char initial[5], note[32];
        who_initial(c->l[i].name, initial);
        int next = c->l[i].lessons_done < cs_lesson_count() ? c->l[i].lessons_done + 1 : cs_lesson_count();
        snprintf(note, sizeof(note), tr(S_CO_LESSON_N), next);
        lv_obj_t *r = row(box, initial, cols[i], c->l[i].name, COL_TEXT, note);
        lv_obj_add_event_cb(r, picked, LV_EVENT_CLICKED, (void *)(intptr_t)i);
        if (i == library_profile() || !focus) focus = r;
    }
    if (library_profile_count() < LIBRARY_LEARNERS) {
        lv_obj_t *add = row(box, LV_SYMBOL_PLUS, COL_TEAL, tr(S_WHO_NEW), COL_TEAL, NULL);
        lv_obj_add_event_cb(add, new_clicked, LV_EVENT_CLICKED, NULL);
        if (!focus) focus = add;
    }
    if (focus) lv_group_focus_obj(focus);
}

const gui_screen_t scr_who = {.create = create};
