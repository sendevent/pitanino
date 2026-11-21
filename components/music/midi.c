// Standard MIDI file (SMF) parser: format 0 and 1, ticks-per-quarter division.
//
// Decisions (see also docs/SONG_FORMAT.md):
// - Format 2 (independent sequences) is rejected with SONG_ERR_UNSUPPORTED; it is
//   practically never used for piano pieces.
// - SMPTE timecode division is rejected with SONG_ERR_UNSUPPORTED.
// - Note-offs pair with note-ons per (channel, pitch) in FIFO order. Notes still on at
//   the end of a track end there. A note with zero raw length is dropped (usually a
//   retrigger artefact); a note that only collapses to zero through rescaling gets 1 tick.
// - Channel 10 (index 9, drums) is ignored. Tempo, time signature and key signature
//   come from the first matching meta event in file order. The title is the first
//   non-empty track name of track 0, else the first non-empty one of any track.
// - Chunk and event lengths are checked strictly: anything running past its chunk or
//   the file is SONG_ERR_FORMAT. Missing end-of-track is tolerated (chunk end is used),
//   and so is a header declaring more tracks than present if at least one was read.
// - Hands: in format 1 the first track with notes is treble, the second bass, further
//   tracks are split by pitch; format 0 or a single note track is split at middle C.

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "music_alloc.h"
#include "song.h"

#define MIDI_MAX_PENDING  128          // simultaneously sounding notes per track
#define MIDI_MAX_TICKS    0x3FFFFFFFu  // keeps start + dur and bar rounding in uint32
#define ORD_MANY          2            // marker: third or later note track

typedef struct {
    uint64_t start;                    // raw ticks
    uint8_t ch, pitch, vel;
} pend_t;

typedef struct {
    song_t *song;
    song_status_t *st;
    uint32_t division;
    bool have_tempo, have_ts, have_key;
    int title_rank;                    // 0 none, 1 from a later track, 2 from track 0
    unsigned track;                    // index of the MTrk chunk being parsed
    uint16_t note_tracks;              // tracks that produced at least one note
    int ord;                           // note-track ordinal of the current track, -1 none yet
    unsigned n_pend;
    pend_t pend[MIDI_MAX_PENDING];
} midi_ctx_t;

static song_err_t fail(midi_ctx_t *c, song_err_t code, const char *msg)
{
    if (c->st) {
        c->st->code = code;
        c->st->line = 0;
        snprintf(c->st->msg, sizeof(c->st->msg), "midi: %s", msg);
    }
    return code;
}

static uint32_t be32(const uint8_t *p)
{
    return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3];
}

static uint16_t be16(const uint8_t *p)
{
    return (uint16_t)(p[0] << 8 | p[1]);
}

// Variable-length quantity, at most 4 bytes (28 bits) as the SMF spec allows
static bool read_vlq(const uint8_t *p, size_t n, size_t *i, uint32_t *out)
{
    uint32_t v = 0;
    for (int k = 0; k < 4; k++) {
        if (*i >= n) return false;
        uint8_t b = p[(*i)++];
        v = v << 7 | (b & 0x7F);
        if (!(b & 0x80)) {
            *out = v;
            return true;
        }
    }
    return false;
}

// Rounded rescale from the file's division to SONG_PPQ; raw ticks fit easily in 64 bits
// (each delta is < 2^28 and the number of events is bounded by the file size)
static uint64_t scale(const midi_ctx_t *c, uint64_t t)
{
    return (t * SONG_PPQ + c->division / 2) / c->division;
}

static song_err_t emit(midi_ctx_t *c, const pend_t *p, uint64_t end)
{
    if (end <= p->start) return SONG_OK;               // zero raw length: drop
    uint64_t s = scale(c, p->start), e = scale(c, end);
    if (e > MIDI_MAX_TICKS) return fail(c, SONG_ERR_TOO_BIG, "song too long");
    if (c->ord < 0) c->ord = c->note_tracks++;
    song_note_t n = {
        .start = (uint32_t)s,
        .dur = e > s ? (uint32_t)(e - s) : 1,
        .pitch = p->pitch,
        .vel = p->vel,
        // temporarily the track ordinal, resolved to a staff once all tracks are known
        .staff = (uint8_t)(c->ord < ORD_MANY ? c->ord : ORD_MANY),
        .accidental = SONG_ACC_NONE,
    };
    if (!song_add_note(c->song, &n)) {
        return c->song->n_notes >= SONG_MAX_NOTES ? fail(c, SONG_ERR_TOO_BIG, "too many notes")
                                                  : fail(c, SONG_ERR_NOMEM, "out of memory");
    }
    return SONG_OK;
}

static song_err_t end_pending(midi_ctx_t *c, unsigned idx, uint64_t t)
{
    song_err_t err = emit(c, &c->pend[idx], t);
    c->n_pend--;
    memmove(&c->pend[idx], &c->pend[idx + 1], (c->n_pend - idx) * sizeof(pend_t));
    return err;
}

static song_err_t note_off(midi_ctx_t *c, uint8_t ch, uint8_t pitch, uint64_t t)
{
    // pend[] is in note-on order, so the first match is the oldest (FIFO pairing)
    for (unsigned i = 0; i < c->n_pend; i++) {
        if (c->pend[i].ch == ch && c->pend[i].pitch == pitch) return end_pending(c, i, t);
    }
    return SONG_OK;                                    // stray off: ignore
}

static song_err_t note_on(midi_ctx_t *c, uint8_t ch, uint8_t pitch, uint8_t vel, uint64_t t)
{
    // Too many hanging notes (a broken file never releasing them): end the oldest
    if (c->n_pend == MIDI_MAX_PENDING) {
        song_err_t err = end_pending(c, 0, t);
        if (err != SONG_OK) return err;
    }
    c->pend[c->n_pend++] = (pend_t){.start = t, .ch = ch, .pitch = pitch, .vel = vel};
    return SONG_OK;
}

// Length of a valid UTF-8 sequence at p (2..4 bytes), 0 if there is none
static int utf8_seq(const uint8_t *p, uint32_t left)
{
    int need = p[0] >= 0xF0 && p[0] <= 0xF4 ? 4 : p[0] >= 0xE0 ? 3 : p[0] >= 0xC2 && p[0] <= 0xDF ? 2 : 0;
    if (need == 0 || (uint32_t)need > left) return 0;
    for (int k = 1; k < need; k++) {
        if ((p[k] & 0xC0) != 0x80) return 0;
    }
    return need;
}

// Sanitized into a local buffer so an empty/blank name never clobbers a title. Text
// is UTF-8 when it is valid UTF-8, else Latin-1 (older files: "F\xfcr Elise")
static void set_title(midi_ctx_t *c, const uint8_t *p, uint32_t n, int rank)
{
    char dst[SONG_TITLE_LEN];
    size_t k = 0;
    for (uint32_t i = 0; i < n && k < SONG_TITLE_LEN - 1; i++) {
        uint8_t b = p[i];
        if (b >= 0x80) {
            int seq = utf8_seq(p + i, n - i);
            if (seq) {
                if (k + (size_t)seq > SONG_TITLE_LEN - 1) break;   // never half a character
                memcpy(dst + k, p + i, (size_t)seq);
                k += (size_t)seq;
                i += (uint32_t)seq - 1;
            } else if (b >= 0xA0) {
                if (k + 2 > SONG_TITLE_LEN - 1) break;
                dst[k++] = (char)(0xC0 | (b >> 6));            // Latin-1 to UTF-8
                dst[k++] = (char)(0x80 | (b & 0x3F));
            }
            continue;
        }
        if (b < 0x20 || b == 0x7F) b = ' ';
        if (b == ' ' && (k == 0 || dst[k - 1] == ' ')) continue;   // trim/collapse spaces
        dst[k++] = (char)b;
    }
    while (k > 0 && dst[k - 1] == ' ') k--;
    dst[k] = '\0';
    if (k == 0) return;                                // empty names don't count
    memcpy(c->song->title, dst, k + 1);
    c->title_rank = rank;
}

static void meta(midi_ctx_t *c, uint8_t type, const uint8_t *p, uint32_t n)
{
    song_t *s = c->song;
    switch (type) {
    case 0x03:
        // Track 0 (format 0: the only track, format 1: the conductor track) holds the
        // song title by convention; other tracks name instruments ("Piano"), so they
        // are only a fallback
        if (c->track == 0 ? c->title_rank < 2 : c->title_rank == 0) {
            set_title(c, p, n, c->track == 0 ? 2 : 1);
        }
        break;
    case 0x51:
        if (!c->have_tempo && n >= 3) {
            uint32_t us = (uint32_t)p[0] << 16 | (uint32_t)p[1] << 8 | p[2];
            if (us) {
                s->tempo_us = us;
                c->have_tempo = true;
            }
        }
        break;
    case 0x58:
        // dd is a power of two; up to 1/64 is plausible and fits ts_den
        if (!c->have_ts && n >= 2 && p[0] >= 1 && p[1] <= 6) {
            s->ts_num = p[0];
            s->ts_den = (uint8_t)(1u << p[1]);
            c->have_ts = true;
        }
        break;
    case 0x59:
        if (!c->have_key && n >= 2) {
            int8_t sf = (int8_t)p[0];
            if (sf >= -7 && sf <= 7 && p[1] <= 1) {
                s->key_fifths = sf;
                s->key_minor = p[1] == 1;
                c->have_key = true;
            }
        }
        break;
    default:
        break;
    }
}

static song_err_t parse_track(midi_ctx_t *c, const uint8_t *p, size_t n)
{
    size_t i = 0;
    uint64_t t = 0;
    uint8_t status = 0;                                // running status, 0 = none
    song_err_t err = SONG_OK;

    c->n_pend = 0;
    c->ord = -1;
    while (i < n && err == SONG_OK) {
        uint32_t delta;
        if (!read_vlq(p, n, &i, &delta)) return fail(c, SONG_ERR_FORMAT, "bad delta time");
        t += delta;
        if (i >= n) return fail(c, SONG_ERR_FORMAT, "truncated event");

        uint8_t b = p[i];
        if (b & 0x80) {
            i++;
        } else if (status) {
            b = status;                                // running status: reuse, data follows
        } else {
            return fail(c, SONG_ERR_FORMAT, "data byte without status");
        }

        if (b == 0xFF || b == 0xF0 || b == 0xF7) {
            // The standard says meta/sysex cancel running status, but files from some
            // programs rely on it carrying on: keep the last channel status (lenient)
            uint8_t type = 0;
            if (b == 0xFF) {
                if (i >= n) return fail(c, SONG_ERR_FORMAT, "truncated meta event");
                type = p[i++];
            }
            uint32_t mlen;
            if (!read_vlq(p, n, &i, &mlen) || mlen > n - i) {
                return fail(c, SONG_ERR_FORMAT, "bad event length");
            }
            if (b == 0xFF) {
                if (type == 0x2F) break;               // end of track; ignore anything after
                meta(c, type, p + i, mlen);
            }
            i += mlen;
            continue;
        }
        if (b >= 0xF0) return fail(c, SONG_ERR_FORMAT, "bad status byte");

        status = b;
        uint8_t hi = b & 0xF0, ch = b & 0x0F;
        size_t nd = (hi == 0xC0 || hi == 0xD0) ? 1 : 2;
        if (n - i < nd) return fail(c, SONG_ERR_FORMAT, "truncated event");
        uint8_t d1 = p[i] & 0x7F, d2 = nd > 1 ? p[i + 1] & 0x7F : 0;
        i += nd;
        if (ch == 9) continue;                         // drums
        if (hi == 0x90 && d2 > 0) err = note_on(c, ch, d1, d2, t);
        else if (hi == 0x80 || hi == 0x90) err = note_off(c, ch, d1, t);
    }
    // Notes left on end with the track
    while (err == SONG_OK && c->n_pend > 0) err = end_pending(c, 0, t);
    return err;
}

static void assign_staves(song_t *s, bool split_all)
{
    for (uint32_t i = 0; i < s->n_notes; i++) {
        song_note_t *n = &s->notes[i];
        if (split_all || n->staff >= ORD_MANY) n->staff = n->pitch < 60 ? STAFF_BASS : STAFF_TREBLE;
        else n->staff = n->staff == 0 ? STAFF_TREBLE : STAFF_BASS;
    }
}

static song_err_t parse(midi_ctx_t *c, const uint8_t *data, size_t len)
{
    if (data == NULL || len < 14 || memcmp(data, "MThd", 4) != 0) {
        return fail(c, SONG_ERR_FORMAT, "not a MIDI file");
    }
    uint32_t hlen = be32(data + 4);
    if (hlen < 6 || hlen > len - 8) return fail(c, SONG_ERR_FORMAT, "bad header");
    uint16_t format = be16(data + 8), ntrk = be16(data + 10), div = be16(data + 12);
    if (format > 2) return fail(c, SONG_ERR_FORMAT, "unknown format");
    if (format == 2) return fail(c, SONG_ERR_UNSUPPORTED, "format 2 not supported");
    if (div & 0x8000) return fail(c, SONG_ERR_UNSUPPORTED, "SMPTE timing not supported");
    if (div == 0) return fail(c, SONG_ERR_FORMAT, "zero division");
    if (ntrk == 0) return fail(c, SONG_ERR_FORMAT, "no tracks");
    c->division = div;

    size_t pos = 8 + (size_t)hlen;
    for (unsigned done = 0; done < ntrk;) {
        if (len - pos < 8) {
            // Header overstating the track count is a common exporter bug: keep what we have
            if (done > 0) break;
            return fail(c, SONG_ERR_FORMAT, "missing track");
        }
        uint32_t clen = be32(data + pos + 4);
        if (clen > len - pos - 8) return fail(c, SONG_ERR_FORMAT, "truncated chunk");
        if (memcmp(data + pos, "MTrk", 4) == 0) {      // unknown chunks are skipped
            c->track = done;
            song_err_t err = parse_track(c, data + pos + 8, clen);
            if (err != SONG_OK) return err;
            done++;
        }
        pos += 8 + (size_t)clen;
    }

    song_t *s = c->song;
    if (s->n_notes == 0) return fail(c, SONG_ERR_EMPTY, "no notes");
    assign_staves(s, format == 0 || c->note_tracks < 2);

    // Length: end of the last note, rounded up to a whole bar
    uint64_t end = 0;
    for (uint32_t i = 0; i < s->n_notes; i++) {
        uint64_t e = (uint64_t)s->notes[i].start + s->notes[i].dur;
        if (e > end) end = e;
    }
    uint32_t bar = song_ticks_per_bar(s);
    if (bar) end = (end + bar - 1) / bar * bar;
    s->length = (uint32_t)end;
    song_finish(s);
    return SONG_OK;
}

song_err_t song_parse_midi(const uint8_t *data, size_t len, song_t *out, song_status_t *st)
{
    song_init(out);
    if (st) {
        st->code = SONG_OK;
        st->line = 0;
        st->msg[0] = '\0';
    }
    // Heap, not stack: the pending table is ~2 KB and tasks have small stacks
    midi_ctx_t *c = music_calloc(1, sizeof(*c));
    if (c == NULL) {
        if (st) {
            st->code = SONG_ERR_NOMEM;
            snprintf(st->msg, sizeof(st->msg), "midi: out of memory");
        }
        return SONG_ERR_NOMEM;
    }
    c->song = out;
    c->st = st;
    song_err_t err = parse(c, data, len);
    free(c);
    if (err != SONG_OK) song_free(out);
    return err;
}
