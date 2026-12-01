/* Mac OS 9 platform: sound, with the Sound Manager. The program makes its eight sounds itself when it starts, as 8-bit
 * samples at 22 kHz, and plays each on a channel of its own. A Mac with no sound output plays nothing and the program
 * goes on. */
#include <Multiverse.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include "../core/platform.h"
#include "mac.h"

#define RATE 22254
#define FIXED_RATE 0x56EE8BA3L          /* 22254.54545 as a Fixed */
#define INIT_MONO 0x0080L               /* a channel of one voice */
#define NSOUNDS 9
#define MAXSAMPLES 16000

static Handle snd[NSOUNDS];
static SndChannelPtr chan[NSOUNDS];
static int ready;
static unsigned char *pcm;
static long npcm;
static unsigned long seed = 12345;

static double noise(void) {
    seed = seed * 1103515245UL + 12345UL;
    return ((double)((seed >> 16) & 0x7FFF) / 16384.0) - 1.0;
}

/* a tone of freq Hz that lasts ms milliseconds and dies away; kind 0 sine, 1 square, 2 noise */
static void tone(double freq, int ms, double vol, int kind) {
    long n = (long)RATE * ms / 1000, i;
    for (i = 0; i < n && npcm < MAXSAMPLES; i++, npcm++) {
        double t = (double)i / RATE, env = 1.0 - (double)i / (double)n, v;
        if (kind == 2) v = noise();
        else {
            v = sin(6.2831853 * freq * t);
            if (kind == 1) v = v >= 0 ? 0.7 : -0.7;
        }
        v *= vol * env * env;
        pcm[npcm] = (unsigned char)(128 + (int)(v * 120.0));
    }
}

static void quiet(int ms) {
    long n = (long)RATE * ms / 1000, i;
    for (i = 0; i < n && npcm < MAXSAMPLES; i++, npcm++) pcm[npcm] = 128;
}

static void make(int which) {
    npcm = 0;
    switch (which) {
    case PF_SND_PLACE: tone(0, 8, 0.5, 2); tone(180, 90, 0.8, 0); break;
    case PF_SND_FLIP: tone(620, 35, 0.6, 0); tone(840, 45, 0.6, 0); break;
    case PF_SND_TILE: tone(0, 12, 0.5, 2); tone(1250, 35, 0.6, 0); break;
    case PF_SND_DICE: { int i; for (i = 0; i < 6; i++) { tone(0, 18, 0.6, 2); quiet(14); } } break;
    case PF_SND_TURN: tone(660, 90, 0.6, 0); tone(880, 150, 0.6, 0); break;
    case PF_SND_END: tone(523, 110, 0.6, 0); tone(659, 110, 0.6, 0); tone(784, 110, 0.6, 0); tone(1047, 260, 0.6, 0); break;
    case PF_SND_BAD: tone(140, 170, 0.6, 1); break;
    case PF_SND_CHAT: tone(1000, 45, 0.5, 0); break;
    default: break;
    }
}

static void put16(unsigned char *p, int v) { p[0] = (unsigned char)(v >> 8); p[1] = (unsigned char)v; }
static void put32(unsigned char *p, long v) { p[0] = (unsigned char)(v >> 24); p[1] = (unsigned char)(v >> 16); p[2] = (unsigned char)(v >> 8); p[3] = (unsigned char)v; }

/* a 'snd ' resource of format 1: the sampled synthesizer, one bufferCmd, and the sound's header and samples */
static Handle snd_of(long n) {
    Handle h = NewHandle(20 + 22 + n);
    unsigned char *p;
    if (!h) return 0;
    HLock(h);
    p = (unsigned char *)*h;
    put16(p, 1);                       /* format 1 */
    put16(p + 2, 1);                   /* one synthesizer */
    put16(p + 4, sampledSynth);
    put32(p + 6, INIT_MONO);
    put16(p + 10, 1);                  /* one command */
    put16(p + 12, 0x8000 | bufferCmd);
    put16(p + 14, 0);
    put32(p + 16, 20);                 /* the header follows the commands */
    put32(p + 20, 0);                  /* samples follow the header */
    put32(p + 24, n);
    put32(p + 28, FIXED_RATE);
    put32(p + 32, 0);
    put32(p + 36, 0);
    p[40] = 0;                         /* standard header */
    p[41] = 60;                        /* middle C */
    memcpy(p + 42, pcm, (size_t)n);
    return h;
}

void pm_sound_start(void) {
    int i;
    pcm = (unsigned char *)NewPtr(MAXSAMPLES);
    if (!pcm) return;
    for (i = 1; i < NSOUNDS; i++) {
        make(i);
        snd[i] = snd_of(npcm);
        if (!snd[i]) return;
        if (SndNewChannel(&chan[i], sampledSynth, INIT_MONO, 0)) { chan[i] = 0; return; }
    }
    DisposePtr((Ptr)pcm);
    pcm = 0;
    ready = 1;
}

void pm_sound_stop(void) {
    int i;
    for (i = 1; i < NSOUNDS; i++) {
        if (chan[i]) SndDisposeChannel(chan[i], true);
        chan[i] = 0;
    }
    ready = 0;
}

void pf_sound(int which) {
    SndCommand c;
    if (!ready || which < 1 || which >= NSOUNDS || !chan[which]) return;
    c.cmd = quietCmd; c.param1 = 0; c.param2 = 0;
    SndDoImmediate(chan[which], &c);
    c.cmd = flushCmd;
    SndDoImmediate(chan[which], &c);
    SndPlay(chan[which], snd[which], true);
}
