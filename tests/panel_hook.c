/* Touch routing for a panel over the stock screen. The keys must never stay blocked. */
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

enum { FW_FP_KEYS_FIRST = 0x0d, FW_FP_KEYS_LAST = 0x11, FW_FP_TOUCH_TAG = 0x13,
       FW_FP_TOUCH_X = 0x14, FW_FP_TOUCH_Y = 0x16 };
static uint8_t fw_fp_regs[32], fw_fp_latched[32], tx_status;
static uint32_t fw_tick_ms = 0xfffffff0u;       /* crosses the tick rollover */
static struct { uint32_t input_grab, touch_top, touch, tap; } g_api;
static unsigned polls;
static void fw_ui_input_poll_tick(void) { ++polls; }
#include HOOK_SOURCE

static void report(unsigned tag, unsigned x, unsigned y) {
    fw_fp_regs[0x13] = (uint8_t)tag;
    fw_fp_regs[0x14] = (uint8_t)(x >> 8); fw_fp_regs[0x15] = (uint8_t)x;
    fw_fp_regs[0x16] = (uint8_t)(y >> 8); fw_fp_regs[0x17] = (uint8_t)y;
}
static bool stock_polled(unsigned ms) {
    unsigned before = polls;
    fw_tick_ms += ms;
    hb_input_hook();
    return polls > before;
}

int main(void) {
    for (int kind = 0; kind < 2; ++kind) {
        #define LIFT() (kind ? report(0xff, 100, 260) : report(0, 9999, 9999))
        g_api.touch_top = 0; g_api.tap = 0; tx_status = 0;
        LIFT(); assert(stock_polled(1) && !g_api.touch);
        report(0, 100, 260); assert(stock_polled(1));                   /* no panel */
        LIFT(); assert(stock_polled(1) && !g_api.tap);

        g_api.touch_top = 150;
        report(0, 100, 149); assert(stock_polled(1));                   /* above it */
        report(0, 100, 260); assert(stock_polled(1));                   /* slid onto it */
        LIFT(); assert(stock_polled(1) && !g_api.tap);

        report(0, 100, 260); assert(!stock_polled(1));                  /* ours */
        assert(g_api.touch == (1u << 31 | 100u << 16 | 260));
        LIFT(); assert(stock_polled(1) && !g_api.touch);
        assert(g_api.tap == (1u << 31 | 100u << 16 | 260));
        g_api.tap = 0;

        report(0, 100, 260); assert(!stock_polled(1) && !stock_polled(2999));
        assert(stock_polled(2) && stock_polled(60000));                 /* stuck finger */
        LIFT(); assert(stock_polled(1) && !g_api.tap);

        report(0, 100, 260); assert(!stock_polled(1));
        tx_status = 0x80; assert(stock_polled(1));                      /* transmit began */
        LIFT(); assert(stock_polled(1) && !g_api.tap);
        tx_status = 0;

        report(0, 100, 260); assert(!stock_polled(1));
        g_api.touch_top = 0; assert(stock_polled(1));                   /* panel went away */
        LIFT(); assert(stock_polled(1) && !g_api.tap);
    }
    puts("PASS");
    return 0;
}
