/* The picture a Sun GX (cg6) board was known by, made again for xglbench's
 * start and for cgsixdemo: a room, the Sun logo and four solids.
 * GPL-2.0-or-later; see COPYING.
 *
 * Nothing here calls XGL, and nothing here lights or projects a point: this
 * file makes triangles with colors and normals, a view, a place for each
 * solid and the lights, and the backend hands all of it to XGL. The room is
 * made where it stands. The logo and each solid are made about their own
 * middles, where a solid's light of its color also is, and are put in the
 * room by XGL's model transform, so a picture in motion costs the processor
 * five small matrices and nothing for each point.
 */
#include "xglbench.h"
#include <math.h>
#include <string.h>
#include <time.h>

#define LOGO_PI 3.14159265358979323846
#define LOGO_GRID 512     /* the most corners one sheet of squares has */
#define LOGO_SOLIDS 4
/* The eye is this far in front of the room's open side. The room is two
 * units across its shorter way and two deep. */
#define LOGO_EYE 4.25
/* The logo's face: its edge, where its middle is (depth from the open side),
 * how far it is turned in its own plane, and how its top and its left lean
 * away from the eye. Then a gap, a bar's height and its shoulder, in bars. */
#define LOGO_SIDE 1.457
#define LOGO_X .073
#define LOGO_Y -.022
#define LOGO_Z .93
#define LOGO_ROLL -.67
#define LOGO_TILT -.909
#define LOGO_LEAN .072
#define LOGO_GAP .20
#define LOGO_HEIGHT 1.4
#define LOGO_SHOULDER .20
/* The solids' motion, by the second: the speed and the turning each settles
 * to, how fast it settles, what meeting another solid multiplies its speed
 * by, and the most it is ever let have. */
#define LOGO_PACE .10f
#define LOGO_SPIN .16f
#define LOGO_SETTLE .5f
#define LOGO_KICK 1.8f
#define LOGO_FASTEST .30f
#define LOGO_STEP (1.0 / 30.0)   /* the longest step the motion takes at once */
/* The logo's own: how many solids it weighs, the slower speed it settles to,
 * the turning of its sway and the spring that brings it back to the way it
 * first lay, and how readily a solid that meets it off its middle turns it. */
#define LOGO_MASS 8.0f
#define LOGO_FLOAT .035f
#define LOGO_SWAY .07f
#define LOGO_SPRING .25f
#define LOGO_TWIST 1.2f

typedef struct { float p[3], v[3], angle[3], turn[3], radius; } logo_body;

/* Red, green and blue of the room, the logo and the solids. */
static const float logo_color[XB_LOGO_PARTS][3] = {
    {.56f, .54f, .47f}, {.50f, .50f, .51f}, {.12f, .58f, 1.0f},
    {1.0f, .08f, .04f}, {.06f, .90f, .10f}, {.98f, .78f, .03f}
};
/* How bright and how tight each one's highlights are. */
static const float logo_gloss[XB_LOGO_PARTS][2] = {
    {0, 8}, {.70f, 18}, {.35f, 24}, {.35f, 24}, {.35f, 24}, {.35f, 24}
};
/* Where each solid starts, from the room's middle and its open side; the
 * ball it meets the logo and the other solids as; and how it first lies.
 * Where it heads and how it turns is by chance. */
static const float logo_start[LOGO_SOLIDS][7] = {
    {-.40f, -.62f, .62f, .30f,   .55f,  .50f,  .15f},
    { .64f, -.46f, .80f, .29f,   .65f,  .00f, -.30f},
    {-.66f,  .52f, .36f, .30f,   .35f,  .00f,  .14f},
    { .65f,  .47f, .31f, .30f,  2.54f, -.55f, 2.74f}
};
/* How the logo first lies, and lies again when nothing has swayed it. */
static const float logo_lie[3] = {(float)LOGO_TILT, (float)LOGO_LEAN, 0};

static xb_logo_corner logo_corners[XB_LOGO_TRIANGLES * 3];
static xb_logo_corner logo_sheet_corners[LOGO_GRID];
static int logo_count, logo_sheet_count, logo_full, logo_part;
static float logo_shade = 1;                /* how much of its color a part shows */
static double logo_turn[9], logo_at[3], logo_size;
static float logo_room[2];
static logo_body logo_bodies[LOGO_SOLIDS + 1];   /* the last is the logo */
static double logo_clock = -1;
static unsigned long logo_seed;             /* 0: taken from the time of day */
/* The logo as the solids meet it: a slab about its middle, by the three ways
 * it lies and half its size each way. Its corners are this round. */
static float logo_slab_way[3][3], logo_slab_half[3], logo_slab_round;
/* What has met what since anyone asked: more than these are not kept. */
static xb_logo_hit logo_hits[16];
static int logo_hit_count;

/* Turn about x, then y, then z, then move; a corner is scaled first. */
static void logo_rotation(double *m, double ax, double ay, double az)
{
    double sx = sin(ax), cx = cos(ax), sy = sin(ay), cy = cos(ay);
    double sz = sin(az), cz = cos(az);
    m[0] = cz * cy; m[1] = cz * sy * sx - sz * cx; m[2] = cz * sy * cx + sz * sx;
    m[3] = sz * cy; m[4] = sz * sy * sx + cz * cx; m[5] = sz * sy * cx - cz * sx;
    m[6] = -sy; m[7] = cy * sx; m[8] = cy * cx;
}

static void logo_place(double x, double y, double z, double ax, double ay,
                       double az, double size)
{
    logo_rotation(logo_turn, ax, ay, az);
    logo_at[0] = x; logo_at[1] = y; logo_at[2] = z;
    logo_size = size;
}

static void logo_corner(double x, double y, double z, double nx, double ny, double nz)
{
    xb_logo_corner *c;
    const double *m = logo_turn;
    if (logo_sheet_count >= LOGO_GRID) { logo_full = 1; return; }
    c = &logo_sheet_corners[logo_sheet_count++];
    x *= logo_size; y *= logo_size; z *= logo_size;
    c->x = (float)(m[0] * x + m[1] * y + m[2] * z + logo_at[0]);
    c->y = (float)(m[3] * x + m[4] * y + m[5] * z + logo_at[1]);
    c->z = (float)(m[6] * x + m[7] * y + m[8] * z + logo_at[2]);
    c->nx = (float)(m[0] * nx + m[1] * ny + m[2] * nz);
    c->ny = (float)(m[3] * nx + m[4] * ny + m[5] * nz);
    c->nz = (float)(m[6] * nx + m[7] * ny + m[8] * nz);
    c->r = logo_color[logo_part][0] * logo_shade;
    c->g = logo_color[logo_part][1] * logo_shade;
    c->b = logo_color[logo_part][2] * logo_shade;
}

static int logo_apart(const xb_logo_corner *a, const xb_logo_corner *b)
{
    return a->x != b->x || a->y != b->y || a->z != b->z;
}

/* The corners added since the last sheet, (rows+1) x (columns+1) of them row
 * by row, become two triangles a square. A triangle with no area, as at the
 * point of the cone, is left out. Each triangle's corners go round the way
 * that makes XGL's own normal for it, the cross product of its first edge
 * and its last, point where its corners' normals do: out of a solid. XGL
 * tells a face turned toward the eye from one turned away by that. */
static void logo_sheet(int rows, int columns)
{
    const xb_logo_corner *q[4], *a, *b, *c;
    xb_logo_corner swap;
    int i, j, k, t;
    static const int order[6] = {0, 1, 2, 2, 1, 3};
    if (logo_sheet_count != (rows + 1) * (columns + 1)) logo_full = 1;
    for (i = 0; i < rows && !logo_full; ++i)
        for (j = 0; j < columns; ++j) {
            q[0] = &logo_sheet_corners[i * (columns + 1) + j];
            q[1] = q[0] + columns + 1; q[2] = q[0] + 1; q[3] = q[1] + 1;
            for (t = 0; t < 6; t += 3) {
                if (!logo_apart(q[order[t]], q[order[t + 1]]) ||
                    !logo_apart(q[order[t + 1]], q[order[t + 2]]) ||
                    !logo_apart(q[order[t + 2]], q[order[t]])) continue;
                if (logo_count + 3 > XB_LOGO_TRIANGLES * 3) { logo_full = 1; break; }
                for (k = 0; k < 3; ++k) logo_corners[logo_count++] = *q[order[t + k]];
                a = &logo_corners[logo_count - 3]; b = a + 1; c = a + 2;
                if (((b->y - a->y) * (c->z - a->z) - (b->z - a->z) * (c->y - a->y)) * (a->nx + b->nx + c->nx) +
                    ((b->z - a->z) * (c->x - a->x) - (b->x - a->x) * (c->z - a->z)) * (a->ny + b->ny + c->ny) +
                    ((b->x - a->x) * (c->y - a->y) - (b->y - a->y) * (c->x - a->x)) * (a->nz + b->nz + c->nz) < 0) {
                    swap = logo_corners[logo_count - 2];
                    logo_corners[logo_count - 2] = logo_corners[logo_count - 1];
                    logo_corners[logo_count - 1] = swap;
                }
            }
        }
    logo_sheet_count = 0;
}

/* A flat rectangle from a corner and its two edges, facing n. */
static void logo_flat(const double *o, const double *u, const double *v,
                      const double *n, int rows, int columns)
{
    int i, j;
    double s, t;
    for (i = 0; i <= rows; ++i)
        for (j = 0; j <= columns; ++j) {
            s = (double)i / rows; t = (double)j / columns;
            logo_corner(o[0] + s * u[0] + t * v[0], o[1] + s * u[1] + t * v[1],
                        o[2] + s * u[2] + t * v[2], n[0], n[1], n[2]);
        }
    logo_sheet(rows, columns);
}

/* An outline of (radius, height, normal) turned about the y axis. Two points
 * in one place make a crease. */
static void logo_lathe(double (*outline)[4], int count, int around)
{
    int i, j, rows;
    double angle;
    rows = -1;
    for (i = 0; i < count; ++i) {
        if (i && outline[i][0] == outline[i - 1][0] && outline[i][1] == outline[i - 1][1]) {
            logo_sheet(rows, around);
            rows = -1;
        }
        for (j = 0; j <= around; ++j) {
            angle = 2 * LOGO_PI * (j % around) / around;
            logo_corner(outline[i][0] * cos(angle), outline[i][1], outline[i][0] * sin(angle),
                        outline[i][2] * cos(angle), outline[i][3], outline[i][2] * sin(angle));
        }
        ++rows;
    }
    logo_sheet(rows, around);
}

/* One of the logo's eight U shapes: a bar with rounded shoulders swept down
 * one leg, round the bend and up the other, and closed at both ends. The U
 * stands on (x0, y0) with its bend lowest. flip stands it on its head where
 * it is; then it is turned about the logo's middle. */
static void logo_u(double x0, double y0, double turn, int flip, int detail,
                   double bar, double gap, double length)
{
    double path[20][4], shape[8][4], x, y, tx, ty, nx, ny, up, a, c, s, middle;
    int legs, bend, count, i, k, m, end, first, last;
    legs = detail; bend = 4 * detail;
    count = 0;
    middle = bar + gap / 2;                  /* of the bend, both ways */
    for (i = 0; i <= legs; ++i) {
        path[count][0] = bar / 2;
        path[count][1] = length - (length - middle) * i / legs;
        path[count][2] = 0; path[count++][3] = -1;
    }
    for (i = 1; i < bend; ++i) {
        a = LOGO_PI + LOGO_PI * i / bend;
        path[count][0] = middle + (bar + gap) / 2 * cos(a);
        path[count][1] = middle + (bar + gap) / 2 * sin(a);
        path[count][2] = -sin(a); path[count++][3] = cos(a);
    }
    for (i = 0; i <= legs; ++i) {
        path[count][0] = bar * 1.5 + gap;
        path[count][1] = middle + (length - middle) * i / legs;
        path[count][2] = 0; path[count++][3] = 1;
    }
    /* Across the bar: foot, side, shoulder and top, then the same back down.
     * Each is (across, height, normal across, normal up). */
    a = bar * LOGO_SHOULDER;
    for (k = 0; k < 8; ++k) {
        s = k < 4 ? -1 : 1;
        m = k < 4 ? k : 7 - k;
        shape[k][0] = s * (bar / 2 - (m == 2 ? a * .2929 : m == 3 ? a : 0));
        shape[k][1] = m == 0 ? 0 : bar * LOGO_HEIGHT - (m == 1 ? a : m == 2 ? a * .2929 : 0);
        shape[k][2] = m == 3 ? 0 : m == 2 ? s * .7071 : s;
        shape[k][3] = m == 3 ? 1 : m == 2 ? .7071 : 0;
    }
    c = cos(turn); s = sin(turn);
    /* The sweep first, then a flat end for each leg. */
    for (end = -1; end < 2; ++end) {
        first = end > 0 ? count - 1 : 0;
        last = end < 0 ? count - 1 : first;
        for (k = 0; k < 8; ++k)
            for (i = first; i <= last; ++i) {
                /* An end is four pairs, each a point and the one opposite. */
                m = end < 0 ? k : k & 1 ? 7 - k / 2 : k / 2;
                tx = path[i][2]; ty = path[i][3];
                /* Across is to the left of the way the path runs. */
                x = path[i][0] - ty * shape[m][0]; y = path[i][1] + tx * shape[m][0];
                if (end < 0) { nx = -ty * shape[m][2]; ny = tx * shape[m][2]; up = shape[m][3]; }
                else { nx = end ? tx : -tx; ny = end ? ty : -ty; up = 0; }
                if (flip) { x = 2 * bar + gap - x; y = length - y; nx = -nx; ny = -ny; }
                x += x0; y += y0;
                /* The logo is made facing the eye, its face in front of its
                 * middle and its foot behind: its y is up, the room's down.
                 * With no shadows to darken the slots, a bar's sides darken
                 * toward its foot. */
                logo_shade = shape[m][1] == 0 ? .22f : 1;
                logo_corner(c * x - s * y, -(s * x + c * y), bar * LOGO_HEIGHT / 2 - shape[m][1],
                            c * nx - s * ny, -(s * nx + c * ny), -up);
            }
        if (end < 0) logo_sheet(7, count - 1);
        else logo_sheet(3, 1);
    }
    logo_shade = 1;
}

/* Eight bars and seven gaps span the logo. A quarter of it is two U shapes
 * side by side, one upright and one on its head, which read "un", and "S"
 * from the side; four quarters, each a quarter turn on, read "sun" along
 * every edge. */
static void logo_sun(int detail)
{
    double bar, gap, block;
    int quarter;
    bar = 1; gap = LOGO_GAP;
    block = 4 * bar + 3 * gap;
    logo_part = 1;
    logo_place(0, 0, 0, 0, 0, 0, LOGO_SIDE / (2 * block + gap));
    for (quarter = 0; quarter < 4; ++quarter) {
        logo_u(gap / 2, gap / 2, LOGO_ROLL + quarter * LOGO_PI / 2, 0, detail, bar, gap, block);
        logo_u(gap / 2 + 2 * bar + 2 * gap, gap / 2, LOGO_ROLL + quarter * LOGO_PI / 2, 1,
               detail, bar, gap, block);
    }
    /* What the solids turn back at: a slab as wide as the logo and as thick
     * as a bar is high. */
    logo_slab_half[0] = logo_slab_half[1] = (float)(LOGO_SIDE / 2);
    logo_slab_half[2] = (float)(bar * LOGO_HEIGHT * logo_size / 2);
    logo_slab_round = (float)((bar + gap / 2) * logo_size);
}

static void logo_walls(int detail)
{
    double w = logo_room[0], h = logo_room[1], o[3], u[3], v[3], n[3];
    int side;
    logo_part = 0;
    logo_place(0, 0, 0, 0, 0, 0, 1);
    for (side = 0; side < 5; ++side) {
        memset(u, 0, sizeof(u)); memset(v, 0, sizeof(v)); memset(n, 0, sizeof(n));
        o[0] = side == 1 ? w : -w; o[1] = side == 3 ? h : -h;
        o[2] = side == 4 ? LOGO_EYE + 2 : LOGO_EYE;
        if (side < 2) { u[1] = 2 * h; v[2] = 2; n[0] = side ? -1 : 1; }
        else if (side < 4) { u[0] = 2 * w; v[2] = 2; n[1] = side == 3 ? -1 : 1; }
        else { u[0] = 2 * w; v[1] = 2 * h; n[2] = -1; }
        logo_flat(o, u, v, n, 3 * detail, 3 * detail);
    }
}

/* Where line i of n crosses a face, from 0 to 1: the first and the last are
 * `band` in from its edges, and between them is where the face is rounded. */
static double logo_line(int i, int n, double band)
{
    if (i <= 0) return 0;
    if (i >= n) return 1;
    return band + (1 - 2 * band) * (i - 1) / (n - 2);
}

/* Rounds a solid with flat faces. p, on one of them, is brought back into
 * the solid whose faces are `inner` from the middle, and then set `round`
 * out from there: a face keeps its middle flat, an edge becomes part of a
 * cylinder and a corner part of a ball. n is the way p was sent. */
static void logo_round(double *p, double (*flat)[3], int faces, double inner,
                       double round, double *n)
{
    double q[3], d;
    int pass, j, k;
    for (k = 0; k < 3; ++k) q[k] = p[k];
    for (pass = 0; pass < 4; ++pass)
        for (j = 0; j < faces; ++j) {
            d = q[0] * flat[j][0] + q[1] * flat[j][1] + q[2] * flat[j][2] - inner;
            for (k = 0; d > 0 && k < 3; ++k) q[k] -= d * flat[j][k];
        }
    for (k = 0; k < 3; ++k) n[k] = p[k] - q[k];
    d = sqrt(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
    for (k = 0; k < 3; ++k) { n[k] /= d; p[k] = q[k] + round * n[k]; }
}

/* The four solids, each about its own middle and upright along y. */
static void logo_solid(int which, int detail)
{
    /* A face of the cube: a corner and its two edges. */
    static const double face[6][9] = {
        {-1, -1, -1, 2, 0, 0, 0, 2, 0}, {-1, -1, 1, 0, 2, 0, 2, 0, 0},
        {-1, -1, -1, 0, 2, 0, 0, 0, 2}, {1, -1, -1, 0, 0, 2, 0, 2, 0},
        {-1, -1, -1, 0, 0, 2, 2, 0, 0}, {-1, 1, -1, 2, 0, 0, 0, 0, 2}
    };
    /* A cylinder whose edges turn smoothly from its ends to its side. */
    static const double rod[8][4] = {
        {0, -2.2, 0, -1}, {.8, -2.2, 0, -1}, {1, -2, 1, 0}, {1, -.7, 1, 0},
        {1, .7, 1, 0}, {1, 2, 1, 0}, {.8, 2.2, 0, 1}, {0, 2.2, 0, 1}
    };
    static const double point[4][3] = {{1, 1, 1}, {1, -1, -1}, {-1, 1, -1}, {-1, -1, 1}};
    double outline[20][4], flat[6][3], p[3], n[3], a, s, t, round;
    const double *from, *to, *last;
    int i, j, k, m, count, across, faces;
    count = 0;
    logo_part = 2 + which;
    if (which == 0 || which == 3) {          /* cube; four corners and four faces */
        faces = which ? 4 : 6;
        round = which ? .12 : .24;
        across = detail + 2;
        logo_place(0, 0, 0, 0, 0, 0, which ? .26 : .21);
        /* A cube's face looks along the one axis neither of its edges runs
         * on; the other solid's looks away from the corner it leaves out. */
        for (i = 0; i < faces; ++i)
            for (k = 0; k < 3; ++k)
                flat[i][k] = which ? -point[i][k] * .57735 :
                             face[i][3 + k] == 0 && face[i][6 + k] == 0 ? face[i][k] : 0;
        for (i = 0; i < faces; ++i) {
            from = point[(i + 1) & 3]; to = point[(i + 2) & 3]; last = point[(i + 3) & 3];
            for (j = 0; j <= across; ++j)
                for (k = 0; k <= across; ++k) {
                    /* The rounding is as wide all along an edge. The other
                     * solid's lines fan out from a corner: nearer the corner
                     * the same width is more of the way across. */
                    a = round / 2;
                    s = logo_line(j, across, a);
                    if (which) a = s * .5 > a ? a / s : .5;
                    t = logo_line(k, across, a);
                    for (m = 0; m < 3; ++m)
                        p[m] = which ? from[m] + s * (to[m] - from[m]) + s * t * (last[m] - to[m]) :
                               face[i][m] + s * face[i][3 + m] + t * face[i][6 + m];
                    logo_round(p, flat, faces, (which ? .57735 : 1) - round, round, n);
                    logo_corner(p[0], p[1], p[2], n[0], n[1], n[2]);
                }
            logo_sheet(across, across);
        }
        return;
    }
    if (which == 1) {                        /* bowl: outside, rim, dished top */
        logo_place(0, 0, 0, 0, 0, 0, .32);
        for (i = 0; i <= 2 * detail; ++i) {
            a = LOGO_PI / 2 * i / (2 * detail);
            outline[count][0] = sin(a); outline[count][1] = cos(a) - .45;
            outline[count][2] = sin(a); outline[count++][3] = cos(a);
        }
        for (i = 0; i < 2; ++i) {
            outline[count][0] = 1 - .1 * i; outline[count][1] = -.45;
            outline[count][2] = 0; outline[count++][3] = -1;
        }
        for (i = 2 * detail; i >= 0; --i) {
            /* Half as deep as it is wide: the normal leans by as much. */
            a = LOGO_PI / 2 * i / (2 * detail);
            s = sqrt(sin(a) * sin(a) + 4 * cos(a) * cos(a));
            outline[count][0] = .9 * sin(a); outline[count][1] = .45 * cos(a) - .45;
            outline[count][2] = -sin(a) / s; outline[count++][3] = -2 * cos(a) / s;
        }
    } else {                                 /* rod */
        logo_place(0, 0, 0, 0, 0, 0, .19);
        memcpy(outline, rod, sizeof(rod));
        count = 8;
    }
    logo_lathe(outline, count, 8 * detail);
}

/* A number from -1 to 1. How the motion starts is by chance. */
static float logo_chance(void)
{
    logo_seed = logo_seed * 1103515245UL + 12345UL;
    return (float)((logo_seed >> 8) & 0xffff) / 32767.5f - 1;
}

static void logo_met(int a, int b, double speed, const float *at)
{
    xb_logo_hit *hit;
    if (logo_hit_count >= (int)(sizeof(logo_hits) / sizeof(logo_hits[0]))) return;
    hit = &logo_hits[logo_hit_count++];
    hit->a = a; hit->b = b; hit->speed = (float)speed;
    hit->x = at[0]; hit->y = at[1]; hit->z = at[2];
}

int xb_logo_hits(xb_logo_hit *hits, int most)
{
    int count;
    count = hits && most > 0 ? (most < logo_hit_count ? most : logo_hit_count) : 0;
    if (count) memcpy(hits, logo_hits, (size_t)count * sizeof(*hits));
    logo_hit_count = 0;
    return count;
}

/* A solid turns back from a wall, or from another solid, that faces n. A
 * wall only turns it back; another solid sends it off faster than it came,
 * and turning the other way: no physics says so. */
static void logo_bounce(logo_body *a, const float *n, int struck)
{
    float along, speed;
    int k;
    along = a->v[0] * n[0] + a->v[1] * n[1] + a->v[2] * n[2];
    if (along >= 0) return;
    for (k = 0; k < 3; ++k) a->v[k] -= 2 * along * n[k];
    if (!struck) return;
    speed = (float)sqrt(a->v[0] * a->v[0] + a->v[1] * a->v[1] + a->v[2] * a->v[2]);
    speed = speed * LOGO_KICK > LOGO_FASTEST ? LOGO_FASTEST / speed : LOGO_KICK;
    for (k = 0; k < 3; ++k) {
        if (speed > 1) a->v[k] *= speed;
        a->turn[k] *= -LOGO_KICK;
    }
}

/* The logo floats. It drifts for h seconds and turns back where its reach
 * comes to a wall; it sways about the way it first lay, held to that as by a
 * spring; and it settles, as a solid does, to a pace and a sway of its own. */
static void logo_float(float h)
{
    logo_body *a = &logo_bodies[LOGO_SOLIDS];
    double m[9], c, s;
    float reach, lo, hi, off, spring, speed, swing, at[3];
    int j, k;
    swing = 0;
    for (k = 0; k < 3; ++k) {
        /* A different spring each way: the sway does not come round again. */
        spring = LOGO_SPRING * (1 + .3f * k);
        off = a->angle[k] - logo_lie[k];
        a->turn[k] -= spring * off * h;
        if (off * a->turn[k] > 0 && fabs(off) > .3) a->turn[k] = 0;
        a->angle[k] += a->turn[k] * h;
        a->p[k] += a->v[k] * h;
        swing += a->turn[k] * a->turn[k] + spring * off * off;
    }
    /* Its edges lie as it was turned in its own plane when it was made. */
    logo_rotation(m, a->angle[0], a->angle[1], a->angle[2]);
    c = cos(LOGO_ROLL); s = sin(LOGO_ROLL);
    for (k = 0; k < 3; ++k) {
        logo_slab_way[0][k] = (float)(c * m[3 * k] - s * m[3 * k + 1]);
        logo_slab_way[1][k] = (float)(s * m[3 * k] + c * m[3 * k + 1]);
        logo_slab_way[2][k] = (float)m[3 * k + 2];
    }
    for (k = 0; k < 3; ++k) {
        /* How far it reaches this way: its flat edges, its round corners
         * and its thickness. */
        reach = logo_slab_round * (float)sqrt(logo_slab_way[0][k] * logo_slab_way[0][k] +
                                              logo_slab_way[1][k] * logo_slab_way[1][k]);
        for (j = 0; j < 3; ++j)
            reach += (float)fabs(logo_slab_way[j][k]) *
                     (logo_slab_half[j] - (j < 2 ? logo_slab_round : 0));
        lo = k < 2 ? -logo_room[k] : (float)LOGO_EYE;
        hi = k < 2 ? logo_room[k] : (float)LOGO_EYE + 2;
        if ((a->p[k] < lo + reach && a->v[k] < 0) || (a->p[k] > hi - reach && a->v[k] > 0)) {
            /* The open side is no wall: it turns things back without a sound. */
            if (k < 2 || a->v[k] > 0) {
                for (j = 0; j < 3; ++j) at[j] = a->p[j];
                at[k] = a->v[k] < 0 ? lo : hi;
                logo_met(XB_LOGO_SIGN, XB_LOGO_WALL, fabs(a->v[k]), at);
            }
            a->v[k] = -a->v[k];
        }
    }
    speed = (float)sqrt(a->v[0] * a->v[0] + a->v[1] * a->v[1] + a->v[2] * a->v[2]);
    swing = (float)sqrt(swing);
    for (k = 0; k < 3; ++k) {
        if (speed > 0) a->v[k] *= 1 + (LOGO_FLOAT - speed) / speed * LOGO_SETTLE * h;
        if (swing > 0) a->turn[k] *= 1 + (LOGO_SWAY - swing) / swing * LOGO_SETTLE * h;
    }
}

/* The solids drift for h seconds, and turn back at the walls, at the open
 * side, at the logo and at each other; then each settles a little nearer to
 * its slow pace. */
static void logo_drift(float h)
{
    logo_body *a, *c, *g;
    float lo[3], hi[3], d, n[3], from[3], arm[3], along, speed, spin;
    int i, j, k;
    g = &logo_bodies[LOGO_SOLIDS];
    logo_float(h);
    for (i = 0; i < LOGO_SOLIDS; ++i) {
        a = &logo_bodies[i];
        /* A wall hides what goes through it, so the solids come closer to
         * the walls than to what they would be seen to cut into. */
        d = a->radius * .8f;
        lo[0] = -logo_room[0] + d; hi[0] = logo_room[0] - d;
        lo[1] = -logo_room[1] + d; hi[1] = logo_room[1] - d;
        lo[2] = (float)LOGO_EYE + d; hi[2] = (float)LOGO_EYE + 2 - d;
        for (k = 0; k < 3; ++k) {
            a->p[k] += a->v[k] * h;
            a->angle[k] += a->turn[k] * h;
            n[0] = n[1] = n[2] = 0;
            if (a->p[k] < lo[k]) {
                a->p[k] = lo[k]; n[k] = 1;
                /* The open side is no wall, and makes no sound. */
                if (k < 2 && a->v[k] < 0) logo_met(i, XB_LOGO_WALL, -a->v[k], a->p);
                logo_bounce(a, n, 0);
            }
            if (a->p[k] > hi[k]) {
                a->p[k] = hi[k]; n[k] = -1;
                if (a->v[k] > 0) logo_met(i, XB_LOGO_WALL, a->v[k], a->p);
                logo_bounce(a, n, 0);
            }
        }
        /* From the nearest point of the logo's slab to the solid's middle. */
        for (k = 0; k < 3; ++k) from[k] = a->p[k] - g->p[k];
        for (j = 0; j < 3; ++j) {
            d = from[0] * logo_slab_way[j][0] + from[1] * logo_slab_way[j][1] +
                from[2] * logo_slab_way[j][2];
            if (d > logo_slab_half[j]) d = logo_slab_half[j];
            if (d < -logo_slab_half[j]) d = -logo_slab_half[j];
            for (k = 0; k < 3; ++k) from[k] -= d * logo_slab_way[j][k];
        }
        d = (float)sqrt(from[0] * from[0] + from[1] * from[1] + from[2] * from[2]);
        if (d > 0 && d < a->radius) {
            /* How fast the two close, where they meet: the logo's part is
             * its drift and its turning there, `arm` from its middle. */
            for (k = 0; k < 3; ++k) {
                from[k] /= d;
                arm[k] = a->p[k] - from[k] * d - g->p[k];
            }
            along = 0;
            for (k = 0; k < 3; ++k)
                along += (a->v[k] - g->v[k] - g->turn[(k + 1) % 3] * arm[(k + 2) % 3] +
                          g->turn[(k + 2) % 3] * arm[(k + 1) % 3]) * from[k];
            if (along < 0) {
                /* A small thing meets a large one: it goes back nearly as
                 * it came, and the large one is moved and turned a little. */
                for (k = 0; k < 3; ++k) n[k] = g->p[k] + arm[k];
                logo_met(i, XB_LOGO_SIGN, -along, n);
                along *= 2 / (LOGO_MASS + 1);
                for (k = 0; k < 3; ++k) {
                    a->v[k] -= along * LOGO_MASS * from[k];
                    g->v[k] += along * from[k];
                    g->turn[k] += along * LOGO_TWIST * (arm[(k + 1) % 3] * from[(k + 2) % 3] -
                                                        arm[(k + 2) % 3] * from[(k + 1) % 3]);
                }
            }
        }
        for (j = 0; j < i; ++j) {
            c = &logo_bodies[j];
            for (k = 0; k < 3; ++k) n[k] = a->p[k] - c->p[k];
            d = (float)sqrt(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
            if (d >= a->radius + c->radius || d <= 0) continue;
            along = 0;
            for (k = 0; k < 3; ++k) {
                n[k] /= d;
                along += (a->v[k] - c->v[k]) * n[k];
                from[k] = (a->p[k] + c->p[k]) / 2;
            }
            if (along < 0) logo_met(j, i, -along, from);
            logo_bounce(a, n, 1);
            for (k = 0; k < 3; ++k) n[k] = -n[k];
            logo_bounce(c, n, 1);
        }
        speed = (float)sqrt(a->v[0] * a->v[0] + a->v[1] * a->v[1] + a->v[2] * a->v[2]);
        spin = (float)sqrt(a->turn[0] * a->turn[0] + a->turn[1] * a->turn[1] +
                           a->turn[2] * a->turn[2]);
        for (k = 0; k < 3; ++k) {
            if (speed > LOGO_FASTEST) a->v[k] *= LOGO_FASTEST / speed;
            else if (speed > 0) a->v[k] *= 1 + (LOGO_PACE - speed) / speed * LOGO_SETTLE * h;
            if (spin > 1.2f) a->turn[k] *= 1.2f / spin;
            else if (spin > 0) a->turn[k] *= 1 + (LOGO_SPIN - spin) / spin * LOGO_SETTLE * h;
        }
    }
}

void xb_logo_move(xb_logo *logo, double seconds)
{
    double m[9], left;
    logo_body *a;
    float (*place)[4], d;
    int i, k;
    if (!logo || !(seconds >= 0)) return;
    if (seconds < logo_clock) logo_clock = -1;
    if (logo_clock < 0) {
        /* Everything starts where the picture has it. Each solid sets off
         * some way at its slow pace, turning a little about each axis, and
         * so does the logo, more slowly: which way is by chance. */
        if (!logo_seed) logo_seed = (unsigned long)time(NULL) | 1;
        logo_hit_count = 0;
        logo_rotation(m, LOGO_TILT, LOGO_LEAN, 0);
        for (i = 0; i <= LOGO_SOLIDS; ++i) {
            a = &logo_bodies[i];
            if (i < LOGO_SOLIDS) {
                a->p[0] = logo_start[i][0]; a->p[1] = logo_start[i][1];
                a->p[2] = (float)LOGO_EYE + logo_start[i][2];
                a->radius = logo_start[i][3];
                for (k = 0; k < 3; ++k) a->angle[k] = logo_start[i][4 + k];
            } else {
                /* Its middle is half its thickness behind its face's. */
                a->p[0] = (float)LOGO_X; a->p[1] = (float)LOGO_Y;
                a->p[2] = (float)(LOGO_EYE + LOGO_Z);
                for (k = 0; k < 3; ++k) {
                    a->p[k] += (float)m[3 * k + 2] * logo_slab_half[2];
                    a->angle[k] = logo_lie[k];
                }
            }
            do {
                for (k = 0; k < 3; ++k) a->v[k] = logo_chance();
                d = (float)sqrt(a->v[0] * a->v[0] + a->v[1] * a->v[1] + a->v[2] * a->v[2]);
            } while (d < .1f || d > 1);
            for (k = 0; k < 3; ++k) {
                a->v[k] *= (i < LOGO_SOLIDS ? LOGO_PACE : LOGO_FLOAT) / d;
                a->turn[k] = logo_chance() * (i < LOGO_SOLIDS ? LOGO_SPIN : LOGO_SWAY);
            }
        }
        logo_clock = 0;
    }
    /* The motion goes by the clock, not by the pictures drawn: a slow board
     * shows fewer of them, and nothing moves the slower. A pause of more
     * than a second is not caught up. */
    left = seconds - logo_clock;
    logo_clock = seconds;
    if (left > 1) left = 1;
    for (; left > 0; left -= LOGO_STEP)
        logo_drift((float)(left > LOGO_STEP ? LOGO_STEP : left));
    for (i = 0; i <= LOGO_SOLIDS; ++i) {
        a = &logo_bodies[i];
        place = logo->parts[i < LOGO_SOLIDS ? 2 + i : 1].place;
        logo_rotation(m, a->angle[0], a->angle[1], a->angle[2]);
        /* XGL multiplies a row vector by its matrix: the turn goes in on its side. */
        for (k = 0; k < 3; ++k) {
            place[k][0] = (float)m[k]; place[k][1] = (float)m[3 + k];
            place[k][2] = (float)m[6 + k]; place[k][3] = 0;
            place[3][k] = a->p[k];
        }
        place[3][3] = 1;
    }
}

int xb_logo_build(xb_logo *logo, int width, int height, int detail)
{
    double near, far;
    int i, k;
    if (!logo || width < 1 || height < 1) return 0;
    if (detail < 1) detail = 1;
    if (detail > 3) detail = 3;
    logo_room[0] = width > height ? (float)width / height : 1;
    logo_room[1] = height > width ? (float)height / width : 1;
    memset(logo, 0, sizeof(*logo));
    logo_count = logo_sheet_count = logo_full = 0;
    for (i = 0; i < XB_LOGO_PARTS; ++i) {
        logo->parts[i].first = logo_count / 3;
        if (i == 0) logo_walls(detail);
        else if (i == 1) logo_sun(detail);
        else logo_solid(i - 2, detail);
        logo->parts[i].triangles = logo_count / 3 - logo->parts[i].first;
        logo->parts[i].shine = logo_gloss[i][0];
        logo->parts[i].power = logo_gloss[i][1];
        for (k = 0; k < 4; ++k) logo->parts[i].place[k][k] = 1;
        if (i >= 2) {
            logo->parts[i].lamp.r = logo_color[i][0];
            logo->parts[i].lamp.g = logo_color[i][1];
            logo->parts[i].lamp.b = logo_color[i][2];
        }
    }
    if (logo_full) return 0;
    logo->corners = logo_corners;
    logo->triangles = logo_count / 3;
    /* The open side fills the window, whatever its shape. A point (x, y, z)
     * goes to x/z and y/z of the window and to a depth of 0 at `near`, 1 at
     * `far`: w is z, as XGL's view transform takes it, row vectors again.
     * `near` is in front of the open side, for a solid that leans out of it. */
    near = LOGO_EYE - .5; far = LOGO_EYE + 2.02;
    logo->view[0][0] = (float)(LOGO_EYE / logo_room[0]);
    logo->view[1][1] = (float)(LOGO_EYE / logo_room[1]);
    logo->view[2][2] = (float)(far / (far - near));
    logo->view[2][3] = 1;
    logo->view[3][2] = (float)(-near * far / (far - near));
    logo->ambient = .38f;
    /* One white light over the right shoulder, and the solids' own. */
    logo->daylight.r = .54f; logo->daylight.g = .52f; logo->daylight.b = .48f;
    logo->daylight_heading.x = -.421f; logo->daylight_heading.y = .361f;
    logo->daylight_heading.z = .832f;
    logo->fade[0] = .38f; logo->fade[1] = 1.86f;
    /* Everything goes on from where it is: a wall that has moved inside a
     * solid brings it in at its next step. */
    xb_logo_move(logo, logo_clock < 0 ? 0 : logo_clock);
    return 1;
}
