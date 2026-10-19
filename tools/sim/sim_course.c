// The course: who's learning, the map, a lesson's page and tasks, the end
#include <string.h>
#include "sim.h"
#include "../../main/gui/scr_course.c"

QueueHandle_t g_midi_queue;

static void shot(const char *tag, const char *name)
{
    char n[64];
    snprintf(n, sizeof(n), "%s_course_%s", tag, name);
    lv_timer_handler();
    sim_shot(n);
}

void sim_course(const char *tag)
{
    lv_obj_clean(lv_screen_active());
    lv_obj_set_style_text_font(lv_screen_active(), FONT_12, 0);
    s_scr = lv_screen_active();
    show_who();
    shot(tag, "1_who");
    s_learner = 0;
    show_map();
    shot(tag, "2_map");
    start_lesson(0);                                    // the first page: all black keys
    shot(tag, "3_page");
    cs_next(&s_run, 1);
    cs_next(&s_run, 2);
    show_step();                                        // a task: groups of two
    after(cs_key(&s_run, 61, 3));
    shot(tag, "4_task");
    start_lesson(1);                                    // names: the big name asked
    while (cs_step(&s_run)->kind == CS_PAGE) cs_next(&s_run, 1);
    show_step();
    after(cs_key(&s_run, (uint8_t)(60 + (s_run.asked + 1) % 12), 2));
    shot(tag, "5_name_wrong");
    start_lesson(1);                                    // a note met: D, both its variants
    cs_next(&s_run, 1);
    cs_next(&s_run, 1);
    while (cs_step(&s_run)->kind != CS_MEET) cs_key(&s_run, (uint8_t)(60 + s_run.asked), 1);
    show_step();
    s_down[64] = true;
    feedback("That's E", COL_LILAC);
    update_keys();
    shot(tag, "5b_meet");
    s_down[64] = false;
    start_lesson(2);                                    // B: a flat only
    while (cs_step(&s_run)->kind != CS_MEET || cs_step(&s_run)->arg != 71) cs_next(&s_run, 1);
    show_step();
    shot(tag, "5c_meet_b");
    start_lesson(3);                                    // octaves: the higher / lower question
    while (cs_step(&s_run)->kind != CS_EAR) {
        if (cs_step(&s_run)->kind == CS_PAGE) cs_next(&s_run, 1);
        else cs_key(&s_run, (uint8_t)(36 + 12 * s_run.done), 1);
    }
    show_step();
    shot(tag, "6_ear");
    start_lesson(5);                                    // the right hand: after the gate
    s_state = ST_LESSON;
    cs_next(&s_run, 1);
    show_step();
    shot(tag, "7_hand_page");
    lesson_done();
    shot(tag, "8_done");
    leave();
}
