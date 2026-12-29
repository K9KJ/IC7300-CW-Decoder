#ifndef CW_PANEL_H
#define CW_PANEL_H
/* CW panel state without radio dependencies. Zero initialize. */
#include "cw_font.h"
#include "cw_live.h"

enum { CW_SPAN = 512, CW_FALL = 40, CW_TRACE = 90 };

/* Tone display: 48 Goertzel bins over 64 ms of 8 kHz audio, triangular window. */
typedef struct {
    int32_t a[CW_BINS], b[CW_BINS];
    unsigned n, floor, rows;
    uint8_t level[CW_BINS], fall[CW_FALL][CW_BINS];
} cw_tone;

/* Eight steps per doubling of power, about 0.38 dB each. */
static inline unsigned cw_log(uint64_t v) {
    unsigned e = 0;
    while (v >= 16) { v >>= 1; ++e; }
    return v < 8 ? 0 : (e << 3) + (unsigned)(v - 8);
}

static inline int cw_tone_push(cw_tone *t, int16_t sample) {
    int window = t->n < CW_SPAN/2 ? (int)t->n : CW_SPAN - 1 - (int)t->n;
    int32_t x = sample / 16 * window / (CW_SPAN/2);
    for (unsigned i = 0; i < CW_BINS; ++i) {
        int32_t v = x + (int32_t)(((int64_t)cw_bin_coeff[i] * t->a[i]) / 16384) - t->b[i];
        t->b[i] = t->a[i];
        t->a[i] = v;
    }
    if (++t->n < CW_SPAN) return 0;
    t->n = 0;
    unsigned sum = 0, raw[CW_BINS];
    for (unsigned i = 0; i < CW_BINS; ++i) {
        int64_t a = t->a[i], b = t->b[i];
        int64_t p = a*a + b*b - cw_bin_coeff[i]*a/16384*b;
        raw[i] = cw_log(p > 0 ? (uint64_t)p : 0);
        sum += raw[i];
        t->a[i] = t->b[i] = 0;
    }
    /* The floor follows quiet spans quickly and loud spans slowly. */
    unsigned mean = sum / CW_BINS;
    if (!t->floor || mean < t->floor) t->floor = mean;
    else t->floor += (mean - t->floor + 15) / 16;
    for (unsigned r = CW_FALL - 1; r; --r)
        for (unsigned i = 0; i < CW_BINS; ++i) t->fall[r][i] = t->fall[r-1][i];
    for (unsigned i = 0; i < CW_BINS; ++i) {
        unsigned v = raw[i] > t->floor ? raw[i] - t->floor : 0;
        t->level[i] = t->fall[0][i] = v > 127 ? 127 : (uint8_t)v;
    }
    ++t->rows;
    return 1;
}

/* Keying trace: one point per 20 ms, square root of power against the envelope. */
typedef struct {
    uint32_t power, n, top;
    uint8_t point[CW_TRACE];
} cw_trace;

static inline unsigned cw_root(uint32_t v) {
    unsigned r = 0;
    for (unsigned bit = 1u << 15; bit; bit >>= 1)
        if ((uint64_t)(r + bit) * (r + bit) <= v) r += bit;
    return r;
}

static inline void cw_trace_push(cw_trace *t, int16_t sample) {
    int x = sample / 32;
    t->power += (uint32_t)(x*x) / 32;
    if (++t->n < 160) return;
    unsigned v = cw_root(t->power);
    t->n = t->power = 0;
    if (v > t->top) t->top = v; else t->top -= t->top / 128;
    unsigned full = t->top < 40 ? 40 : t->top;
    for (unsigned i = 0; i + 1 < CW_TRACE; ++i) t->point[i] = t->point[i+1];
    t->point[CW_TRACE-1] = (uint8_t)(v * 100 / full > 100 ? 100 : v * 100 / full);
}

typedef struct {
    cw_live live;
    cw_tone tone;
    cw_trace trace;
    unsigned hold;
    char held[CW_ROWS][CW_COLS + 1];
} cw_panel;

static inline void cw_panel_push(cw_panel *p, int16_t pcm12) {
    int16_t pcm8[1];
    if (!cw_resample(&p->live, pcm12, pcm8)) return;
    char ch = cw_auto_push(&p->live.decoder, pcm8[0]);
    if (ch) cw_put(&p->live, ch);
    cw_tone_push(&p->tone, pcm8[0]);
    cw_trace_push(&p->trace, pcm8[0]);
}

enum { CW_BTN_NONE = -1, CW_BTN_HOLD, CW_BTN_CLEAR, CW_BTN_SPEED, CW_BTN_TONE, CW_BTN_CLOSE };

static inline void cw_panel_hold(cw_panel *p) {
    p->hold = !p->hold;
    for (unsigned r = 0; r < CW_ROWS; ++r)
        for (unsigned j = 0; j <= CW_COLS; ++j) p->held[r][j] = p->live.lines[r][j];
}

/* A lock keeps the current value. With nothing measured yet it stays automatic. */
static inline void cw_panel_press(cw_panel *p, int button) {
    cw_auto *d = &p->live.decoder;
    if (button == CW_BTN_HOLD) cw_panel_hold(p);
    if (button == CW_BTN_SPEED) d->lock_wpm = d->lock_wpm ? 0 : d->wpm;
    if (button == CW_BTN_TONE) d->lock_hz = d->lock_hz ? 0 : d->hz;
    if (button == CW_BTN_CLEAR) {
        cw_live_clear(&p->live);
        for (unsigned r = 0; r < CW_ROWS; ++r) p->held[r][0] = 0;
    }
}
#endif
