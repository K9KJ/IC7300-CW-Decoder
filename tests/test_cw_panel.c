/* CW panel logic: same text as the plain decoder, locks, HOLD, CLR and the tone display.
   Reads 12 kHz signed mono from stdin. */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "../src/cw_panel.h"

static int16_t pcm[2000000];

static unsigned loudest(const cw_tone *t) {
    unsigned best = 0;
    for (unsigned i = 0; i < CW_BINS; ++i) if (t->level[i] > t->level[best]) best = i;
    return CW_BIN_FIRST + CW_BIN_STEP * best;
}

int main(void) {
    static cw_panel p, q;
    static cw_live plain;
    size_t n = fread(pcm, 2, 2000000, stdin);
    unsigned peak = 0, hz = 0;
    for (size_t i = 0; i < n; ++i) {
        cw_panel_push(&p, pcm[i]);
        cw_live_push(&plain, pcm[i]);
        for (unsigned b = 0; !p.tone.n && b < CW_BINS; ++b)
            if (p.tone.level[b] > peak) { peak = p.tone.level[b]; hz = loudest(&p.tone); }
    }
    assert(!memcmp(p.live.lines, plain.lines, sizeof plain.lines));
    assert(p.live.total > 10 && peak > 60 && hz == 700);
    for (unsigned i = 0; i < CW_TRACE; ++i) assert(p.trace.point[i] <= 100);

    /* HOLD freezes the view while decoding goes on. */
    char last[CW_COLS + 1];
    strcpy(last, p.live.lines[CW_ROWS-1]);
    cw_panel_press(&p, CW_BTN_HOLD);
    cw_put(&p.live, 'X');
    assert(p.hold && !strcmp(p.held[CW_ROWS-1], last) && strcmp(p.live.lines[CW_ROWS-1], last));
    cw_panel_press(&p, CW_BTN_CLEAR);
    assert(!p.held[CW_ROWS-1][0] && !p.live.lines[CW_ROWS-1][0]);
    cw_panel_press(&p, CW_BTN_HOLD);
    assert(!p.hold);

    /* Locks keep the measured values through a break. With none measured they stay automatic. */
    cw_panel_press(&q, CW_BTN_SPEED);
    cw_panel_press(&q, CW_BTN_TONE);
    assert(!q.live.decoder.lock_wpm && !q.live.decoder.lock_hz);
    for (size_t i = 0; i < n / 2; ++i) cw_panel_push(&q, pcm[i]);
    unsigned wpm = q.live.decoder.wpm;
    cw_panel_press(&q, CW_BTN_SPEED);
    q.live.decoder.hz = 700;
    cw_panel_press(&q, CW_BTN_TONE);
    cw_live_break(&q.live);
    assert(wpm && q.live.decoder.wpm == wpm && q.live.decoder.lock_hz == 700);
    unsigned total = q.live.total;
    for (size_t i = 0; i < n; ++i) cw_panel_push(&q, pcm[i]);
    assert(q.live.decoder.wpm == wpm && q.live.total > total + 10);

    /* A tone lock ignores a signal 200 Hz away. */
    cw_live_break(&q.live);
    q.live.decoder.lock_hz = 900;
    total = q.live.total;
    for (size_t i = 0; i < n; ++i) cw_panel_push(&q, pcm[i]);
    assert(q.live.total <= total + 2);
    cw_panel_press(&q, CW_BTN_SPEED);
    cw_panel_press(&q, CW_BTN_TONE);
    assert(!q.live.decoder.lock_wpm && !q.live.decoder.lock_hz);
    puts("PASS");
    return 0;
}
