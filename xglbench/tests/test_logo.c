/* Portable tests of the opening image: what it is made of, and how it
 * moves. Never draws and never measures XGL. GPL-2.0-or-later; see COPYING.
 * The picture's source is included, not linked, so that a test can say how
 * the motion starts and look at what moves.
 */
#include "../logo.c"
#include <stdio.h>
#include <stdlib.h>

static int failures;

static void check(int ok, const char *what)
{
    if (ok) return;
    fprintf(stderr, "logo test failed: %s\n", what);
    ++failures;
}

static double length(const double *v)
{
    return sqrt(logo_dot(v, v));
}

/* A place neither stretches nor shears: XGL lights with the normals it is
 * given, and they are only as long as they were made. */
static int rigid(float (*m)[4])
{
    int i, j, k;
    double dot;
    for (i = 0; i < 3; ++i)
        for (j = 0; j < 3; ++j) {
            dot = 0;
            for (k = 0; k < 3; ++k) dot += (double)m[i][k] * m[j][k];
            if (fabs(dot - (i == j)) > 1e-4) return 0;
        }
    return m[0][3] == 0 && m[1][3] == 0 && m[2][3] == 0 && m[3][3] == 1;
}

static void made(int width, int height, int detail, int *triangles)
{
    static xb_logo logo;
    const xb_logo_corner *c;
    double n, w, h, x, y, deep;
    int i, k, sum, unit, colored, inside, front, back, square;
    char what[96];
    sprintf(what, "%dx%d at detail %d is made", width, height, detail);
    check(xb_logo_build(&logo, width, height, detail), what);
    check(logo.triangles > 0 && logo.triangles <= XB_LOGO_TRIANGLES, "its triangles fit");
    *triangles = logo.triangles;
    sum = 0;
    for (i = 0; i < XB_LOGO_PARTS; ++i) {
        check(logo.parts[i].first == sum && logo.parts[i].triangles > 0, "its parts follow one another");
        check(rigid(logo.parts[i].place), "a part is placed without stretching");
        check((i >= 2) == (logo.parts[i].lamp.r > 0 || logo.parts[i].lamp.g > 0 ||
                           logo.parts[i].lamp.b > 0), "each solid, and nothing else, is a lamp");
        check(logo.parts[i].glow > 0 && logo.parts[i].glow <= 1 &&
              (i < 2 || (logo.parts[i].glow > logo.parts[0].glow && logo.parts[i].glow > logo.parts[1].glow)),
              "the solids take more of the ambient light than the room and the logo");
        check(logo.parts[i].matte > 0 && logo.parts[i].matte <= 1 && logo.parts[i].shine <= 1,
              "XGL's coefficients are within 0 and 1");
        check(i == 1 || (logo.parts[i].matte == 1 && logo.parts[i].sheen.r == 1 &&
                         logo.parts[i].sheen.g == 1 && logo.parts[i].sheen.b == 1),
              "all but the logo take the lights fully, with white highlights");
        check(i < 2 || logo.parts[i].power >= 60, "the glass solids' highlights are small and sharp");
        sum += logo.parts[i].triangles;
        if (i == 1) {
            check(logo.metal.first == sum && (logo.metal.triangles > 0) == (logo_model > 0),
                  "a board's bare metal follows it, and the logo has none");
            sum += logo.metal.triangles;
        }
    }
    check(!logo_model || (logo.metal.shine > logo.parts[1].shine && logo.metal.power < logo.parts[1].power &&
                          logo.metal.matte < 1 && logo.metal.sheen.r == 1 && logo.metal.sheen.b == 1),
          "a board's bare metal shines more than its paint, broadly and white");
    /* The logo is steel: less of the lights than a painted thing, strong
     * highlights, a little cool. A board in its place is painted. */
    check(logo_model ? logo.parts[1].matte == 1 && logo.parts[1].sheen.b == logo.parts[1].sheen.r :
          logo.parts[1].matte < 1 && logo.parts[1].shine >= logo.parts[2].shine &&
          logo.parts[1].sheen.b > logo.parts[1].sheen.r, "the logo is steel, and a board painted");
    check(sum == logo.triangles, "its parts are all of it");
    check(logo.clear == 0 && logo.glass == 0, "nothing shows through a solid unless the caller says");
    /* XGL's own normal for a triangle, the cross product of its first edge
     * and its last, points as its corners' normals do: XGL tells a face
     * toward the eye from one turned away by it, when solids are seen
     * through and only their near faces are drawn. */
    for (i = k = 0; i < logo.triangles; ++i) {
        c = logo.corners + 3 * i;
        x = (c[1].y - c[0].y) * (c[2].z - c[0].z) - (c[1].z - c[0].z) * (c[2].y - c[0].y);
        y = (c[1].z - c[0].z) * (c[2].x - c[0].x) - (c[1].x - c[0].x) * (c[2].z - c[0].z);
        n = (c[1].x - c[0].x) * (c[2].y - c[0].y) - (c[1].y - c[0].y) * (c[2].x - c[0].x);
        if (!(x * (c[0].nx + c[1].nx + c[2].nx) + y * (c[0].ny + c[1].ny + c[2].ny) +
              n * (c[0].nz + c[1].nz + c[2].nz) > 0)) ++k;
    }
    check(k == 0, "every triangle goes round the way its normals point");
    unit = colored = inside = 1;
    w = width > height ? (double)width / height : 1;
    h = height > width ? (double)height / width : 1;
    for (i = 0; i < logo.triangles * 3; ++i) {
        c = &logo.corners[i];
        n = sqrt((double)c->nx * c->nx + (double)c->ny * c->ny + (double)c->nz * c->nz);
        if (fabs(n - 1) > 2e-3) unit = 0;
        if (c->r < 0 || c->r > 1 || c->g < 0 || c->g > 1 || c->b < 0 || c->b > 1) colored = 0;
        if (i < logo.parts[0].triangles * 3) {
            /* The room: as wide and as high as the window's shape, and its
             * open side the window's edge exactly. */
            if (fabs(c->x) > w + 1e-4 || fabs(c->y) > h + 1e-4 ||
                c->z < LOGO_EYE - 1e-4 || c->z > LOGO_EYE + 2 + 1e-4) inside = 0;
            x = c->x * logo.view[0][0] / c->z; y = c->y * logo.view[1][1] / c->z;
            if (fabs(x) > 1 + 1e-4 || fabs(y) > 1 + 1e-4) inside = 0;
        }
    }
    check(unit, "every normal is one long");
    check(colored, "every color is a color");
    check(inside, "the room fills the window and no more");
    check(logo.view[2][3] == 1 && logo.view[3][3] == 0, "depth divides: the view is in perspective");
    /* Dark and light are XGL's lights' doing alone. A board's parts are of
     * their own colors, but none is shaded either. */
    for (i = k = 0; i < logo.triangles * 3; ++i)
        if ((!logo_model || i < logo.parts[1].first * 3 || i >= logo.parts[2].first * 3) &&
            logo.corners[i].r != logo_color[i < logo.parts[1].first * 3 ? 0 : i < logo.parts[2].first * 3 ? 1 :
                                            i < logo.parts[3].first * 3 ? 2 : i < logo.parts[4].first * 3 ? 3 :
                                            i < logo.parts[5].first * 3 ? 4 : 5][0]) ++k;
    check(k == 0, "each part is one color: no shade is painted on");
    /* The logo is rounded behind as in front, and at the ends of its legs:
     * what faces forward is matched by what faces back, and a flat end is
     * narrower than the bar it ends, by the round of its edges. */
    front = back = square = 0;
    deep = x = 0;
    for (i = logo.parts[1].first * 3; i < logo.parts[2].first * 3; ++i) {
        c = &logo.corners[i];
        x += c->z;
        if (fabs(c->z) > deep) deep = fabs(c->z);
        if (c->nz < -.99) ++front;
        if (c->nz > .99) ++back;
        if (i % 3 == 0 && fabs(c->nz) < 1e-4 && c[1].nx == c->nx && c[1].ny == c->ny && c[2].nx == c->nx &&
            c[2].ny == c->ny)
            for (k = 0; k < 3; ++k)
                if (fabs(c[k].z) > logo_thick - logo_shapes[LOGO_SOLIDS].round + 1e-5) ++square;
    }
    if (!logo_model) {
        check(front > 0 && front == back && fabs(x) < 1e-3, "the logo is the same behind as in front");
        check(fabs(deep - logo_thick) < 1e-5, "and as thick as it is taken to be");
        check(square == 0, "the ends of the logo's legs are rounded too");
    }
    check(fabs(logo.view[0][0] * w - logo.view[1][1] * h) < 1e-4, "the picture is not stretched");
    for (k = 0; k < 3; ++k)
        check(fabs(logo.parts[2].place[3][k] - (k == 2 ? LOGO_EYE : 0) - logo_start[0][k]) < 1e-5,
              "before it moves, a solid is where the picture has it");
}

/* The boards a word in the demo puts in the logo's place: each made within
 * the logo's outline, though the GX's handles stand taller than the logo is
 * thick, of no more triangles than the logo, as heavy and as hard to turn,
 * and painted in more than one color; each made with the rest of the
 * picture as the logo is. */
static void cards(void)
{
    static xb_logo logo;
    logo_shape slab;
    const logo_shape *box = &logo_shapes[LOGO_SOLIDS];
    const xb_logo_corner *c, *first;
    double d, e;
    int card, detail, i, sun, out, outside, colors, count, bare;
    for (detail = 1; detail <= 3; ++detail) {
        xb_logo_card(0);
        check(xb_logo_build(&logo, 512, 512, detail), "the logo is made");
        sun = logo.parts[1].triangles;
        slab = *box;
        for (card = XB_LOGO_PGC; card <= XB_LOGO_GX + 1; ++card) {   /* the PGC, the GX+, the first GX */
            logo_model = card;
            logo_clock = -1;
            made(512, 512, detail, &count);
            logo_clock = -1;
            made(640, 480, detail, &count);
            check(xb_logo_build(&logo, 512, 512, detail), "a board is made");
            check(logo.parts[1].triangles > 0 && logo.parts[1].triangles + logo.metal.triangles <= sun,
                  "a board has no more triangles than the logo");
            out = outside = colors = bare = 0;
            first = &logo.corners[logo.parts[1].first * 3];
            for (i = logo.parts[1].first * 3; i < logo.parts[2].first * 3; ++i) {
                c = &logo.corners[i];
                d = fabs(c->x) - slab.box[0]; e = fabs(c->y) - slab.box[1];
                d = sqrt((d > 0 ? d * d : 0) + (e > 0 ? e * e : 0)) - slab.disc;
                if (d > slab.round + 1e-6) ++out;
                if (fabs(c->x) > box->box[0] + box->round + 1e-6 || fabs(c->y) > box->box[1] + box->round + 1e-6 ||
                    fabs(c->z) > box->box[2] + box->round + 1e-6) ++outside;
                if (c->r != first->r || c->g != first->g || c->b != first->b) ++colors;
                if (logo_bare(c) != (i >= logo.metal.first * 3)) ++bare;
            }
            check(!bare, "all of a board's bare metal, and nothing else, is drawn as metal");
            check(!out, "a board is within the logo's outline");
            check(!outside, "and inside what the solids meet of it");
            check(colors > 0, "a board is of more than one color");
            check(box->mass == slab.mass && box->turning == slab.turning, "and as heavy and hard to turn as the logo");
        }
    }
    check(xb_logo_card(0) && !xb_logo_card(0), "and a word puts the logo back");
}

/* The words: one board for the PGC's, again nothing more; for the GX's,
 * by chance either GX, both coming up over a few tries, and again while
 * either is there, the other one. */
static void words(void)
{
    int seed, first, kinds = 0;
    xb_logo_card(0);
    check(xb_logo_card(XB_LOGO_PGC) && logo_model == XB_LOGO_PGC && !xb_logo_card(XB_LOGO_PGC),
          "the PGC's word puts it there, and again does nothing");
    for (seed = 1; seed <= 40; ++seed) {
        logo_seed = (unsigned long)seed * 2654435761UL | 1;
        check(xb_logo_card(seed & 1 ? 0 : XB_LOGO_PGC), "another word takes it away");
        check(xb_logo_card(XB_LOGO_GX) && (logo_model == XB_LOGO_GX || logo_model == XB_LOGO_GX + 1),
              "the GX's word puts one GX or the other there");
        first = logo_model;
        kinds |= 1 << (first - XB_LOGO_GX);
        check(xb_logo_card(XB_LOGO_GX) && logo_model == 2 * XB_LOGO_GX + 1 - first, "and again the other");
    }
    check(kinds == 3, "both GXs come up by chance");
    check(xb_logo_card(0) && !logo_model && !xb_logo_card(0), "and the logo's word puts it back");
}

/* Run to `seconds`, a picture every `step`. */
static void run(xb_logo *logo, double seconds, double step, unsigned long seed)
{
    double t;
    logo_seed = seed;
    logo_clock = -1;
    xb_logo_build(logo, 512, 512, 1);
    for (t = step; t < seconds; t += step) xb_logo_move(logo, t);
    xb_logo_move(logo, seconds);
}

/* Body i at rest, square to the room. */
static logo_body *rest(int i, double x, double y, double z)
{
    logo_body *a = &logo_bodies[i];
    memset(a, 0, sizeof(*a));
    a->way[0] = a->way[4] = a->way[8] = 1;
    a->p[0] = x; a->p[1] = y; a->p[2] = z;
    return a;
}

/* A board comes in where the logo was, turned as it was, going and turning
 * as it went; where nothing is in its way it moves nothing. The logo back
 * from a board sends a solid in its way off, as fast as a solid goes, and
 * it is heard, and it gets out. */
static void swaps(void)
{
    static xb_logo logo;
    logo_body before, *o = &logo_bodies[LOGO_SOLIDS], *a;
    xb_logo_hit hits[16];
    double n[3], c[3], along;
    int k, got, found;
    run(&logo, 3, .05, 11);
    xb_logo_hits(hits, 16);
    memcpy(&before, o, sizeof(before));
    xb_logo_card(XB_LOGO_PGC);
    check(xb_logo_build(&logo, 512, 512, 1), "the PGC comes in");
    check(!memcmp(&before, o, sizeof(before)), "where the logo was, turned as it was, going as it went");
    check(xb_logo_hits(hits, 16) == 0, "and with nothing in its way");
    /* The cube across the logo from its middle, where the PGC is not. */
    a = rest(0, 0, 0, 0);
    for (k = 0; k < 3; ++k) { a->p[k] = o->p[k] + o->way[3 * k + 1] * .62; a->v[k] = o->v[k]; }
    check(!(logo_touch(0, LOGO_SOLIDS, n, c) > 0), "the PGC does not reach a solid where the logo was");
    xb_logo_card(0);
    check(xb_logo_build(&logo, 512, 512, 1), "the logo comes back");
    check(logo_touch(0, LOGO_SOLIDS, n, c) > 0, "and the solid is in its way");
    along = 0;
    for (k = 0; k < 3; ++k) along += (a->v[k] - o->v[k]) * n[k];
    check(along > LOGO_MOST * LOGO_PACE * .99, "it is sent off from the logo as fast as a solid goes");
    got = xb_logo_hits(hits, 16);
    for (found = 0; got-- > 0;) if (hits[got].a == 0 && hits[got].b == XB_LOGO_SIGN) found = 1;
    check(found, "and is heard to be");
    for (k = 0; k < 150 && logo_touch(0, LOGO_SOLIDS, n, c) > 0; ++k) xb_logo_move(&logo, logo_clock + LOGO_STEP);
    check(k < 150, "and is out of the logo's way within five seconds");
}

/* Some way to look, one long, by chance. */
static void anyway(double *d)
{
    double n;
    do {
        d[0] = logo_chance(); d[1] = logo_chance(); d[2] = logo_chance();
        n = length(d);
    } while (n < .1 || n > 1);
    d[0] /= n; d[1] /= n; d[2] /= n;
}

/* How much motion body i has in it: going and turning. */
static double energy(int i)
{
    return logo_shapes[i].mass * logo_dot(logo_bodies[i].v, logo_bodies[i].v) / 2 +
           logo_shapes[i].turning * logo_dot(logo_bodies[i].turn, logo_bodies[i].turn) / 2;
}

/* How far body i is into a wall or through the open side, as it is shaped. */
static double walled(int i)
{
    double d[3], x[3], edge, depth, worst;
    int k, side;
    worst = -9;
    for (k = 0; k < 3; ++k)
        for (side = 0; side < 2; ++side) {
            edge = k < 2 ? logo_room[k] : 1;
            edge = (side ? edge : -edge) + (k < 2 ? 0 : LOGO_EYE + 1);
            d[0] = d[1] = d[2] = 0; d[k] = side ? 1 : -1;
            logo_furthest(i, d, x);
            depth = side ? x[k] + logo_shapes[i].round - edge : edge - x[k] + logo_shapes[i].round;
            if (depth > worst) worst = depth;
        }
    return worst;
}

/* What each thing meets the others as is what is drawn of it; and the way
 * the nearest points of two are found can be checked without finding them
 * another way. */
static void shaped(void)
{
    static xb_logo logo;
    const xb_logo_part *part;
    const xb_logo_corner *c;
    logo_body *a;
    double d[3], back[3], x[3], n[3], at[2][3], drawn, e, out, in, gap, loose, off;
    int i, j, k, t, o, wrong, early;
    logo_seed = 21; logo_clock = -1;
    check(xb_logo_build(&logo, 512, 512, 3), "the finest picture is made");
    out = in = 0;
    for (i = 0; i <= LOGO_SOLIDS; ++i) {
        part = &logo.parts[i < LOGO_SOLIDS ? 2 + i : 1];
        rest(i, 0, 0, 0);
        check(logo_shapes[i].round > 0 && logo_shapes[i].reach > logo_shapes[i].round &&
              logo_shapes[i].turning > 0, "a shape has a size");
        check(logo_shapes[i].mass == (i < LOGO_SOLIDS ? 1 : LOGO_MASS), "the logo is the heavy one");
        for (t = 0; t < 300; ++t) {
            anyway(d);
            drawn = -9;
            for (j = part->first * 3; j < (part->first + part->triangles) * 3; ++j) {
                c = &logo.corners[j];
                e = c->x * d[0] + c->y * d[1] + c->z * d[2];
                if (e > drawn) drawn = e;
            }
            logo_furthest(i, d, x);
            e = logo_dot(x, d) + logo_shapes[i].round;
            if (drawn - e > out) out = drawn - e;
            if (e - drawn > in) in = e - drawn;
            if (e > logo_shapes[i].reach + 1e-9) out = 9;
        }
    }
    /* The sharp rim of the bowl and the sharp feet of the logo's bars are
     * the most that shows outside a shape: a pixel or two of a big window. */
    check(out < .015, "nothing drawn reaches far outside its shape");
    check(in < .015, "no shape reaches far outside what is drawn");
    /* Two bodies any way up, anywhere near: their nearest points are in
     * them, and one flat slab, as thick as they are apart, lies between. */
    loose = off = 0;
    wrong = early = 0;
    for (t = 0; t < 3000; ++t) {
        i = t % (LOGO_SOLIDS + 1); j = (i + 1 + t / 7 % LOGO_SOLIDS) % (LOGO_SOLIDS + 1);
        for (o = 0; o < 2; ++o) {
            a = &logo_bodies[o ? j : i];
            logo_rotation(a->way, 3.2 * logo_chance(), 3.2 * logo_chance(), 3.2 * logo_chance());
            for (k = 0; k < 3; ++k) a->p[k] = (t & 3 ? .5 : 1.2) * logo_chance();
        }
        gap = logo_gap(i, j, 9, at);
        if (gap < 0) { wrong = 1; continue; }
        if (gap == 0) {
            /* They meet: then no way of looking shows them apart. */
            for (k = 0; k < 40; ++k) {
                anyway(d);
                back[0] = -d[0]; back[1] = -d[1]; back[2] = -d[2];
                logo_furthest(i, back, x); logo_furthest(j, d, n);
                if ((x[0] - n[0]) * d[0] + (x[1] - n[1]) * d[1] + (x[2] - n[2]) * d[2] > 1e-7) wrong = 1;
            }
            continue;
        }
        for (k = 0; k < 3; ++k) { n[k] = (at[0][k] - at[1][k]) / gap; back[k] = -n[k]; }
        logo_furthest(i, back, x);
        if (logo_dot(n, at[0]) - logo_dot(n, x) > loose) loose = logo_dot(n, at[0]) - logo_dot(n, x);
        logo_furthest(j, n, x);
        if (logo_dot(n, x) - logo_dot(n, at[1]) > loose) loose = logo_dot(n, x) - logo_dot(n, at[1]);
        for (k = 0; k < 10; ++k) {
            anyway(d);
            logo_furthest(i, d, x);
            if (logo_dot(d, at[0]) - logo_dot(d, x) > off) off = logo_dot(d, at[0]) - logo_dot(d, x);
            logo_furthest(j, d, x);
            if (logo_dot(d, at[1]) - logo_dot(d, x) > off) off = logo_dot(d, at[1]) - logo_dot(d, x);
        }
        /* Asked only whether they are within less, it says no, and early. */
        if (gap > 1e-6 && logo_gap(i, j, gap * .9, at) != -1) early = 1;
        if (logo_gap(i, j, gap * 1.1, at) < 0) early = 1;
    }
    check(!wrong, "what meets is not told apart, and what is apart has a gap");
    check(loose < 1e-6, "nothing of either body lies nearer the other than its nearest point");
    check(off < 1e-9, "a nearest point belongs to its body");
    check(!early, "two that are further apart than was asked about are told so");
}

/* The benchmark's picture sets off as it is written down: the same whatever
 * the seed and however many pictures are drawn, so that one run's five
 * seconds are another's. Chance comes back when it is asked for. */
static void fixed(void)
{
    static xb_logo logo;
    double was[LOGO_SOLIDS + 1][3], apart, d;
    int i, k, pass;
    xb_logo_chance(0);
    check(logo_clock < 0, "asking for the written start begins again");
    logo_seed = 3;
    xb_logo_build(&logo, 512, 512, 1);
    xb_logo_move(&logo, 0);
    for (i = 0; i <= LOGO_SOLIDS; ++i) {
        for (k = 0; k < 3; ++k)
            check(logo_bodies[i].v[k] == logo_set[i][k] && logo_bodies[i].turn[k] == logo_set[i][3 + k],
                  "the written start is what is written");
        d = length(logo_bodies[i].v) / (i < LOGO_SOLIDS ? LOGO_PACE : LOGO_FLOAT);
        check(d > .9 && d < 1.1, "the written start is at the usual pace");
        d = length(logo_bodies[i].turn) / (i < LOGO_SOLIDS ? LOGO_SPIN : LOGO_TUMBLE);
        check(d > .5 && d < 1, "and turning as slowly as usual");
    }
    run(&logo, 5, .05, 3);
    check(logo_hit_count > 0, "something meets in the benchmark's five seconds");
    for (i = 0; i <= LOGO_SOLIDS; ++i)
        for (k = 0; k < 3; ++k) was[i][k] = logo_bodies[i].p[k];
    for (pass = 0; pass < 2; ++pass) {
        run(&logo, 5, pass ? .2 : .0131, 77 + pass);
        apart = 0;
        for (i = 0; i <= LOGO_SOLIDS; ++i)
            for (k = 0; k < 3; ++k)
                if (fabs(logo_bodies[i].p[k] - was[i][k]) > apart) apart = fabs(logo_bodies[i].p[k] - was[i][k]);
        check(apart < .02, "the written start's five seconds are the same at any seed and rate");
    }
    xb_logo_chance(1);
    check(logo_clock < 0, "asking for chance begins again");
    run(&logo, 5, .05, 3);
    for (i = 0; i <= LOGO_SOLIDS; ++i)
        for (k = 0; k < 3; ++k) was[i][k] = logo_bodies[i].p[k];
    run(&logo, 5, .05, 77);
    apart = 0;
    for (i = 0; i <= LOGO_SOLIDS; ++i)
        for (k = 0; k < 3; ++k)
            if (fabs(logo_bodies[i].p[k] - was[i][k]) > apart) apart = fabs(logo_bodies[i].p[k] - was[i][k]);
    check(apart > .05, "chance starts differently by its seed");
    xb_logo_hits(NULL, 0);
}

/* Whether a point of a wall is in one of a group's shadow triangles there. */
static int shaded(const xb_logo *logo, const xb_logo_shade *g, const xb_logo_corner *at)
{
    const xb_logo_corner *c;
    double p[3][2], q[2], d[3];
    int i, k, ax, u, v;
    ax = fabs(at->nx) > .5 ? 0 : fabs(at->ny) > .5 ? 1 : 2;
    u = (ax + 1) % 3; v = (ax + 2) % 3;
    q[0] = (&at->x)[u]; q[1] = (&at->x)[v];
    for (i = g->first; i < g->first + g->triangles; ++i) {
        c = logo->shade_corners + 3 * i;
        if (c->nx != at->nx || c->ny != at->ny || c->nz != at->nz) continue;
        for (k = 0; k < 3; ++k) { p[k][0] = (&c[k].x)[u]; p[k][1] = (&c[k].x)[v]; }
        for (k = 0; k < 3; ++k)
            d[k] = (p[(k + 1) % 3][0] - p[k][0]) * (q[1] - p[k][1]) - (p[(k + 1) % 3][1] - p[k][1]) * (q[0] - p[k][0]);
        if ((d[0] >= -1e-7 && d[1] >= -1e-7 && d[2] >= -1e-7) || (d[0] <= 1e-7 && d[1] <= 1e-7 && d[2] <= 1e-7)) return 1;
    }
    return 0;
}

/* Which lights the shadows say do not reach a place on a wall: -1 if two
 * patches there disagree. */
static int unlit(const xb_logo *logo, const xb_logo_corner *at)
{
    int i, dark = 0, hits = 0;
    for (i = 0; i < logo->shade_count; ++i)
        if (shaded(logo, &logo->shades[i], at)) {
            if (hits++ && (int)logo->shades[i].dark != dark) return -1;
            dark = (int)logo->shades[i].dark;
        }
    return dark;
}

/* Shadows on the walls: none unless asked; a group for each set of lights
 * that some patch is out of; every triangle lies just off a wall, inside
 * the room, facing as the wall does and of the wall's color; the patches of
 * every wall square that has any cover it once, with no gaps and nothing
 * twice; every light a patch is said to be out of really has something
 * between it and the patch; a thing's shadow is where its light would have
 * struck the wall behind it; and where two lights' shadows cross, the
 * patch there is out of both. */
static void shadows(void)
{
    static xb_logo logo;
    static const double way[13][3] = {
        {1,0,0},{0,1,0},{0,0,1},{1,1,0},{1,-1,0},{1,0,1},{1,0,-1},{0,1,1},{0,1,-1},{1,1,1},{1,1,-1},{1,-1,1},{1,-1,-1}
    };
    const xb_logo_corner *c;
    xb_logo_corner mid;
    const xb_logo_shade *g;
    double w, h, lift, t, area[5], cell[5], reach[LOGO_SOLIDS + 1][26], d[3], out[3], at[3], to[3], len, far[3];
    int i, j, k, n, bits, total, ok, ax, most = 0, light, body, step, steps, hit, checked = 0, in;
    logo_seed = 5; logo_clock = -1;
    check(xb_logo_build(&logo, 640, 480, 2) && logo.shade_count == 0, "no shadows unless they are asked for");
    xb_logo_move(&logo, 30);
    check(logo.shade_count == 0, "nor when things move");
    w = 640.0 / 480; h = 1;
    cell[0] = cell[1] = 2 * h * 2 / 36; cell[2] = cell[3] = 2 * w * 2 / 36; cell[4] = 2 * w * 2 * h / 36;
    len = sqrt(logo.daylight_heading.x * logo.daylight_heading.x + logo.daylight_heading.y * logo.daylight_heading.y +
               logo.daylight_heading.z * logo.daylight_heading.z);
    far[0] = logo.daylight_heading.x / len; far[1] = logo.daylight_heading.y / len; far[2] = logo.daylight_heading.z / len;
    for (j = 0; j < 40; ++j) {
        xb_logo_move(&logo, 30 + j * 2.5);
        xb_logo_shadows(&logo);
        check(logo.shade_count >= 5 && logo.shade_count <= XB_LOGO_SHADES, "every light throws shadows");
        total = 0; ok = 1;
        for (i = 0; i < logo.shade_count; ++i) {
            g = &logo.shades[i];
            for (bits = 0, k = 0; k < 8 * (int)sizeof(g->dark); ++k) bits += g->dark >> k & 1u;
            if (g->first != total || g->triangles < 1 || g->dark >> (LOGO_SOLIDS + 1)) ok = 0;
            if (i && g->dark <= logo.shades[i - 1].dark) ok = 0;
            if (bits > most) most = bits;
            total += g->triangles;
        }
        check(ok && total <= XB_LOGO_SHADE_TRIANGLES, "the groups follow one another, each of its own set of lights");
        memset(area, 0, sizeof(area));
        for (i = 0, ok = 1; i < total * 3; ++i) {
            c = &logo.shade_corners[i];
            ax = fabs(c->nx) > .5 ? 0 : fabs(c->ny) > .5 ? 1 : 2;
            if (fabs(fabs((&c->nx)[ax]) - 1) > 1e-6 || fabs((&c->nx)[(ax + 1) % 3]) + fabs((&c->nx)[(ax + 2) % 3]) > 1e-6) ok = 0;
            /* How far it is off the wall it faces away from. */
            lift = ax == 0 ? w - fabs(c->x) : ax == 1 ? h - fabs(c->y) : LOGO_EYE + 2 - c->z;
            if (lift < LOGO_SHADE_LIFT * .5 || lift > LOGO_SHADE_LIFT * 1.5) ok = 0;
            if ((&c->nx)[ax] * (ax == 2 ? 1 : (&c->x)[ax]) > 0) ok = 0;      /* it faces into the room */
            if (fabs(c->x) > w + 1e-4 || fabs(c->y) > h + 1e-4 || c->z < LOGO_EYE - 1e-4 || c->z > LOGO_EYE + 2 + 1e-4) ok = 0;
            if (c->r != logo_color[0][0] || c->g != logo_color[0][1] || c->b != logo_color[0][2]) ok = 0;
            if (i % 3 == 0) {
                k = ax == 2 ? 4 : 2 * ax + ((&c->x)[ax] > 0);
                d[0] = (&c[1].x)[(ax + 1) % 3] - (&c->x)[(ax + 1) % 3]; d[1] = (&c[1].x)[(ax + 2) % 3] - (&c->x)[(ax + 2) % 3];
                out[0] = (&c[2].x)[(ax + 1) % 3] - (&c->x)[(ax + 1) % 3]; out[1] = (&c[2].x)[(ax + 2) % 3] - (&c->x)[(ax + 2) % 3];
                area[k] += fabs(d[0] * out[1] - d[1] * out[0]) / 2;
            }
        }
        check(ok, "every shadow lies just off a wall, inside the room, and is the wall's color");
        /* A wall square with any shadow is drawn again whole, once: what
         * is drawn on a wall is a whole number of its squares. */
        for (k = 0, ok = 1; k < 5; ++k) {
            t = area[k] / cell[k];
            if (fabs(t - floor(t + .5)) > 2e-3 || t > 36 + 1e-3) ok = 0;
        }
        check(ok, "the patches of a wall square cover it once, with no gaps and nothing twice");
        if (j % 8) continue;
        /* Each thing from 26 sides, a little generously: what is outside
         * that is outside the thing. A patch out of a light must have
         * some thing on the line from its middle to the light. */
        for (body = 0; body <= LOGO_SOLIDS; ++body)
            for (k = 0; k < 26; ++k) {
                for (n = 0; n < 3; ++n) d[n] = k < 13 ? way[k][n] : -way[k - 13][n];
                logo_edge(body, d, out);
                reach[body][k] = d[0] * out[0] + d[1] * out[1] + d[2] * out[2] + .02 * sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
            }
        for (i = 0, ok = 1; i < logo.shade_count; ++i) {
            g = &logo.shades[i];
            for (k = g->first; k < g->first + g->triangles; k += 5) {
                c = logo.shade_corners + 3 * k;
                at[0] = (c[0].x + c[1].x + c[2].x) / 3; at[1] = (c[0].y + c[1].y + c[2].y) / 3;
                at[2] = (c[0].z + c[1].z + c[2].z) / 3;
                for (light = 0; light <= LOGO_SOLIDS; ++light) {
                    if (!(g->dark >> light & 1u)) continue;
                    for (n = 0; n < 3; ++n) to[n] = light ? logo_bodies[light - 1].p[n] - at[n] : -4 * far[n];
                    steps = (int)(sqrt(to[0] * to[0] + to[1] * to[1] + to[2] * to[2]) / .01) + 1;
                    for (step = 1, hit = 0; step < steps && !hit; ++step)
                        for (body = 0; body <= LOGO_SOLIDS && !hit; ++body) {
                            if (body == light - 1) continue;
                            for (n = 0, in = 1; n < 26 && in; ++n) {
                                t = 0;
                                for (ax = 0; ax < 3; ++ax)
                                    t += (n < 13 ? way[n][ax] : -way[n - 13][ax]) * (at[ax] + to[ax] * step / steps);
                                if (t > reach[body][n]) in = 0;
                            }
                            hit = in;
                        }
                    if (!hit) ok = 0;
                    ++checked;
                }
            }
        }
        check(ok, "a patch is out of a light only when something is between them");
    }
    check(most >= 3 && checked > 500, "some patches are out of three lights or more");
    check(logo.lamp_shade > 0 && logo.lamp_shade < 1, "a lamp's shadow takes a part of its light, not all");
    /* The cube alone in the middle of the room: the far light throws its
     * shadow on the back wall where a ray through its middle ends. */
    rest(0, 0, 0, LOGO_EYE + 1.0);
    for (i = 1; i <= LOGO_SOLIDS; ++i) rest(i, 0, 0, LOGO_EYE + 50 + 5.0 * i);  /* the rest far beyond the back wall */
    xb_logo_shadows(&logo);
    t = (LOGO_EYE + 2 - logo_bodies[0].p[2]) / far[2];
    memset(&mid, 0, sizeof(mid));
    mid.x = (float)(logo_bodies[0].p[0] + t * far[0]);
    mid.y = (float)(logo_bodies[0].p[1] + t * far[1]);
    mid.nz = -1;
    check(unlit(&logo, &mid) == 1, "the far light's shadow is behind what throws it");
    mid.x += .9f;
    check(unlit(&logo, &mid) == 0, "and not far to one side of it");
    /* A lamp throws no shadow of the solid it is inside. */
    for (i = 0, ok = 1; i < logo.shade_count; ++i) if (logo.shades[i].dark & 2u) ok = 0;
    check(ok && logo.shade_count >= 1, "a lamp throws no shadow of its own solid");
    /* The cube between the bowl and the back wall: straight behind it the
     * wall is out of the bowl's lamp; where the far light's shadow of it
     * falls inside that, the wall is out of both and of nothing else. */
    rest(1, 0, 0, LOGO_EYE + .5);
    rest(0, 0, 0, LOGO_EYE + 1.5);
    xb_logo_shadows(&logo);
    mid.x = 0; mid.y = 0;
    k = unlit(&logo, &mid);
    check(k >= 0 && (k & 4) && !(k & 2), "a lamp's shadow of a thing is straight behind the thing");
    t = (LOGO_EYE + 2 - logo_bodies[0].p[2]) / far[2];
    mid.x = (float)(logo_bodies[0].p[0] + t * far[0]);
    mid.y = (float)(logo_bodies[0].p[1] + t * far[1]);
    check(unlit(&logo, &mid) == 5, "where two lights' shadows cross, the wall is out of both");
    xb_logo_shadows(NULL);
}

/* No lamp is on a surface of its own solid, still or moved, at any detail:
 * a corner lit from no distance has no direction to its light. */
static void lamps(void)
{
    static xb_logo logo;
    const xb_logo_part *p;
    const xb_logo_corner *c;
    double at[3], d, least = 9;
    int detail, pass, i, j, k;
    for (detail = 1; detail <= 3; ++detail)
        for (pass = 0; pass < 2; ++pass) {
            logo_seed = 4;
            logo_clock = -1;
            xb_logo_build(&logo, 640, 480, detail);
            if (pass) xb_logo_move(&logo, 7.3);
            for (i = 2; i < XB_LOGO_PARTS; ++i) {
                p = &logo.parts[i];
                for (j = p->first * 3; j < (p->first + p->triangles) * 3; ++j) {
                    c = &logo.corners[j];
                    for (d = 0, k = 0; k < 3; ++k) {
                        at[k] = c->x * p->place[0][k] + c->y * p->place[1][k] + c->z * p->place[2][k] + p->place[3][k];
                        d += (at[k] - p->lamp_at[k]) * (at[k] - p->lamp_at[k]);
                    }
                    if (d < least) least = d;
                }
                for (d = 0, k = 0; k < 3; ++k)
                    d += (p->lamp_at[k] - p->place[3][k]) * (p->lamp_at[k] - p->place[3][k]);
                check(i == 3 ? d > .03 * .03 && d < .06 * .06 : d == 0,
                      "a lamp is at its solid's middle, the bowl's a little way behind its dish");
            }
        }
    check(sqrt(least) > .03, "no lamp is on a surface of its own solid");
}

/* A solid that bumps into something is brighter for a moment, its lamp and
 * its own color, and then as it was. */
static void flashes(void)
{
    static xb_logo logo;
    const xb_logo_part *p;
    float most[XB_LOGO_PARTS], least[XB_LOGO_PARTS];
    double t;
    int i, bad = 0, lit = 0, checked = 0;
    check(logo_flashes == 1, "until told, a solid flashes only on another solid");
    xb_logo_flash(2);
    logo_clock = -1;        /* a picture made anew while in motion goes on as it was, flash and all */
    xb_logo_build(&logo, 640, 480, 1);
    for (i = 0; i < XB_LOGO_PARTS; ++i) {
        check(logo.parts[i].bright == 1 && logo.parts[i].glow == logo_gloss[i][2], "nothing flashes in the still picture");
        most[i] = 0; least[i] = 9;
    }
    logo_seed = 4;
    logo_clock = -1;
    for (t = .05; t < 120; t += .05) {
        xb_logo_move(&logo, t);
        for (i = 0; i < XB_LOGO_PARTS; ++i) {
            p = &logo.parts[i];
            if (i < 2 ? p->bright != 1 || p->glow != logo_gloss[i][2] :
                        p->bright < 1 || p->bright > 2.0001f || p->glow < logo_gloss[i][2] || p->glow > 1) ++bad;
            if (i >= 2) { ++checked; lit += p->bright > 1; }
            /* Flashing, its surface is its own color gone toward white; else no other color at all. */
            if (p->bright > 1 ? p->flash.r < logo_color[i][0] || p->flash.g < logo_color[i][1] ||
                                p->flash.b < logo_color[i][2] || p->flash.r > 1 || p->flash.g > 1 || p->flash.b > 1 ||
                                p->flash.r + p->flash.g + p->flash.b <= logo_color[i][0] + logo_color[i][1] + logo_color[i][2] ||
                                p->flashing <= 0 || p->flashing > 1 :
                                p->flash.r != 0 || p->flash.g != 0 || p->flash.b != 0 || p->flashing != 0) ++bad;
            if (p->bright > most[i]) most[i] = p->bright;
            if (p->bright < least[i]) least[i] = p->bright;
        }
    }
    check(!bad, "only the solids flash, and no further than XGL can show");
    for (i = 2; i < XB_LOGO_PARTS; ++i)
        check(most[i] > 1.2f && least[i] == 1, "each solid flashes when it is bumped and is then as it was");
    check(lit < checked / 8, "a flash is brief: most of the time nothing is flashing");
    logo_clock = -1;
    xb_logo_move(&logo, 0);
    for (i = 2; i < XB_LOGO_PARTS; ++i) check(logo.parts[i].bright == 1, "a new start has no flash left in it");
    /* The flash is as much as the surfaces met fast: the top of the bowl's
     * dome against the cube's flat side, each coming at the other, at the
     * usual pace between them, at twice that, and faster than the fullest
     * flash is for. Both flash, and alike. Told not to, neither does. */
    for (i = 0; i < 4; ++i) {
        logo_body *a = rest(1, 0, -logo_shapes[1].middle, LOGO_EYE + 1), *g;
        double fast = i == 0 ? 1 : i == 1 ? 2 : 4;
        a->v[1] = LOGO_PACE * fast / 2;
        g = rest(0, 0, logo_shapes[1].ball + logo_shapes[1].round + logo_shapes[0].box[1] + logo_shapes[0].round - .003, LOGO_EYE + 1);
        g->v[1] = -LOGO_PACE * fast / 2;
        logo_flash[0] = logo_flash[1] = 0;
        xb_logo_flash(i == 3 ? 0 : i == 1 ? 1 : 2);     /* two solids flash either way */
        logo_meet(0, 1, 1.0 / 30);
        if (i < 3)
            check(fabs(logo_flash[0] - (fast < LOGO_FLASH_FULL ? fast : LOGO_FLASH_FULL) / LOGO_FLASH_FULL) < 1e-9 &&
                  logo_flash[1] == logo_flash[0],
                  "a flash is in proportion to how fast the two met, up to the fullest");
        else check(logo_flash[0] == 0 && logo_flash[1] == 0, "told not to flash, they do not");
    }
    /* Asked to flash on anything, it flashes as much on a wall and on the
     * logo, which itself has no lamp to flash; and not on either when it
     * is to flash only on another solid. */
    for (i = 2; i >= 1; --i) {
        xb_logo_flash(i);
        if (i == 1) {
            logo_body *a = rest(0, -logo_room[0] + logo_shapes[0].box[0] + logo_shapes[0].round - .004, .2, LOGO_EYE + .8), *g;
            a->v[0] = -2 * LOGO_PACE;
            logo_flash[0] = logo_flash[1] = 0;
            logo_wall(0, 1.0 / 30);
            check(a->v[0] > 0 && logo_flash[0] == 0, "a solid that flashes only on a solid does not on a wall");
            a = rest(1, 0, -logo_shapes[1].middle, LOGO_EYE + 1);
            a->v[1] = 2 * LOGO_PACE;
            g = rest(LOGO_SOLIDS, 0, logo_shapes[1].ball + logo_shapes[1].round + logo_thick - .003, LOGO_EYE + 1);
            logo_rotation(g->way, LOGO_PI / 2, 0, 0);
            logo_meet(1, LOGO_SOLIDS, 1.0 / 30);
            check(a->v[1] < 0 && logo_flash[1] == 0, "nor on the logo");
            continue;
        }
    {
        logo_body *a = rest(0, -logo_room[0] + logo_shapes[0].box[0] + logo_shapes[0].round - .004, .2, LOGO_EYE + .8), *g;
        a->v[0] = -2 * LOGO_PACE;
        logo_flash[0] = logo_flash[1] = 0;
        logo_wall(0, 1.0 / 30);
        check(fabs(logo_flash[0] - 2 / LOGO_FLASH_FULL) < 1e-9, "a solid that meets a wall flashes as much");
        a = rest(1, 0, -logo_shapes[1].middle, LOGO_EYE + 1);
        a->v[1] = 2 * LOGO_PACE;
        g = rest(LOGO_SOLIDS, 0, logo_shapes[1].ball + logo_shapes[1].round + logo_thick - .003, LOGO_EYE + 1);
        logo_rotation(g->way, LOGO_PI / 2, 0, 0);
        logo_meet(1, LOGO_SOLIDS, 1.0 / 30);
        check(a->v[1] < 0 && fabs(logo_flash[1] - 2 / LOGO_FLASH_FULL) < 1e-9, "and one that meets the logo");
    }
    }
    logo_flash[0] = logo_flash[1] = 0;
    xb_logo_hits(NULL, 0);
}

int main(void)
{
    static xb_logo logo, other;
    logo_body before[LOGO_SOLIDS + 1], *a, *g;
    xb_logo_hit hits[16];
    double n[3], c[3], at[2][3], top, speed, apart, t, far, was, deep, moved[3];
    int count[4], met[4], eighth[8], bad, told, i, j, k, steps, seen;

    made(512, 512, 1, &count[1]);
    made(512, 512, 2, &count[2]);
    made(512, 512, 3, &count[3]);
    check(count[1] < count[2] && count[2] < count[3], "more detail is more triangles");
    check(count[1] < 2000, "the least detail is light enough for an SX");
    made(640, 480, 2, &count[0]);
    check(count[0] == count[2], "the window's shape does not change the count");
    made(480, 640, 2, &count[0]);
    made(1152, 900, 2, &count[0]);
    check(!xb_logo_build(&logo, 0, 480, 2) && !xb_logo_build(NULL, 640, 480, 2), "nonsense is refused");
    shaped();
    cards();
    words();
    swaps();

    /* How it starts is by chance, and the same chance gives the same start. */
    run(&logo, 0, 1, 11);
    memcpy(before, logo_bodies, sizeof(before));
    run(&other, 0, 1, 11);
    check(!memcmp(before, logo_bodies, sizeof(before)), "one seed, one start");
    run(&other, 0, 1, 12);
    check(memcmp(before, logo_bodies, sizeof(before)) != 0, "another seed, another start");
    for (i = 0; i <= LOGO_SOLIDS; ++i) {
        a = &logo_bodies[i];
        check(fabs(length(a->v) - (i < LOGO_SOLIDS ? LOGO_PACE : LOGO_FLOAT)) < 1e-9, "each sets off at its slow pace");
        check(length(a->turn) > 0 && length(a->turn) < 2 * (i < LOGO_SOLIDS ? LOGO_SPIN : LOGO_TUMBLE),
              "each turns, and slowly");
    }
    /* The same chance is the same motion too, to the last place. */
    run(&logo, 20, .05, 11);
    memcpy(before, logo_bodies, sizeof(before));
    run(&other, 20, .05, 11);
    check(!memcmp(before, logo_bodies, sizeof(before)), "one seed, one motion");

    /* The motion goes by the clock: many pictures or few, it is where it is. */
    run(&logo, 2, 1.0 / 76, 5);
    run(&other, 2, 1.0 / 8, 5);
    far = 0;
    for (i = 1; i < XB_LOGO_PARTS; ++i) {
        apart = 0;
        for (k = 0; k < 3; ++k)
            apart += (logo.parts[i].place[3][k] - other.parts[i].place[3][k]) *
                     (logo.parts[i].place[3][k] - other.parts[i].place[3][k]);
        if (sqrt(apart) > far) far = sqrt(apart);
    }
    check(far < .03, "76 frames a second and 8 show the same motion");
    seen = 0;
    for (i = 0; i < LOGO_SOLIDS; ++i)
        if (fabs(logo.parts[2 + i].place[3][0] - logo_start[i][0]) > .02 ||
            fabs(logo.parts[2 + i].place[3][1] - logo_start[i][1]) > .02 ||
            fabs(logo.parts[2 + i].place[3][2] - LOGO_EYE - logo_start[i][2]) > .02) ++seen;
    check(seen == LOGO_SOLIDS, "two seconds are enough to see every solid move");
    check(memcmp(logo.parts[1].place, logo.parts[0].place, sizeof(logo.parts[0].place)) != 0,
          "the logo floats: it has a place of its own");

    /* What a meeting does. Struck in line with its middle, a solid comes
     * back from a wall as fast as it went and is not set turning. */
    a = rest(0, 0, 0, LOGO_EYE + 1);
    a->v[0] = -LOGO_PACE;
    n[0] = 1; n[1] = n[2] = 0;
    c[0] = -.2; c[1] = 0; c[2] = LOGO_EYE + 1;
    check(logo_strike(0, -1, c, n, 1) == LOGO_PACE && fabs(a->v[0] - LOGO_PACE) < 1e-12 && length(a->turn) == 0,
          "a wall gives back the speed it met");
    check(logo_strike(0, -1, c, n, 1) == 0 && fabs(a->v[0] - LOGO_PACE) < 1e-12, "and nothing more to what is leaving");
    /* Struck off its middle it is set turning, and loses no motion by it. */
    a->v[0] = -LOGO_PACE; a->v[1] = .03;
    c[1] = .15; c[2] += .1;
    was = energy(0);
    logo_strike(0, -1, c, n, 1);
    check(length(a->turn) > .05 && a->v[0] > -LOGO_PACE && a->v[0] < LOGO_PACE, "a corner that strikes sets the solid turning");
    check(fabs(energy(0) - was) < 1e-12, "and a wall takes none of its motion");
    /* The cube come down flat on a wall goes back flat; on a corner, turning. */
    a = rest(0, -1 + logo_shapes[0].box[0] + logo_shapes[0].round - .004, .2, LOGO_EYE + .8);
    a->v[0] = -LOGO_PACE;
    logo_hit_count = 0;
    logo_wall(0, 1.0 / 30);
    check(fabs(a->v[0] - LOGO_PACE) < 1e-12 && length(a->turn) < 1e-12, "a flat side come down flat is not sent spinning");
    check(xb_logo_hits(hits, 16) == 1 && hits[0].a == 0 && hits[0].b == XB_LOGO_WALL &&
          fabs(hits[0].speed - LOGO_PACE) < 1e-6 && fabs(hits[0].x + 1) < 1e-6 && fabs(hits[0].y - .2) < 1e-6,
          "and the wall it met, how fast and where, is told");
    check(walled(0) < .004 && walled(0) > 0, "it is eased out of the wall, not thrown out");
    a = rest(0, 0, 0, LOGO_EYE + logo_shapes[0].box[2] + logo_shapes[0].round - .004);
    a->v[2] = -LOGO_PACE;
    logo_wall(0, 1.0 / 30);
    check(fabs(a->v[2] - LOGO_PACE) < 1e-12 && xb_logo_hits(hits, 16) == 0, "the open side turns it back without a sound");
    a = rest(0, 0, 0, LOGO_EYE + 1);
    logo_rotation(a->way, .6, .5, .3);
    n[0] = n[2] = 0; n[1] = 1;
    logo_furthest(0, n, c);
    a->p[1] = 1 - c[1] - logo_shapes[0].round + .004;
    a->v[1] = LOGO_PACE;
    was = energy(0);
    logo_wall(0, 1.0 / 30);
    check(length(a->turn) > .05 && a->v[1] < LOGO_PACE && fabs(energy(0) - was) < 1e-12,
          "on a corner it goes back turning, with all its motion");
    xb_logo_hits(hits, 16);
    /* The top of the bowl's dome against the cube's flat side, each coming
     * at the other: two solids part faster than they met. */
    a = rest(1, 0, -logo_shapes[1].middle, LOGO_EYE + 1);
    a->v[1] = LOGO_PACE;
    g = rest(0, 0, logo_shapes[1].ball + logo_shapes[1].round + logo_shapes[0].box[1] + logo_shapes[0].round - .003, LOGO_EYE + 1);
    g->v[1] = -LOGO_PACE;
    logo_meet(0, 1, 1.0 / 30);
    check(fabs(a->v[1] + LOGO_KICK * LOGO_PACE) < 1e-6 && fabs(g->v[1] - LOGO_KICK * LOGO_PACE) < 1e-6,
          "two solids part faster than they met");
    check(length(a->turn) < 1e-6 && length(g->turn) < 1e-6, "and met squarely, neither is set turning");
    check(xb_logo_hits(hits, 16) == 1 && hits[0].a == 0 && hits[0].b == 1 && fabs(hits[0].speed - 2 * LOGO_PACE) < 1e-6,
          "and which two met, and how fast, is told");
    check(logo_gap(0, 1, 9, at) > logo_shapes[0].round + logo_shapes[1].round - .003, "they are eased apart");
    logo_meet(0, 1, 1.0 / 30);
    check(xb_logo_hits(hits, 16) == 0 && fabs(a->v[1] + LOGO_KICK * LOGO_PACE) < 1e-6, "two that are parting are left to part");
    /* The same dome against the logo's face: a small thing meets a large. */
    a = rest(1, 0, -logo_shapes[1].middle, LOGO_EYE + 1);
    a->v[1] = LOGO_PACE;
    g = rest(LOGO_SOLIDS, 0, logo_shapes[1].ball + logo_shapes[1].round + logo_thick - .003, LOGO_EYE + 1);
    logo_rotation(g->way, LOGO_PI / 2, 0, 0);
    logo_meet(1, LOGO_SOLIDS, 1.0 / 30);
    check(fabs(a->v[1] + LOGO_PACE * (LOGO_MASS - 1) / (LOGO_MASS + 1)) < 1e-6 &&
          fabs(g->v[1] - LOGO_PACE * 2 / (LOGO_MASS + 1)) < 1e-6 && length(g->turn) < 1e-6,
          "a solid comes back from the logo nearly as it went, and the logo is moved a little");
    check(xb_logo_hits(hits, 16) == 1 && hits[0].a == 1 && hits[0].b == XB_LOGO_SIGN, "and that it was the logo is told");
    /* Off the logo's middle, the logo is set turning too. */
    a = rest(1, .5, -logo_shapes[1].middle, LOGO_EYE + 1);
    a->v[1] = LOGO_PACE;
    g = rest(LOGO_SOLIDS, 0, logo_shapes[1].ball + logo_shapes[1].round + logo_thick - .003, LOGO_EYE + 1);
    logo_rotation(g->way, LOGO_PI / 2, 0, 0);
    was = energy(1);
    logo_meet(1, LOGO_SOLIDS, 1.0 / 30);
    check(length(g->turn) > .01 && fabs(g->turn[2]) > 10 * fabs(g->turn[0]) && fabs(energy(1) + energy(LOGO_SOLIDS) - was) < 1e-12,
          "struck off its middle the logo turns about its middle, and no motion is lost");
    xb_logo_hits(hits, 16);
    /* Far apart, nothing happens. */
    a = rest(0, -.5, 0, LOGO_EYE + 1); a->v[0] = LOGO_PACE;
    g = rest(3, .5, 0, LOGO_EYE + 1); g->v[0] = -LOGO_PACE;
    logo_meet(0, 3, 1.0 / 30);
    check(a->v[0] == LOGO_PACE && g->v[0] == -LOGO_PACE && xb_logo_hits(hits, 16) == 0, "two that do not touch do not meet");

    /* Ten minutes in a wide room. Everything stays in the room and out of
     * everything else, as it is shaped; nothing goes or turns faster than
     * the most it may; a speed gained tapers off; and the logo, the slowest
     * thing there, drifts every way and turns every way up. */
    logo_seed = 3; logo_clock = -1;
    xb_logo_build(&logo, 640, 480, 1);
    top = apart = deep = 0;
    far = 0;
    steps = bad = 0;
    memset(met, 0, sizeof(met));
    memset(eighth, 0, sizeof(eighth));
    g = &logo_bodies[LOGO_SOLIDS];
    xb_logo_move(&logo, 0);
    for (k = 0; k < 3; ++k) { c[k] = g->p[k]; moved[k] = 0; }
    for (t = .05; t < 600; t += .05) {
        xb_logo_move(&logo, t);
        /* What met while it moved: which two, how fast and where. */
        told = xb_logo_hits(hits, 16);
        for (i = 0; i < told; ++i) {
            if (hits[i].a < 0 || hits[i].a > XB_LOGO_SIGN || hits[i].b <= hits[i].a) bad = 1;
            if (hits[i].b < 0 || hits[i].b > XB_LOGO_WALL || hits[i].a == hits[i].b) bad = 1;
            if (!(hits[i].speed > 0) || hits[i].speed > 1.2f) bad = 2;
            if (fabs(hits[i].x) > 4.0 / 3 + 1e-3 || fabs(hits[i].y) > 1.001 ||
                hits[i].z < LOGO_EYE - 1e-3 || hits[i].z > LOGO_EYE + 2.001) bad = 3;
            ++met[hits[i].a == XB_LOGO_SIGN ? 3 : hits[i].b == XB_LOGO_WALL ? 0 : hits[i].b == XB_LOGO_SIGN ? 1 : 2];
        }
        if (xb_logo_hits(hits, 16)) bad = 4;
        for (i = 0; i <= LOGO_SOLIDS; ++i) {
            a = &logo_bodies[i];
            speed = length(a->v);
            if (!(speed == speed) || !(a->p[0] == a->p[0]) || !(a->way[0] == a->way[0])) far = 3;
            if (speed > LOGO_MOST * (i < LOGO_SOLIDS ? LOGO_PACE : LOGO_FLOAT) * 1.0001 ||
                length(a->turn) > LOGO_MOST * (i < LOGO_SOLIDS ? LOGO_SPIN : LOGO_TUMBLE) * 1.0001) far = 2;
            if (i < LOGO_SOLIDS) {
                if (speed > top) top = speed;
                apart += speed; ++steps;
            }
            /* It starts as the picture has it, a solid leaning out of the
             * open side and into the logo: that is eased away at first. */
            if (t < 3) continue;
            if (walled(i) > .02) far = 1;
            for (j = i + 1; j <= LOGO_SOLIDS; ++j) {
                was = logo_gap(i, j, logo_shapes[i].round + logo_shapes[j].round, at);
                if (was >= 0 && logo_shapes[i].round + logo_shapes[j].round - was > deep)
                    deep = logo_shapes[i].round + logo_shapes[j].round - was;
            }
        }
        for (k = 0; k < 3; ++k) if (fabs(g->p[k] - c[k]) > moved[k]) moved[k] = fabs(g->p[k] - c[k]);
        /* Which way the logo's face looks. */
        ++eighth[(g->way[2] < 0) | (g->way[5] < 0) << 1 | (g->way[8] < 0) << 2];
    }
    check(far == 0, far == 1 ? "something left the room" : far == 2 ? "something went or turned too fast" :
                    "the motion came to no number");
    check(deep < .02, "nothing is far inside anything else");
    check(bad == 0, bad == 1 ? "a meeting names what cannot meet" : bad == 2 ? "a meeting has no speed, or too much" :
                    bad == 3 ? "a meeting is outside the room" : "meetings told once were told again");
    check(met[0] > 50 && met[1] > 10 && met[2] > 10 && met[3] > 0,
          "solids meet walls, the logo and one another, and the logo meets a wall");
    check(met[0] + met[1] + met[2] + met[3] < 6000, "and not at every step");
    check(top > LOGO_PACE * 1.2, "a solid that has met another has gone faster for it");
    check(apart / steps > LOGO_PACE * .8 && apart / steps < LOGO_PACE * 1.5, "the solids keep near their slow pace");
    check(moved[0] > .05 && moved[1] > .05 && moved[2] > .05, "the logo drifts every way in a wide room");
    seen = 0;
    for (k = 0; k < 8; ++k) if (eighth[k]) ++seen;
    check(seen >= 6 && eighth[0] + eighth[1] + eighth[2] + eighth[3] > 200 &&
          eighth[4] + eighth[5] + eighth[6] + eighth[7] > 200,
          "the logo turns any which way: its face and its back are both seen");
    for (i = 0; i < XB_LOGO_PARTS; ++i) check(rigid(logo.parts[i].place), "a part is still placed without stretching");

    /* A window that changes shape goes on from where the motion was. */
    memcpy(before, logo_bodies, sizeof(before));
    xb_logo_build(&logo, 480, 640, 1);
    apart = 0;
    for (i = 0; i <= LOGO_SOLIDS; ++i)
        for (k = 0; k < 3; ++k)
            if (fabs(before[i].p[k] - logo_bodies[i].p[k]) > apart) apart = fabs(before[i].p[k] - logo_bodies[i].p[k]);
    check(apart < 1e-6 && logo_clock > 599, "a new shape of window does not start the motion again");
    /* What the narrower room leaves outside its walls comes in, and gently. */
    was = 0;
    for (i = 0; i <= LOGO_SOLIDS; ++i) if (walled(i) > was) was = walled(i);
    xb_logo_move(&logo, logo_clock + .05);
    deep = 0;
    for (i = 0; i <= LOGO_SOLIDS; ++i) if (walled(i) > deep) deep = walled(i);
    check(was < .02 || (deep < was && deep > was - .05), "what a narrower room leaves outside comes in gently");
    for (t = logo_clock; t < 640; t += .05) xb_logo_move(&logo, t);
    for (i = 0; i <= LOGO_SOLIDS; ++i) check(walled(i) < .02, "and all the way in");
    xb_logo_hits(hits, 16);
    /* Time that goes back starts it again; a long pause is not caught up. */
    xb_logo_move(&logo, 0);
    check(logo_clock == 0 && fabs(logo_bodies[0].p[0] - logo_start[0][0]) < 1e-6, "an earlier time starts again");
    check(xb_logo_hits(hits, 16) == 0 && xb_logo_hits(NULL, 0) == 0, "and nothing has met yet");
    xb_logo_move(&logo, 500);
    check(fabs(logo_bodies[0].p[0] - logo_start[0][0]) < LOGO_MOST * LOGO_PACE * 1.01, "a long pause is one second of motion");

    fixed();
    lamps();
    flashes();
    shadows();

    if (failures) return 1;
    printf("logo tests passed\n");
    return 0;
}
