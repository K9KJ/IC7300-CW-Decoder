#include "../src/cw_auto.h"
#ifdef ARM_COMPILE_CHECK
char check(cw_auto *s, int16_t v) { return cw_auto_push(s,v); }
#else
#include <math.h>
#include <stdio.h>
#include <string.h>
static cw_auto s;
static unsigned speed, hz, n;
static char out[128];

static void feed(unsigned dits, int amp) {
    unsigned count = (9600*dits + speed/2)/speed;
    for (unsigned i=0; i<count; ++i) {
        char c = cw_auto_push(&s, (int16_t)(amp*sin(6.283185307179586*hz*i/8000)));
        if (c && n < sizeof(out)-1) out[n++] = c;
    }
}
int main(void) {
    int errors = 0;
    for (speed=10; speed<=35; ++speed) {
        s = (cw_auto){0};
        n = 0;
        for (unsigned rep=0; rep<6; ++rep) {
            hz = 525 + 75*rep;
            const char *m[] = {"-.-.","--.-",".--",".----",".-",".--"};
            for (unsigned k=0; k<6; ++k) {
                for (const char *p=m[k]; *p; ++p) {
                    feed(*p=='-' ? 3 : 1, rep%2 ? 800 : 12000);
                    if (p[1]) feed(1,0);
                }
                feed(k==1 || k==5 ? 7 : 3,0);
            }
            if (cw_distance(s.hz,hz)>25) ++errors;
            /* The next call has another pitch, after a short pause. */
            feed(7,0);
        }
        out[n]=0;
        printf("%u -> %u %s\n",speed,s.wpm,out);
        /* Each call jumps 75 Hz and 24 dB. Known limit: CQ may be damaged while
           the decoder moves. The callsign must be exact every time. */
        unsigned calls = 0;
        for (const char *p=out; (p=strstr(p,"W1AW")); ++p) ++calls;
        if (cw_distance(speed,s.wpm)>2 || calls!=6 || n>47 ||
            strncmp(out,"CQ W1AW ",8)) ++errors;
        feed(speed*2,0);
        if (s.hz) ++errors;
    }
    return errors != 0;
}
#endif
