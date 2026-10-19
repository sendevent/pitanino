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
    while (cs_step(&s_run)->kind == CS_PAGE || cs_step(&s_run)->kind == CS_MEET) cs_next(&s_run, 1);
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
    // Phase 2: the pictures, the ticks, a hold, a hand-over, a black key asked as a flat
    static const struct { int lesson, step; const char *name; } pages[] = {
        {8, 0, "9a_lines"}, {8, 1, "9b_treble"}, {8, 2, "9c_treble_c"}, {8, 3, "9d_beetles"},
        {9, 1, "9e_beat"}, {9, 2, "9f_lengths"}, {9, 3, "9g_hold"}, {10, 1, "9h_acc"},
        {11, 0, "9i_bass"}, {11, 1, "9j_bass_cg"}, {12, 1, "9k_song"},
        {5, 0, "t1_sit"}, {5, 1, "t2_hand"}, {5, 2, "t3_press"}, {5, 3, "t4_detach"}, {5, 6, "t6_feel"},
        {5, 7, "t7_blind"},
    };
    for (size_t i = 0; i < sizeof(pages) / sizeof(pages[0]); i++) {
        start_lesson(pages[i].lesson);
        s_state = ST_LESSON;
        s_run.step = pages[i].step;
        s_run.holding = false;
        if (cs_step(&s_run)->blind) s_run.asked = 0;
        show_step();
        if (cs_step(&s_run)->kind == CS_HOLD) {           // two beats held of four
            s_run.holding = true;
            s_run.hold_ms = 0;
            beats_frame(2 * CS_BEAT_MS + 100);
        }
        if (cs_step(&s_run)->kind == CS_BEAT) {
            s_run.done = 3;
            show_step();
            beats_frame(s_run.beat_t0 + 3 * CS_BEAT_MS + 20);
        }
        shot(tag, pages[i].name);
    }
    start_lesson(5);                                    // as loud: one press too loud
    s_state = ST_LESSON;
    s_run.step = 4;
    const uint8_t vel[] = {70, 76, 118, 66, 72};
    memcpy(s_run.vel, vel, sizeof(vel));
    s_even_missed = true;
    show_step();
    feedback(tr(S_CO_UNEVEN_LOUD), COL_SUN);
    shot(tag, "t5_even");
    s_even_missed = false;
    start_lesson(10);                                   // a black key named as a flat
    s_state = ST_LESSON;
    s_run.step = 3;
    s_run.asked = 3;
    s_run.asked_flat = true;
    show_step();
    shot(tag, "9l_flat_asked");
    start_lesson(8);                                    // back from Beetles, not passed yet
    s_run.step = 3;
    g_gui.course_handoff = CO_HANDOFF_BEETLES;
    g_gui.course_result = true;
    g_gui.course_passed = false;
    g_gui.course_pct = 70;
    come_back();
    shot(tag, "9m_not_yet");
    // Phase 3: every step of its lessons, the tasks caught in the middle
    for (int lesson = 13; lesson < cs_lesson_count(); lesson++) {
        for (int step = 0; step < cs_lesson(lesson)->n_steps; step++) {
            start_lesson(lesson);
            s_state = ST_LESSON;
            cs_start_at(&s_run, lesson, step, 1, 0);
            memset(s_down, 0, sizeof(s_down));
            const cs_step_t *st = cs_step(&s_run);
            show_step();
            if (st->kind == CS_RHYTHM) {
                // The third slot of the first pass: two taps so far (the right hand)
                // The second pass, its fifth slot: the taps before it lit
                uint32_t t = cs_rhythm_t0(&s_run) + 12 * CS_SLOT_MS + 10;
                s_run.done = 1;
                show_step();
                beats_frame(t);
                for (int k = 8; k < 12; k++) {
                    const char *lane[CS_RH_LANES];
                    int len[CS_RH_LANES];
                    int lanes = cs_rhythm_lanes(st, lane, len);
                    for (int l = 0; l < lanes; l++) {
                        if (lane[l][k % len[l]] != 'x') continue;
                        s_run.rh_hit[l] = k;
                        rhythm_tapped(st, l ? 48 : 72);
                    }
                }
            } else if (st->kind == CS_SEQ && st->pic) {
                s_run.seq_pos = 3;                      // reading: three notes played
                show_step();
            } else if (st->kind == CS_HELD) {
                s_run.holding = true;
                s_run.seq_pos = 2;
                s_down[st->arg] = true;
                s_down[st->seq[1]] = true;
                s_hint = true;
                update_keys();
            } else if (st->kind == CS_CHORD) {
                uint8_t keys[CS_CHORD_MAX];
                int n = cs_chord_keys(st, 0, keys);
                for (int i = 0; i < n; i++) s_down[keys[i]] = true;
                s_run.done = 1;
                show_step();
                feedback(tr(S_CO_SPREAD), COL_SUN);
            }
            char name[24];
            snprintf(name, sizeof(name), "p3_%02d_%d", lesson + 1, step + 1);
            shot(tag, name);
            s_hint = false;
        }
    }
    memset(s_down, 0, sizeof(s_down));
    start_lesson(6);                                    // the right hand: after the gate
    s_state = ST_LESSON;
    cs_next(&s_run, 1);
    show_step();
    shot(tag, "7_hand_page");
    lesson_done();
    shot(tag, "8_done");
    leave();
}
