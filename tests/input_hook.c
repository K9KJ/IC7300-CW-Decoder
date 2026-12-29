/* Host check of the patched hb_input_hook. test_loader.py supplies HOOK_SOURCE,
 * the function text cut from the patched loader.c. */
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

static struct { uint32_t input_grab; } g_api;
static volatile uint8_t fw_fp_regs[32], fw_fp_latched[32], tx_status;
static int polls, transmit_presses, other_presses, visit;
#define FW_FP_KEYS_FIRST 0x0d
#define FW_FP_KEYS_LAST  0x11
#define FW_FP_TOUCH_TAG  0x13

/* Model of the documented scanner: one key byte per pass, rotating. */
static void fw_ui_input_poll_tick(void)
{
    int k = FW_FP_KEYS_FIRST + visit++ % 5;
    uint8_t pressed = fw_fp_regs[k] & (uint8_t)~fw_fp_latched[k];
    polls++;
    if (k == FW_FP_KEYS_FIRST && (pressed & 1)) { transmit_presses++; tx_status = 0; }
    if (pressed & (k == FW_FP_KEYS_FIRST ? 0xfe : 0xff)) other_presses++;
    fw_fp_latched[k] = fw_fp_regs[k];
}
#include HOOK_SOURCE

static void reset(int grab, int tx, int offset)
{
    memset((void *)fw_fp_regs, 0, 32); memset((void *)fw_fp_latched, 0, 32);
    fw_fp_regs[FW_FP_TOUCH_TAG] = 0xff;
    g_api.input_grab = grab; tx_status = tx ? 0x80 : 0;
    polls = transmit_presses = other_presses = 0; visit = offset;
}
static void run(int n) { while (n--) hb_input_hook(); }
#define CHECK(x) do { if (!(x)) { printf("FAIL line %d: %s\n", __LINE__, #x); return 1; } } while (0)

int main(void)
{
    reset(0, 0, 0); run(7); CHECK(polls == 7);                  /* no app: stock behavior */
    reset(1, 0, 0); fw_fp_regs[0x0d] = 0x09; run(20);           /* receive: all keys hidden */
    CHECK(polls == 0 && fw_fp_latched[0x0d] == 0x09);
    for (int offset = 0; offset < 5; offset++)
        for (int touching = 0; touching < 2; touching++) {
            reset(1, 1, offset);
            fw_fp_regs[FW_FP_TOUCH_TAG] = touching ? 0 : 0xff;
            run(12);
            CHECK(touching ? polls == 0 : polls == 12);
            fw_fp_regs[0x0d] = 0x09;                            /* TRANSMIT and MENU together */
            fw_fp_regs[0x0e] = 0x10;                            /* and EXIT */
            run(6);
            CHECK(transmit_presses == 1 && other_presses == 0 && !tx_status);
            fw_fp_regs[0x0d] = fw_fp_regs[0x0e] = 0; run(12);
            fw_fp_regs[0x0d] = 1; run(12);                      /* cannot start a transmission */
            CHECK(transmit_presses == 1);
            g_api.input_grab = 0; run(12);                      /* held key: no late press */
            CHECK(transmit_presses == 1);
        }
    puts("input hook passed");
    return 0;
}
