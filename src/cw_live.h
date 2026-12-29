#ifndef CW_LIVE_H
#define CW_LIVE_H
/* Receive-only CW text from 12 kHz signed mono audio. Zero initialize. */
#include "cw_auto.h"

#ifndef CW_WIDTH
#define CW_WIDTH 24
#endif
enum { CW_ROWS = 4, CW_COLS = CW_WIDTH };

typedef struct {
    cw_auto decoder;
    int16_t mid[32];
    unsigned pos, phase, column, total, dirty;
    char lines[CW_ROWS][CW_COLS + 1];
} cw_live;

/* 12 to 8 kHz. Interpolate by two and decimate by three through one
   Blackman-windowed sinc, 3 kHz cutoff at 24 kHz, Q15 with gain two. */
static inline int cw_resample(cw_live *s, int16_t in, int16_t out[1]) {
    static const int16_t taps[63] = {
        0,-1,-2,0,9,20,22,0,-46,-89,
        -84,0,144,260,232,0,-360,-625,-539,0,
        793,1354,1157,0,-1710,-2984,-2654,0,4733,10256,
        14688,16383,14688,10256,4733,0,-2654,-2984,-1710,0,
        1157,1354,793,0,-539,-625,-360,0,232,260,
        144,0,-84,-89,-46,0,22,20,9,0,
        -2,-1,0
    };
    s->pos = (s->pos - 1) & 31u;
    s->mid[s->pos] = in;
    /* Input n makes 24 kHz samples 2n and 2n+1. Keep every third. */
    unsigned phase = s->phase;
    s->phase = phase == 2 ? 0 : phase + 1;
    if (phase == 2) return 0;
    int64_t sum = 0;
    for (unsigned i = phase; i < 63; i += 2)
        sum += (int32_t)s->mid[(s->pos + i/2) & 31u] * taps[i];
    int32_t y = (int32_t)((sum + 16384) >> 15);
    out[0] = y > 32767 ? 32767 : y < -32768 ? -32768 : (int16_t)y;
    return 1;
}

static inline void cw_put(cw_live *s, char ch) {
    if (s->column == CW_COLS) {
        for (unsigned r = 0; r + 1 < CW_ROWS; ++r)
            for (unsigned j = 0; j <= CW_COLS; ++j)
                s->lines[r][j] = s->lines[r+1][j];
        s->column = 0;
        s->lines[CW_ROWS-1][0] = 0;
    }
    if (ch == ' ' && !s->column) return;
    s->lines[CW_ROWS-1][s->column++] = ch;
    s->lines[CW_ROWS-1][s->column] = 0;
    ++s->total;
    s->dirty = 1;
}

static inline void cw_live_push(cw_live *s, int16_t pcm12) {
    int16_t pcm8[1];
    if (cw_resample(s, pcm12, pcm8)) {
        char ch = cw_auto_push(&s->decoder, pcm8[0]);
        if (ch) cw_put(s, ch);
    }
}

/* Forget partial Morse, speed and pitch after lost audio or transmit.
   Text already shown and any locks stay. */
static inline void cw_live_break(cw_live *s) {
    unsigned wpm = s->decoder.lock_wpm, hz = s->decoder.lock_hz;
    s->decoder = (cw_auto){0};
    s->decoder.wpm = s->decoder.lock_wpm = wpm;
    s->decoder.lock_hz = hz;
    for (unsigned i = 0; i < 32; ++i) s->mid[i] = 0;
    s->pos = s->phase = 0;
}

static inline void cw_live_clear(cw_live *s) {
    for (unsigned r = 0; r < CW_ROWS; ++r) s->lines[r][0] = 0;
    s->column = 0;
    s->dirty = 1;
}

/* Lost receive audio in 0.75 ms blocks. The SDK counts gaps of up to four
   blocks and samples dropped from a full queue. It restarts silently after a
   longer stall, so also compare arrivals with the clock about once a second.
   A shortfall under 10 ms per check is ignored as clock tolerance. */
typedef struct {
    uint32_t start, got, gaps, drops, part, blocks;
    unsigned on;
} cw_loss;

static inline void cw_loss_update(cw_loss *l, uint32_t now, uint32_t n,
                                  uint32_t gaps, uint32_t drops,
                                  unsigned receiving, unsigned drained) {
    if (!receiving || !l->on) {
        l->on = receiving;
        l->start = now;
        l->got = 0;
        l->gaps = gaps;
        l->drops = drops;
        return;
    }
    uint32_t dropped = drops - l->drops;
    l->blocks += gaps - l->gaps;
    l->gaps = gaps;
    l->drops = drops;
    l->part += dropped;
    l->blocks += l->part / 9;
    l->part %= 9;
    l->got += n + dropped;
    if (now - l->start >= 1000 && drained) {
        uint32_t want = (now - l->start) * 12;
        if (want > l->got + 120) l->blocks += (want - l->got) / 9;
        l->start = now;
        l->got = 0;
    }
}
#endif
