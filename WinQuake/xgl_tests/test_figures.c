/* Host contracts of finding a texture's figures: discs, stars and other
 * closed shapes of one color. Nothing here draws; the renderer does not
 * use the finder yet. */
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../xgl_figures.h"

#define SIDE 64
#define GROUND 40
#define BRIGHT 220
static unsigned char texels[SIDE * SIDE], palette[768];
static xgl_figure_t found[XGL_FIGURES];

/* Index i is the gray i. */
static void gray_palette(void)
{
    int i;
    for (i = 0; i < 256; ++i) palette[i * 3] = palette[i * 3 + 1] = palette[i * 3 + 2] = (unsigned char)i;
}

static void fill(int side, int level) { memset(texels, level, (size_t)side * side); }

/* A disc about a middle that may lie on the repeat's border. Returns its texels. */
static int disc(int side, float cx, float cy, float radius, int level)
{
    int x, y, count = 0;
    float dx, dy;
    for (y = 0; y < side; ++y)
        for (x = 0; x < side; ++x) {
            dx = (float)fabs(x + .5f - cx); dy = (float)fabs(y + .5f - cy);
            if (dx > side * .5f) dx = side - dx;
            if (dy > side * .5f) dy = side - dy;
            if (dx * dx + dy * dy <= radius * radius) { texels[y * side + x] = (unsigned char)level; ++count; }
        }
    return count;
}

/* A star of five points about the middle of the repeat. Returns its texels. */
static int star(int side, float outer, float inner, int level)
{
    float corner[10][2], angle, px, py;
    int i, j, x, y, in, count = 0;
    for (i = 0; i < 10; ++i) {
        angle = (float)(3.14159265358979 * (i / 5.0 - .5));
        corner[i][0] = side * .5f + (i & 1 ? inner : outer) * (float)cos(angle);
        corner[i][1] = side * .5f + (i & 1 ? inner : outer) * (float)sin(angle);
    }
    for (y = 0; y < side; ++y)
        for (x = 0; x < side; ++x) {
            px = x + .5f; py = y + .5f; in = 0;
            for (i = 0, j = 9; i < 10; j = i++)
                if ((corner[i][1] > py) != (corner[j][1] > py) &&
                    px < (corner[j][0] - corner[i][0]) * (py - corner[i][1]) / (corner[j][1] - corner[i][1]) + corner[i][0]) in = !in;
            if (in) { texels[y * side + x] = (unsigned char)level; ++count; }
        }
    return count;
}

/* The area the figure's triangles cover, and that each names corners it has. */
static float triangles_area(const xgl_figure_t *figure)
{
    float area = 0;
    const float *a, *b, *c;
    int i, k, corners = figure->outline;
    for (i = 0; i < figure->holes; ++i) corners += figure->hole[i];
    for (i = 0; i < figure->triangles; ++i) {
        for (k = 0; k < 3; ++k) assert(figure->triangle[i][k] < corners);
        a = figure->corner[figure->triangle[i][0]]; b = figure->corner[figure->triangle[i][1]];
        c = figure->corner[figure->triangle[i][2]];
        area += (float)fabs((b[0] - a[0]) * (c[1] - a[1]) - (b[1] - a[1]) * (c[0] - a[0])) * .5f;
    }
    return area;
}

static void test_disc(void)
{
    int count, i;
    fill(32, GROUND);
    count = disc(32, 16, 16, 9, BRIGHT);
    assert(XGL_FiguresFind(texels, 32, 32, palette, found, XGL_FIGURES) == 1);
    assert(found[0].kind == XGL_FIGURE_ROUND);
    assert(found[0].area == count && found[0].holes == 0);
    assert(found[0].outline == 12 && found[0].triangles == 10);
    assert(found[0].color[0] == BRIGHT && found[0].step > 150);
    assert(found[0].box[0] == 7 && found[0].box[2] == 25 && found[0].box[1] == 7 && found[0].box[3] == 25);
    /* Its corners lie on one circle about the disc's middle, of the disc's area. */
    for (i = 0; i < found[0].outline; ++i) {
        float dx = found[0].corner[i][0] - 16, dy = found[0].corner[i][1] - 16;
        assert(fabs(sqrt(dx * dx + dy * dy) - 9.2) < .5);
    }
    assert(fabs(triangles_area(&found[0]) - count) < .02 * count);
    assert(found[0].left < .1f);
    /* Small ones have fewer sides. */
    fill(32, GROUND);
    count = disc(32, 16, 16, 4, BRIGHT);
    assert(XGL_FiguresFind(texels, 32, 32, palette, found, XGL_FIGURES) == 1);
    assert(found[0].kind == XGL_FIGURE_ROUND && found[0].outline == 8 && found[0].area == count);
}

static void test_disc_across_border(void)
{
    int count;
    fill(32, GROUND);
    count = disc(32, 0, 0, 8, BRIGHT);
    assert(XGL_FiguresFind(texels, 32, 32, palette, found, XGL_FIGURES) == 1);
    assert(found[0].kind == XGL_FIGURE_ROUND && found[0].area == count);
    /* One whole figure, not four quarters: its box is as wide as the disc. */
    assert(found[0].box[2] - found[0].box[0] == 16 && found[0].box[3] - found[0].box[1] == 16);
}

static void test_star(void)
{
    int count, corners;
    float area;
    fill(SIDE, GROUND);
    count = star(SIDE, 26, 11, BRIGHT);
    assert(XGL_FiguresFind(texels, SIDE, SIDE, palette, found, XGL_FIGURES) == 1);
    /* All of it but a texel or two at its points, which are too thin to tell. */
    assert(found[0].kind == XGL_FIGURE_OTHER && found[0].holes == 0);
    assert(found[0].area <= count && found[0].area >= count - 10);
    corners = found[0].outline;
    assert(corners >= 10 && corners <= XGL_FIGURE_OUTLINE);
    assert(found[0].triangles == corners - 2);
    area = triangles_area(&found[0]);
    assert(fabs(area - count) < .08 * count);
    assert(found[0].left < .25f);
}

static void test_ring(void)
{
    int count, corners;
    fill(SIDE, GROUND);
    count = disc(SIDE, 32, 32, 22, BRIGHT);
    count -= disc(SIDE, 32, 32, 12, GROUND);
    assert(XGL_FiguresFind(texels, SIDE, SIDE, palette, found, XGL_FIGURES) == 1);
    assert(found[0].kind == XGL_FIGURE_OTHER && found[0].holes == 1 && found[0].area == count);
    corners = found[0].outline + found[0].hole[0];
    assert(found[0].hole[0] >= 4 && found[0].hole[0] <= XGL_FIGURE_HOLE);
    assert(found[0].triangles == corners);
    assert(fabs(triangles_area(&found[0]) - count) < .1 * count);
}

/* What the straight cuts draw exactly is left to them. */
static void test_tiles_and_bars_have_none(void)
{
    int x, y;
    /* A checker of four tiles. */
    for (y = 0; y < SIDE; ++y)
        for (x = 0; x < SIDE; ++x) texels[y * SIDE + x] = (unsigned char)(((x / 32) ^ (y / 32)) & 1 ? BRIGHT : GROUND);
    assert(XGL_FiguresFind(texels, SIDE, SIDE, palette, found, XGL_FIGURES) == 0);
    /* One tile in a border. */
    fill(SIDE, GROUND);
    for (y = 8; y < 56; ++y) for (x = 8; x < 56; ++x) texels[y * SIDE + x] = BRIGHT;
    assert(XGL_FiguresFind(texels, SIDE, SIDE, palette, found, XGL_FIGURES) == 0);
    /* The same tile veined: what is cut out of it does not make it a figure. */
    for (x = 8; x < 56; ++x) texels[(20 + x / 6) * SIDE + x] = GROUND;
    assert(XGL_FiguresFind(texels, SIDE, SIDE, palette, found, XGL_FIGURES) == 0);
    /* Upright bars. */
    fill(SIDE, GROUND);
    for (y = 10; y < 54; ++y) for (x = 0; x < SIDE; ++x) if (x % 16 >= 5 && x % 16 < 11) texels[y * SIDE + x] = BRIGHT;
    assert(XGL_FiguresFind(texels, SIDE, SIDE, palette, found, XGL_FIGURES) == 0);
    /* An upright cross. */
    fill(SIDE, GROUND);
    for (y = 12; y < 52; ++y) for (x = 26; x < 38; ++x) texels[y * SIDE + x] = BRIGHT;
    for (y = 26; y < 38; ++y) for (x = 12; x < 52; ++x) texels[y * SIDE + x] = BRIGHT;
    assert(XGL_FiguresFind(texels, SIDE, SIDE, palette, found, XGL_FIGURES) == 0);
}

static void test_rough_and_faint_have_none(void)
{
    unsigned seed = 12345;
    int i;
    /* Patches of every size in four grays. */
    for (i = 0; i < SIDE * SIDE; ++i) {
        seed = seed * 1103515245u + 12345u;
        texels[i] = (unsigned char)(40 + 50 * ((seed >> 16) & 3));
    }
    assert(XGL_FiguresFind(texels, SIDE, SIDE, palette, found, XGL_FIGURES) == 0);
    /* A disc that hardly stands out. */
    fill(32, GROUND);
    disc(32, 16, 16, 9, GROUND + 20);
    assert(XGL_FiguresFind(texels, 32, 32, palette, found, XGL_FIGURES) == 0);
    /* One plain color. */
    fill(32, GROUND);
    assert(XGL_FiguresFind(texels, 32, 32, palette, found, XGL_FIGURES) == 0);
}

static void test_several_and_limits(void)
{
    int big, small;
    /* Two discs of one color: each is one of several, and discs are kept so. */
    fill(SIDE, GROUND);
    big = disc(SIDE, 18, 18, 10, BRIGHT);
    small = disc(SIDE, 46, 46, 6, BRIGHT);
    assert(XGL_FiguresFind(texels, SIDE, SIDE, palette, found, XGL_FIGURES) == 2);
    assert(found[0].area == big && found[1].area == small);
    assert(found[0].kind == XGL_FIGURE_ROUND && found[1].kind == XGL_FIGURE_ROUND);
    /* No more than asked for, the largest first. */
    assert(XGL_FiguresFind(texels, SIDE, SIDE, palette, found, 1) == 1 && found[0].area == big);
    /* Two stars of one color are not: neither is alone of its color. */
    fill(SIDE, GROUND);
    star(SIDE, 26, 11, BRIGHT);
    {
        static unsigned char two[SIDE * 2 * SIDE];
        int y;
        for (y = 0; y < SIDE; ++y) { memcpy(two + y * 2 * SIDE, texels + y * SIDE, SIDE); memcpy(two + y * 2 * SIDE + SIDE, texels + y * SIDE, SIDE); }
        assert(XGL_FiguresFind(two, 2 * SIDE, SIDE, palette, found, XGL_FIGURES) == 0);
    }
    /* What cannot be examined. */
    fill(SIDE, GROUND);
    disc(SIDE, 32, 32, 12, BRIGHT);
    assert(XGL_FiguresFind(texels, SIDE, SIDE, palette, found, XGL_FIGURES) == 1);
    assert(XGL_FiguresFind(NULL, SIDE, SIDE, palette, found, XGL_FIGURES) == 0);
    assert(XGL_FiguresFind(texels, SIDE, SIDE, NULL, found, XGL_FIGURES) == 0);
    assert(XGL_FiguresFind(texels, SIDE, SIDE, palette, NULL, XGL_FIGURES) == 0);
    assert(XGL_FiguresFind(texels, SIDE, SIDE, palette, found, 0) == 0);
    assert(XGL_FiguresFind(texels, 4, 4, palette, found, XGL_FIGURES) == 0);
    assert(XGL_FiguresFind(texels, 512, 4, palette, found, XGL_FIGURES) == 0);
}

int main(void)
{
    gray_palette();
    test_disc();
    test_disc_across_border();
    test_star();
    test_ring();
    test_tiles_and_bars_have_none();
    test_rough_and_faint_have_none();
    test_several_and_limits();
    puts("XGL figure tests passed");
    return 0;
}
