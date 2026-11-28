/* Tests of the core's painter (paint.c): coverage, rings, gradients and blending. */
#include <stdio.h>
#include <math.h>
#include <stdlib.h>
#include "../core/paint.h"

static int fails;
#define CHECK(c) do { if (!(c)) { fails++; printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); } } while (0)
static const unsigned char *at(pn_image *im, int x, int y) { return im->px + (y * im->w + x) * 4; }

int main(void) {
    pn_image im;
    pn_paint red = pn_solid(0xff0000, 1), g;
    pn_path p;
    int x, y, sum = 0;
    pn_image_new(&im, 64, 64);
    pn_image_clear(&im, 0, 0, 0, 1);
    pn_fill_rect(&im, 10, 10, 20.5f, 10, &red);
    CHECK(at(&im, 15, 15)[0] == 255 && at(&im, 15, 15)[1] == 0);
    CHECK(at(&im, 30, 15)[0] > 110 && at(&im, 30, 15)[0] < 145);      /* half a pixel covered */
    CHECK(at(&im, 9, 15)[0] == 0 && at(&im, 31, 15)[0] == 0);
    /* a circle's area */
    pn_image_clear(&im, 0, 0, 0, 0);
    pn_fill_circle(&im, 32, 32, 20, &red);
    for (y = 0; y < 64; y++) for (x = 0; x < 64; x++) sum += at(&im, x, y)[3];
    CHECK(fabs(sum / 255.0 - 3.14159 * 400) < 12);
    /* a ring leaves its middle empty */
    pn_image_clear(&im, 0, 0, 0, 0);
    pn_path_begin(&p); pn_path_ring(&p, 32, 32, 16, 4); pn_fill(&im, &p, &red);
    CHECK(at(&im, 32, 32)[3] == 0 && at(&im, 48, 32)[3] == 255);
    /* a gradient from black to white */
    g = pn_linear(0, 0, 64, 0, 0x000000, 1, 0xffffff, 1);
    pn_fill_rect(&im, 0, 0, 64, 4, &g);
    CHECK(at(&im, 0, 1)[0] < 8 && at(&im, 63, 1)[0] > 247 && abs(at(&im, 32, 1)[0] - 130) < 6);
    /* half-transparent over opaque */
    pn_image_clear(&im, 0, 0, 1, 1);
    red = pn_solid(0xff0000, 0.5f);
    pn_fill_rect(&im, 0, 0, 64, 64, &red);
    CHECK(abs(at(&im, 5, 5)[0] - 128) <= 1 && abs(at(&im, 5, 5)[2] - 127) <= 1 && at(&im, 5, 5)[3] == 255);
    pn_image_free(&im);
    if (fails) { printf("%d failed\n", fails); return 1; }
    printf("test_paint: ok\n");
    return 0;
}
