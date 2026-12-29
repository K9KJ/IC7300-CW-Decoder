/* Lost-audio counter: steady audio, clock tolerance, gaps, drops, stalls, transmit. */
#include <assert.h>
#include <stdio.h>
#include "../src/cw_live.h"

static uint32_t run(cw_loss *l, uint32_t *now, unsigned ms, unsigned per_ms_x100) {
    uint32_t sent = 0;
    for (unsigned t = 10; t <= ms; t += 10) {
        uint32_t due = (uint32_t)((uint64_t)t * per_ms_x100 / 100);
        *now += 10;
        cw_loss_update(l, *now, due - sent, 0, 0, 1, 1);
        sent = due;
    }
    return l->blocks;
}

int main(void) {
    cw_loss l = {0};
    uint32_t now = 0xffffff00u;             /* crosses the tick rollover */
    cw_loss_update(&l, now, 0, 0, 0, 1, 1);
    assert(run(&l, &now, 60000, 1200) == 0);
    assert(run(&l, &now, 60000, 1195) == 0);   /* 0.4 % slow clock */
    assert(run(&l, &now, 60000, 1205) == 0);

    l = (cw_loss){0};                       /* short gaps are filled, so length is right */
    cw_loss_update(&l, 0, 0, 0, 0, 1, 1);
    for (unsigned t = 1; t <= 200; ++t) cw_loss_update(&l, t * 10, 120, t, 0, 1, 1);
    assert(l.blocks == 200);

    l = (cw_loss){0};                       /* dropped samples count once, in blocks */
    cw_loss_update(&l, 0, 0, 0, 0, 1, 1);
    for (unsigned t = 1; t <= 200; ++t) cw_loss_update(&l, t * 10, 110, 0, t * 10, 1, 1);
    assert(l.blocks == 2000 / 9);

    l = (cw_loss){0};                       /* a 50 ms stall the SDK does not report */
    cw_loss_update(&l, 0, 0, 0, 0, 1, 1);
    for (unsigned t = 1; t <= 200; ++t)
        cw_loss_update(&l, t * 10, t > 20 && t <= 25 ? 0 : 120, 0, 0, 1, 1);
    assert(l.blocks == 600 / 9);

    l = (cw_loss){0};                       /* no audio at all */
    cw_loss_update(&l, 0, 0, 0, 0, 1, 1);
    for (unsigned t = 1; t <= 300; ++t) cw_loss_update(&l, t * 10, 0, 0, 0, 1, 1);
    assert(l.blocks >= 3900);

    l = (cw_loss){0};                       /* transmit is not lost receive audio */
    cw_loss_update(&l, 0, 0, 0, 0, 1, 1);
    for (unsigned t = 1; t <= 500; ++t) cw_loss_update(&l, t * 10, 0, t, t * 9, 0, 1);
    cw_loss_update(&l, 5010, 120, 500, 4500, 1, 1);
    for (unsigned t = 502; t <= 900; ++t) cw_loss_update(&l, t * 10, 120, 500, 4500, 1, 1);
    assert(l.blocks == 0);
    puts("PASS lost-audio counter");
    return 0;
}
