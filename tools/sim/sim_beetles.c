// The Beetles screen in its states, each written to out/<tag>_<name>.ppm. Includes the
// screen's source to reach its state (the round, the timers).
#include "sim.h"
#include "../../main/gui/scr_beetles.c"

static void shot(const char *name)
{
    if (s_state == ST_PLAY) frame(sim_now_ms);
    sim_shot(name);
}

static void wait(uint32_t ms)
{
    for (uint32_t t = 0; t < ms; t += 30) {
        sim_now_ms += 30;
        frame(sim_now_ms);
    }
}

static void press(uint8_t p) { midi(0x90, p, 100, 0); }
static void release(uint8_t p) { midi(0x80, p, 0, 0); }

static void catch_n(int n)
{
    for (int i = 0; i < n; i++) {
        wait(900);
        uint8_t p = s_round.cur.pitch;
        press(p);
        if (s_round.holding) wait((uint32_t)s_round.cur.len * BT_BEAT_MS / 2);
        release(p);
    }
    wait(700);
}

static uint8_t wrong_of(uint8_t p) { return p == 64 ? 65 : 64; }

static void round_at(int level) { start_round(level, false); }

void sim_beetles(const char *tag)
{
    char n[64];
#define SHOT(x) do { snprintf(n, sizeof(n), "%s_bt%s", tag, x); shot(n); } while (0)
    library_beetles_t *b = library_beetles();
    memset(b, 0, sizeof(*b));
    memset(b->best, 255, sizeof(b->best));
    b->unlocked = 4;
    b->best[0] = 100; b->best[1] = 96; b->best[2] = 92; b->best[3] = 85;
    lv_obj_clean(lv_screen_active());
    create(lv_screen_active());
    SHOT("01_levels");

    round_at(3);
    catch_n(6);
    SHOT("02_play");
    wait(3000);
    SHOT("03_play_hint");
    press(s_round.cur.pitch);
    sim_now_ms += 100;
    SHOT("04_caught");
    release(s_caught.pitch);
    wait(700);
    press(wrong_of(s_round.cur.pitch));
    sim_now_ms += 60;
    SHOT("05_wrong_shake");
    release(wrong_of(s_round.cur.pitch));
    wait(800);
    SHOT("06_wrong_after");

    round_at(4);
    catch_n(3);
    uint8_t want = s_round.cur.pitch;
    press(want >= 72 ? want - 12 : want + 12);
    SHOT("07_octave");
    release(want >= 72 ? want - 12 : want + 12);

    round_at(2);
    catch_n(4);
    SHOT("08_find");
    press(s_round.cur.pitch);
    sim_now_ms += 100;
    SHOT("09_find_caught");
    release(s_caught.pitch);

    round_at(10);
    catch_n(2);
    while (s_round.cur.len < BT_LEN_HALF) catch_n(1);
    press(s_round.cur.pitch);
    wait(1000);
    SHOT("10_len_hold");
    wait((uint32_t)s_round.cur.len * BT_BEAT_MS / 2 - 1000);
    SHOT("11_len_letgo");
    release(s_round.hold_pitch);
    sim_now_ms += 100;
    SHOT("12_len_right");
    wait(700);
    press(s_round.cur.pitch);
    wait(400);
    release(s_round.hold_pitch);
    sim_now_ms += 100;
    SHOT("13_len_short");
    wait(700);
    press(s_round.cur.pitch);
    wait((uint32_t)s_round.cur.len * BT_BEAT_MS / 2 + 1500);
    SHOT("14_len_long");
    release(s_caught.pitch);

    round_at(11);
    while (s_round.cur.len != BT_LEN_EIGHTH) catch_n(1);
    wait(900);
    press(s_round.cur.pitch);
    wait(150);
    SHOT("15_eighth");
    release(s_round.hold_pitch);

    round_at(6);
    catch_n(2);
    SHOT("16_bass");
    key(LV_KEY_ESC);
    SHOT("17_pause");
    key(LV_KEY_ESC);

    start_round(2, true);                               // from the levels: the leftmost key first
    SHOT("17b_gate");
    press(38);                                          // not that one
    release(38);
    SHOT("17c_gate_other");
    press(24);                                          // the leftmost white key, shifted down
    release(24);
    SHOT("17d_gate_open");
    g_state.key_offset = 0;

    round_at(3);
    catch_n(BT_ROUND);
    wait(100);
    SHOT("18_result_pass");

    round_at(10);
    for (int i = 0; i < BT_ROUND; i++) {
        wait(900);
        uint8_t p = s_round.cur.pitch;
        if (i % 4 == 1) { press(wrong_of(p)); release(wrong_of(p)); }
        press(p);
        wait((uint32_t)s_round.cur.len * BT_BEAT_MS / 2 + (i % 5 == 2 ? 2000 : i % 5 == 3 ? -300 : 0));
        if (s_round.holding) release(p);
    }
    wait(800);
    SHOT("19_result_len");

    b->unlocked = 12;
    round_at(12);
    catch_n(BT_ROUND);
    wait(100);
    SHOT("20_result_last");
}
