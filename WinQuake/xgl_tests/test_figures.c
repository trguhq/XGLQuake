/* Host contracts of finding a texture's figures: discs, stars and other
 * closed shapes of one color. Nothing here draws. */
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

/* The thick part of a ring below a level cut, open upward like a U, or
 * open to the left when `turned`: the ring is about cx, cy (down, across
 * when turned) between the two radii, and what lies more than `cut` above
 * its middle is left out. Returns its texels. */
static int crescent(unsigned char *into, int side, float cx, float cy, float outer, float inner, float cut, int turned, int level)
{
    int x, y, count = 0;
    double dx, dy, d;
    for (y = 0; y < side; ++y)
        for (x = 0; x < side; ++x) {
            dx = (turned ? y : x) + .5 - cx; dy = (turned ? x : y) + .5 - cy;
            d = sqrt(dx * dx + dy * dy);
            if (d <= outer && d >= inner && dy >= cut) { into[y * side + x] = (unsigned char)level; ++count; }
        }
    return count;
}

/* Whether each corner of the outline has another, or itself, as its image
 * across the upright line (axis 0) or the level one (axis 1) at `line`. */
static int mirrored_across(const xgl_figure_t *figure, int axis, float line)
{
    int i, j;
    for (i = 0; i < figure->outline; ++i) {
        for (j = 0; j < figure->outline; ++j)
            if (fabs(figure->corner[j][axis] - (2 * line - figure->corner[i][axis])) < 1e-3 &&
                fabs(figure->corner[j][!axis] - figure->corner[i][!axis]) < 1e-3) break;
        if (j == figure->outline) return 0;
    }
    return 1;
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
    int count, corners, i, on_line;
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
    /* Each of its five points has a corner: a point is thin, and is kept
     * for how far it stands out, not for its area. */
    for (i = 0; i < 5; ++i) {
        double angle = 3.14159265358979 * (2 * i / 5.0 - .5), tx = 32 + 26 * cos(angle), ty = 32 + 26 * sin(angle), d, near = 99;
        int j;
        for (j = 0; j < corners; ++j) {
            d = sqrt((found[0].corner[j][0] - tx) * (found[0].corner[j][0] - tx) + (found[0].corner[j][1] - ty) * (found[0].corner[j][1] - ty));
            if (d < near) near = d;
        }
        assert(near < 2.5);
    }
    /* It is its own image left to right, and so is its outline, exactly:
     * every corner has its like across the middle. */
    assert(found[0].mirror == 1 && mirrored_across(&found[0], 0, 32));
    assert(!mirrored_across(&found[0], 1, 32));
    /* The two corners of the notch between its lower points, one texel
     * either side of the middle, are one corner on the middle. */
    on_line = 0;
    for (i = 0; i < corners; ++i)
        if (found[0].corner[i][0] == 32) { ++on_line; assert(found[0].corner[i][1] > 42 && found[0].corner[i][1] < 44); }
    assert(on_line == 1);
}

/* A curve gets corners enough to follow it, more than the 24 an outline
 * is first brought to, and no more than an outline may have. */
static void test_curves(void)
{
    static unsigned char large[128 * 128];
    const xgl_figure_t *figure = &found[0];
    double mx, my, d, off, worst;
    int count, i, j;
    fill(SIDE, GROUND);
    count = crescent(texels, SIDE, 32, 30, 24, 15, -8, 0, BRIGHT);
    assert(XGL_FiguresFind(texels, SIDE, SIDE, palette, found, XGL_FIGURES) == 1);
    assert(figure->kind == XGL_FIGURE_OTHER && figure->holes == 0 && figure->area >= count - 6);
    assert(figure->outline >= 20 && figure->outline <= XGL_FIGURE_OUTLINE);
    assert(figure->triangles == figure->outline - 2);
    assert(fabs(triangles_area(figure) - count) < .03 * count);
    assert(figure->mirror == 1 && mirrored_across(figure, 0, 32));
    /* The middle of each side lies near one circle or the other; the two
     * sides that close its ends, along the cut, are not on either. A rough
     * straightening leaves sides a texel off. */
    worst = 0;
    for (i = 0; i < figure->outline; ++i) {
        j = (i + 1) % figure->outline;
        if (figure->corner[i][1] < 22.6f && figure->corner[j][1] < 22.6f) continue;
        mx = .5 * (figure->corner[i][0] + figure->corner[j][0]); my = .5 * (figure->corner[i][1] + figure->corner[j][1]);
        d = sqrt((mx - 32) * (mx - 32) + (my - 30) * (my - 30));
        off = fabs(d - 24) < fabs(d - 15) ? fabs(d - 24) : fabs(d - 15);
        if (off > worst) worst = off;
    }
    assert(worst < .75);
    assert(figure->left < .05f);
    /* On its side it is its own image top to bottom. */
    fill(SIDE, GROUND);
    count = crescent(texels, SIDE, 32, 30, 24, 15, -8, 1, BRIGHT);
    assert(XGL_FiguresFind(texels, SIDE, SIDE, palette, found, XGL_FIGURES) == 1);
    assert(figure->mirror == 2 && mirrored_across(figure, 1, 32) && !mirrored_across(figure, 0, 38));
    assert(figure->left < .05f);
    /* A large one has more corners than the rough 24. */
    memset(large, GROUND, sizeof(large));
    count = crescent(large, 128, 64, 60, 52, 36, -20, 0, BRIGHT);
    assert(XGL_FiguresFind(large, 128, 128, palette, found, XGL_FIGURES) == 1);
    assert(figure->outline > 24 && figure->outline <= XGL_FIGURE_OUTLINE);
    assert(figure->triangles == figure->outline - 2 && figure->left < .03f);
    assert(figure->mirror == 1 && mirrored_across(figure, 0, 64));
    assert(XGL_FIGURE_OUTLINE == 40 && XGL_FIGURE_CORNERS == 56 && XGL_FIGURE_TRIANGLES <= 255);
}

/* A diamond is its own image both ways, and is drawn to its edges. */
static void test_diamond(void)
{
    int x, y, count = 0;
    fill(SIDE, GROUND);
    for (y = 0; y < SIDE; ++y)
        for (x = 0; x < SIDE; ++x)
            if (abs(x - 32) + abs(y - 32) <= 13) { texels[y * SIDE + x] = BRIGHT; ++count; }
    assert(XGL_FiguresFind(texels, SIDE, SIDE, palette, found, XGL_FIGURES) == 1);
    assert(found[0].kind == XGL_FIGURE_CONVEX && found[0].mirror == 3);
    assert(mirrored_across(&found[0], 0, 32.5f) && mirrored_across(&found[0], 1, 32.5f));
    assert(found[0].outline == 8 && found[0].triangles == 6);
    /* Sides through the corners of its texels, as a rough straightening
     * lays them, leave a tenth of it undrawn. */
    assert(found[0].left < .03f);
    assert(fabs(triangles_area(&found[0]) - count) < .03 * count);
}

/* A figure meant as its own image, of which the art shaded one part into
 * another color, is given that part back from its image. */
static void test_mended(void)
{
    int x, y, count, shaded;
    fill(SIDE, GROUND);
    count = star(SIDE, 26, 11, BRIGHT);
    shaded = 0;
    for (y = 0; y < 30; ++y)
        for (x = 46; x < SIDE; ++x) if (texels[y * SIDE + x] == BRIGHT) { texels[y * SIDE + x] = 150; ++shaded; }
    assert(shaded > 30 && shaded < 60);
    assert(XGL_FiguresFind(texels, SIDE, SIDE, palette, found, XGL_FIGURES) == 1);
    /* Its own texels are what they were; its box and its outline are the
     * whole star's. */
    assert(found[0].area <= count - shaded && found[0].area >= count - shaded - 10);
    assert(found[0].box[0] == 9 && found[0].box[2] == 55);
    assert(found[0].mirror == 1 && mirrored_across(&found[0], 0, 32));
    assert(fabs(triangles_area(&found[0]) - count) < .08 * count);
    /* With that part gone to the ground instead, mending would draw what
     * is not there: it is left as it is. */
    for (y = 0; y < 30; ++y)
        for (x = 46; x < SIDE; ++x) if (texels[y * SIDE + x] == 150) texels[y * SIDE + x] = GROUND;
    assert(XGL_FiguresFind(texels, SIDE, SIDE, palette, found, XGL_FIGURES) == 1);
    assert(found[0].mirror == 0 && found[0].box[2] == 47 && !mirrored_across(&found[0], 0, 32));
    assert(fabs(triangles_area(&found[0]) - (count - shaded)) < .08 * count);
    /* And one with too little of an image is no image at all. */
    fill(SIDE, GROUND);
    star(SIDE, 26, 11, BRIGHT);
    for (y = 0; y < SIDE; ++y)
        for (x = 38; x < SIDE; ++x) if (texels[y * SIDE + x] == BRIGHT) texels[y * SIDE + x] = 150;
    assert(XGL_FiguresFind(texels, SIDE, SIDE, palette, found, XGL_FIGURES) >= 1);
    assert(found[0].mirror == 0 && found[0].box[2] == 38);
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

/* An oval about cx, cy, which may lie on the repeat's border, parted into
 * panes by an upright and a slanting line `gap` texels wide. Returns the
 * whole oval's texels. */
static int panes(unsigned char *into, int width, int height, float cx, float cy, float rx, float ry, int gap, int level)
{
    int x, y, count = 0;
    float dx, dy;
    for (y = 0; y < height; ++y)
        for (x = 0; x < width; ++x) {
            dx = x + .5f - cx; dy = y + .5f - cy;
            if (dx > width * .5f) dx -= width;
            if (dx < -width * .5f) dx += width;
            if (dy > height * .5f) dy -= height;
            if (dy < -height * .5f) dy += height;
            if (dx * dx / (rx * rx) + dy * dy / (ry * ry) > 1) continue;
            ++count;
            if (gap && (fabs(dx + 3) < gap * .5f || fabs(dy - dx * .4f + 2) < gap * .5f)) continue;
            into[y * width + x] = (unsigned char)level;
        }
    return count;
}

/* Regions of one color with only thin lines between them are one figure,
 * where what they make together has nothing cut into it. */
static void test_joined(void)
{
    static unsigned char wide[128 * 128];
    float dx, dy, d2;
    int whole, joined, i, x, y, gap, inner, count;
    /* Unparted, the oval is one region and a figure as it always was. */
    fill(SIDE, GROUND);
    whole = panes(texels, SIDE, SIDE, 32, 32, 24, 18, 0, BRIGHT);
    assert(XGL_FiguresFind(texels, SIDE, SIDE, palette, found, XGL_FIGURES) == 1);
    assert(found[0].kind == XGL_FIGURE_CONVEX && found[0].area == whole);
    /* Parted by lines two texels wide it is four panes, none alone of its
     * color: joined, they are the oval again, lines and all, drawn as its
     * hull. */
    fill(SIDE, GROUND);
    panes(texels, SIDE, SIDE, 32, 32, 24, 18, 2, BRIGHT);
    assert(XGL_FiguresFind(texels, SIDE, SIDE, palette, found, XGL_FIGURES) == 1);
    assert(found[0].kind == XGL_FIGURE_CONVEX && found[0].holes == 0);
    assert(found[0].area > .98 * whole && found[0].area <= whole);
    assert(found[0].box[0] == 8 && found[0].box[1] == 14 && found[0].box[2] == 56 && found[0].box[3] == 50);
    assert(found[0].outline >= 10 && found[0].outline <= 24);
    assert(fabs(triangles_area(&found[0]) - whole) < .06 * whole);
    for (i = 0; i < found[0].outline; ++i) {
        dx = (found[0].corner[i][0] - 32) / 24; dy = (found[0].corner[i][1] - 32) / 18;
        assert(dx * dx + dy * dy > .8f && dx * dx + dy * dy < 1.2f);
    }
    joined = found[0].area;
    /* Lines four wide are still bridged; six wide part what they part. */
    for (gap = 4; gap <= 8; gap += 2) {
        fill(SIDE, GROUND);
        panes(texels, SIDE, SIDE, 32, 32, 24, 18, gap, BRIGHT);
        assert(XGL_FiguresFind(texels, SIDE, SIDE, palette, found, XGL_FIGURES) == (gap == 4));
    }
    /* Across the repeat's border as within it. */
    fill(SIDE, GROUND);
    panes(texels, SIDE, SIDE, 0, 0, 24, 18, 2, BRIGHT);
    assert(XGL_FiguresFind(texels, SIDE, SIDE, palette, found, XGL_FIGURES) == 1);
    assert(found[0].kind == XGL_FIGURE_CONVEX && found[0].area == joined);
    assert(found[0].box[2] - found[0].box[0] == 48 && found[0].box[3] - found[0].box[1] == 36);
    assert(found[0].box[0] < 0 || found[0].box[2] > SIDE);
    /* Next to the border the joining neither takes in a texel from across
     * it nor gives one up for want of what lies across it. */
    fill(SIDE, GROUND);
    panes(texels, SIDE, SIDE, 25, 19, 24, 18, 2, BRIGHT);
    assert(XGL_FiguresFind(texels, SIDE, SIDE, palette, found, XGL_FIGURES) == 1);
    assert(found[0].area == joined);
    assert(found[0].box[0] == 1 && found[0].box[1] == 1 && found[0].box[2] == 49 && found[0].box[3] == 37);
    fill(SIDE, GROUND);
    panes(texels, SIDE, SIDE, 39, 45, 24, 18, 2, BRIGHT);
    assert(XGL_FiguresFind(texels, SIDE, SIDE, palette, found, XGL_FIGURES) == 1);
    assert(found[0].area == joined);
    assert(found[0].box[0] == 15 && found[0].box[1] == 27 && found[0].box[2] == 63 && found[0].box[3] == 63);
    /* Only in a texture of 64 texels a side or more: in a smaller one, and
     * in one that is narrow either way, what lies two texels apart are
     * different things. */
    fill(SIDE, GROUND);
    panes(texels, 32, 32, 16, 16, 12, 9, 2, BRIGHT);
    assert(XGL_FiguresFind(texels, 32, 32, palette, found, XGL_FIGURES) == 0);
    fill(SIDE, GROUND);
    panes(texels, 48, 48, 24, 24, 18, 13, 2, BRIGHT);
    assert(XGL_FiguresFind(texels, 48, 48, palette, found, XGL_FIGURES) == 0);
    memset(wide, GROUND, sizeof(wide));
    panes(wide, 56, 56, 28, 28, 22, 16, 2, BRIGHT);
    assert(XGL_FiguresFind(wide, 56, 56, palette, found, XGL_FIGURES) == 0);
    memset(wide, GROUND, sizeof(wide));
    panes(wide, 128, 48, 64, 24, 30, 14, 2, BRIGHT);
    assert(XGL_FiguresFind(wide, 128, 48, palette, found, XGL_FIGURES) == 0);
    memset(wide, GROUND, sizeof(wide));
    panes(wide, 48, 128, 24, 64, 14, 30, 2, BRIGHT);
    assert(XGL_FiguresFind(wide, 48, 128, palette, found, XGL_FIGURES) == 0);
    memset(wide, GROUND, sizeof(wide));
    whole = panes(wide, 128, 64, 64, 32, 40, 20, 2, BRIGHT);
    assert(XGL_FiguresFind(wide, 128, 64, palette, found, XGL_FIGURES) == 1);
    assert(found[0].kind == XGL_FIGURE_CONVEX && found[0].area > .98 * whole && found[0].area <= whole);
    /* What the panes make together is held to a figure's size: under half
     * the texture it is one, over half it is none. */
    fill(SIDE, GROUND);
    whole = panes(texels, SIDE, SIDE, 32, 32, 28, 22.5f, 2, BRIGHT);
    assert(whole < SIDE * SIDE / 2);
    assert(XGL_FiguresFind(texels, SIDE, SIDE, palette, found, XGL_FIGURES) == 1);
    fill(SIDE, GROUND);
    whole = panes(texels, SIDE, SIDE, 32, 32, 28, 24, 2, BRIGHT);
    assert(whole > SIDE * SIDE / 2 && whole < SIDE * SIDE * .52);
    assert(XGL_FiguresFind(texels, SIDE, SIDE, palette, found, XGL_FIGURES) == 0);
    /* It must hold most of its color. With a few specks of the color
     * elsewhere it does; with a quarter of the color in specks it does
     * not, and the color is taken for the wall's own. */
    for (count = 8; count <= 12; count += 4) {
        fill(SIDE, GROUND);
        panes(texels, SIDE, SIDE, 32, 32, 24, 18, 2, BRIGHT);
        for (i = 0; i < count; ++i)
            for (y = 0; y < 6; ++y)
                for (x = 0; x < 6; ++x) texels[((i & 1 ? 56 : 2) + y) * SIDE + 3 + 10 * (i / 2) + x] = BRIGHT;
        assert(XGL_FiguresFind(texels, SIDE, SIDE, palette, found, XGL_FIGURES) == (count == 8));
    }
    /* The color must lie mostly in regions of a figure's size. An oval
     * glazed in panes of a hundred texels is joined; with panes of 49,
     * most of them cut smaller by its rim, it is a pattern and is not. */
    for (gap = 12; gap >= 9; gap -= 3) {
        fill(SIDE, GROUND);
        for (y = 0; y < SIDE; ++y)
            for (x = 0; x < SIDE; ++x) {
                dx = (x + .5f - 32) / 24; dy = (y + .5f - 32) / 18;
                if (dx * dx + dy * dy <= 1 && x % gap >= 2 && y % gap >= 2) texels[y * SIDE + x] = BRIGHT;
            }
        assert(XGL_FiguresFind(texels, SIDE, SIDE, palette, found, XGL_FIGURES) == (gap == 12));
    }
    /* So with one pane of a figure's size among the small ones: it holds
     * under a third of the color. */
    for (y = 20; y < 36; ++y) for (x = 20; x < 36; ++x) texels[y * SIDE + x] = BRIGHT;
    assert(XGL_FiguresFind(texels, SIDE, SIDE, palette, found, XGL_FIGURES) == 0);
    /* A color that also runs right round the repeat is the wall's ground,
     * and nothing of it is joined: a band of it stopping short of the
     * border leaves the oval a figure, one right across leaves none. */
    for (count = SIDE - 8; count <= SIDE; count += 8) {
        fill(SIDE, GROUND);
        panes(texels, SIDE, SIDE, 32, 32, 24, 18, 2, BRIGHT);
        for (y = 2; y < 5; ++y) for (x = 0; x < count; ++x) texels[y * SIDE + x] = BRIGHT;
        assert(XGL_FiguresFind(texels, SIDE, SIDE, palette, found, XGL_FIGURES) == (count < SIDE));
    }
    /* A bite out of the oval's rim leaves it its hull; with a quarter of
     * it gone too much is cut into it, and it is no figure. */
    fill(SIDE, GROUND);
    whole = panes(texels, SIDE, SIDE, 32, 32, 24, 18, 2, BRIGHT);
    for (y = 0; y < 28; ++y) for (x = 40; x < SIDE; ++x) texels[y * SIDE + x] = GROUND;
    assert(XGL_FiguresFind(texels, SIDE, SIDE, palette, found, XGL_FIGURES) == 1);
    assert(found[0].kind == XGL_FIGURE_CONVEX && found[0].area < .92 * whole);
    for (y = 0; y < 31; ++y) for (x = 30; x < SIDE; ++x) texels[y * SIDE + x] = GROUND;
    assert(XGL_FiguresFind(texels, SIDE, SIDE, palette, found, XGL_FIGURES) == 0);
    /* Lights in a row join into a bar, which straight cuts draw; three in
     * an L into nothing with a hull of its own. */
    fill(SIDE, GROUND);
    for (i = 0; i < 4; ++i)
        for (y = 26; y < 38; ++y) for (x = 6 + 14 * i; x < 18 + 14 * i; ++x) texels[y * SIDE + x] = BRIGHT;
    assert(XGL_FiguresFind(texels, SIDE, SIDE, palette, found, XGL_FIGURES) == 0);
    fill(SIDE, GROUND);
    for (i = 0; i < 3; ++i)
        for (y = 0; y < 14; ++y)
            for (x = 0; x < 14; ++x) texels[(16 + y + (i == 2 ? 16 : 0)) * SIDE + 16 + x + (i == 1 ? 16 : 0)] = BRIGHT;
    assert(XGL_FiguresFind(texels, SIDE, SIDE, palette, found, XGL_FIGURES) == 0);
    /* A thin ring in four pieces encloses more ground than there is ring,
     * and drawn as a disc would account for little of what is there. */
    fill(SIDE, GROUND);
    for (y = 0; y < SIDE; ++y)
        for (x = 0; x < SIDE; ++x) {
            dx = x + .5f - 32; dy = y + .5f - 32; d2 = dx * dx + dy * dy;
            if (d2 <= 22 * 22 && d2 > 17 * 17 && fabs(dx) >= 1 && fabs(dy) >= 1) texels[y * SIDE + x] = BRIGHT;
        }
    assert(XGL_FiguresFind(texels, SIDE, SIDE, palette, found, XGL_FIGURES) == 0);
    /* A color that gave a figure is not looked at again: a disc keeps to
     * itself though a ring of its color lies close about it. */
    fill(SIDE, GROUND);
    inner = 0;
    for (y = 0; y < SIDE; ++y)
        for (x = 0; x < SIDE; ++x) {
            dx = x + .5f - 32; dy = y + .5f - 32; d2 = dx * dx + dy * dy;
            if (d2 <= 12 * 12) { texels[y * SIDE + x] = BRIGHT; ++inner; }
            else if (d2 > 14.5f * 14.5f && d2 <= 17 * 17) texels[y * SIDE + x] = BRIGHT;
        }
    assert(XGL_FiguresFind(texels, SIDE, SIDE, palette, found, XGL_FIGURES) == 1);
    assert(found[0].kind == XGL_FIGURE_ROUND && found[0].area == inner);
    /* Two discs close together stay two. */
    fill(SIDE, GROUND);
    disc(SIDE, 20, 32, 10, BRIGHT);
    disc(SIDE, 43, 32, 10, BRIGHT);
    assert(XGL_FiguresFind(texels, SIDE, SIDE, palette, found, XGL_FIGURES) == 2);
    assert(found[0].kind == XGL_FIGURE_ROUND && found[1].kind == XGL_FIGURE_ROUND);
}

int main(void)
{
    gray_palette();
    test_disc();
    test_disc_across_border();
    test_star();
    test_curves();
    test_diamond();
    test_mended();
    test_ring();
    test_tiles_and_bars_have_none();
    test_rough_and_faint_have_none();
    test_several_and_limits();
    test_joined();
    puts("XGL figure tests passed");
    return 0;
}
