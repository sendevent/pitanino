// Standard MIDI file parser. Files are assembled in memory with a tiny writer.
#include <string.h>

#include "unity.h"
#include "song.h"
#include "tests.h"

// ---- writer ----------------------------------------------------------------------

typedef struct {
    uint8_t b[65536];
    size_t n;
} buf_t;

static buf_t trk, file;                    // current track body, whole file

static void put(buf_t *w, uint8_t v)
{
    TEST_ASSERT_TRUE(w->n < sizeof(w->b));
    w->b[w->n++] = v;
}

static void put_n(buf_t *w, const void *p, size_t n)
{
    for (size_t i = 0; i < n; i++) put(w, ((const uint8_t *)p)[i]);
}

static void be(buf_t *w, uint32_t v, int bytes)
{
    while (bytes--) put(w, (uint8_t)(v >> (8 * bytes)));
}

static void vlq(buf_t *w, uint32_t v)
{
    uint8_t tmp[5];
    int k = 0;
    do {
        tmp[k++] = v & 0x7F;
        v >>= 7;
    } while (v);
    while (k--) put(w, (uint8_t)(tmp[k] | (k ? 0x80 : 0)));
}

static void header(uint16_t format, uint16_t ntrk, uint16_t div)
{
    file.n = 0;
    trk.n = 0;
    put_n(&file, "MThd", 4);
    be(&file, 6, 4);
    be(&file, format, 2);
    be(&file, ntrk, 2);
    be(&file, div, 2);
}

static void end_track(void)
{
    put_n(&file, "MTrk", 4);
    be(&file, (uint32_t)trk.n, 4);
    put_n(&file, trk.b, trk.n);
    trk.n = 0;
}

static void ev3(uint32_t dt, uint8_t st, uint8_t a, uint8_t b)
{
    vlq(&trk, dt);
    put(&trk, st);
    put(&trk, a);
    put(&trk, b);
}

static void on(uint32_t dt, uint8_t ch, uint8_t pitch, uint8_t vel) { ev3(dt, 0x90 | ch, pitch, vel); }
static void off(uint32_t dt, uint8_t ch, uint8_t pitch) { ev3(dt, 0x80 | ch, pitch, 64); }

static void meta(uint32_t dt, uint8_t type, const void *data, uint32_t len)
{
    vlq(&trk, dt);
    put(&trk, 0xFF);
    put(&trk, type);
    vlq(&trk, len);
    put_n(&trk, data, len);
}

static void eot(uint32_t dt) { meta(dt, 0x2F, NULL, 0); }

static song_t song;
static song_status_t st;

static song_err_t parse(void)
{
    return song_parse_midi(file.b, file.n, &song, &st);
}

static void assert_note(uint32_t i, uint32_t start, uint32_t dur, uint8_t pitch, uint8_t staff)
{
    TEST_ASSERT_TRUE(i < song.n_notes);
    TEST_ASSERT_EQUAL_UINT32(start, song.notes[i].start);
    TEST_ASSERT_EQUAL_UINT32(dur, song.notes[i].dur);
    TEST_ASSERT_EQUAL_UINT8(pitch, song.notes[i].pitch);
    TEST_ASSERT_EQUAL_UINT8(staff, song.notes[i].staff);
    TEST_ASSERT_EQUAL_INT8(SONG_ACC_NONE, song.notes[i].accidental);
}

// ---- tests -----------------------------------------------------------------------

static void test_format0(void)
{
    header(0, 1, 480);
    on(0, 0, 48, 70);
    on(0, 0, 72, 90);
    off(480, 0, 72);
    off(480, 0, 48);
    eot(0);
    end_track();
    TEST_ASSERT_EQUAL(SONG_OK, parse());
    TEST_ASSERT_EQUAL(SONG_OK, st.code);
    TEST_ASSERT_EQUAL_UINT32(2, song.n_notes);
    assert_note(0, 0, 960, 48, STAFF_BASS);
    assert_note(1, 0, 480, 72, STAFF_TREBLE);
    TEST_ASSERT_EQUAL_UINT8(70, song.notes[0].vel);
    TEST_ASSERT_EQUAL_UINT8(90, song.notes[1].vel);
    TEST_ASSERT_EQUAL_UINT32(1920, song.length);   // one 4/4 bar
    TEST_ASSERT_EQUAL_UINT32(500000, song.tempo_us);
    song_free(&song);
}

static void test_format1_staves(void)
{
    static const uint8_t tempo[] = {0x07, 0xA1, 0x20};   // 500000 -> 0x07A120
    header(1, 4, 480);
    meta(0, 0x51, tempo, 3);                       // tempo track, no notes
    eot(0);
    end_track();
    on(0, 0, 50, 80);                              // right hand, even though low
    off(480, 0, 50);
    eot(0);
    end_track();
    on(0, 1, 70, 80);                              // left hand, even though high
    off(480, 1, 70);
    eot(0);
    end_track();
    on(0, 2, 40, 80);                              // third note track: split by pitch
    on(0, 2, 80, 80);
    off(480, 2, 40);
    off(0, 2, 80);
    eot(0);
    end_track();
    TEST_ASSERT_EQUAL(SONG_OK, parse());
    TEST_ASSERT_EQUAL_UINT32(4, song.n_notes);
    assert_note(0, 0, 480, 40, STAFF_BASS);
    assert_note(1, 0, 480, 50, STAFF_TREBLE);
    assert_note(2, 0, 480, 70, STAFF_BASS);
    assert_note(3, 0, 480, 80, STAFF_TREBLE);
    song_free(&song);
}

static void test_format1_single_note_track_splits(void)
{
    header(1, 2, 480);
    eot(0);
    end_track();
    on(0, 0, 59, 80);
    on(0, 0, 60, 80);
    off(240, 0, 59);
    off(0, 0, 60);
    eot(0);
    end_track();
    TEST_ASSERT_EQUAL(SONG_OK, parse());
    assert_note(0, 0, 240, 59, STAFF_BASS);
    assert_note(1, 0, 240, 60, STAFF_TREBLE);
    song_free(&song);
}

static void test_running_status_and_vel0(void)
{
    header(0, 1, 480);
    // 90 3C 40 | (240) 3C 00 | (0) 3E 40 | (240) 3E 00 -- running status, vel 0 = off
    on(0, 0, 60, 64);
    vlq(&trk, 240); put(&trk, 60); put(&trk, 0);
    vlq(&trk, 0); put(&trk, 62); put(&trk, 64);
    vlq(&trk, 240); put(&trk, 62); put(&trk, 0);
    eot(0);
    end_track();
    TEST_ASSERT_EQUAL(SONG_OK, parse());
    TEST_ASSERT_EQUAL_UINT32(2, song.n_notes);
    assert_note(0, 0, 240, 60, STAFF_TREBLE);
    assert_note(1, 240, 240, 62, STAFF_TREBLE);
    song_free(&song);
}

// Some programs keep running status across meta events (against the standard): read
// those files anyway. A data byte with no status before it at all is still an error.
static void test_running_status_after_meta(void)
{
    header(0, 1, 480);
    on(0, 0, 60, 64);
    meta(0, 0x01, "x", 1);
    vlq(&trk, 480); put(&trk, 60); put(&trk, 0);   // note-on velocity 0 by running status
    eot(0);
    end_track();
    TEST_ASSERT_EQUAL(SONG_OK, parse());
    TEST_ASSERT_EQUAL_UINT32(1, song.n_notes);
    TEST_ASSERT_EQUAL_UINT32(480, song.notes[0].dur);
    song_free(&song);

    header(0, 1, 480);
    vlq(&trk, 0); put(&trk, 60); put(&trk, 64);    // no status yet
    eot(0);
    end_track();
    TEST_ASSERT_EQUAL(SONG_ERR_FORMAT, parse());
    TEST_ASSERT_EQUAL_UINT32(0, song.n_notes);
    TEST_ASSERT_NULL(song.notes);
}

// Titles in Latin-1 (older files) come out as UTF-8; a character is never cut
static void test_title_latin1(void)
{
    header(0, 1, 480);
    meta(0, 0x03, "F\xfcr Elise", 9);
    on(0, 0, 60, 80);
    off(480, 0, 60);
    eot(0);
    end_track();
    TEST_ASSERT_EQUAL(SONG_OK, parse());
    TEST_ASSERT_EQUAL_STRING("Für Elise", song.title);
    song_free(&song);

    char name[100];
    memset(name, 'a', sizeof(name));
    memcpy(name + SONG_TITLE_LEN - 2, "\xd0\x96\xd0\x96", 4);   // a 2-byte letter at the very end
    header(0, 1, 480);
    meta(0, 0x03, name, sizeof(name));
    on(0, 0, 60, 80);
    off(480, 0, 60);
    eot(0);
    end_track();
    TEST_ASSERT_EQUAL(SONG_OK, parse());
    TEST_ASSERT_EQUAL_size_t(SONG_TITLE_LEN - 2, strlen(song.title));   // the letter left out whole
    song_free(&song);
}

static void test_overlapping_fifo(void)
{
    header(0, 1, 480);
    on(0, 0, 64, 10);
    on(100, 0, 64, 20);
    off(100, 0, 64);                               // ends the first (t=0..200)
    off(300, 0, 64);                               // ends the second (t=100..500)
    on(0, 1, 64, 30);                              // other channel, same pitch
    off(0, 0, 64);                                 // stray off on ch 0: ignored
    off(20, 1, 64);
    eot(0);
    end_track();
    TEST_ASSERT_EQUAL(SONG_OK, parse());
    TEST_ASSERT_EQUAL_UINT32(3, song.n_notes);
    assert_note(0, 0, 200, 64, STAFF_TREBLE);
    TEST_ASSERT_EQUAL_UINT8(10, song.notes[0].vel);
    assert_note(1, 100, 400, 64, STAFF_TREBLE);
    TEST_ASSERT_EQUAL_UINT8(20, song.notes[1].vel);
    assert_note(2, 500, 20, 64, STAFF_TREBLE);
    TEST_ASSERT_EQUAL_UINT8(30, song.notes[2].vel);
    song_free(&song);
}

static void test_hanging_notes_end_with_track(void)
{
    header(0, 1, 480);
    on(0, 0, 60, 80);
    on(480, 0, 64, 80);
    eot(480);                                      // both still on at t=960
    end_track();
    TEST_ASSERT_EQUAL(SONG_OK, parse());
    assert_note(0, 0, 960, 60, STAFF_TREBLE);
    assert_note(1, 480, 480, 64, STAFF_TREBLE);
    song_free(&song);

    // Without an end-of-track event the chunk end is the track end
    header(0, 1, 480);
    on(0, 0, 60, 80);
    ev3(240, 0xB0, 64, 127);                       // sustain pedal, just to advance time
    end_track();
    TEST_ASSERT_EQUAL(SONG_OK, parse());
    assert_note(0, 0, 240, 60, STAFF_TREBLE);
    song_free(&song);
}

static void test_zero_length_dropped(void)
{
    header(0, 1, 480);
    on(0, 0, 60, 80);
    off(0, 0, 60);                                 // zero raw length: dropped
    on(0, 0, 62, 80);
    off(480, 0, 62);
    eot(0);
    end_track();
    TEST_ASSERT_EQUAL(SONG_OK, parse());
    TEST_ASSERT_EQUAL_UINT32(1, song.n_notes);
    assert_note(0, 0, 480, 62, STAFF_TREBLE);
    song_free(&song);

    // A note that collapses to 0 only through rescaling keeps a minimal duration
    header(0, 1, 9600);
    on(0, 0, 60, 80);
    off(1, 0, 60);
    eot(0);
    end_track();
    TEST_ASSERT_EQUAL(SONG_OK, parse());
    assert_note(0, 0, 1, 60, STAFF_TREBLE);
    song_free(&song);
}

static void test_drums_ignored(void)
{
    header(0, 1, 480);
    on(0, 9, 36, 100);
    off(480, 9, 36);
    eot(0);
    end_track();
    TEST_ASSERT_EQUAL(SONG_ERR_EMPTY, parse());
    TEST_ASSERT_EQUAL(SONG_ERR_EMPTY, st.code);

    // A drum-only track doesn't count as a note track for hand assignment
    header(1, 3, 480);
    on(0, 9, 36, 100);
    off(480, 9, 36);
    eot(0);
    end_track();
    on(0, 0, 50, 80);
    off(480, 0, 50);
    eot(0);
    end_track();
    on(0, 1, 70, 80);
    off(480, 1, 70);
    eot(0);
    end_track();
    TEST_ASSERT_EQUAL(SONG_OK, parse());
    TEST_ASSERT_EQUAL_UINT32(2, song.n_notes);
    assert_note(0, 0, 480, 50, STAFF_TREBLE);
    assert_note(1, 0, 480, 70, STAFF_BASS);
    song_free(&song);
}

static void test_division_rescale(void)
{
    header(0, 1, 96);
    on(0, 0, 60, 80);
    off(96, 0, 60);                                // quarter
    on(0, 0, 62, 80);
    off(1, 0, 62);                                 // 1/96 quarter = 5 ticks
    eot(0);
    end_track();
    TEST_ASSERT_EQUAL(SONG_OK, parse());
    assert_note(0, 0, 480, 60, STAFF_TREBLE);
    assert_note(1, 480, 5, 62, STAFF_TREBLE);
    song_free(&song);

    header(0, 1, 960);
    on(1, 0, 60, 80);                              // 0.5 -> rounds to 1
    off(959, 0, 60);                               // ends at 960 -> 480
    on(1001, 0, 62, 80);                           // 1961 -> 980.5 -> 981
    off(959, 0, 62);                               // 2920 -> 1460
    eot(0);
    end_track();
    TEST_ASSERT_EQUAL(SONG_OK, parse());
    assert_note(0, 1, 479, 60, STAFF_TREBLE);
    assert_note(1, 981, 479, 62, STAFF_TREBLE);
    song_free(&song);

    // Large delta times are rescaled in 64 bits without overflow
    header(0, 1, 1);
    on(0, 0, 60, 80);
    off(0x0FFFFFF, 0, 60);                         // 2^24 quarters -> ~8e9 ticks
    eot(0);
    end_track();
    TEST_ASSERT_EQUAL(SONG_ERR_TOO_BIG, parse());
    TEST_ASSERT_EQUAL_UINT32(0, song.n_notes);
}

static void test_metas_first_wins(void)
{
    static const uint8_t tempo1[] = {0x09, 0x27, 0xC0};   // 600000 = 100 bpm
    static const uint8_t tempo2[] = {0x07, 0xA1, 0x20};
    static const uint8_t ts1[] = {3, 2, 24, 8};           // 3/4
    static const uint8_t ts2[] = {6, 3, 24, 8};
    static const uint8_t key1[] = {0xFE, 1};              // 2 flats, minor (G minor)
    static const uint8_t key2[] = {3, 0};
    header(1, 2, 480);
    meta(0, 0x03, "  \x01" "Für Elise\t ", sizeof("  \x01" "Für Elise\t ") - 1);
    meta(0, 0x51, tempo1, 3);
    meta(0, 0x58, ts1, 4);
    meta(0, 0x59, key1, 2);
    eot(0);
    end_track();
    meta(0, 0x03, "Piano", 5);
    meta(0, 0x51, tempo2, 3);
    meta(0, 0x58, ts2, 4);
    meta(0, 0x59, key2, 2);
    on(0, 0, 60, 80);
    off(480, 0, 60);
    eot(0);
    end_track();
    TEST_ASSERT_EQUAL(SONG_OK, parse());
    TEST_ASSERT_EQUAL_UINT32(600000, song.tempo_us);
    TEST_ASSERT_EQUAL_UINT8(3, song.ts_num);
    TEST_ASSERT_EQUAL_UINT8(4, song.ts_den);
    TEST_ASSERT_EQUAL_INT8(-2, song.key_fifths);
    TEST_ASSERT_TRUE(song.key_minor);
    TEST_ASSERT_EQUAL_STRING("Für Elise", song.title);  // UTF-8 kept, controls gone, trimmed
    TEST_ASSERT_EQUAL_UINT32(1440, song.length);        // one 3/4 bar
    song_free(&song);
}

static void test_title(void)
{
    // Empty / blank names are skipped; long names are truncated
    char longname[100];
    memset(longname, 'a', sizeof(longname));
    header(1, 2, 480);
    meta(0, 0x03, "   ", 3);
    eot(0);
    end_track();
    meta(0, 0x03, longname, sizeof(longname));
    on(0, 0, 60, 80);
    off(480, 0, 60);
    eot(0);
    end_track();
    TEST_ASSERT_EQUAL(SONG_OK, parse());
    TEST_ASSERT_EQUAL_size_t(SONG_TITLE_LEN - 1, strlen(song.title));
    TEST_ASSERT_EQUAL_CHAR('a', song.title[0]);
    song_free(&song);
}

static void test_title_prefers_track0(void)
{
    // Conductor track name beats an earlier-or-later instrument name
    header(1, 2, 480);
    meta(0, 0x03, "", 0);
    meta(0, 0x01, "text", 4);
    meta(0, 0x03, "Ode to Joy", 10);
    eot(0);
    end_track();
    meta(0, 0x03, "Piano", 5);
    on(0, 0, 60, 80);
    off(480, 0, 60);
    eot(0);
    end_track();
    TEST_ASSERT_EQUAL(SONG_OK, parse());
    TEST_ASSERT_EQUAL_STRING("Ode to Joy", song.title);
    song_free(&song);

    // No name in track 0: fall back to the first named track
    header(1, 3, 480);
    meta(0, 0x03, " \t ", 3);
    eot(0);
    end_track();
    on(0, 0, 60, 80);
    off(480, 0, 60);
    eot(0);
    end_track();
    meta(0, 0x03, "Left", 4);
    meta(0, 0x03, "Other", 5);
    on(0, 1, 48, 80);
    off(480, 1, 48);
    eot(0);
    end_track();
    TEST_ASSERT_EQUAL(SONG_OK, parse());
    TEST_ASSERT_EQUAL_STRING("Left", song.title);
    song_free(&song);
}

static void test_overstated_track_count(void)
{
    header(1, 5, 480);                             // claims 5, has 2
    eot(0);
    end_track();
    on(0, 0, 60, 80);
    off(480, 0, 60);
    eot(0);
    end_track();
    TEST_ASSERT_EQUAL(SONG_OK, parse());
    TEST_ASSERT_EQUAL_UINT32(1, song.n_notes);
    song_free(&song);

    header(0, 2, 480);                             // trailing junk shorter than a chunk header
    on(0, 0, 60, 80);
    off(480, 0, 60);
    end_track();
    put_n(&file, "MTr", 3);
    TEST_ASSERT_EQUAL(SONG_OK, parse());
    song_free(&song);

    header(0, 2, 480);                             // a present but truncated chunk still fails
    on(0, 0, 60, 80);
    off(480, 0, 60);
    end_track();
    put_n(&file, "MTrk\0\0\0\x10\0", 9);
    TEST_ASSERT_EQUAL(SONG_ERR_FORMAT, parse());
}

static void test_sysex_and_other_events_skipped(void)
{
    header(0, 1, 480);
    vlq(&trk, 0); put(&trk, 0xF0); vlq(&trk, 5);       // sysex with VLQ length
    put_n(&trk, "\x7E\x7F\x09\x01\xF7", 5);
    vlq(&trk, 0); put(&trk, 0xF7); vlq(&trk, 200);     // escape, 2-byte length
    for (int i = 0; i < 200; i++) put(&trk, 0x90);     // would look like note-ons
    vlq(&trk, 0); put(&trk, 0xC0); put(&trk, 5);       // program change: 1 data byte
    vlq(&trk, 0); put(&trk, 5);                        // ... with running status
    vlq(&trk, 0); put(&trk, 0xD0); put(&trk, 40);      // channel pressure: 1 byte
    ev3(0, 0xE0, 0, 64);                               // pitch bend: 2 bytes
    ev3(0, 0xA0, 60, 10);                              // poly pressure: 2 bytes
    ev3(0, 0xB0, 7, 100);                              // control change: 2 bytes
    meta(0, 0x7F, "\x00\x00\x41", 3);                  // sequencer specific
    on(0, 0, 60, 80);
    off(480, 0, 60);
    eot(0);
    end_track();
    TEST_ASSERT_EQUAL(SONG_OK, parse());
    TEST_ASSERT_EQUAL_UINT32(1, song.n_notes);
    assert_note(0, 0, 480, 60, STAFF_TREBLE);
    song_free(&song);
}

static void test_unknown_chunk_skipped(void)
{
    header(0, 1, 480);
    put_n(&file, "XFIH", 4);
    be(&file, 3, 4);
    put_n(&file, "abc", 3);
    on(0, 0, 60, 80);
    off(480, 0, 60);
    eot(0);
    end_track();
    TEST_ASSERT_EQUAL(SONG_OK, parse());
    TEST_ASSERT_EQUAL_UINT32(1, song.n_notes);
    song_free(&song);
}

static void test_unsupported(void)
{
    header(0, 1, 0xE728);                          // SMPTE -25 fps, 40 ticks/frame
    on(0, 0, 60, 80);
    off(480, 0, 60);
    end_track();
    TEST_ASSERT_EQUAL(SONG_ERR_UNSUPPORTED, parse());
    TEST_ASSERT_EQUAL(SONG_ERR_UNSUPPORTED, st.code);

    header(2, 1, 480);
    on(0, 0, 60, 80);
    off(480, 0, 60);
    end_track();
    TEST_ASSERT_EQUAL(SONG_ERR_UNSUPPORTED, parse());
}

static void test_header_errors(void)
{
    static const uint8_t junk[] = "MThx\0\0\0\6\0\0\0\1\1\xE0";
    TEST_ASSERT_EQUAL(SONG_ERR_FORMAT, song_parse_midi(junk, 14, &song, &st));
    TEST_ASSERT_EQUAL(SONG_ERR_FORMAT, song_parse_midi(NULL, 0, &song, NULL));
    TEST_ASSERT_EQUAL(SONG_ERR_FORMAT, song_parse_midi((const uint8_t *)"MThd", 4, &song, &st));

    header(0, 1, 480);                             // header only, track missing
    TEST_ASSERT_EQUAL(SONG_ERR_FORMAT, parse());
    header(0, 0, 480);                             // zero tracks
    TEST_ASSERT_EQUAL(SONG_ERR_FORMAT, parse());
    header(0, 1, 0);                               // zero division
    end_track();
    TEST_ASSERT_EQUAL(SONG_ERR_FORMAT, parse());
    header(3, 1, 480);                             // unknown format
    end_track();
    TEST_ASSERT_EQUAL(SONG_ERR_FORMAT, parse());

    header(0, 1, 480);                             // header length too small
    file.b[7] = 5;
    end_track();
    TEST_ASSERT_EQUAL(SONG_ERR_FORMAT, parse());

    header(0, 1, 480);                             // chunk longer than the file
    on(0, 0, 60, 80);
    end_track();
    file.b[file.n - 5] = 0x7F;
    TEST_ASSERT_EQUAL(SONG_ERR_FORMAT, parse());

    header(0, 1, 480);                             // 5-byte VLQ
    put_n(&trk, "\x81\x81\x81\x81\x01\x90\x3C\x40", 8);
    end_track();
    TEST_ASSERT_EQUAL(SONG_ERR_FORMAT, parse());

    header(0, 1, 480);                             // meta length past chunk end
    put_n(&trk, "\x00\xFF\x03\x10" "ab", 6);
    end_track();
    TEST_ASSERT_EQUAL(SONG_ERR_FORMAT, parse());

    header(0, 1, 480);                             // system common status in a file
    put_n(&trk, "\x00\xF2\x00\x00", 4);
    end_track();
    TEST_ASSERT_EQUAL(SONG_ERR_FORMAT, parse());
    TEST_ASSERT_EQUAL(SONG_ERR_FORMAT, st.code);
    TEST_ASSERT_TRUE(strlen(st.msg) > 0);
    TEST_ASSERT_NULL(song.notes);
}

static void test_empty(void)
{
    header(1, 2, 480);
    meta(0, 0x03, "Silence", 7);
    eot(0);
    end_track();
    eot(1920);
    end_track();
    TEST_ASSERT_EQUAL(SONG_ERR_EMPTY, parse());
    TEST_ASSERT_EQUAL_UINT32(0, song.n_notes);
    TEST_ASSERT_NULL(song.notes);
}

static void test_too_many_notes(void)
{
    header(0, 1, 480);
    for (int i = 0; i <= SONG_MAX_NOTES; i++) {
        on(0, 0, 60, 80);
        off(10, 0, 60);
    }
    eot(0);
    end_track();
    TEST_ASSERT_EQUAL(SONG_ERR_TOO_BIG, parse());
    TEST_ASSERT_EQUAL(SONG_ERR_TOO_BIG, st.code);
    TEST_ASSERT_NULL(song.notes);
}

static void test_length_rounded_to_bar(void)
{
    static const uint8_t ts[] = {6, 3, 24, 8};    // 6/8: bar = 1440
    header(0, 1, 480);
    meta(0, 0x58, ts, 4);
    on(1440, 0, 60, 80);
    off(1, 0, 60);                                 // ends at 1441
    eot(5000);
    end_track();
    TEST_ASSERT_EQUAL(SONG_OK, parse());
    TEST_ASSERT_EQUAL_UINT8(8, song.ts_den);
    TEST_ASSERT_EQUAL_UINT32(2880, song.length);
    song_free(&song);
}

// ---- robustness ------------------------------------------------------------------

static uint32_t rng = 12345;

static uint32_t rnd(void)
{
    rng ^= rng << 13;
    rng ^= rng >> 17;
    rng ^= rng << 5;
    return rng;
}

static void check_result(const uint8_t *d, size_t n)
{
    song_t s;
    song_status_t ss;
    song_err_t e = song_parse_midi(d, n, &s, &ss);
    TEST_ASSERT_EQUAL(e, ss.code);
    if (e != SONG_OK) {
        TEST_ASSERT_NULL(s.notes);
        TEST_ASSERT_EQUAL_UINT32(0, s.n_notes);
        return;
    }
    TEST_ASSERT_TRUE(s.n_notes > 0);
    for (uint32_t i = 0; i < s.n_notes; i++) {
        const song_note_t *x = &s.notes[i];
        TEST_ASSERT_TRUE(x->dur >= 1 && x->pitch < 128 && x->vel >= 1 && x->vel <= 127);
        TEST_ASSERT_TRUE(x->staff <= STAFF_BASS);
        TEST_ASSERT_TRUE(x->start + x->dur <= s.length);
        if (i) TEST_ASSERT_TRUE(s.notes[i - 1].start <= x->start);
    }
    TEST_ASSERT_TRUE(s.title[SONG_TITLE_LEN - 1] == '\0');
    song_free(&s);
}

static void build_sample(void)
{
    static const uint8_t tempo[] = {0x07, 0xA1, 0x20};
    static const uint8_t ts[] = {3, 2, 24, 8};
    header(1, 3, 96);
    meta(0, 0x03, "Sample", 6);
    meta(0, 0x51, tempo, 3);
    meta(0, 0x58, ts, 4);
    eot(0);
    end_track();
    vlq(&trk, 0); put(&trk, 0xF0); vlq(&trk, 2); put(&trk, 1); put(&trk, 0xF7);
    for (int i = 0; i < 12; i++) {
        on(0, 0, (uint8_t)(60 + i), 80);
        vlq(&trk, 48); put(&trk, (uint8_t)(60 + i)); put(&trk, 0);   // running status
    }
    eot(0);
    end_track();
    for (int i = 0; i < 6; i++) {
        on(0, 1, (uint8_t)(40 + i), 60);
        on(0, 9, 36, 100);
        off(96, 1, (uint8_t)(40 + i));
    }
    eot(0);
    end_track();
    check_result(file.b, file.n);
}

static void test_fuzz_truncations(void)
{
    build_sample();
    static uint8_t copy[sizeof(file.b)];
    for (size_t n = 0; n <= file.n; n++) {
        memcpy(copy, file.b, n);                   // exact-size copy so ASan sees overreads
        check_result(copy, n);
    }
}

static void test_fuzz_bitflips(void)
{
    build_sample();
    static uint8_t copy[sizeof(file.b)];
    for (int iter = 0; iter < 20000; iter++) {
        memcpy(copy, file.b, file.n);
        int flips = 1 + (int)(rnd() % 4);
        for (int k = 0; k < flips; k++) copy[rnd() % file.n] ^= (uint8_t)(1u << (rnd() % 8));
        check_result(copy, file.n);
    }
}

static void test_fuzz_random(void)
{
    static uint8_t data[512];
    for (int iter = 0; iter < 20000; iter++) {
        size_t n = rnd() % sizeof(data);
        for (size_t i = 0; i < n; i++) data[i] = (uint8_t)rnd();
        // Mostly valid headers so the track parser gets exercised too
        if (n >= 22 && (iter & 3)) {
            memcpy(data, "MThd\0\0\0\6", 8);
            data[8] = 0;
            data[9] = (uint8_t)(rnd() % 2);
            data[10] = 0;
            data[11] = (uint8_t)(1 + rnd() % 3);
            data[12] &= 0x7F;
            memcpy(data + 14, "MTrk", 4);
            uint32_t clen = (uint32_t)(iter & 4 ? n - 22 : rnd() % n);
            data[18] = 0; data[19] = 0;
            data[20] = (uint8_t)(clen >> 8); data[21] = (uint8_t)clen;
        }
        check_result(data, n);
    }
}

void run_midi_tests(void)
{
    RUN_TEST(test_format0);
    RUN_TEST(test_format1_staves);
    RUN_TEST(test_format1_single_note_track_splits);
    RUN_TEST(test_running_status_and_vel0);
    RUN_TEST(test_running_status_after_meta);
    RUN_TEST(test_title_latin1);
    RUN_TEST(test_overlapping_fifo);
    RUN_TEST(test_hanging_notes_end_with_track);
    RUN_TEST(test_zero_length_dropped);
    RUN_TEST(test_drums_ignored);
    RUN_TEST(test_division_rescale);
    RUN_TEST(test_metas_first_wins);
    RUN_TEST(test_title);
    RUN_TEST(test_title_prefers_track0);
    RUN_TEST(test_overstated_track_count);
    RUN_TEST(test_sysex_and_other_events_skipped);
    RUN_TEST(test_unknown_chunk_skipped);
    RUN_TEST(test_unsupported);
    RUN_TEST(test_header_errors);
    RUN_TEST(test_empty);
    RUN_TEST(test_too_many_notes);
    RUN_TEST(test_length_rounded_to_bar);
    RUN_TEST(test_fuzz_truncations);
    RUN_TEST(test_fuzz_bitflips);
    RUN_TEST(test_fuzz_random);
}
