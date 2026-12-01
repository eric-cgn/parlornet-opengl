/* Mac OS 9 platform: the screen's color depth. OpenGL on Mac OS 9 draws in thousands or millions of colors, so the program
 * reads the main screen's depth when it starts, and when the screen is at 256 colors or fewer it changes it to thousands of
 * colors for as long as it runs and puts it back when it quits. This file has the plan and the words. It needs no Toolbox,
 * so the tests build it. */
#include <stdio.h>
#include "logic.h"

const char *pm_screen_name(int bits) {
    switch (bits) {
    case 1: return "black and white";
    case 2: return "4 grays";
    case 4: return "16 colors";
    case 8: return "256 colors";
    case 16: return "thousands of colors";
    case 24: case 32: return "millions of colors";
    default: return "an unknown depth";
    }
}

/* The depth to change to: 0 when the screen is fine as it is, 16 or 32 when it must be changed and can be, and -1 when it
 * cannot be. Thousands of colors is tried first, since it is less for the card to move. */
int pm_screen_plan(int bits, int has16, int has32) {
    if (bits >= 16) return 0;
    if (has16) return 16;
    if (has32) return 32;
    return -1;
}

/* A pixel format is good enough when it has at least five bits of each of red, green and blue. An indexed format has none. */
int pm_format_ok(long red, long green, long blue) {
    return red >= 5 && green >= 5 && blue >= 5;
}

void pm_screen_text(int bits, int was, char *out, int size) {
    if (was && was != bits) snprintf(out, (size_t)size, "screen: %s, %d-bit (changed from %s for this run)", pm_screen_name(bits), bits, pm_screen_name(was));
    else snprintf(out, (size_t)size, "screen: %s, %d-bit", pm_screen_name(bits), bits);
}

int pm_present_mode(int call_ok, long value) {
    if (!call_ok) return PM_PRESENT_WINDOW;              /* another renderer, which draws into the window */
    if (value == 0) return PM_PRESENT_WINDOW;
    if (value == 1) return PM_PRESENT_DIRECT;
    return PM_PRESENT_UNKNOWN;                           /* an older PowerBook Air plug-in, which did not answer */
}

const char *pm_present_name(int mode) {
    return mode == PM_PRESENT_WINDOW ? "window copy" : mode == PM_PRESENT_DIRECT ? "direct copy" : "unknown";
}
