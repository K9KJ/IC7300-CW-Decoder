#ifndef CW_AUTO_H
#define CW_AUTO_H
/* CW decoder for one continuous signed 8 kHz mono stream. Zero initialize.
   Integer only, no variable division.

   Twenty-five narrow filters cover 400 through 1000 Hz and one is followed.
   Noise is judged in the other filters at about the same moment. The radio
   turns its gain up in a pause, so comparing the whole passband with its own
   past would hide the next dot or dash. Lengths are in ticks of 5 ms. */
#include <stdint.h>

#ifndef CW_ON
#define CW_STAY 2400    /* leave a silent station after this, 1/240 dit */
#define CW_DECAY 100
#define CW_ON 6         /* power over nearby noise that starts a mark */
#define CW_OFF 3        /* and that ends one */
#define CW_HOP 14       /* power over nearby noise that moves to a new station */
#define CW_STRONG 13    /* average mark over nearby noise, or print nothing */
#define CW_FIT 70       /* worst average timing error accepted, 1/240 dit */
#endif

enum { CW_TONES = 25, CW_TAPS = 10, CW_KEEP = 24, CW_FIFO = 64, CW_PRIME = 9 };

typedef struct {
    int16_t wave[400];                  /* 4096*sin, 25 Hz per step */
    uint16_t turn[CW_TONES];
    int32_t re[CW_TONES], im[CW_TONES], past[CW_TAPS][CW_TONES][2];
    uint32_t smooth[CW_TONES], quietest[CW_TONES], noise, peak;
    uint16_t busy[CW_TONES];            /* heard beside the followed station */
    unsigned ready, phase, tap, bin, last, seen;
    unsigned hz, wpm;                   /* zero until known */
    unsigned on, run, other;            /* state, its ticks, ticks against it */
    unsigned before, own, moved;        /* gap before a mark, ticks it led */
    uint8_t durations[CW_KEEP];         /* 10 ms units, bit 7 is a gap */
    uint8_t ticks[CW_KEEP], isgap[CW_KEEP];
    unsigned pos, marks, fit, best, strength, fresh;
    int bias;                           /* ticks added to marks by keying */
    uint16_t wait[CW_FIFO];             /* marks and gaps not yet read */
    unsigned waiting, primed, code, started, spaced, ended;
    char out[CW_FIFO];
    unsigned head, tail;
    unsigned lock_wpm, lock_hz;         /* zero is automatic */
} cw_auto;

static inline unsigned cw_distance(unsigned a, unsigned b) {
    return a > b ? a-b : b-a;
}

static inline void cw_begin(cw_auto *s) {
    static const int16_t quarter[81] = {
        0,80,161,241,321,401,481,561,641,720,799,878,956,1034,1112,1189,1266,
        1342,1418,1493,1567,1641,1715,1788,1860,1931,2001,2071,2140,2208,2276,
        2342,2408,2472,2536,2598,2660,2721,2780,2839,2896,2953,3008,3062,3115,
        3166,3217,3266,3314,3360,3406,3450,3492,3534,3574,3612,3650,3685,3720,
        3753,3784,3814,3843,3870,3896,3920,3942,3963,3983,4001,4017,4032,4046,
        4057,4068,4076,4083,4089,4093,4095,4096
    };
    for (unsigned n = 0; n < 400; ++n) {
        unsigned k = n % 160, v = (unsigned)quarter[k <= 80 ? k : 160-k];
        s->wave[n] = (int16_t)(n % 320 < 160 ? (int)v : -(int)v);
    }
    s->ready = 1;
}

/* Fit recent lengths to one or three dits and gaps to one, three or seven.
   Keying shape and noise lengthen marks and shorten gaps alike, so fit that
   offset too. The error is in 1/240 dit, which keeps speeds comparable. */
static inline void cw_timing(cw_auto *s) {
    unsigned best = ~0u, n = 0;
    for (unsigned i = 0; i < CW_KEEP; ++i) n += !!s->ticks[i];
    if (n < 3) return;
    for (unsigned speed = 5; speed <= 45; ++speed) {
        if (s->lock_wpm && speed != s->lock_wpm) continue;
        for (int bias = -1; bias <= 2; ++bias) {
            unsigned cost = 0;
            for (unsigned i = 0; i < CW_KEEP && cost < best; ++i) {
                if (!s->ticks[i]) continue;
                int len = s->ticks[i] + (s->isgap[i] ? bias : -bias);
                unsigned t = (unsigned)(len < 0 ? 0 : len) * speed, err = cw_distance(t,240);
                unsigned three = cw_distance(t,720) / 2;
                if (three < err) err = three;
                if (s->isgap[i]) {
                    unsigned seven = t > 1680 ? 0 : (1680-t) / 4;
                    if (seven < err) err = seven;
                }
                cost += err > 200 ? 200 : err;
            }
            cost += (unsigned)(bias < 0 ? -bias : bias) * n;
            if (cost < best) { best = cost; s->wpm = speed; s->bias = bias; }
        }
    }
    /* Average error, without dividing. */
    unsigned mean = 0;
    while (best >= n) { best -= n; ++mean; }
    s->fit = mean;
}

static inline void cw_say(cw_auto *s, char ch) {
    unsigned next = (s->head + 1) % CW_FIFO;
    if (next != s->tail) { s->out[s->head] = ch; s->head = next; }
}

static inline char cw_letter(unsigned code) {
    static const char tree[] =
        "  ETIANMSURWDKGOHVF*L*PJBXCYZQ**"
        "54*3***2**+****16=/***(*7***8*90";
    if (code < 64) return tree[code];
    if (code == 76) return '?';         /* ..--.. */
    if (code == 85) return '.';         /* .-.-.- */
    if (code == 115) return ',';        /* --..-- */
    if (code == 90) return '@';         /* .--.-. */
    if (code == 97) return '-';         /* -....- */
    return '*';
}

/* Uneven or faint marks are noise, not Morse. */
static inline void cw_print(cw_auto *s) {
    if (s->fit > CW_FIT || s->strength < 16*CW_STRONG) return;
    if (s->spaced && s->started) cw_say(s,' ');
    cw_say(s,cw_letter(s->code));
    s->started = 1;
}

/* Turn waiting lengths into text with the latest fit. */
static inline void cw_read(cw_auto *s) {
    for (unsigned i = 0; i < s->waiting; ++i) {
        int len = (s->wait[i] & 0x7fff) + (s->wait[i] >> 15 ? s->bias : -s->bias);
        unsigned t = (unsigned)(len < 0 ? 0 : len) * s->wpm;
        if (!(s->wait[i] >> 15)) {
            s->code = (s->code ? s->code : 1) * 2 + (t >= 480);
            if (s->code > 127) s->code = 128;
        } else if (t >= 480 && s->code) {
            cw_print(s);
            s->code = 0;
            s->spaced = t >= 1200;
        } else if (t >= 1200) s->spaced = 1;
    }
    s->waiting = 0;
}

static inline void cw_note(cw_auto *s, unsigned len, unsigned gap) {
    if (s->waiting < CW_FIFO) s->wait[s->waiting++] = (uint16_t)(len | gap << 15);
    if (gap ? len <= 200 : len <= 160) {
        s->ticks[s->pos] = (uint8_t)len;
        s->isgap[s->pos] = (uint8_t)gap;
        s->durations[s->pos] = (uint8_t)((len+1)/2 | gap << 7);
        s->pos = (s->pos + 1) % CW_KEEP;
        cw_timing(s);
    }
    if (!gap) {
        ++s->marks;
        ++s->fresh;
        if (s->marks == 1) s->strength = 16*s->best;
        else s->strength = s->strength - s->strength/8 + 2*s->best;
        s->best = 0;
    }
}

/* Follow a new station. Its speed and level are unknown. */
static inline void cw_move(cw_auto *s, unsigned bin) {
    s->bin = bin;
    s->peak = 0;
    s->marks = s->primed = s->waiting = s->code = 0;
    s->fit = ~0u;
    s->strength = s->fresh = 0;
    s->spaced = 1;
    for (unsigned i = 0; i < CW_KEEP; ++i) s->ticks[i] = s->durations[i] = 0;
    s->pos = 0;
}

static inline char cw_auto_push(cw_auto *s, int16_t sample) {
    if (!s->ready) cw_begin(s);
    int32_t x = sample / 4;
    for (unsigned i = 0; i < CW_TONES; ++i) {
        unsigned n = s->turn[i];
        s->re[i] += x * s->wave[n+80];
        s->im[i] += x * s->wave[n];
        n += 16 + i;
        s->turn[i] = (uint16_t)(n >= 320 ? n - 320 : n);
    }
    char ch = 0;
    if (s->tail != s->head) {
        ch = s->out[s->tail];
        s->tail = (s->tail + 1) % CW_FIFO;
    }
    if (++s->phase < 40) return ch;
    s->phase = 0;

    /* Power in each filter over the last 20, 30 or 50 ms, weighted to the
       middle. Slower code allows a narrower filter. */
    uint32_t p[CW_TONES], base = 0;
    s->tap = (s->tap + 1) % CW_TAPS;
    for (unsigned i = 0; i < CW_TONES; ++i) {
        static const int8_t shape[3][CW_TAPS] = {
            {0,0,1,2,3,3,2,1,0,0}, {0,0,0,2,4,4,2,0,0,0}, {1,1,1,1,2,2,1,1,1,1}};
        const int8_t *weight = shape[s->fit > 40 ? 0 : s->wpm >= 28 ? 1 : s->wpm <= 15 && s->marks >= 16 && s->fit <= 25 ? 2 : 0];
        int32_t a = 0, b = 0;
        s->past[s->tap][i][0] = s->re[i] / 16384;
        s->past[s->tap][i][1] = s->im[i] / 16384;
        s->re[i] = s->im[i] = 0;
        for (unsigned k = 0; k < CW_TAPS; ++k) {
            unsigned at = (s->tap + 1 + k) % CW_TAPS;
            a += weight[k] * s->past[at][i][0];
            b += weight[k] * s->past[at][i][1];
        }
        a /= 8; b /= 8;
        p[i] = (uint32_t)((int64_t)a*a + (int64_t)b*b) / 4;
        s->smooth[i] += p[i]/32;
        s->smooth[i] -= s->smooth[i]/32;
    }
    /* Each filter's own quiet level shows which ones the radio passes. It rises
       slowly, so that a dash does not count as noise. */
    for (unsigned i = 0; i < CW_TONES; ++i) {
        uint32_t *q = &s->quietest[i];
        if (p[i] < *q) *q -= (*q - p[i])/16; else *q += *q/64 + 16;
        if (*q > base) base = *q;
    }

    unsigned lo = 0, hi = CW_TONES - 1;
    if (s->lock_hz) {
        unsigned at = (s->lock_hz - 400 + 12) / 25;
        lo = at > 2 ? at - 2 : 0;
        hi = at + 2 < CW_TONES ? at + 2 : CW_TONES - 1;
    }
    unsigned top = lo, loud = lo;
    for (unsigned i = lo; i <= hi; ++i) {
        if (p[i] > p[top] && s->quietest[i] >= base/8) top = i;
        if (s->smooth[i] > s->smooth[loud]) loud = i;
        if (s->busy[i]) --s->busy[i];
    }
    if (s->bin < lo || s->bin > hi) cw_move(s,loud);
    /* Noise now: every passed filter away from this station and the loudest. */
    uint32_t near = 0, used = 0;
    for (unsigned i = 0; i < CW_TONES; ++i)
        if (s->quietest[i] >= base/8 && cw_distance(i,top) > 2 && cw_distance(i,s->bin) > 2) {
            near += p[i]/32;
            ++used;
        }
    /* 32/used in sixteenths */
    static const uint16_t share[CW_TONES+1] = {
        0,512,256,171,128,102,85,73,64,57,51,47,43,39,37,34,32,30,28,27,26,24,23,22,21,20};
    near = near/16*share[used];
    /* The spectrum is broad while a mark starts or stops, so a move needs a
       signal that stays clear of this one. */
    if (cw_distance(top,s->bin) <= 2 || p[top]/CW_HOP <= near + 8) s->seen = 0;
    else s->seen = cw_distance(top,s->last) < 2 ? s->seen + 1 : 1;
    s->last = top;
    unsigned quiet = s->on ? 0 : s->run;
    /* Another station heard while this one sends is not a reply to it. */
    if (s->on && cw_distance(top,s->bin) > 2 && p[s->bin] >= p[top]/8) s->busy[top] = 600;
    if (s->seen >= 5 && p[top]/4 > p[s->bin] &&
        (s->on ? s->seen >= 12 && p[top]/16 > p[s->bin] : !s->marks || quiet > 300 ||
         (quiet*s->wpm >= CW_STAY && !s->busy[top]))) {
        cw_read(s);
        cw_move(s,top);
        s->noise = near;
        s->run = s->other = s->seen;
        s->on = 0;
        s->moved = 1;
    } else if (loud != s->bin && cw_distance(loud,s->bin) <= 2 &&
               s->smooth[loud]/5 > s->smooth[s->bin]/4)
        s->bin += loud > s->bin ? 1 : -1;

    uint32_t level = p[s->bin];
    s->noise += near/16;
    s->noise -= s->noise/16;
    if (level > s->peak) s->peak += (level - s->peak)/2;
    else s->peak -= s->peak/CW_DECAY;

    /* Half the peak level is a quarter of its power. */
    uint32_t start = s->peak/4, stop = s->peak/6, floor = s->noise/4*3 + near/4 + 4;
    if (start < CW_ON*floor) start = CW_ON*floor;
    if (stop < CW_OFF*floor) stop = CW_OFF*floor;
    unsigned key = level > (s->on ? stop : start);

    if (key) while (s->best < 40 && level >= (uint64_t)floor*(s->best+1)) ++s->best;
    if (s->run < 1000) ++s->run;
    s->other = key == s->on ? 0 : s->other + 1;
    /* A third of a dit is too short to be keying. */
    unsigned least = 2;
    if (s->wpm && s->fit <= CW_FIT) while (least < 8 && (least+1)*s->wpm <= 84) ++least;
    if (s->on && key && level >= p[top]/8) ++s->own;
    if (s->other >= least) {
        unsigned len = s->run - s->other;
        s->run = s->other;
        if (!s->on) {
            s->before = len;
            s->own = s->moved ? s->other : 0;
            s->moved = 0;
        } else if (s->own*3 < len) {
            /* Clicks from a stronger station. Still in the same gap. */
            s->run += s->before + len;
            s->best = 0;
        } else {
            s->hz = 400 + 25*s->bin;
            s->ended = 0;
            if (s->waiting || s->code || s->started) cw_note(s,s->before,1);
            cw_note(s,len,0);
            /* Wait for a few marks before trusting the speed. */
            if (s->marks >= CW_PRIME && s->fresh >= 3) s->primed = 1;
            if (s->primed || s->waiting > CW_FIFO - 4) cw_read(s);
        }
        s->on = !s->on;
        s->other = 0;
    }
    if (!s->on) {
        unsigned gone = s->run*s->wpm, over = s->run >= 200 && gone >= 2640 && !s->ended;
        /* Finish a character without waiting for the next one. */
        if (over) s->primed = s->fresh >= 3;
        if (s->primed && s->code && gone >= 600) {
            cw_read(s);
            if (s->code) {
                cw_print(s);
                s->code = s->spaced = 0;
            }
        }
        if (over) {
            /* After a long silence, one or two stray marks are noise. */
            s->hz = s->primed = s->fresh = s->waiting = s->code = 0;
            s->spaced = s->ended = 1;
        }
    }
    return ch;
}
#endif
