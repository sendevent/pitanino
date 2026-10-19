// Parses a song file (ABC or MIDI) with the firmware's own parser and prints what the
// device will play: header, range, one line per note. With -m FILE it also writes the
// parsed song as a Standard MIDI file (format 0), for listening and for comparing
// against a reference. Used by songcheck.py (assets/songs_work).
//
//   songcheck song.abc [-m out.mid]

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "song.h"

static const char *s_names[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};

static void put32(FILE *f, uint32_t v) { fputc(v >> 24, f); fputc(v >> 16, f); fputc(v >> 8, f); fputc(v, f); }

static void put_var(uint8_t *buf, size_t *n, uint32_t v)
{
    uint8_t tmp[5];
    int k = 0;
    tmp[k++] = v & 0x7F;
    while (v >>= 7) tmp[k++] = (uint8_t)(0x80 | (v & 0x7F));
    while (k) buf[(*n)++] = tmp[--k];
}

typedef struct { uint32_t t; uint8_t on, pitch, vel, ch; } ev_t;

static int ev_cmp(const void *a, const void *b)
{
    const ev_t *x = a, *y = b;
    if (x->t != y->t) return x->t < y->t ? -1 : 1;
    return (int)x->on - (int)y->on;                    // offs first
}

static int write_midi(const song_t *s, const char *path)
{
    ev_t *ev = calloc(s->n_notes * 2 + 1, sizeof(ev_t));
    uint8_t *buf = malloc(s->n_notes * 2 * 8 + 64);
    if (!ev || !buf) return 1;
    size_t ne = 0, n = 0;
    for (uint32_t i = 0; i < s->n_notes; i++) {
        const song_note_t *x = &s->notes[i];
        uint8_t ch = x->staff == STAFF_BASS ? 1 : 0;
        ev[ne++] = (ev_t){x->start, 1, x->pitch, x->vel, ch};
        ev[ne++] = (ev_t){x->start + x->dur, 0, x->pitch, 0, ch};
    }
    qsort(ev, ne, sizeof(ev_t), ev_cmp);
    // Tempo, time signature, then the notes (piano on both channels)
    put_var(buf, &n, 0);
    buf[n++] = 0xFF; buf[n++] = 0x51; buf[n++] = 3;
    buf[n++] = (uint8_t)(s->tempo_us >> 16); buf[n++] = (uint8_t)(s->tempo_us >> 8); buf[n++] = (uint8_t)s->tempo_us;
    int dd = 0;
    for (int d = s->ts_den; d > 1; d >>= 1) dd++;
    put_var(buf, &n, 0);
    buf[n++] = 0xFF; buf[n++] = 0x58; buf[n++] = 4;
    buf[n++] = s->ts_num; buf[n++] = (uint8_t)dd; buf[n++] = 24; buf[n++] = 8;
    uint32_t now = 0;
    for (size_t i = 0; i < ne; i++) {
        put_var(buf, &n, ev[i].t - now);
        now = ev[i].t;
        buf[n++] = (uint8_t)((ev[i].on ? 0x90 : 0x80) | ev[i].ch);
        buf[n++] = ev[i].pitch;
        buf[n++] = ev[i].on ? ev[i].vel : 0;
    }
    put_var(buf, &n, 0);
    buf[n++] = 0xFF; buf[n++] = 0x2F; buf[n++] = 0;
    FILE *f = fopen(path, "wb");
    if (!f) return 1;
    fwrite("MThd", 1, 4, f);
    put32(f, 6);
    fputc(0, f); fputc(0, f); fputc(0, f); fputc(1, f);
    fputc(SONG_PPQ >> 8, f); fputc(SONG_PPQ & 0xFF, f);
    fwrite("MTrk", 1, 4, f);
    put32(f, (uint32_t)n);
    fwrite(buf, 1, n, f);
    fclose(f);
    free(ev);
    free(buf);
    return 0;
}

int main(int argc, char **argv)
{
    const char *in = NULL, *mid = NULL;
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "-m") && i + 1 < argc) mid = argv[++i];
        else in = argv[i];
    }
    if (!in) {
        fprintf(stderr, "usage: songcheck song.abc|song.mid [-m out.mid]\n");
        return 64;
    }
    FILE *f = fopen(in, "rb");
    if (!f) { perror(in); return 1; }
    fseek(f, 0, SEEK_END);
    long len = ftell(f);
    fseek(f, 0, SEEK_SET);
    uint8_t *data = malloc((size_t)len + 1);
    if (fread(data, 1, (size_t)len, f) != (size_t)len) return 1;
    fclose(f);
    song_t s;
    song_status_t st;
    song_init(&s);
    song_err_t e = song_parse(data, (size_t)len, &s, &st);
    if (e != SONG_OK) {
        printf("error %s line %d: %s\n", song_err_name(e), st.line, st.msg);
        return 2;
    }
    uint8_t lo = 127, hi = 0;
    for (uint32_t i = 0; i < s.n_notes; i++) {
        if (s.notes[i].pitch < lo) lo = s.notes[i].pitch;
        if (s.notes[i].pitch > hi) hi = s.notes[i].pitch;
    }
    printf("title\t%s\n", s.title);
    printf("meter\t%u/%u\nbpm\t%.1f\nkey_fifths\t%d\nminor\t%d\n", s.ts_num, s.ts_den, song_bpm(&s), s.key_fifths, s.key_minor);
    printf("notes\t%u\nbars\t%u\nlevel\t%d\n", s.n_notes, song_bar_index(&s, s.length ? s.length - 1 : 0) + 1, song_level(&s));
    printf("range\t%s%d\t%s%d\t%u\t%u\n", s_names[lo % 12], lo / 12 - 1, s_names[hi % 12], hi / 12 - 1, lo, hi);
    printf("fits_c2_c6\t%d\n", lo >= 36 && hi <= 84);
    // bar beat(1-based, in quarters) pitch name dur(quarters) staff
    for (uint32_t i = 0; i < s.n_notes; i++) {
        const song_note_t *x = &s.notes[i];
        uint32_t bar = song_bar_index(&s, x->start);
        double beat = (double)(x->start - song_bar_start(&s, bar)) / SONG_PPQ + 1;
        printf("n\t%u\t%.3f\t%u\t%s%d\t%.3f\t%s\n", bar, beat, x->pitch, s_names[x->pitch % 12], x->pitch / 12 - 1,
               (double)x->dur / SONG_PPQ, x->staff == STAFF_BASS ? "L" : "R");
    }
    if (mid && write_midi(&s, mid)) { fprintf(stderr, "cannot write %s\n", mid); return 1; }
    song_free(&s);
    free(data);
    return 0;
}
