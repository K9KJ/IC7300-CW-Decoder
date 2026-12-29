/* CW DECODE panel built into the loader image. Receive only: reads demodulated
   audio and draws under the scope. No keying, settings or file calls.

   The panel never grabs input. The loader gives it touches that start inside
   the panel; Icom's firmware keeps every key, dial and other touch. It shows
   only while Icom leaves that part of the main screen blank, so any menu or
   popup hides it. */
#ifdef HOST_TEST
#include "cw_live.h"
#include <stdio.h>
int main(void) {
    static cw_live s;
    int16_t x;
    while (fread(&x, sizeof x, 1, stdin) == 1) cw_live_push(&s, x);
    for (unsigned r = 0; r < CW_ROWS; ++r) puts(s.lines[r]);
    return 0;
}
#else
#define CW_WIDTH 28
#include "cw_panel.h"
#include "hb/abi.h"
#include "hb/app.h"
#include "hb/audio.h"
#include "hb/firmware.h"
#include "hb/gfx.h"
#include "hb/input.h"

struct hb_loader_api *hb__runtime_api(void);

/* Same transmit status bit as the loader. Unconfirmed on a US radio. */
#define TX_ACTIVE ((*(volatile uint8_t *)0x203902d4u) >> 7)
#define GR2(off) FW_VDC5_REG(FW_VDC5_GR2, off)
#define GR3(off) FW_VDC5_REG(FW_VDC5_GR3, off)
enum { SD_CARD_SCREEN = 0x2f, TOP = 150, H = HB_SCREEN_H - TOP, W = HB_SCREEN_W, STRIDE = W * 2 };

cw_panel panel;
cw_loss loss;
volatile uint32_t received, breaks, gaps, draws, paused, visible;
static int back, pressed = CW_BTN_NONE;
static uint32_t flip_ms;

#define GREEN HB_RGB(112,224,112)
#define AMBER HB_RGB(255,199,81)
#define RED HB_RGB(255,92,92)
#define GREY HB_RGB(150,150,150)

/* ---- overlay ---- */

static void clean(const void *p, uint32_t len) {
    for (uint32_t a = (uint32_t)p & ~31u; a < (uint32_t)p + len; a += 32)
        __asm__ volatile("mcr p15, 0, %0, c7, c10, 1" :: "r"(a) : "memory");
    __asm__ volatile("dsb" ::: "memory");
}

static hb_canvas canvas(void) {
    return (hb_canvas){(hb_color *)(back ? HB_FB1 : HB_FB0), W, H, W};
}

static bool applied(void *arg) {
    (void)arg;
    return !(GR3(GR_UPDATE) & 0x111) || hb_millis() - flip_ms > 50;
}

static void update(uint32_t bits) {
    GR3(GR_UPDATE) |= bits;
    flip_ms = hb_millis();
    hb_wait_until(applied, 0);
}

/* Only over a panel laid out the way we expect. */
static bool layout_ok(void) {
    return !(GR2(GR_FLM6) >> 28) && ((GR2(GR_FLM6) >> 16) & 0x7ff) == W - 1 &&
           ((GR2(GR_FLM5) >> 16) & 0x7ff) == HB_SCREEN_H - 1 &&
           ((GR2(GR_FLM3) >> 16) & 0x7fff) == STRIDE;
}

/* Same blended RGB565 setup Icom uses for its own layer, but shorter and lower.
   Written on every frame, because a power button restart resets the layer. */
static void show(void) {
    uint32_t v = GR2(GR_AB2), area = (((v >> 16) + TOP) << 16) | H;
    hb_canvas c = canvas();
    clean(c.pixels, STRIDE * H);
    GR3(GR_FLM1) = GR2(GR_FLM1);
    GR3(GR_FLM2) = (uint32_t)c.pixels;
    GR3(GR_FLM3) = GR2(GR_FLM3);
    GR3(GR_FLM4) = GR2(GR_FLM4);
    GR3(GR_FLM5) = ((uint32_t)(H - 1) << 16) | (GR2(GR_FLM5) & 0xffff);
    GR3(GR_FLM6) = GR2(GR_FLM6);
    GR3(GR_AB2) = GR3(GR_AB4) = area;
    GR3(GR_AB3) = GR3(GR_AB5) = GR2(GR_AB3);
    GR3(GR_AB6) = 0;
    GR3(GR_AB7) = 0x00ff0000;
    GR3(GR_AB1) = (GR3(GR_AB1) & ~0xd003u) | 3;
    GR3(GR_FLM_RD) |= 1;
    back ^= 1;
    update(0x111);
}

static void hide(void) {
    if (!visible) return;
    visible = 0;
    pressed = CW_BTN_NONE;
    hb__runtime_api()->touch_top = 0;
    hb__runtime_api()->tap = 0;
    GR3(GR_AB1) = (GR3(GR_AB1) & ~3u) | 1;
    GR3(GR_FLM_RD) &= ~1u;
    update(0x11);
}

/* Has Icom left our part of the main screen black? */
static bool blank(void) {
    if (fw_current_screen != 0 || !layout_ok()) return false;
    const volatile uint16_t *p = (const volatile uint16_t *)GR2(GR_FLM2);
    if (!p) return false;
    for (int y = TOP + 6; y < HB_SCREEN_H; y += 6)
        for (int x = y % 7; x < W; x += 7)
            if (p[y*W + x]) return false;
    return true;
}

/* ---- drawing ---- */

static hb_color mix(hb_color bg, hb_color fg, unsigned a) {
    unsigned r = ((bg >> 11) * (15-a) + (fg >> 11) * a) / 15;
    unsigned g = (((bg >> 5) & 63) * (15-a) + ((fg >> 5) & 63) * a) / 15;
    unsigned b = ((bg & 31) * (15-a) + (fg & 31) * a) / 15;
    return (hb_color)(r << 11 | g << 5 | b);
}

static void text(hb_canvas *c, int x, int y, const char *s, hb_color color) {
    for (; *s; ++s, x += CW_FONT_W) {
        unsigned ch = (uint8_t)*s;
        if (ch < CW_FONT_FIRST || ch > CW_FONT_LAST) ch = '?';
        const uint8_t *g = cw_font[ch - CW_FONT_FIRST];
        if (x < 0 || x + CW_FONT_W > c->w || y < 0 || y + CW_FONT_H_PX > c->h) continue;
        for (int i = 0; i < CW_FONT_W * CW_FONT_H_PX; ++i) {
            unsigned a = i & 1 ? g[i/2] & 15 : g[i/2] >> 4;
            hb_color *p = &c->pixels[(y + i / CW_FONT_W) * c->stride + x + i % CW_FONT_W];
            if (a) *p = mix(*p, color, a);
        }
    }
}

static int width(const char *s) { int n = 0; while (s[n]) ++n; return n * CW_FONT_W; }

static char *number(char *end, unsigned v) {
    *end = 0;
    do *--end = (char)('0' + v % 10); while (v /= 10);
    return end;
}

static hb_color heat(unsigned v) {
    if (v < 32) return HB_RGB(0, 0, 40 + v*4);
    if (v < 64) return HB_RGB(0, (v-32)*7, 168 + (v-32)*2);
    if (v < 96) return HB_RGB((v-64)*7, 224, 232 - (v-64)*7);
    return HB_RGB(255, 224 + (v-96)/2, (v-96)*4);
}

static void button(hb_canvas *c, int i, const char *name, const char *state, bool on) {
    int x = i * 96 + 1, w = 94, y = 94, h = 27;
    for (int k = 0; k < h; ++k) {
        int v = i == pressed ? 120 : 76 - k*2;
        hb_fill_rect(c, x, y + k, w, 1, HB_RGB(v, v, v));
    }
    hb_fill_rect(c, x, y, w, 1, GREY);
    int len = width(name) + (state ? width(state) + 6 : 0), at = x + (w - len)/2;
    text(c, at, y + 6, name, HB_WHITE);
    if (state) text(c, at + width(name) + 6, y + 6, state, on ? AMBER : GREEN);
}

static void draw(unsigned tx) {
    hb_canvas c = canvas();
    cw_auto *d = &panel.live.decoder;
    char num[12];
    hb_clear(&c, HB_BLACK);
    for (int k = 0; k < 16; ++k) hb_fill_rect(&c, 0, k, W, 1, HB_RGB(64-k*3, 64-k*3, 64-k*3));
    const char *title = tx ? "CW DECODE - PAUSED" : "CW DECODE";
    text(&c, (W - width(title))/2, 0, title, tx ? RED : HB_WHITE);
    if (loss.blocks) {
        text(&c, 4, 0, "LOST", RED);
        text(&c, 50, 0, number(num + 11, loss.blocks > 99999 ? 99999 : loss.blocks), RED);
    }
    text(&c, W - 34, 0, "WPM", HB_WHITE);
    if (d->wpm) {
        char *n = number(num + 11, d->wpm);
        text(&c, W - 38 - width(n), 0, n, d->lock_wpm ? AMBER : HB_WHITE);
    }

    for (int r = 0; r < CW_ROWS; ++r)
        text(&c, 4, 19 + 18*r, panel.hold ? panel.held[r] : panel.live.lines[r], GREEN);

    /* Keying trace with the decoder's own start level, half of the peak. */
    int x0 = 290, y1 = 89;
    hb_fill_rect(&c, x0 - 2, 18, CW_TRACE + 3, 73, HB_RGB(24,24,24));
    hb_fill_rect(&c, x0, y1 - 50*60/100, CW_TRACE, 1, HB_RGB(120,90,30));
    for (int i = 1; i < CW_TRACE; ++i)
        hb_line(&c, x0 + i - 1, y1 - panel.trace.point[i-1]*60/100, x0 + i,
                y1 - panel.trace.point[i]*60/100, GREEN);

    /* Tone spectrum over its waterfall, 300 to 1240 Hz. */
    int x2 = 384;
    hb_fill_rect(&c, x2 - 1, 18, 2*CW_BINS - 1, 73, HB_RGB(24,24,24));
    for (int i = 0; i < CW_BINS - 1; ++i) {
        int h = panel.tone.level[i] * 30 / 127;
        hb_fill_rect(&c, x2 + 2*i, 50 - h, 2, h + 1, HB_RGB(150,190,230));
        for (int r = 0; r < CW_FALL - 1; ++r)
            hb_fill_rect(&c, x2 + 2*i, 52 + r, 2, 1, heat(panel.tone.fall[r][i]));
    }
    unsigned hz = d->lock_hz ? d->lock_hz : d->hz;
    if (hz) hb_fill_rect(&c, x2 + (int)(hz - CW_BIN_FIRST) * 2 / CW_BIN_STEP, 19, 1, 72,
                         d->lock_hz ? AMBER : HB_WHITE);

    button(&c, CW_BTN_HOLD, "HOLD", panel.hold ? "ON" : 0, true);
    button(&c, CW_BTN_CLEAR, "CLR", 0, false);
    button(&c, CW_BTN_SPEED, "SPD", d->lock_wpm ? "LOCK" : "AUTO", d->lock_wpm);
    button(&c, CW_BTN_TONE, "TONE", d->lock_hz ? "LOCK" : "AUTO", d->lock_hz);
    button(&c, CW_BTN_CLOSE, "CLOSE", 0, false);
    show();
    ++draws;
}

/* The loader packs a finger position as bit 31, X in 30..16 and Y in 15..0. */
static int button_at(uint32_t at) {
    int x = (at >> 16) & 0x7fff, y = at & 0xffff;
    return at && y >= TOP + 92 && x / 96 <= CW_BTN_CLOSE ? x / 96 : CW_BTN_NONE;
}

/* ---- main loop ---- */

int main(void) {
    static int16_t buf[1024];
    struct hb_loader_api *api = hb__runtime_api();
    if (!hb_audio_open()) return 1;
    uint32_t lost = 0, shown = 0, checked = 0, pass = hb_millis(), tx_end = pass - 250;
    unsigned was_tx = 0, clear_runs = 0, exit_ready = 0;
    for (;;) {
        uint32_t now = hb_millis(), touch = api->touch, tap = api->tap;
        /* A long silence means a power button restart. Do not outlive it.
           Close on the SD Card menu too: Homebrew Apps needs this memory, and
           nothing extra should run during a firmware update. */
        if (now - pass > 2000 || fw_current_screen == SD_CARD_SCREEN) break;
        pass = now;
        if (now - checked >= 50) {
            checked = now;
            clear_runs = blank() ? clear_runs + 1 : 0;
            if (!clear_runs) { hide(); exit_ready = 0; }
        }
        if (visible) {
            /* Icom also acts on EXIT. Ignore a press that began in a menu. */
            bool exit = hb_key_down(HB_KEY_EXIT);
            if (exit && exit_ready) break;
            exit_ready = !exit;
            pressed = button_at(touch);
            if (tap) {
                int b = button_at(tap);
                api->tap = 0;
                if (b == CW_BTN_CLOSE) break;
                cw_panel_press(&panel, b);
                if (b == CW_BTN_CLEAR) loss.blocks = 0;
            }
        }

        unsigned tx = TX_ACTIVE;
        int n = hb_audio_read(buf, 1024);
        if (tx != was_tx || hb_audio_overruns() != lost) {
            lost = hb_audio_overruns();
            cw_live_break(&panel.live);
            ++breaks;
            if (was_tx && !tx) tx_end = now;
            was_tx = tx;
        }
        paused = tx;
        if (!tx)
            for (int i = 0; i < n; ++i) cw_panel_push(&panel, buf[i]);
        received += (uint32_t)n;
        gaps = hb_audio_gaps();
        /* Switching back to receive leaves a short gap that is not lost audio. */
        cw_loss_update(&loss, hb_millis(), (uint32_t)n, gaps, lost,
                       !tx && now - tx_end >= 250, n < 1024);

        if (clear_runs >= 3 && now - shown >= 80) {
            shown = now;
            draw(tx);
            visible = 1;
            api->touch_top = TOP;
        }
        hb_yield();
    }
    hide();
    hb_audio_close();
    return 0;
}
#endif
