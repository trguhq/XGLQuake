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
 *
 * How they move is worked out here as well: each is a body that drifts and
 * turns, and meets the walls and the others as it is shaped.
 *
 * In the demo the logo's place can also be taken by one of two graphics
 * boards, built of boxes from a table: IBM's Professional Graphics
 * Controller and the Sun GX, both of Curtis Priem's design.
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
 * to, how fast it settles, how much faster two solids part than they met,
 * and how many times what it settles to anything is ever let go or turn. */
#define LOGO_PACE .10
#define LOGO_SPIN .16
#define LOGO_SETTLE .5
#define LOGO_KICK 1.8
#define LOGO_MOST 3.0
#define LOGO_STEP (1.0 / 30.0)   /* the longest step the motion takes at once */
#define LOGO_EASE .1             /* how fast what overlaps is moved apart, at most */
/* The logo's own: how many solids it weighs, and the slower speed and the
 * slower turning it settles to. Nothing holds it to the way it first lay. */
#define LOGO_MASS 8.0
#define LOGO_FLOAT .04
#define LOGO_TUMBLE .12

/* A thing that moves: where its middle is, how fast that goes, how fast it
 * turns about each of the room's axes, and how it is turned, a matrix whose
 * columns are its own x, y and z in the room. */
typedef struct { double p[3], v[3], turn[3], way[9]; } logo_body;
/* What it is to the others: a core and, all round the core, `round` more.
 * The core is a box, with a disc lying across one of its axes added to it;
 * or four points; or a ball about (0, middle, 0) kept only above `floor`,
 * where its flat side is `rim` across. A cube with round edges, a rod, the
 * logo's slab with its round corners, a four-cornered solid and a bowl are
 * each one of these, to the size they are drawn; the bowl's hollow is not
 * known here, and its flat side is flat. reach is the furthest any of it is
 * from its middle; then its weight and how hard it is to turn. */
enum { LOGO_BOX, LOGO_POINTS, LOGO_BALL };
typedef struct {
    int kind, across;
    double box[3], disc, point[4][3], ball, middle, floor, rim;
    double round, reach, mass, turning;
} logo_shape;

/* Red, green and blue of the room, the logo and the solids. The room is
 * dim, that the solids' own lights show on it. */
static const float logo_color[XB_LOGO_PARTS][3] = {
    {.505f, .49f, .435f}, {.50f, .52f, .56f}, {0, .62f, 1.0f},
    {1.0f, 0, 0}, {0, .78f, 0}, {1.0f, .80f, 0}
};
/* The lights inside the solids. The solids' own colors have none of their
 * lesser channels, so that another solid's light cannot mix them in. */
static const float logo_lamp_color[LOGO_SOLIDS][3] = {
    {.12f, .58f, 1.0f}, {1.0f, .08f, .04f}, {.06f, .90f, .10f}, {.98f, .78f, .03f}
};
/* How bright and how tight each one's highlights are (XGL's specular
 * coefficient and power), its share of the ambient light, and its share of
 * the other lights (the ambient and diffuse coefficients). The solids,
 * which are lamps, take most of the ambient light, and the room and the
 * logo less, so that what no light reaches is deep. The solids are glass:
 * small, sharp, bright highlights. The logo is steel: a cool grey that takes
 * less of the lights than a painted one, with strong highlights, a little
 * cool, and colored by the lamps. Tighter ones than these fall between its
 * corners on its broad faces, which XGL lights at their corners, and it
 * reads as black. */
static const float logo_gloss[XB_LOGO_PARTS][4] = {
    {0, 8, .63f, 1}, {1, 30, .7f, .7f},
    {.8f, 70, .75f, 1}, {.8f, 70, .75f, 1}, {.8f, 70, .75f, 1}, {.8f, 70, .75f, 1}
};
static const float logo_steel[3] = {.9f, .93f, 1};   /* the logo's highlights */
/* Where each solid starts, from the room's middle and its open side, and
 * how it first lies. Where it heads and how it turns is by chance. */
static const float logo_start[LOGO_SOLIDS][6] = {
    {-.40f, -.62f, .62f,   .55f,  .50f,  .15f},
    { .64f, -.46f, .80f,   .65f,  .00f, -.30f},
    {-.66f,  .52f, .36f,   .35f,  .00f,  .14f},
    { .65f,  .47f, .31f,  2.54f, -.55f, 2.74f}
};

/* How each sets off, and the logo last, when it is not left to chance: the
 * way it goes and the way it turns, by the second. The benchmark's picture
 * starts so, that one run's five seconds are another's. */
static const float logo_set[LOGO_SOLIDS + 1][6] = {
    { .060f,  .050f,  .062f,   .10f, -.08f,  .06f},
    {-.070f,  .060f, -.040f,  -.06f,  .11f,  .05f},
    { .050f, -.060f,  .060f,   .08f,  .05f, -.10f},
    {-.060f, -.050f,  .060f,  -.09f, -.07f,  .08f},
    { .020f, -.015f,  .030f,   .06f, -.07f,  .05f}
};
static int logo_fixed;
/* How far along its own upright each solid's lamp is from its middle. The
 * bowl's dish comes down to its middle, so its lamp is a little way into
 * the bowl behind the dish: a lamp is never on a surface. */
static double logo_lamp_up[LOGO_SOLIDS];

static xb_logo_corner logo_corners[XB_LOGO_TRIANGLES * 3];
static xb_logo_corner logo_sheet_corners[LOGO_GRID];
static int logo_count, logo_sheet_count, logo_full, logo_part;
static double logo_turn[9], logo_at[3], logo_size;
static float logo_room[2];
static logo_body logo_bodies[LOGO_SOLIDS + 1];   /* the last is the logo */
static logo_shape logo_shapes[LOGO_SOLIDS + 1];
/* The way each two were last found to lie from each other. */
static double logo_parted[LOGO_SOLIDS + 1][LOGO_SOLIDS + 1][3];
static double logo_clock = -1;
static unsigned long logo_seed;             /* 0: taken from the time of day */
static double logo_thick;                   /* half the logo's thickness */
/* What has met what since anyone asked: more than these are not kept. */
static xb_logo_hit logo_hits[16];
static int logo_hit_count;
/* What is in the logo's place, 0 for the logo, and what was when it was
 * last made; and the color of a board's part, when one is being made. */
static int logo_model, logo_built;
static const float *logo_paint;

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

static double logo_dot(const double *a, const double *b)
{
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}

static void logo_cross(const double *a, const double *b, double *c)
{
    c[0] = a[1] * b[2] - a[2] * b[1];
    c[1] = a[2] * b[0] - a[0] * b[2];
    c[2] = a[0] * b[1] - a[1] * b[0];
}

/* How far a shape reaches from its middle, and how hard it is to turn. */
static void logo_weigh(logo_shape *s, double mass)
{
    double across, flat;
    int k;
    if (s->kind == LOGO_POINTS) s->reach = sqrt(logo_dot(s->point[0], s->point[0]));
    else if (s->kind == LOGO_BALL) {
        s->rim = sqrt(s->ball * s->ball - (s->floor - s->middle) * (s->floor - s->middle));
        s->reach = sqrt(s->rim * s->rim + s->floor * s->floor);
        if (s->reach < s->middle + s->ball) s->reach = s->middle + s->ball;
    } else {
        flat = 0;
        for (k = 0; k < 3; ++k) if (k != s->across) flat += s->box[k] * s->box[k];
        flat = sqrt(flat) + s->disc;
        across = s->box[s->across];
        s->reach = sqrt(flat * flat + across * across);
    }
    s->reach += s->round;
    s->mass = mass;
    s->turning = mass * .3 * s->reach * s->reach;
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
    c->r = logo_paint ? logo_paint[0] : logo_color[logo_part][0];
    c->g = logo_paint ? logo_paint[1] : logo_color[logo_part][1];
    c->b = logo_paint ? logo_paint[2] : logo_color[logo_part][2];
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
    double path[24][6], x, y, tx, ty, nx, ny, up, a, c, s, e, r, w, side, across, high, lean, middle;
    int legs, bend, steps, count, i, j, k, m, end, first, last;
    legs = detail; bend = 4 * detail;
    a = bar * LOGO_SHOULDER;
    /* A leg's end is rounded as the bar's edges are: the bar narrows to it
     * all round, in two steps, or in one at the least detail. Each place on
     * the path is (x, y, the way it runs, how far the bar is narrowed, how
     * far its sides lean to the way it runs). */
    steps = detail > 1 ? 2 : 1;
    count = 0;
    middle = bar + gap / 2;                  /* of the bend, both ways */
    memset(path, 0, sizeof(path));
    for (j = 0; j < steps; ++j) {
        path[count][0] = bar / 2; path[count][1] = length - (j ? a * .2929 : 0);
        path[count][3] = -1;
        path[count][4] = j ? a * .2929 : a; path[count++][5] = j ? -.7071 : -1;
    }
    for (i = 0; i <= legs; ++i) {
        path[count][0] = bar / 2;
        path[count][1] = length - a - (length - a - middle) * i / legs;
        path[count++][3] = -1;
    }
    for (i = 1; i < bend; ++i) {
        r = LOGO_PI + LOGO_PI * i / bend;
        path[count][0] = middle + (bar + gap) / 2 * cos(r);
        path[count][1] = middle + (bar + gap) / 2 * sin(r);
        path[count][2] = -sin(r); path[count++][3] = cos(r);
    }
    for (i = 0; i <= legs; ++i) {
        path[count][0] = bar * 1.5 + gap;
        path[count][1] = middle + (length - a - middle) * i / legs;
        path[count++][3] = 1;
    }
    for (j = steps - 1; j >= 0; --j) {
        path[count][0] = bar * 1.5 + gap; path[count][1] = length - (j ? a * .2929 : 0);
        path[count][3] = 1;
        path[count][4] = j ? a * .2929 : a; path[count++][5] = j ? .7071 : 1;
    }
    c = cos(turn); s = sin(turn);
    /* The sweep first, then a flat end for each leg. */
    for (end = -1; end < 2; ++end) {
        first = end > 0 ? count - 1 : 0;
        last = end < 0 ? count - 1 : first;
        /* The sweep goes all the way round the bar and closes on itself:
         * the logo turns its back too. Round the bar there are twelve
         * places: back, shoulder, side, side, shoulder and face, then the
         * same back down. The back's edges are rounded as the face's are. */
        for (k = 0; k < (end < 0 ? 13 : 4); ++k)
            for (i = first; i <= last; ++i) {
                /* An end is its four corners, where the narrowing has
                 * brought each edge's three places together. */
                m = end < 0 ? k % 12 : k == 0 ? 0 : k == 1 ? 11 : k == 2 ? 5 : 6;
                side = m < 6 ? -1 : 1;
                if (m > 5) m = 11 - m;
                up = m < 3 ? -1 : 1;             /* the back's half or the face's */
                if (m > 2) m = 5 - m;            /* 0 flat, 1 shoulder, 2 side */
                e = path[i][4]; r = a - e;
                lean = path[i][5]; w = sqrt(1 - lean * lean);
                across = side * (bar / 2 - e - (m == 0 ? r : m == 1 ? r * .2929 : 0));
                high = e + (m == 0 ? 0 : m == 1 ? r * .2929 : r);
                if (up > 0) high = bar * LOGO_HEIGHT - high;
                side *= w * (m == 0 ? 0 : m == 1 ? .7071 : 1);
                up *= w * (m == 0 ? 1 : m == 1 ? .7071 : 0);
                tx = path[i][2]; ty = path[i][3];
                /* Across is to the left of the way the path runs. */
                x = path[i][0] - ty * across; y = path[i][1] + tx * across;
                nx = -ty * side + lean * tx; ny = tx * side + lean * ty;
                if (flip) { x = 2 * bar + gap - x; y = length - y; nx = -nx; ny = -ny; }
                x += x0; y += y0;
                /* The logo is made facing the eye, its face in front of its
                 * middle and its back behind: its y is up, the room's down. */
                logo_corner(c * x - s * y, -(s * x + c * y), bar * LOGO_HEIGHT / 2 - high,
                            c * nx - s * ny, -(s * nx + c * ny), -up);
            }
        if (end < 0) logo_sheet(12, count - 1);
        else logo_sheet(1, 1);
    }
}


/* Eight bars and seven gaps span the logo. A quarter of it is two U shapes
 * side by side, one upright and one on its head, which read "un", and "S"
 * from the side; four quarters, each a quarter turn on, read "sun" along
 * every edge. */
static void logo_sun(int detail)
{
    logo_shape *shape = &logo_shapes[LOGO_SOLIDS];
    double bar, gap, block;
    int quarter;
    bar = 1; gap = LOGO_GAP;
    block = 4 * bar + 3 * gap;
    logo_part = 1;
    logo_place(0, 0, 0, 0, 0, 0, LOGO_SIDE / (2 * block + gap));
    /* Its edges lie along its own x and y: how it is turned in its own
     * plane is part of how it is put in the room. */
    for (quarter = 0; quarter < 4; ++quarter) {
        logo_u(gap / 2, gap / 2, quarter * LOGO_PI / 2, 0, detail, bar, gap, block);
        logo_u(gap / 2 + 2 * bar + 2 * gap, gap / 2, quarter * LOGO_PI / 2, 1,
               detail, bar, gap, block);
    }
    /* What the solids and the walls meet: a slab as wide as the logo and as
     * thick as a bar is high, its corners as round as a U's bend and its
     * edges as a bar's shoulder. */
    memset(shape, 0, sizeof(*shape));
    logo_thick = bar * LOGO_HEIGHT * logo_size / 2;
    shape->kind = LOGO_BOX; shape->across = 2;
    shape->round = bar * LOGO_SHOULDER * logo_size;
    shape->disc = (bar + gap / 2) * logo_size - shape->round;
    shape->box[0] = shape->box[1] = LOGO_SIDE / 2 - (bar + gap / 2) * logo_size;
    shape->box[2] = logo_thick - shape->round;
    logo_weigh(shape, LOGO_MASS);
}

/* The boards that can take the logo's place: IBM's Professional Graphics
 * Controller of 1984, three boards deep with a 9-pin socket on its bracket,
 * and the Sun GX this picture belongs to, either the GX+ or the first GX of
 * 1989, each the kind for two SBus slots with handles to pull it out by.
 * In hundredths of an inch: a box
 * from one corner to the other, its color, and how many of it there are
 * across and down and how far apart. A board's parts are on its side toward
 * -z, the side the logo shows first, and it is laid out as a photograph of
 * that side is: x to the right and y down, as the room's y goes. A part that sits on a board has no
 * face against it; one marked LOGO_WHOLE has all six; one with no depth is
 * only its face toward -z. One marked LOGO_FINE is left out at the least
 * detail, as one with no depth is, and one marked LOGO_FINEST at all but
 * the most: parts hidden between boards. A board itself, of the first two
 * colors, is cut into squares of about two inches for the lamps' light on
 * its faces that look away from z = 0 here, and a chip of the third color
 * has a row of pins along each long side when there is detail.
 * Color 13 is a 9-pin D-sub socket, 14 a 13W3 and 15 a screw's round head
 * or, with no depth, a hole, made by logo_dsub; 16 is a PC's bracket for two
 * slots, made by logo_bracket, and 17 an SBus card's connector, by logo_sbus;
 * 18 an oscillator's can, 19 an electrolytic capacitor and 20 a ceramic one,
 * by logo_can, logo_tin and logo_ceramic; 21 a PC board's edge fingers, by
 * logo_fingers. Their box is only how far they reach. 22 to 25 are plain
 * boxes again, of the palette's colors from 14 on; 26 is a chip in a
 * zig-zag in-line package standing on its edge, by logo_zip, 27 the back of
 * a 13W3 socket behind the bracket, by logo_back, 28 a tantalum capacitor
 * dipped in yellow, by logo_ceramic, 29 an SBus connector as 17 is but
 * with its contacts as two bars, 30 a chip as 26 is but with both ends of
 * its top cut away, by logo_zipends, and 31 a 13W3 socket's coaxial pins
 * behind it, by logo_coax. 32 to 34 are plain boxes of the palette's
 * colors from 18 on, the last the PGC's board again, uncut. A row with no
 * depth on the board's far side, at positive z, faces that way. */
#define LOGO_WHOLE 64
#define LOGO_FINE 128
#define LOGO_FINEST 256
static const float logo_paints[][3] = {
    {.36f, .31f, .23f}, {.11f, .30f, .21f},             /* the PGC's boards, the GX's */
    {.07f, .07f, .08f}, {.07f, .07f, .08f},             /* a chip; black, without pins */
    {.68f, .68f, .65f}, {.86f, .66f, .26f},             /* pins and solder; gold */
    {.78f, .80f, .85f}, {.95f, .70f, .10f},             /* steel; yellow */
    {.15f, .30f, .80f}, {.08f, .10f, .16f},             /* blue; the handles */
    {.50f, .48f, .55f}, {.72f, .70f, .76f},             /* grey ceramic; the SunGX's lid */
    {.17f, .17f, .18f}, {.10f, .13f, .42f},             /* a socket's face; navy */
    {.53f, .48f, .70f}, {.80f, .70f, .48f},             /* purple ceramic; tan */
    {.70f, .36f, .16f}, {.42f, .38f, .35f},             /* orange glass; taupe ceramic */
    {.45f, .27f, .20f}, {.75f, .12f, .10f},             /* brown ceramic; red */
    {.36f, .31f, .23f}                                  /* the PGC's board */
};
static const short logo_pgc[][11] = {
    /* the front board and the back one, each with edge fingers for its own
     * slot; the middle board, shorter, between them; the bracket for the
     * two slots; its 9-pin socket, the socket's body behind it, and the
     * bracket's two screws */
    {-666, -195, -43,  640,  195, -37,  0, 1, 1, 0, 0},
    {-650, -195,  -3,   35,  195,   3, 34 + LOGO_WHOLE, 1, 1, 0, 0},
    {-666, -195,  37,  640,  195,  43,  0, 1, 1, 0, 0},
    { 210,  195, -43,  520,  225, -37, 21, 1, 1, 0, 0},
    { 210,  195,  37,  520,  225,  43, 21, 1, 1, 0, 0},
    { 644, -225, -122, 689,  247,  43, 16, 1, 1, 0, 0},
    { 647, -170, -15,  682,  -50,  35, 13, 1, 1, 0, 0},
    { 600, -170, -15,  644,  -50,  37,  3, 1, 1, 0, 0},
    { 647, -200, -75,  655, -176, -51, 15, 1, 2, 0, 350},
    /* on the front, from the left end: a place for a chip left empty, five
     * chips with their capacitors, and a crystal lying down; another empty
     * place and seven chips, six with capacitors; a large chip; four chips
     * and six, with theirs; a bus bar in three; eight chips; 320 KB of
     * memory in 40, a capacitor by each; a bus bar in four, a resistor
     * pack, five pads, a post, and five chips by the bracket */
    {-630, -137, -44, -560, -131, -44,  4, 1, 2, 0, 31},
    {-632,  -83, -58, -555,  -58, -43,  2, 1, 5, 0, 47},
    {-647,  -80, -44, -638,  -60, -44, 32, 1, 5, 0, 47},
    {-628,  150, -61, -550,  192, -43,  6, 1, 1, 0, 0},
    {-540, -185, -44, -450, -179, -44,  4, 1, 2, 0, 31},
    {-549, -131, -58, -469, -106, -43,  2, 1, 2, 0, 49},
    {-559, -129, -44, -550, -108, -44, 32, 1, 2, 0, 49},
    {-530,  -36, -58, -426,  -11, -43,  2, 1, 1, 0, 0},
    {-531,   12, -58, -426,   37, -43,  2, 1, 3, 0, 47},
    {-545,   14, -44, -535,   35, -44, 32, 1, 3, 0, 47},
    {-531,  157, -58, -446,  182, -43,  2, 1, 1, 0, 0},
    {-546,  159, -44, -536,  180, -44, 32, 1, 1, 0, 0},
    {-462, -130, -58, -316,  -80, -43,  2, 1, 1, 0, 0},
    {-407,  -36, -58, -327,  -11, -43,  2, 1, 4, 0, 47},
    {-321,  -34, -44, -313,  -13, -44, 32, 1, 4, 0, 47},
    {-300, -132, -58, -195, -107, -43,  2, 1, 6, 0, 48},
    {-190, -130, -44, -183, -109, -44, 32, 1, 6, 0, 48},
    {-172, -137, -50, -148,  -52, -43,  7, 1, 3, 0, 89},
    {-133, -180, -58,  -33, -155, -43,  2, 1, 8, 0, 47},
    { -24, -179, -44,  -17, -156, -44, 32, 1, 8, 0, 47},
    {  -6, -183, -58,   71, -158, -43,  2, 5, 8, 100, 48},
    {  76, -184, -44,   83, -157, -44, 32, 5, 8, 100, 48},
    { 491, -176, -50,  515,  -90, -43,  7, 1, 4, 0, 92},
    { 522, -184, -52,  604, -160, -43,  7, 1, 1, 0, 0},
    { 536, -131, -44,  584, -125, -44,  4, 1, 1, 0, 0},
    { 604, -145, -55,  639, -117, -43,  6, 1, 1, 0, 0},
    { 526, -104, -58,  629,  -79, -43,  2, 1, 5, 0, 63},
    /* its red capacitors, the headers along its edges, their pins, and the
     * posts holding the boards apart */
    {-656, -166, -60, -640, -150, -43, 33 + LOGO_FINE, 1, 1, 0, 0},
    {-168,  140, -60, -152,  158, -43, 33 + LOGO_FINE, 1, 1, 0, 0},
    { 241,  180, -60,  257,  194, -43, 33 + LOGO_FINE, 1, 1, 0, 0},
    { 552,  178, -60,  568,  194, -43, 33 + LOGO_FINE, 2, 1, 50, 0},
    { 615, -190, -60,  633, -172, -43, 33 + LOGO_FINE, 1, 1, 0, 0},
    {-415, -188, -63, -165, -163, -43,  3, 1, 2, 0, 353},
    {-413, -184, -64, -167, -167, -64,  4, 1, 2, 0, 353},
    {-415, -189, -37, -165, -163,  -3,  3, 1, 2, 0, 353},
    {-415, -189,   3, -165, -163,  37,  3, 1, 2, 0, 353},
    {-166, -186, -52, -149, -165, -43,  6 + LOGO_FINE, 1, 2, 0, 352},
    {-164, -183, -37, -151, -170,  37,  6 + LOGO_FINE, 1, 2, 0, 353},
    /* the middle board's, facing the front: the character ROM, eight chips
     * at its left end and nine at its right; between, columns of six, six,
     * six, and five under a DIP switch, of which only those by its edges
     * show; and its red capacitors */
    {-551, -178, -18, -431, -126,  -3,  3, 1, 1, 0, 0},
    {-639, -140, -18, -559, -115,  -3,  3, 1, 7, 0, 42},
    {-610,  154, -18, -559,  179,  -3,  3, 1, 1, 0, 0},
    { -80, -172, -18,   23, -147,  -3,  3, 1, 9, 0, 41},
    {-530,  -73, -18, -447,  -48,  -3,  3 + LOGO_FINEST, 1, 4, 0, 48},
    {-553,  119, -18, -437,  144,  -3,  3 + LOGO_FINE, 1, 1, 0, 0},
    {-526,  158, -18, -436,  183,  -3,  3 + LOGO_FINE, 1, 1, 0, 0},
    {-425, -110, -18, -327,  -85,  -3,  3 + LOGO_FINEST, 1, 1, 0, 0},
    {-422,  -72, -18, -340,  -47,  -3,  3 + LOGO_FINEST, 1, 5, 0, 48},
    {-309, -126, -18, -219, -101,  -3,  3 + LOGO_FINEST, 1, 6, 0, 49},
    {-182, -118, -16, -112,  -93,  -3,  8 + LOGO_FINE, 1, 1, 0, 0},
    {-182,  -76, -18, -112,  -51,  -3,  3 + LOGO_FINEST, 1, 5, 0, 49},
    {-626,  155, -20, -612,  171,  -3, 33 + LOGO_FINE, 1, 1, 0, 0},
    {-619, -190, -20, -606, -173,  -3, 33 + LOGO_FINE, 1, 1, 0, 0},
    {-127, -190, -20, -113, -173,  -3, 33 + LOGO_FINE, 1, 1, 0, 0},
    {-112,  172, -20,  -98,  189,  -3, 33 + LOGO_FINE, 1, 1, 0, 0},
    /* the back board's, facing in: the 8088 and a chip above it, the two
     * firmware chips and a third beside them, the DAC and a chip below it,
     * the jumper, a crystal, a row of chips and a resistor pack along its
     * top, and at its right, where no middle board covers them, three rows
     * of four and one of five */
    { 305,  -90,  22,  495,  -40,  37,  2, 1, 1, 0, 0},
    { 292, -160,  22,  425, -110,  37,  2, 1, 1, 0, 0},
    {  57,   15,  22,  107,  155,  37,  2, 2, 1, 80, 0},
    { -20,   45,  22,   30,  185,  37,  2 + LOGO_FINEST, 1, 1, 0, 0},
    { 500, -190,   7,  595,  -70,  37,  6, 1, 1, 0, 0},
    { 520,  -62,  22,  605,  -37,  37,  2, 1, 1, 0, 0},
    { 295, -190,  15,  310, -165,  37,  8, 1, 1, 0, 0},
    { 245,  -62,  25,  290,  -48,  37,  6 + LOGO_FINE, 1, 1, 0, 0},
    {-635, -180,  22, -545, -155,  37,  2, 1, 1, 0, 0},
    {-525, -180,  30, -440, -155,  37,  7, 1, 1, 0, 0},
    {-125, -180,  22,  -48, -155,  37,  2, 1, 1, 0, 0},
    { -15, -180,  22,   48, -155,  37,  2, 1, 1, 0, 0},
    {  65, -180,  22,  162, -155,  37,  2, 2, 1, 107, 0},
    { 205,    8,  22,  308,   33,  37,  3 + LOGO_FINEST, 1, 3, 0, 47},
    { 315,    8,  22,  405,   33,  37,  3 + LOGO_FINEST, 1, 3, 0, 47},
    { 414,    8,  22,  507,   33,  37,  3 + LOGO_FINEST, 1, 3, 0, 47},
    { 522,    8,  22,  609,   33,  37,  3 + LOGO_FINEST, 1, 3, 0, 47},
    { 192,  149,  22,  258,  174,  37,  3 + LOGO_FINE, 1, 1, 0, 0},
    { 290,  149,  22,  328,  174,  37,  3 + LOGO_FINE, 1, 1, 0, 0},
    { 335,  149,  22,  428,  174,  37,  3 + LOGO_FINE, 1, 1, 0, 0},
    { 435,  149,  22,  524,  174,  37,  3 + LOGO_FINE, 1, 1, 0, 0},
    { 552,  149,  22,  615,  174,  37,  3 + LOGO_FINE, 1, 1, 0, 0},
    /* on the far side of the back board, flat: a stripe for each row of
     * pins of the chips there, in rows and columns as they stand */
    {-635, -184,  45, -545, -180,  45,  4, 1, 6, 0, 54},
    {-635, -154,  45, -545, -150,  45,  4, 1, 6, 0, 54},
    {-620,  140,  45, -545,  144,  45,  4, 1, 2, 0, 30},
    {-525, -184,  45, -441, -180,  45,  4, 1, 2, 0, 324},
    {-525, -154,  45, -441, -150,  45,  4, 1, 2, 0, 324},
    {-537, -130,  45, -422, -126,  45,  4, 1, 3, 0, 54},
    {-537, -100,  45, -422,  -96,  45,  4, 1, 3, 0, 54},
    {-541,   32,  45, -440,   36,  45,  4, 1, 2, 0, 54},
    {-541,   62,  45, -440,   66,  45,  4, 1, 2, 0, 54},
    {-420,  -76,  45, -294,  -72,  45,  4, 1, 4, 0, 54},
    {-420,  -46,  45, -294,  -42,  45,  4, 1, 4, 0, 54},
    {-278, -130,  45, -178, -126,  45,  4, 1, 3, 0, 54},
    {-278, -100,  45, -178,  -96,  45,  4, 1, 3, 0, 54},
    {-275,   32,  45, -155,   36,  45,  4, 1, 2, 0, 54},
    {-275,   62,  45, -155,   66,  45,  4, 1, 2, 0, 54},
    {-125, -184,  45,  -48, -180,  45,  4, 1, 3, 0, 54},
    {-125, -154,  45,  -48, -150,  45,  4, 1, 3, 0, 54},
    {-158,  -22,  45,  -50,  -18,  45,  4, 1, 2, 0, 108},
    {-158,    8,  45,  -50,   12,  45,  4, 1, 2, 0, 108},
    {-125,   32,  45,  -42,   36,  45,  4, 1, 2, 0, 108},
    {-125,   62,  45,  -42,   66,  45,  4, 1, 2, 0, 108},
    { -15, -184,  45,   48, -180,  45,  4, 1, 3, 0, 54},
    { -15, -154,  45,   48, -150,  45,  4, 1, 3, 0, 54},
    { -42,  -22,  45,   55,  -18,  45,  4, 1, 2, 0, 30},
    {  65, -184,  45,  162, -180,  45,  4, 1, 3, 0, 54},
    {  65, -154,  45,  162, -150,  45,  4, 1, 3, 0, 54},
    { 172, -184,  45,  264, -180,  45,  4, 1, 2, 0, 54},
    { 172, -154,  45,  264, -150,  45,  4, 1, 2, 0, 54},
    { 172,  -76,  45,  228,  -72,  45,  4, 1, 2, 0, 30},
    {  50,   20,  45,   54,  150,  45,  4, 2, 1, 80, 0},
    { -25,   50,  45,  -21,  180,  45,  4, 2, 1, 56, 0},
    { 110,   20,  45,  114,  150,  45,  4, 2, 1, 80, 0},
    { 205,    3,  45,  308,    7,  45,  4, 1, 3, 0, 47},
    { 205,   33,  45,  308,   37,  45,  4, 1, 3, 0, 47},
    { 315,    3,  45,  405,    7,  45,  4, 1, 3, 0, 47},
    { 315,   33,  45,  405,   37,  45,  4, 1, 3, 0, 47},
    { 414,    3,  45,  507,    7,  45,  4, 1, 3, 0, 47},
    { 414,   33,  45,  507,   37,  45,  4, 1, 3, 0, 47},
    { 522,    3,  45,  609,    7,  45,  4, 1, 3, 0, 47},
    { 522,   33,  45,  609,   37,  45,  4, 1, 3, 0, 47},
    { 192,  144,  45,  258,  148,  45,  4, 1, 2, 0, 30},
    { 290,  144,  45,  328,  148,  45,  4, 1, 2, 0, 30},
    { 335,  144,  45,  428,  148,  45,  4, 1, 2, 0, 30},
    { 435,  144,  45,  524,  148,  45,  4, 1, 2, 0, 30},
    { 552,  144,  45,  615,  148,  45,  4, 1, 2, 0, 30},
    { 305,  -97,  45,  495,  -93,  45,  4, 1, 2, 0, 60},
    { 292, -167,  45,  425, -163,  45,  4, 1, 2, 0, 60},
    { 520,  -67,  45,  605,  -63,  45,  4, 1, 2, 0, 30},
    { 616, -133,  45,  620,  -87,  45,  4, 2, 1, 11, 0},
    {-413, -187,  45, -167, -183,  45,  4, 1, 2, 0, 10},
    {-413,  166,  45, -167,  170,  45,  4, 1, 2, 0, 10}
};
static const short logo_gxp[][11] = {
    /* the board; under its back edge the two SBus connectors where SBus
     * puts them, their contacts as bars, and over each connector a handle */
    {-335, -289,  -3,  335,  289,   3,  1, 1, 1, 0, 0},
    {-312, -277,   3,  -33, -248,  40, 29, 2, 1, 340, 0},
    {-331, -289, -88,  -13, -266, -68,  9 + LOGO_WHOLE, 2, 1, 340, 0},
    {-321, -289, -68, -301, -272,  -3,  9, 2, 1, 340, 0},
    { -43, -289, -68,  -23, -272,  -3,  9, 2, 1, 340, 0},
    /* the backplate SBus specifies for two slots, its edge by the board
     * reaching further along two stretches; the 13W3 socket and its back;
     * the plate's holes, three countersunk along its far edge and four
     * tapped; the two screws holding the L brackets behind it, the brackets
     * with their feet on the board, and the nut and the screw's end behind
     * each */
    {-335,  289, -65,  335,  294,   8,  6 + LOGO_WHOLE, 1, 1, 0, 0},
    {-284,  289,   8,  -56,  294,  13,  6 + LOGO_WHOLE, 2, 1, 340, 0},
    {-292,  294, -49,  -84,  318,   1, 14, 1, 1, 0, 0},
    {-296,  237, -45,  -81,  289,  -3, 27, 1, 1, 0, 0},
    {-257,  228, -35, -120,  259,  -3, 31, 1, 1, 0, 0},
    {-330,  294, -57, -322,  294, -48, 15, 3, 1, 326, 0},
    {-328,  294, -24, -320,  294, -16, 15, 2, 1, 648, 0},
    { -20,  294, -24,  -12,  294, -16, 15, 2, 1,  32, 0},
    {  77,  294, -33,   93,  298, -17, 15, 2, 1, 199, 0},
    {  71,  285, -45,   99,  289,  -3,  6, 2, 1, 199, 0},
    {  71,  265,  -7,   99,  285,  -3,  6, 2, 1, 199, 0},
    {  76,  276, -34,   94,  285, -16,  6, 2, 1, 199, 0},
    {  80,  262, -30,   90,  276, -20,  6, 2, 1, 199, 0},
    /* the SunGX: the pins under its socket, the socket, the ceramic chip
     * and its lid */
    {-214, -218,  -7,  -42,  -46,  -3,  4, 1, 1, 0, 0},
    {-216, -220, -27,  -40,  -44,  -7,  3, 1, 1, 0, 0},
    {-220, -224, -36,  -36,  -40, -27, 10, 1, 1, 0, 0},
    {-175, -179, -37,  -81,  -85, -37, 11, 1, 1, 0, 0},
    /* the video memory: 32 chips standing on edge in two columns of 16,
     * in six pairs and then four */
    { -10, -163, -40,  134, -152,  -3, 30, 2, 6, 166, 54},
    { -10, -143, -40,  134, -132,  -3, 30, 2, 6, 166, 54},
    { -10,  163, -40,  134,  174,  -3, 30, 2, 4, 166, 20},
    /* four oscillators; the RAMDAC; a square chip; an inductor */
    {-327, -174, -28, -245, -122,  -3, 18, 1, 4, 0, 55},
    {-138,   54, -15,  -18,  174,  -3,  2, 1, 1, 0, 0},
    {-204,   59, -15, -164,   99,  -3,  3, 1, 1, 0, 0},
    {-246,  107,  -7, -213,  123,  -3,  3, 1, 1, 0, 0},
    /* small chips: along the back edge four and a little one, across the
     * middle three, down the side four, and three more */
    {   2, -218,  -8,   50, -187,  -3,  2, 3, 1, 70, 0},
    { 251, -218,  -8,  305, -182,  -3,  2, 1, 1, 0, 0},
    { 200, -215,  -7,  232, -190,  -3,  2, 1, 1, 0, 0},
    { -77,    3,  -8,  -45,   29,  -3,  2, 3, 1, -63, 0},
    {-317,  181,  -8, -277,  202,  -3,  2, 1, 4, 0, -37},
    {-260,  192,  -8, -222,  213,  -3,  2, 1, 1, 0, 0},
    {-249,  145,  -8, -216,  175,  -3,  2, 1, 1, 0, 0},
    {-315, -221,  -8, -265, -191,  -3,  2, 1, 1, 0, 0},
    /* the electrolytic capacitor, three ceramic ones, six tantalums, a
     * row of nine diodes and resistors lying along y, and flat, small
     * capacitors between the memory's columns and down its far side */
    {-201,  149, -48, -176,  174,  -3, 19, 1, 1, 0, 0},
    {-120,  203, -28, -100,  213,  -3, 20, 1, 1, 0, 0},
    {-143,  200, -28, -123,  210,  -3, 20, 1, 1, 0, 0},
    {-181,  203, -28, -161,  213,  -3, 20, 1, 1, 0, 0},
    { -43,  194, -13,  -24,  228,  -3,  7, 1, 1, 0, 0},
    {-165,  156, -13, -151,  186,  -3,  7, 1, 1, 0, 0},
    {-196,  113, -13, -168,  132,  -3,  7, 1, 1, 0, 0},
    {-313,  219, -13, -273,  241,  -3,  7, 1, 1, 0, 0},
    {-260, -218, -13, -241, -184,  -3,  7, 1, 1, 0, 0},
    { 301, -175, -13,  323, -139,  -3,  7, 1, 1, 0, 0},
    {-214,  191,  -9, -208,  203,  -3, 24, 4, 1, 12, 0},
    {-163,  191,  -9, -157,  203,  -3, 24, 5, 1, 15, 0},
    { 139, -110,  -5,  147,  -90,  -5, 23, 1, 4, 0, 54},
    { 139,   91,  -5,  147,  109,  -5, 23, 1, 5, 0, 37},
    { 309, -112,  -5,  317,  -92,  -5, 23, 1, 3, 0, 49},
    { 309,   34,  -5,  317,   54,  -5, 23, 1, 3, 0, 43},
    { 309,  172,  -5,  317,  192,  -5, 23, 1, 3, 0, 36},
    /* on the far side, flat: the video memory's solder, a stripe for each
     * row of a chip's pins; the SunGX's, four rings of 18 a side */
    {  -8, -165,   5,  133, -161,   5,  4, 2, 6, 166, 54},
    {  -8, -155,   5,  133, -151,   5,  4, 2, 6, 166, 54},
    {  -8, -145,   5,  133, -141,   5,  4, 2, 6, 166, 54},
    {  -8, -135,   5,  133, -131,   5,  4, 2, 6, 166, 54},
    {  -8,  161,   5,  133,  165,   5,  4, 2, 8, 166, 10},
    {-216, -220,   5, -212,  -45,   5,  4, 4, 1, 10, 0},
    { -76, -220,   5,  -72,  -45,   5,  4, 4, 1, 10, 0},
    {-216, -220,   5,  -41, -216,   5,  4, 1, 4, 0, 10},
    {-216,  -80,   5,  -41,  -76,   5,  4, 1, 4, 0, 10},
    /* its capacitors, and three parts in white by the plate */
    {-315, -225,   5, -305, -209,   5, 23, 1, 1, 0, 0},
    {   1, -225,   5,   11, -210,   5, 23, 1, 1, 0, 0},
    {  55, -225,   5,   61, -212,   5, 23, 1, 1, 0, 0},
    { 293, -226,   5,  304, -212,   5, 23, 1, 1, 0, 0},
    { 207, -209,   5,  211, -197,   5, 23, 1, 1, 0, 0},
    { 227, -212,   5,  238, -197,   5, 23, 1, 1, 0, 0},
    { 247, -211,   5,  253, -197,   5, 23, 1, 1, 0, 0},
    {-275, -203,   5, -269, -190,   5, 23, 1, 1, 0, 0},
    {-238, -205,   5, -227, -190,   5, 23, 1, 1, 0, 0},
    { 111, -201,   5,  121, -187,   5, 23, 1, 1, 0, 0},
    { 186, -201,   5,  192, -186,   5, 23, 1, 1, 0, 0},
    {-301, -180,   5, -295, -165,   5, 23, 1, 4, 0, 54},
    {-235, -148,   5, -229, -134,   5, 23, 1, 1, 0, 0},
    { -35, -147,   5,  -29, -131,   5, 23, 1, 1, 0, 0},
    {-275, -135,   5, -265, -120,   5, 23, 1, 3, 0, 51},
    { -37, -122,   5,  -26, -101,   5, 23, 1, 1, 0, 0},
    { 139, -107,   5,  150,  -93,   5, 23, 1, 4, 0, 54},
    { 307, -107,   5,  318,  -93,   5, 23, 1, 6, 0, 47},
    {-236,  -66,   5, -229,  -53,   5, 23, 1, 1, 0, 0},
    { -35,  -57,   5,  -29,  -43,   5, 23, 1, 1, 0, 0},
    {-226,  -29,   5, -214,  -13,   5, 23, 1, 1, 0, 0},
    {-201,  -29,   5, -195,  -13,   5, 23, 1, 1, 0, 0},
    {-147,  -29,   5, -141,  -13,   5, 23, 1, 1, 0, 0},
    {-235,  -28,   5, -229,  -15,   5, 23, 1, 1, 0, 0},
    {-179,  -28,   5, -169,  -13,   5, 23, 1, 1, 0, 0},
    { -54,  -28,   5,  -44,  -13,   5, 23, 1, 2, 0, 28},
    {-125,    0,   5, -114,   16,   5, 23, 1, 1, 0, 0},
    { -85,    0,   5,  -78,   15,   5, 23, 1, 1, 0, 0},
    {-276,    6,   5, -264,   22,   5, 23, 1, 1, 0, 0},
    {-146,    3,   5, -141,   14,   5, 23, 1, 1, 0, 0},
    {-177,   45,   5, -172,   56,   5, 23, 1, 1, 0, 0},
    { -32,   90,   5,  -26,  106,   5, 23, 1, 1, 0, 0},
    {-146,  100,   5, -138,  120,   5, 23, 4, 1, 10, 0},
    { -32,  120,   5,  -27,  131,   5, 23, 1, 1, 0, 0},
    {-247,  131,   5, -240,  147,   5, 23, 1, 1, 0, 0},
    { 139,   93,   5,  150,  109,   5, 23, 1, 2, 0, 37},
    {-147,  140,   5, -139,  160,   5, 23, 6, 1, 10, 0},
    {-176,  142,   5, -170,  155,   5, 23, 1, 1, 0, 0},
    {-248,  158,   5, -238,  174,   5, 23, 2, 1, 16, 0},
    {-315,  160,   5, -311,  170,   5, 23, 1, 1, 0, 0},
    { 139,  164,   5,  150,  178,   5, 23, 1, 1, 0, 0},
    { 308,  241,   5,  319,  259,   5, 23, 1, 1, 0, 0},
    {-327,   49,   5, -318,   67,   5, 23, 1, 1, 0, 0},
    {-284,   47,   5, -274,   69,   5, 23, 1, 1, 0, 0},
    {-318,   89,   5, -309,  108,   5, 23, 1, 1, 0, 0},
    {-296,   90,   5, -287,  112,   5, 23, 1, 1, 0, 0},
    {-266,  189,   5, -256,  208,   5, 23, 1, 1, 0, 0},
    {-237,  189,   5, -227,  211,   5, 23, 1, 1, 0, 0},
    { -25,  227,   5,  -17,  248,   5, 10, 1, 1, 0, 0},
    { 141,  228,   5,  150,  252,   5, 10, 1, 1, 0, 0},
    /* the tails of the oscillators, the diodes and resistors and the
     * 13W3's pins, the posts holding the 13W3 and the screws holding the
     * L brackets */
    {-318, -165,   5, -314, -161,   5,  4, 2, 4, 60, 55},
    {-318, -135,   5, -314, -131,   5,  4, 2, 4, 60, 55},
    {-213,  183,   5, -209,  187,   5,  4, 4, 2, 12, 25},
    {-162,  183,   5, -158,  187,   5,  4, 5, 2, 15, 25},
    {-223,  237,   5, -219,  241,   5,  4, 5, 1, 11, 0},
    {-228,  246,   5, -224,  250,   5,  4, 5, 1, 11, 0},
    {-247,  226,   5, -243,  251,   5,  4, 1, 1, 0, 0},
    {-159,  226,   5, -155,  251,   5,  4, 2, 1, 26, 0},
    {-287,  237,   5, -279,  245,   5,  6, 2, 1, 189, 0},
    {  79,  264,   5,   91,  276,   5,  6, 2, 1, 199, 0}
};
/* The first GX, measured from photographs of a 501-1481 as its GX+ was,
 * with the GX+'s handles. */
static const short logo_gx[][11] = {
    /* the board, the SBus connectors under its back edge, their contacts as
     * two bars, and a handle over each, as the GX+'s */
    {-335, -289,  -3,  335,  289,   3,  1, 1, 1, 0, 0},
    {-312, -277,   3,  -33, -248,  40, 29, 2, 1, 340, 0},
    {-331, -289, -88,  -13, -266, -68,  9 + LOGO_WHOLE, 2, 1, 340, 0},
    {-321, -289, -68, -301, -272,  -3,  9, 2, 1, 340, 0},
    { -43, -289, -68,  -23, -272,  -3,  9, 2, 1, 340, 0},
    /* the backplate, as the GX+'s with three tabs along its top; the 13W3
     * socket and, behind the plate, the back of it; the two screws holding
     * the L brackets behind the plate, and the brackets */
    {-335,  289, -65,  335,  294,   8,  6 + LOGO_WHOLE, 1, 1, 0, 0},
    {-284,  289,   8,  -56,  294,  13,  6 + LOGO_WHOLE, 2, 1, 340, 0},
    {-311,  289, -77, -297,  294, -65,  6, 2, 1, 271, 0},
    { 302,  289, -77,  316,  294, -65,  6, 1, 1, 0, 0},
    {-291,  294, -49,  -83,  318,   1, 14, 1, 1, 0, 0},
    {-296,  240, -45,  -78,  289,  -3, 27, 1, 1, 0, 0},
    {-255,  237, -35, -119,  262,  -3, 31, 1, 1, 0, 0},
    {  78,  294, -33,   92,  298, -17, 15, 2, 1, 194, 0},
    {  71,  285, -45,   99,  289,  -3,  6, 2, 1, 194, 0},
    {  71,  258,  -7,   99,  285,  -3,  6, 2, 1, 194, 0},
    /* along the SBus edge: the PROM, its leads at its ends; the two
     * AM29C827s; five 74FCT245s and a small chip; two more small chips;
     * two tantalums; U113, SUN MICRO-B, its leads at its ends; a resistor
     * pack; two more 74FCT245s and a small chip; TEC, in purple ceramic
     * with gold pads at two corners; a tantalum by it and a pack */
    {-312, -238, -17, -267, -183,  -3,  2, 1, 1, 0, 0},
    {-306, -245,  -5, -273, -238,  -5,  4, 1, 2, 0, 62},
    {-249, -238, -12, -220, -176,  -3,  2, 1, 2, 0, 63},
    {-196, -230, -12, -167, -179,  -3,  2, 3, 1, 56, 0},
    {-196, -172, -12, -167, -121,  -3,  2, 2, 1, 56, 0},
    { -77, -158, -10,  -62, -123,  -3,  2, 1, 1, 0, 0},
    {-301, -156, -10, -267, -141,  -3,  2, 1, 2, 0, 57},
    {-200, -117, -14, -170, -100,  -3,  7, 2, 1, 61, 0},
    { -32, -236, -16,   82, -117,  -3,  2, 1, 1, 0, 0},
    { -29, -243,  -5,   79, -236,  -5,  4, 1, 2, 0, 126},
    { 101, -235, -23,  110, -130,  -3,  3, 1, 1, 0, 0},
    { 131, -238, -12,  160, -186,  -3,  2, 1, 2, 0, 54},
    { 138, -118, -10,  153,  -84,  -3,  2, 1, 1, 0, 0},
    { 172, -246, -18,  321,  -96,  -8, 22, 1, 1, 0, 0},
    { 180, -240, -20,  196, -231, -20,  5, 1, 2, 0, 15},
    { 298, -133, -20,  315, -124, -20,  5, 1, 2, 0, 15},
    { 282,  -97, -14,  314,  -77,  -3,  7, 1, 1, 0, 0},
    { 172,  -86, -23,  268,  -79,  -3,  3, 1, 1, 0, 0},
    /* down the middle the video memory, 32 chips of 64K by 4 bits standing
     * on edge in two columns of 16, with a capacitor for each pair between
     * the columns and a resistor pack each side */
    {-177,  -88, -36,  -59,  -77,  -3, 26, 2, 16, 159, 20},
    { -45,  -84,  -5,  -32,  -76,  -5, 23, 1, 16, 0, 20},
    {-201,  -92, -23, -194,    2,  -3,  3, 1, 1, 0, 0},
    { 102,   62, -23,  110,  160,  -3,  3, 1, 1, 0, 0},
    /* down the other side four 74ALS245s, FBC in purple ceramic with gold
     * pads at two corners, and four more */
    { 125,  -75, -12,  155,  -23,  -3,  2, 4, 1, 51, 0},
    { 129,  -19, -18,  318,  170,  -8, 22, 1, 1, 0, 0},
    { 146,    2, -20,  160,   10, -20,  5, 1, 2, 0, 14},
    { 285,  127, -20,  299,  135, -20,  5, 1, 2, 0, 15},
    { 125,  185, -12,  155,  236,  -3,  2, 4, 1, 51, 0},
    /* down the first side the oscillator; a pack in yellow; the Bt chip in
     * its taupe ceramic, its pins along it; a resistor; the RAMDAC, its
     * leads at its ends */
    {-314,  -70, -28, -264,   11,  -3, 18, 1, 1, 0, 0},
    {-255,  -75, -23, -245,    9,  -3,  7, 1, 1, 0, 0},
    {-240,  -97, -20, -209,   -1,  -3, 25, 1, 1, 0, 0},
    {-247,  -95,  -5, -240,   -3,  -5,  4, 2, 1, 38, 0},
    {-240,    4,  -7, -219,   14,  -3,  8, 1, 1, 0, 0},
    {-312,   31, -20, -199,  146,  -3,  2, 1, 1, 0, 0},
    {-309,   24,  -5, -202,   31,  -5,  4, 1, 2, 0, 122},
    /* by the 13W3: the electrolytic capacitor, the tantalum dipped in
     * yellow, three filters in blue ceramic, a resistor, six diodes and
     * their leads, a coil, and a small chip */
    {-319,  162, -51, -287,  194,  -3, 19, 1, 1, 0, 0},
    {-286,  168, -33, -265,  182,  -3, 28, 1, 1, 0, 0},
    {-262,  172, -31, -241,  181,  -3, 20, 1, 1, 0, 0},
    {-235,  166, -31, -214,  175,  -3, 20, 1, 1, 0, 0},
    {-228,  181, -31, -207,  190,  -3, 20, 1, 1, 0, 0},
    {-197,  167,  -6, -190,  184,  -3, 24, 1, 1, 0, 0},
    {-259,  206,  -9, -253,  221,  -3, 24, 6, 1, 10, 0},
    {-257,  197,  -4, -255,  230,  -4,  4, 6, 1, 10, 0},
    {-195,  204, -13, -185,  221,  -3, 10, 1, 1, 0, 0},
    {-306,  208, -10, -272,  224,  -3,  2, 1, 1, 0, 0},
    /* along the bracket two small chips and two tantalums */
    { -58,  228, -10,  -43,  262,  -3,  2, 2, 1, 68, 0},
    { -24,  232, -14,   -5,  260,  -3,  7, 1, 1, 0, 0},
    {  65,  227, -14,   96,  246,  -3,  7, 1, 1, 0, 0},
    /* on the far side, flat: the video memory's solder, a stripe for each
     * row of its pins; TEC's two rings of pins and FBC's four */
    {-177,  -90,   5,  -58,  -86,   5,  4, 2, 32, 159, 10},
    { 180, -238,   5,  313, -234,   5,  4, 1, 2, 0, 10},
    { 180, -118,   5,  313, -114,   5,  4, 1, 2, 0, 10},
    { 180, -222,   5,  184, -120,   5,  4, 2, 1, 10, 0},
    { 300, -222,   5,  304, -120,   5,  4, 2, 1, 10, 0},
    { 137,  -12,   5,  310,   -8,   5,  4, 1, 4, 0, 10},
    { 137,  129,   5,  310,  133,   5,  4, 1, 4, 0, 10},
    { 137,   24,   5,  141,  127,   5,  4, 4, 1, 10, 0},
    { 277,   24,   5,  281,  127,   5,  4, 4, 1, 10, 0},
    /* its 45 capacitors, 16 of them between the memory's pins */
    { -47,  -86,   5,  -31,  -77,   5, 23, 1, 16, 0, 20},
    {-175, -222,   5, -159, -213,   5, 23, 1, 1, 0, 0},
    {-107, -222,   5,  -91, -213,   5, 23, 1, 1, 0, 0},
    { -53, -222,   5,  -37, -213,   5, 23, 1, 1, 0, 0},
    {-236, -176,   5, -220, -167,   5, 23, 1, 1, 0, 0},
    {-177, -166,   5, -161, -157,   5, 23, 2, 1, 54, 0},
    {-246, -137,   5, -230, -128,   5, 23, 1, 1, 0, 0},
    {-294, -115,   5, -278, -106,   5, 23, 1, 1, 0, 0},
    {-262,  -85,   5, -246,  -76,   5, 23, 1, 1, 0, 0},
    {  -6, -217,   5,   10, -208,   5, 23, 1, 1, 0, 0},
    {  18, -137,   5,   34, -128,   5, 23, 1, 1, 0, 0},
    { 146, -231,   5,  162, -222,   5, 23, 1, 1, 0, 0},
    { 201, -207,   5,  217, -198,   5, 23, 2, 1, 69, 0},
    { 146, -177,   5,  162, -168,   5, 23, 1, 1, 0, 0},
    { 200, -132,   5,  216, -123,   5, 23, 2, 1, 71, 0},
    {-267,   37,   5, -251,   46,   5, 23, 1, 1, 0, 0},
    { 126,  -24,   5,  142,  -15,   5, 23, 1, 1, 0, 0},
    { 220,  -24,   5,  236,  -15,   5, 23, 2, 1, 50, 0},
    {-228,  118,   5, -212,  124,   5, 23, 1, 4, 0, 10},
    {-263,  146,   5, -247,  155,   5, 23, 1, 1, 0, 0},
    { 131,  179,   5,  147,  188,   5, 23, 3, 1, 80, 0},
    /* its 32 resistors */
    {-104, -208,   5,  -92, -202,   5,  3, 1, 4, 0, 13},
    { -50, -208,   5,  -38, -202,   5,  3, 1, 3, 0, 13},
    {-291, -177,   5, -279, -171,   5,  3, 1, 1, 0, 0},
    { -67, -177,   5,  -55, -171,   5,  3, 1, 1, 0, 0},
    { -71, -164,   5,  -59, -158,   5,  3, 1, 2, 0, 10},
    {  -1, -206,   5,   11, -200,   5,  3, 1, 8, 0, 10},
    {  45, -205,   5,   57, -199,   5,  3, 1, 8, 0, 10},
    {  -1, -115,   5,   11, -109,   5,  3, 2, 1, 25, 0},
    {-305,  205,   5, -293,  211,   5,  3, 1, 3, 0, 10},
    /* the tails of the oscillator, the packs and the Bt chip, and of the
     * 13W3: its two rows, its coaxes and its two screws; the L brackets'
     * screws */
    {-306,  -56,   5, -302,    0,   5,  4, 2, 1, 31, 0},
    {-252,  -70,   5, -248,    4,   5,  4, 1, 1, 0, 0},
    {-241,  -92,   5, -237,   -6,   5,  4, 2, 1, 30, 0},
    {-200,  -88,   5, -196,   -2,   5,  4, 1, 1, 0, 0},
    { 104, -230,   5,  108, -135,   5,  4, 1, 1, 0, 0},
    { 176,  -85,   5,  264,  -81,   5,  4, 1, 1, 0, 0},
    { 104,   66,   5,  108,  156,   5,  4, 1, 1, 0, 0},
    {-222,  245,   5, -218,  249,   5,  4, 5, 1, 11, 0},
    {-227,  256,   5, -223,  260,   5,  4, 5, 1, 11, 0},
    {-246,  235,   5, -242,  261,   5,  4, 1, 1, 0, 0},
    {-159,  235,   5, -155,  261,   5,  4, 2, 1, 27, 0},
    {-284,  248,   5, -276,  256,   5,  6, 2, 1, 185, 0},
    {  80,  266,   5,   90,  276,   5,  6, 2, 1, 194, 0}
};
/* How big an inch is: as much as fits inside the logo's slab. */
static const struct { const short (*row)[11]; int rows; double inch; } logo_cards[3] = {
    {logo_pgc, sizeof(logo_pgc) / sizeof(logo_pgc[0]), .1071},
    {logo_gxp, sizeof(logo_gxp) / sizeof(logo_gxp[0]), .205},
    {logo_gx, sizeof(logo_gx) / sizeof(logo_gx[0]), .205}
};
static const float logo_card_gloss[4] = {.35f, 20, .63f, 1};
/* A board's bare metal shines more than its paint, its highlights white and
 * broad: its plates are flat and have few corners, and XGL lights only
 * those, so that a highlight as tight as the logo's is seldom seen there. */
static const float logo_metal_gloss[4] = {1, 7, .6f, .6f};

/* A box from corner a to corner b: every face, or all but the one toward
 * +z, or for one with no depth its face toward -z, as bit 1 of `whole`
 * says; its face across z toward -z cut `columns` by `rows` if bit 2 is
 * set, and the one toward +z if bit 4 is. */
static void logo_box(const double *a, const double *b, int columns, int rows, int whole)
{
    double o[3], u[3], v[3], n[3];
    int k, side, cut;
    for (k = 0; k < 3; ++k)
        for (side = 0; side < 2; ++side) {
            if (a[2] == b[2] ? k < 2 || side != (a[2] > 0) : k == 2 && side && !(whole & 1))
                continue;
            cut = k == 2 && whole >> (side + 1) & 1;
            memset(u, 0, sizeof(u)); memset(v, 0, sizeof(v)); memset(n, 0, sizeof(n));
            memcpy(o, a, sizeof(o));
            if (side) o[k] = b[k];
            n[k] = side ? 1 : -1;
            u[(k + 1) % 3] = b[(k + 1) % 3] - a[(k + 1) % 3];
            v[(k + 2) % 3] = b[(k + 2) % 3] - a[(k + 2) % 3];
            logo_flat(o, u, v, n, cut ? columns : 1, cut ? rows : 1);
        }
}

/* The faces of the box from a to b that mask names, each one square: bit
 * 2k for its face toward -k, the axis, and 2k + 1 for its face toward +k. */
static void logo_faces(const double *a, const double *b, int mask)
{
    double o[3], u[3], v[3], n[3];
    int k, side;
    for (k = 0; k < 3; ++k)
        for (side = 0; side < 2; ++side) {
            if (!(mask >> (2 * k + side) & 1)) continue;
            memset(u, 0, sizeof(u)); memset(v, 0, sizeof(v)); memset(n, 0, sizeof(n));
            memcpy(o, a, sizeof(o));
            if (side) o[k] = b[k];
            n[k] = side ? 1 : -1;
            u[(k + 1) % 3] = b[(k + 1) % 3] - a[(k + 1) % 3];
            v[(k + 2) % 3] = b[(k + 2) % 3] - a[(k + 2) % 3];
            logo_flat(o, u, v, n, 1, 1);
        }
}

/* Board `which` in the logo's place: about the middle of all of it, which
 * is the logo's middle. What the solids meet is a box round all of it, as
 * heavy and as hard to turn as the logo: it goes on as the logo went. */
/* The outline of a shape for a socket, in mm round its middle: n corners,
 * corner i at d[i] rounded by r in k steps from the outward direction e[i]
 * degrees to e[i + 1]; or, without e and d, a regular shape with its
 * corners R out, the first toward +across. A point and its outward
 * direction, across and up, a step. */
static double logo_jack_line[16][4];

static int logo_jack_shape(int n, const double *e, const double (*d)[2],
                        double R, double r, int k)
{
    int i, j, m = 0;
    double a0, a1, t;
    for (i = 0; i < n; ++i) {
        a0 = e ? e[i] : (i - .5) * 360 / n;
        a1 = e ? e[i + 1] : (i + .5) * 360 / n;
        for (j = 0; j <= k; ++j, ++m) {
            double *q = logo_jack_line[m];
            t = (a0 + (a1 - a0) * j / k) * LOGO_PI / 180;
            q[2] = cos(t);
            q[3] = sin(t);
            q[0] = (d ? d[i][0] : R * cos(i * 2 * LOGO_PI / n)) + r * q[2];
            q[1] = (d ? d[i][1] : R * sin(i * 2 * LOGO_PI / n)) + r * q[3];
        }
    }
    return m;
}

/* The socket being made: its middle on the bracket's face, in hundredths
 * of an inch, and whether it sticks out toward +y rather than +x. */
static double logo_jack_at[3];
static int logo_jack_out;

/* The outline made last, moved (u, v) mm across and up: its walls from
 * from to to mm out of the bracket, or, when they are the same, its face
 * there. Up is -z, and across is +x or, out along x, -y: as the socket is
 * seen from outside. */
static void logo_jack(int m, double u, double v, double from, double to)
{
    const double *q;
    double p[3], n[3], s = 100 / 25.4;
    int i, j, out = logo_jack_out, face = from == to, columns = face ? m / 2 - 1 : m;
    for (i = 0; i < 2; ++i)
        for (j = 0; j <= columns; ++j) {
            q = logo_jack_line[face ? (i ? m - 1 - j : j) : j % m];
            p[out] = logo_jack_at[out] + (i ? to : from) * s;
            p[!out] = logo_jack_at[!out] + (out ? 1 : -1) * (q[0] + u) * s;
            p[2] = logo_jack_at[2] - (q[1] + v) * s;
            n[out] = face;
            n[!out] = face ? 0 : (out ? 1 : -1) * q[2];
            n[2] = face ? 0 : -q[3];
            logo_corner(p[0], p[1], p[2], n[0], n[1], n[2]);
        }
    logo_sheet(1, columns);
}

/* A D-sub socket through a board's bracket, or a screw's head on one, from
 * its row: the bracket's face at the row's low end along x or y, whichever
 * it is the thinner, and its middle at the row's middle the other two ways.
 * A screw's head is as round as the row is high and stands as far out as
 * the row reaches, or with no depth is a hole, but only when there is
 * detail. A socket's steel D
 * reaches that far, 7.9 mm high and, at its wide side toward -z, 16.33 mm
 * wide for nine pins or 38.38 for a 13W3, its sides 10 degrees in and its
 * corners rounded; its dark face is 1 mm back inside it. A hex post either
 * side, 3/16 inch across and as long, on centres 8.66 mm wider than the D,
 * has a hole for the cable's screw. Then the holes for its pins, 2.77 mm
 * apart and their rows 2.84: five over four, or the 13W3's five over five
 * between its three coaxial pins, one at an end and two at the other. At
 * the least detail the D's corners are square and the posts four-sided,
 * and the holes and pins, flat, are left out. */
static void logo_dsub(const double *a, const double *b, int kind, int detail)
{
    static const double sides[5] = {-10, 90, 190, 270, 350};
    static const double ring[4][3] = {{2.85, 2, 2}, {2, 5, 2}, {1.3, 2, 2}, {.55, 5, 1}};
    static const double at[3] = {-14.5, 7.6, 14.5};
    double d[4][2], w = kind == 14 ? 38.38 : 16.33, t = tan(LOGO_PI / 18), deep, f;
    double r = detail < 2 ? 0 : 1.1;
    int i, j, m, k = detail < 3 ? detail : 3, coax = kind == 14;
    logo_jack_out = b[0] - a[0] > b[1] - a[1];
    for (i = 0; i < 3; ++i) logo_jack_at[i] = (a[i] + b[i]) / 2;
    logo_jack_at[logo_jack_out] = a[logo_jack_out];
    deep = (b[logo_jack_out] - a[logo_jack_out]) * .254;
    f = deep - .85;
    logo_paint = logo_paints[6];
    if (kind == 15) {
        if (detail < 2) return;
        m = logo_jack_shape(4, NULL, NULL, 0, (b[2] - a[2]) * .127, deep ? k : 1);
        i = !deep;
        if (!deep) { logo_paint = logo_paints[2]; deep = .15; }
        for (; i < 2; ++i) logo_jack(m, 0, 0, i * deep, deep);
        return;
    }
    d[0][0] = w / 2 - r * (t + 1 / cos(LOGO_PI / 18));
    d[3][0] = d[0][0] - (7.9 - 2 * r) * t;
    d[1][0] = -d[0][0]; d[2][0] = -d[3][0];
    d[0][1] = d[1][1] = 3.95 - r; d[2][1] = d[3][1] = r - 3.95;
    for (i = 0; i < 2; ++i) {
        logo_paint = logo_paints[i ? 12 : 6];
        m = logo_jack_shape(4, sides, (const double (*)[2])d, 0, i && r ? r - .4 : r, k);
        logo_jack(m, 0, 0, i ? deep - 1 : 0, deep - i);
    }
    logo_paint = logo_paints[6];
    m = logo_jack_shape(detail < 2 ? 4 : 6, NULL, NULL, 2.75, 0, 1);
    for (j = -1; j < 2; j += 2)
        for (i = 0; i < 2; ++i) logo_jack(m, j * (w + 8.66) / 2, 0, i * (deep - 1), deep - 1);
    if (detail < 2) return;
    logo_paint = logo_paints[2];
    m = logo_jack_shape(4, NULL, NULL, 0, 1.4, 2);
    for (j = -1; j < 2; j += 2) logo_jack(m, j * (w + 8.66) / 2, 0, f, f);
    m = logo_jack_shape(4, NULL, NULL, 0, .8, 1);
    for (i = 0; i < 10 - !coax; ++i)
        logo_jack(m, 2.77 * (i < 5 ? i - 2 - coax : i - 6.5 - 2 * coax),
                  i < 5 ? 1.42 : -1.42, f, f);
    for (i = 0; coax && i < 12; ++i) {
        logo_paint = logo_paints[(int)ring[i % 4][1]];
        m = logo_jack_shape(4, NULL, NULL, 0, ring[i % 4][0], (int)ring[i % 4][2]);
        logo_jack(m, at[i / 4], 0, f + .15 * (i % 4), f + .15 * (i % 4));
    }
}

/* A PC's bracket for two slots, two of IBM's side by side 0.8 inch apart,
 * from its row: the plate 0.03 inch thick at the row's low x, its top at
 * the low y and its tongues' tips at the high, and the flange at its top
 * bent out to the high x. One bracket is 4.725 inches long and 0.72 wide,
 * the side away from the card's parts along the row's high z; its tongue
 * 0.4 wide in its middle and 0.285 long, the corners above it cut at 45
 * degrees; its top 0.23 stepped 0.125 toward the parts, and its flange
 * 0.45 out with a slot for the screw open at the side. The plate is both
 * its faces, for steel this thin, in pieces from the row's corner in
 * hundredths: from y0 to y1, the edges going from z0 and z1 to z2 and z3. */
static const short logo_isa[7][6] = {
    {  0,  11,   0, 154,   0, 154}, { 11,  23,   0, 154,  13, 165},
    { 23, 428,  13, 165,  13, 165},
    {428, 444,  13,  85,  29,  69}, {444, 472,  29,  69,  29,  69},
    {428, 444,  93, 165, 109, 149}, {444, 472, 109, 149, 109, 149}
};

static void logo_bracket(const double *a, const double *b, int detail)
{
    double p[3], q[3];
    int i, j, side;
    logo_paint = logo_paints[6];
    for (i = 0; i < 7; ++i)
        for (side = 0; side < 2; ++side) {
            for (j = 0; j < 4; ++j)
                logo_corner(a[0] + 3 * side, a[1] + logo_isa[i][j / 2],
                            a[2] + logo_isa[i][2 + j], side ? 1 : -1, 0, 0);
            logo_sheet(1, 1);
        }
    for (i = 0; i < (detail < 2 ? 1 : 3); ++i) {
        memcpy(p, a, sizeof(p));
        memcpy(q, b, sizeof(q));
        q[1] = a[1] + 3;
        q[2] = a[2] + 154;
        if (i) { p[0] += i == 1 ? 0 : 29; q[0] = i == 1 ? a[0] + 11 : b[0]; q[2] = a[2] + 21; }
        else if (detail > 1) p[2] += 21;
        logo_box(p, q, 1, 1, 0);
    }
}

/* An SBus card's connector, from its row: the board's face away from its
 * parts at the row's low z and the connector's middle at the row's middle
 * the other two ways. SBus gives it 71 mm long and 7.3 wide, its face 9.3
 * off the board and its underside 1.5, on a foot 2.7 long at its -x end
 * and 3.1 at its +x, its pins showing between them. Its slot is 5 deep and
 * 5.7 across, 64.06 long on the side toward the board's edge, its ends 8
 * degrees in and its corners rounded; standing in it 96 contacts, 0.62 by
 * 0.38 and 3.7 high, in two rows 2.54 apart, 1.27 apart along them. Through
 * the board their pins come out in four rows 1.905 apart, each of 24 every
 * 2.54, every other row moved along 1.27. At the least detail the slot's
 * corners are square and its contacts two bars, as they always are when
 * `bars` says so; the pins through the board are one patch unless there is
 * the most detail, and none at the least. */
static void logo_sbus(const double *a, const double *b, int detail, int bars)
{
    static const double sides[5] = {-8, 90, 188, 270, 352};
    static const double block[4][6] = {
        {-35.5, -3.65, 1.5, 35.5, 3.65, 9.3}, {-35.5, -3.65, 0, -32.8, 3.65, 1.5},
        {32.4, -3.65, 0, 35.5, 3.65, 1.5}, {-30.2, -3.05, 0, 30.2, 3.05, 1.5}
    };
    double d[4][2], c[3], p[3], q[3], u[3], v[3], n[3], s = 100 / 25.4;
    double t = tan(8 * LOGO_PI / 180), r = detail < 2 ? 0 : .5, x, y, w, h;
    const double *e;
    int i, j, m, k = detail < 2 ? 1 : 2, at, many;
    for (i = 0; i < 3; ++i) c[i] = (a[i] + b[i]) / 2;
    c[2] = a[2];
    for (i = 0; i < 4; ++i) {
        logo_paint = logo_paints[i < 3 ? 3 : 4];
        for (j = 0; j < 3; ++j) { p[j] = c[j] + block[i][j] * s; q[j] = c[j] + block[i][j + 3] * s; }
        logo_box(p, q, 1, 1, 0);
    }
    d[0][0] = 32.03 - r * (t + 1 / cos(8 * LOGO_PI / 180));
    d[3][0] = d[0][0] - (5.7 - 2 * r) * t;
    d[1][0] = -d[0][0]; d[2][0] = -d[3][0];
    d[0][1] = d[1][1] = 2.85 - r; d[2][1] = d[3][1] = r - 2.85;
    m = logo_jack_shape(4, sides, (const double (*)[2])d, 0, r, k);
    logo_paint = logo_paints[3];
    for (i = 0; i < 2; ++i)                     /* the slot's walls */
        for (j = 0; j <= m; ++j) {
            e = logo_jack_line[j % m];
            logo_corner(c[0] + e[0] * s, c[1] - e[1] * s, c[2] + (i ? 9.3 : 4.3) * s,
                        -e[2], e[3], 0);
        }
    logo_sheet(1, m);
    for (i = 0; i < 2; ++i)                     /* the face round the slot */
        for (j = 0; j <= m; ++j) {
            e = logo_jack_line[j % m];
            at = j % m / (k + 1);
            logo_corner(c[0] + (i ? (at == 0 || at == 3 ? 35.5 : -35.5) : e[0]) * s,
                        c[1] - (i ? (at < 2 ? 3.65 : -3.65) : e[1]) * s, c[2] + 9.3 * s, 0, 0, 1);
        }
    logo_sheet(1, m);
    logo_paint = logo_paints[12];
    for (i = 0; i < 2; ++i)                     /* its floor */
        for (j = 0; j < m / 2; ++j) {
            e = logo_jack_line[i ? m - 1 - j : j];
            logo_corner(c[0] + e[0] * s, c[1] - e[1] * s, c[2] + 4.3 * s, 0, 0, 1);
        }
    logo_sheet(1, m / 2 - 1);
    logo_paint = logo_paints[5];                /* the contacts: tip, then sides */
    many = detail < 2 || bars ? 2 : 96;
    for (i = 0; i < many; ++i) {
        x = many < 96 ? 0 : (i % 48 - 23.5) * 1.27;
        y = i < many / 2 ? -1.27 : 1.27;
        w = many < 96 ? 30.16 : .31;
        for (j = 0; j < 3; ++j) {
            p[0] = c[0] + (x - w) * s;
            p[1] = c[1] + (y + (j == 2 ? .19 : -.19)) * s;
            p[2] = c[2] + (j ? 4.3 : 8) * s;
            u[0] = 2 * w * s; u[1] = u[2] = 0;
            v[0] = 0; v[1] = j ? 0 : .38 * s; v[2] = j ? 3.7 * s : 0;
            n[0] = 0; n[1] = j ? (j == 1 ? -1 : 1) : 0; n[2] = !j;
            logo_flat(p, u, v, n, 1, 1);
        }
    }
    if (detail < 2) return;
    logo_paint = logo_paints[4];                /* the pins through the board */
    many = detail < 3 ? 1 : 96;
    for (i = 0; i < many; ++i) {
        x = many < 96 ? 0 : (i % 24 * 2 + i / 24 % 2) * 1.27 - 29.845;
        y = many < 96 ? 0 : (i / 24 - 1.5) * 1.905;
        w = many < 96 ? 30.4 : .5;
        h = many < 96 ? 3.4 : .5;
        p[0] = c[0] + (x - w) * s; p[1] = c[1] + (y - h) * s; p[2] = c[2] - 7;
        u[0] = 2 * w * s; u[1] = u[2] = 0;
        v[0] = v[2] = 0; v[1] = 2 * h * s;
        n[0] = n[1] = 0; n[2] = -1;
        logo_flat(p, u, v, n, 1, 1);
    }
}

/* A rounded rectangle, its corners' middles d and rounded r in k steps,
 * about c in hundredths: one loop of a sheet's corners, flat across the
 * axis, depth along it; facing out from the loop by out and along the axis
 * by up. The outline's across is along x, and its up along y or, when the
 * axis is y, z. logo_lid fills the outline made last. */
static void logo_ring(const double *c, const double (*d)[2], double r, int k, int axis,
                      double depth, double out, double up)
{
    static const double sides[5] = {0, 90, 180, 270, 360};
    double p[3], n[3];
    const double *q;
    int j, m = logo_jack_shape(4, sides, d, 0, r, k), o = 3 - axis;
    for (j = 0; j <= m; ++j) {
        q = logo_jack_line[j % m];
        p[0] = c[0] + q[0]; p[o] = c[o] + q[1]; p[axis] = depth;
        n[0] = out * q[2]; n[o] = out * q[3]; n[axis] = up;
        logo_corner(p[0], p[1], p[2], n[0], n[1], n[2]);
    }
}

static void logo_lid(const double *c, int m, int axis, double depth, double up)
{
    double p[3], n[3];
    const double *q;
    int i, j, o = 3 - axis;
    n[0] = n[o] = 0; n[axis] = up;
    for (i = 0; i < 2; ++i)
        for (j = 0; j < m / 2; ++j) {
            q = logo_jack_line[i ? m - 1 - j : j];
            p[0] = c[0] + q[0]; p[o] = c[o] + q[1]; p[axis] = depth;
            logo_corner(p[0], p[1], p[2], n[0], n[1], n[2]);
        }
    logo_sheet(1, m / 2 - 1);
}

/* An oscillator in its can, from its row: its base the row across x and y,
 * the board at the row's high z and the can's top at its low. The base, 0.02
 * inch thick on glass beads 0.015 off the board, reaches 0.035 out all round
 * the can, whose corners are rounded 0.07 and its top's edge 0.04, in one
 * step, or two at the most detail, when the base's edge shows too; at the
 * least the top's edge is square. */
static void logo_can(const double *a, const double *b, int detail)
{
    double d[4][2], c[3], top = a[2], base = b[2] - 3.5, t;
    int i, k = detail < 3 ? 1 : 2, m = 4 * (k + 1), steps = detail - 1;
    c[0] = (a[0] + b[0]) / 2; c[1] = (a[1] + b[1]) / 2; c[2] = 0;
    for (i = 0; i < 4; ++i) {
        d[i][0] = (i == 0 || i == 3 ? 1 : -1) * ((b[0] - a[0]) / 2 - 10.5);
        d[i][1] = (i < 2 ? 1 : -1) * ((b[1] - a[1]) / 2 - 10.5);
    }
    logo_paint = logo_paints[6];
    if (detail > 2) {
        logo_ring(c, (const double (*)[2])d, 10.5, k, 2, b[2] - 1.5, 1, 0);
        logo_ring(c, (const double (*)[2])d, 10.5, k, 2, base, 1, 0);
        logo_sheet(1, m);
    }
    logo_ring(c, (const double (*)[2])d, 10.5, k, 2, base, 0, -1);
    logo_ring(c, (const double (*)[2])d, 7, k, 2, base, 0, -1);
    logo_sheet(1, m);
    logo_ring(c, (const double (*)[2])d, 7, k, 2, base, 1, 0);
    logo_ring(c, (const double (*)[2])d, 7, k, 2, steps ? top + 4 : top, 1, 0);
    for (i = 1; i <= steps; ++i) {
        t = LOGO_PI / 2 * i / steps;
        logo_ring(c, (const double (*)[2])d, 3 + 4 * cos(t), k, 2, top + 4 - 4 * sin(t),
                  cos(t), -sin(t));
    }
    logo_sheet(1 + steps, m);
    logo_lid(c, m, 2, top, -1);
}

/* An electrolytic capacitor standing on the board, from its row: as round
 * as the row is wide, the board at the row's high z and its top at the low.
 * Its navy sleeve is rolled over its top's edge onto an aluminium disc; at
 * the least detail it is a plain cylinder. */
static void logo_tin(const double *a, const double *b, int detail)
{
    double o[5][4], disc[2][4], r = (b[0] - a[0]) / 2, h = b[2] - a[2], size = logo_size;
    double in = detail < 2 ? 0 : detail < 3 ? 2.5 : 4;
    int i, count = detail < 2 ? 2 : detail < 3 ? 3 : 5;
    int around = detail < 2 ? 6 : detail < 3 ? 8 : 12;
    static const double shape[5][4] = {
        {0, 0, 1, 0}, {0, -2.5, 1, 0}, {-.73, -.73, .707, .707}, {-2.5, 0, 0, 1}, {-4, 0, 0, 1}
    };
    for (i = 0; i < count; ++i) {
        o[i][0] = r + shape[i][0];
        o[i][1] = i ? h + shape[i][1] : 0;
        o[i][2] = shape[i][2]; o[i][3] = shape[i][3];
    }
    if (count == 3) { o[2][0] = r - 2.5; o[2][1] = h; o[2][2] = 0; o[2][3] = 1; }
    if (count == 2) o[1][1] = h;
    for (i = 0; i < 2; ++i) {
        disc[i][0] = i ? 0 : r - in; disc[i][1] = h - (in ? .5 : 0);
        disc[i][2] = 0; disc[i][3] = 1;
    }
    logo_place((a[0] + b[0]) / 2 * size, (a[1] + b[1]) / 2 * size, b[2] * size,
               -LOGO_PI / 2, 0, 0, size);
    logo_paint = logo_paints[13];
    logo_lathe(o, count, around);
    logo_paint = logo_paints[6];
    logo_lathe(disc, 2, around);
    logo_place(0, 0, 0, 0, 0, 0, size);
}

/* A dipped capacitor, from its row: kind 20 a ceramic one, thin, blue and
 * rounded 0.05 inch, on three leads 0.07 apart; 28 a tantalum one, yellow
 * and rounded 0.09, on two 0.1 apart. As wide as the row along x and as
 * thick along y, its top at the row's low z and the board at its high,
 * 0.03 inch under it on its leads, which show unless there is the least
 * detail. */
static void logo_ceramic(const double *a, const double *b, int detail, int kind)
{
    double d[4][2], c[3], p[3], q[3], r = kind == 20 ? 5 : 9;
    double w = (b[0] - a[0]) / 2 - r, h = (b[2] - 3 - a[2]) / 2 - r;
    int i, k = detail < 3 ? 1 : 2, m = 4 * (k + 1), leads = kind == 20 ? 3 : 2;
    c[0] = (a[0] + b[0]) / 2; c[1] = 0; c[2] = (a[2] + b[2] - 3) / 2;
    for (i = 0; i < 4; ++i) {
        d[i][0] = i == 0 || i == 3 ? w : -w;
        d[i][1] = i < 2 ? h : -h;
    }
    logo_paint = logo_paints[kind == 20 ? 8 : 7];
    logo_ring(c, (const double (*)[2])d, r, k, 1, a[1], 1, 0);
    logo_ring(c, (const double (*)[2])d, r, k, 1, b[1], 1, 0);
    logo_sheet(1, m);
    logo_lid(c, m, 1, a[1], -1);
    logo_lid(c, m, 1, b[1], 1);
    if (detail < 2) return;
    logo_paint = logo_paints[4];
    for (i = 0; i < leads; ++i) {
        p[0] = c[0] + (leads == 3 ? (i - 1) * 7 : i * 10 - 5) - 1; q[0] = p[0] + 2;
        p[1] = (a[1] + b[1]) / 2 - 1; q[1] = p[1] + 2;
        p[2] = b[2] - 3; q[2] = b[2];
        logo_box(p, q, 1, 1, 0);
    }
}

/* A chip in a zig-zag in-line package standing on its edge, from its row:
 * long along x and thin along y, its top at the row's low z and the board
 * at its high. Its top is cut away along its +y edge, 0.055 inch across and
 * 0.07 down, as the first GX's video memory chips are, all turned the same
 * way; at the least detail it is a plain box. */
static void logo_zip(const double *a, const double *b, int detail)
{
    double p[3], q[3], s = sqrt(5.5 * 5.5 + 7 * 7);
    int i, j;
    logo_paint = logo_paints[3];
    if (detail < 2) { logo_box(a, b, 1, 1, 0); return; }
    logo_faces(a, b, 1 << 2);
    memcpy(p, a, sizeof(p)); memcpy(q, b, sizeof(q));
    p[2] = a[2] + 7;
    logo_faces(p, q, 1 << 3);
    p[2] = q[2] = a[2]; q[1] = b[1] - 5.5;
    logo_faces(p, q, 1 << 4);
    for (i = 0; i < 4; ++i)
        logo_corner(i & 1 ? b[0] : a[0], i < 2 ? b[1] - 5.5 : b[1], i < 2 ? a[2] : a[2] + 7,
                    0, 7 / s, -5.5 / s);
    logo_sheet(1, 1);
    for (i = 0; i < 2; ++i) {
        p[0] = i ? b[0] : a[0];
        for (j = 0; j < 2; ++j) {
            logo_corner(p[0], a[1], j ? a[2] : b[2], i ? 1 : -1, 0, 0);
            logo_corner(p[0], b[1], j ? a[2] + 7 : b[2], i ? 1 : -1, 0, 0);
        }
        logo_sheet(1, 1);
        logo_corner(p[0], a[1], a[2], i ? 1 : -1, 0, 0);
        logo_corner(p[0], b[1] - 5.5, a[2], i ? 1 : -1, 0, 0);
        logo_corner(p[0], b[1], a[2] + 7, i ? 1 : -1, 0, 0);
        logo_corner(p[0], b[1], a[2] + 7, i ? 1 : -1, 0, 0);
        logo_sheet(1, 1);
    }
}

/* A chip in a zig-zag in-line package standing on its edge, from its row,
 * as logo_zip's but with both ends of its top cut away at 45 degrees, 0.07
 * inch each way, as the GX+'s video memory chips are; at the least detail
 * it is a plain box. */
static void logo_zipends(const double *a, const double *b, int detail)
{
    double p[3], q[3], n = sqrt(.5), x, y, k = 7;
    int i;
    logo_paint = logo_paints[3];
    if (detail < 2) { logo_box(a, b, 1, 1, 0); return; }
    memcpy(p, a, sizeof(p)); memcpy(q, b, sizeof(q));
    p[2] = a[2] + k;
    logo_faces(p, q, 1 | 2 | 1 << 2 | 1 << 3);
    p[0] = a[0] + k; q[0] = b[0] - k; p[2] = q[2] = a[2];
    logo_faces(p, q, 1 << 4);
    for (i = 0; i < 2; ++i) {
        y = i ? b[1] : a[1];
        logo_corner(a[0], y, a[2] + k, 0, i ? 1 : -1, 0);
        logo_corner(b[0], y, a[2] + k, 0, i ? 1 : -1, 0);
        logo_corner(a[0] + k, y, a[2], 0, i ? 1 : -1, 0);
        logo_corner(b[0] - k, y, a[2], 0, i ? 1 : -1, 0);
        logo_sheet(1, 1);
        x = i ? b[0] : a[0];
        logo_corner(x, a[1], a[2] + k, i ? n : -n, 0, -n);
        logo_corner(x, b[1], a[2] + k, i ? n : -n, 0, -n);
        logo_corner(i ? x - k : x + k, a[1], a[2], i ? n : -n, 0, -n);
        logo_corner(i ? x - k : x + k, b[1], a[2], i ? n : -n, 0, -n);
        logo_sheet(1, 1);
    }
}

/* A 13W3 socket's three coaxial pins behind it, from their row: the
 * socket's cut face at the row's high y and the board at its high z, the
 * pins laid out along x about the row's middle as they are in the socket's
 * face. Each is round, 0.22 inch thick, and comes out of the cut at the
 * row's low z, then turns down through a right angle 0.11 round, in one
 * step or at the most detail two, to stand on the board with its outside at
 * the row's low y. The one at the end is tin and the two at the other dark;
 * at the least detail they are left to the socket's plain box. */
static void logo_coax(const double *a, const double *b, int detail)
{
    static const double coax[3] = {-57.1, 29.9, 57.1};
    double r = 11, z = a[2] + r, down = a[1] + r, bend = down + r, t, f, y, h, ny, nz;
    int i, j, n, k = detail < 3 ? 1 : 2, rings = k + 3;
    if (detail < 2) return;
    for (n = 0; n < 3; ++n) {
        logo_paint = logo_paints[n ? 12 : 4];
        for (i = 0; i < rings; ++i) {
            t = i == 0 ? 0 : i == rings - 1 ? LOGO_PI / 2 : (i - 1) * LOGO_PI / 2 / k;
            y = i == 0 ? b[1] : i == rings - 1 ? down : bend - r * sin(t);
            h = i == rings - 1 ? b[2] : z + r - r * cos(t);
            for (j = 0; j <= 8; ++j) {
                f = j * LOGO_PI / 4;
                ny = sin(f) * sin(t); nz = sin(f) * cos(t);
                logo_corner((a[0] + b[0]) / 2 + coax[n] + r * cos(f), y + r * ny, h + r * nz,
                            cos(f), ny, nz);
            }
        }
        logo_sheet(rings - 1, 8);
    }
}

/* The back of a 13W3 socket behind a board's bracket, its plastic and its
 * leads, from its row: as long as the row along x and as deep along y, the
 * bracket at the row's high y, its top at the row's low z and the board at
 * its high. Its top is a slab 0.09 inch thick over all of it, and under the
 * slab between blocks 0.31 long at its ends it is cut back 0.22 from its
 * inner face. Out of the cut come its three coaxial pins, by logo_coax, and
 * its ten other pins, in two rows 0.056 above and below the coaxial ones'
 * middles, 0.21 inch up as the pins are in the socket's face; each turns
 * down 0.15 or 0.04 out from the cut, the upper row the further. A hole in
 * each end block's inner face shows the end of the screw from the socket's
 * post there. All as the socket's face is laid out; at the least detail it
 * is a plain box, and the leads' turns and the holes show only at the most. */
static void logo_back(const double *a, const double *b, int detail)
{
    double p[3], q[3], c[3], mid = (a[0] + b[0]) / 2, x, y, z, u;
    int i, m, side;
    logo_paint = logo_paints[3];
    if (detail < 2) { logo_box(a, b, 1, 1, 0); return; }
    logo_faces(a, b, 1 | 2 | 1 << 4);
    memcpy(p, a, sizeof(p)); memcpy(q, b, sizeof(q));
    q[2] = a[2] + 9;
    logo_faces(p, q, 1 << 2);
    for (side = 0; side < 2; ++side) {
        p[0] = side ? b[0] - 31 : a[0]; q[0] = p[0] + 31;
        p[1] = a[1]; q[1] = b[1]; p[2] = a[2] + 9; q[2] = b[2];
        logo_faces(p, q, 1 << 2);
        q[1] = a[1] + 22;
        logo_faces(p, q, side ? 1 : 2);
    }
    p[0] = a[0] + 31; q[0] = b[0] - 31;
    p[1] = a[1] + 22; q[1] = b[1]; p[2] = a[2] + 9; q[2] = b[2];
    logo_faces(p, q, 1 << 2);
    p[1] = a[1]; q[1] = a[1] + 22; q[2] = p[2];
    logo_faces(p, q, 1 << 5);
    c[2] = b[2] - 21;
    logo_paint = logo_paints[4];
    for (i = 0; i < 10; ++i) {
        u = i < 5 ? 2.77 * (i - 3) : 2.77 * (i - 8.5);
        x = mid + u * 100 / 25.4;
        y = a[1] + (i < 5 ? 7 : 18);
        z = c[2] + (i < 5 ? -5.6 : 5.6);
        p[0] = x - 1.25; q[0] = x + 1.25;
        logo_corner(p[0], y, z, 0, -1, 0);
        logo_corner(q[0], y, z, 0, -1, 0);
        logo_corner(p[0], y, b[2], 0, -1, 0);
        logo_corner(q[0], y, b[2], 0, -1, 0);
        logo_sheet(1, 1);
        if (detail < 3) continue;
        logo_corner(p[0], y, z, 0, 0, -1);
        logo_corner(q[0], y, z, 0, 0, -1);
        logo_corner(p[0], a[1] + 22, z, 0, 0, -1);
        logo_corner(q[0], a[1] + 22, z, 0, 0, -1);
        logo_sheet(1, 1);
    }
    if (detail < 3) return;
    for (i = 0; i < 4; ++i) {
        c[0] = mid + (i & 1 ? 92.6 : -92.6); c[1] = 0; c[2] = b[2] - 21;
        logo_paint = logo_paints[i < 2 ? 2 : 6];
        m = logo_jack_shape(4, NULL, NULL, 0, i < 2 ? 5.5 : 3, 2);
        logo_lid(c, m, 1, a[1] - (i < 2 ? .4 : .8), -1);
    }
}

/* Whether a corner is of a board's bare metal: its pins and solder, gold,
 * steel, or the SunGX's lid. */
static int logo_bare(const xb_logo_corner *c)
{
    static const int bare[4] = {4, 5, 6, 11};
    const float *k;
    int i;
    for (i = 0; i < 4; ++i) {
        k = logo_paints[bare[i]];
        if (c->r == k[0] && c->g == k[1] && c->b == k[2]) return 1;
    }
    return 0;
}

/* A board's bare metal goes to the end of its triangles from `first`, to
 * be drawn polished as metal. How many triangles it is. */
static int logo_metal(int first, int count)
{
    xb_logo_corner t[3], *c;
    int end = first + count, last = end;
    while (first < end) {
        c = &logo_corners[first * 3];
        if (!logo_bare(c)) { ++first; continue; }
        --end;
        memcpy(t, c, sizeof(t));
        memcpy(c, &logo_corners[end * 3], sizeof(t));
        memcpy(&logo_corners[end * 3], t, sizeof(t));
    }
    return last - end;
}

/* A PC board's edge fingers, from its row: the tab along its edge in the
 * board's color, 0.01 inch thinner each side than the row, and over both
 * its faces, at the row's, a gold finger 0.06 inch wide every tenth of an
 * inch, from 0.02 inch off the tab's root to 0.03 short of the edge. At
 * the least detail the tab is the row, gold all over. */
static void logo_fingers(const double *a, const double *b, int detail)
{
    double x, z, p[3], q[3];
    int i, side, n = (int)((b[0] - a[0]) / 10 + .5);
    logo_paint = logo_paints[5];
    if (detail < 2) { logo_box(a, b, 1, 1, 1); return; }
    for (i = 0; i < 3; ++i) { p[i] = a[i]; q[i] = b[i]; }
    p[2] += 1; q[2] -= 1;
    logo_paint = logo_paints[0];
    logo_box(p, q, 1, 1, 1);
    logo_paint = logo_paints[5];
    for (side = -1; side < 2; side += 2) {
        z = side < 0 ? a[2] : b[2];
        for (i = 0; i < n; ++i) {
            x = a[0] + 10 * i + 2;
            logo_corner(x, a[1] + 2, z, 0, 0, side);
            logo_corner(x + 6, a[1] + 2, z, 0, 0, side);
            logo_corner(x, b[1] - 3, z, 0, 0, side);
            logo_corner(x + 6, b[1] - 3, z, 0, 0, side);
            logo_sheet(1, 1);
        }
    }
}

static void logo_card(int which, int detail)
{
    const short (*row)[11] = logo_cards[which].row;
    logo_shape *shape = &logo_shapes[LOGO_SOLIDS];
    double low[3], high[3], a[3], b[3], p[3], q[3], turning, inch = logo_cards[which].inch;
    int i, k, n, pass, paint, along, side;
    for (k = 0; k < 3; ++k) { low[k] = 1e9; high[k] = -1e9; }
    logo_place(0, 0, 0, 0, 0, 0, inch / 100);
    for (pass = 0; pass < 2; ++pass)
        for (i = 0; i < logo_cards[which].rows; ++i)
            for (n = 0; n < row[i][7] * row[i][8]; ++n) {
                for (k = 0; k < 3; ++k) {
                    a[k] = row[i][k] + (k == 0 ? n % row[i][7] * row[i][9] : k == 1 ? n / row[i][7] * row[i][10] : 0);
                    b[k] = a[k] + row[i][k + 3] - row[i][k];
                    if (pass) { a[k] -= (low[k] + high[k]) / 2; b[k] -= (low[k] + high[k]) / 2; }
                    else { if (a[k] < low[k]) low[k] = a[k]; if (b[k] > high[k]) high[k] = b[k]; }
                }
                if (!pass || ((row[i][2] == row[i][5] || row[i][6] & LOGO_FINE) && detail < 2)
                    || (row[i][6] & LOGO_FINEST && detail < 3))
                    continue;
                paint = row[i][6] % LOGO_WHOLE;
                if (paint == 16) { logo_bracket(a, b, detail); continue; }
                if (paint == 17 || paint == 29) { logo_sbus(a, b, detail, paint == 29); continue; }
                if (paint == 18) { logo_can(a, b, detail); continue; }
                if (paint == 19) { logo_tin(a, b, detail); continue; }
                if (paint == 20 || paint == 28) { logo_ceramic(a, b, detail, paint); continue; }
                if (paint == 21) { logo_fingers(a, b, detail); continue; }
                if (paint == 26) { logo_zip(a, b, detail); continue; }
                if (paint == 30) { logo_zipends(a, b, detail); continue; }
                if (paint == 31) { logo_coax(a, b, detail); continue; }
                if (paint == 27) { logo_back(a, b, detail); continue; }
                if (paint > 12 && paint < 22) { logo_dsub(a, b, paint, detail); continue; }
                if (paint > 21) paint -= paint > 31 ? 14 : 8;
                logo_paint = logo_paints[paint];
                logo_box(a, b, paint < 2 ? ((int)(b[0] - a[0]) / 220 + 1) * detail : 1,
                         paint < 2 ? ((int)(b[1] - a[1]) / 200 + 1) * detail : 1,
                         (paint < 2 || row[i][6] & LOGO_WHOLE) | (row[i][2] < 0) << 1
                         | (row[i][5] > 0) << 2);
                if (paint != 2 || detail < 2) continue;
                logo_paint = logo_paints[4];
                along = b[1] - a[1] > b[0] - a[0];
                for (side = 0; side < 2; ++side) {
                    memcpy(p, a, sizeof(p)); memcpy(q, b, sizeof(q));
                    p[along] += 3; q[along] -= 3;
                    p[!along] = side ? b[!along] : a[!along] - 7;
                    q[!along] = p[!along] + 7;
                    p[2] = q[2] = b[2] - 2;
                    logo_box(p, q, 1, 1, 0);
                }
            }
    logo_paint = NULL;
    turning = shape->turning;
    memset(shape, 0, sizeof(*shape));
    shape->kind = LOGO_BOX; shape->across = 2;
    shape->round = .01;
    for (k = 0; k < 3; ++k) shape->box[k] = (high[k] - low[k]) / 2 * inch / 100 - shape->round;
    logo_weigh(shape, LOGO_MASS);
    shape->turning = turning;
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
    logo_shape *shape = &logo_shapes[which];
    double outline[20][4], flat[6][3], p[3], n[3], a, s, t, round;
    const double *from, *to, *last;
    int i, j, k, m, count, across, faces;
    count = 0;
    logo_part = 2 + which;
    memset(shape, 0, sizeof(*shape));
    if (which == 0 || which == 3) {          /* cube; four corners and four faces */
        faces = which ? 4 : 6;
        round = which ? .12 : .24;
        across = detail + 2;
        logo_place(0, 0, 0, 0, 0, 0, which ? .26 : .21);
        /* What it meets the others as is what is drawn: the solid whose
         * faces lie `round` further in, and `round` all about that. */
        shape->kind = which ? LOGO_POINTS : LOGO_BOX;
        shape->round = round * logo_size;
        for (k = 0; k < 3; ++k) shape->box[k] = (1 - round) * logo_size;
        for (i = 0; i < 4; ++i)
            for (k = 0; k < 3; ++k)
                shape->point[i][k] = point[i][k] * (.57735 - round) / .57735 * logo_size;
        logo_weigh(shape, 1);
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
        /* Half a ball, the edge of its flat side a little rounded. */
        shape->kind = LOGO_BALL;
        shape->round = .06 * logo_size;
        shape->ball = logo_size - shape->round;
        shape->middle = -.45 * logo_size;
        logo_lamp_up[1] = .12 * logo_size;
        shape->floor = shape->middle + shape->round;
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
        /* A line down its middle, a disc across that, and its round edges. */
        shape->kind = LOGO_BOX; shape->across = 1;
        shape->round = (rod[6][1] - rod[5][1]) * logo_size;
        shape->box[1] = rod[5][1] * logo_size;
        shape->disc = rod[1][0] * logo_size;
    }
    logo_weigh(shape, 1);
    logo_lathe(outline, count, 8 * detail);
}

/* A number from -1 to 1. How the motion starts is by chance, and the chance
 * is these two lines of plain arithmetic: it asks nothing of any system's
 * library, and is the same on all of them. */
static float logo_chance(void)
{
    logo_seed = logo_seed * 1103515245UL + 12345UL;
    return (float)((logo_seed >> 8) & 0xffff) / 32767.5f - 1;
}

void xb_logo_chance(int chance)
{
    logo_fixed = !chance;
    logo_clock = -1;
}

/* A solid that bumps into another flashes, and the other too; or, when it
 * is asked for, one that bumps into anything: a wall or the logo as well.
 * Its lamp is brighter and its
 * own color fuller for an instant, the more the harder it was hit, and
 * both fall back by the clock. The picture drawn straight after the bump
 * has all of it and the next ones what is left, which is nothing after a
 * sixth of a second: on a slow board it is one picture long. A touch too
 * gentle to hear does not flash, so nothing that rests on another glows. */
#define LOGO_FLASH_FULL 2.5     /* of the usual pace: the speed of the fullest flash, as of the loudest sound */
#define LOGO_FLASH_SOLID 1.75   /* a solid seen through is solid from this share of the fullest flash */
#define LOGO_FLASH_LAMP 1.0     /* how much brighter the lamp is at the most */
#define LOGO_FLASH_GLOW .3      /* and how much more of the ambient light the solid takes */
#define LOGO_FLASH_WHITE .9     /* and how far toward white its surface goes */
#define LOGO_FLASH_TIME .06     /* seconds in which a flash falls to about a third */
#define LOGO_FLASH_LEAST .06    /* less of a flash than this is none */
#define LOGO_FLASH_SPEED .2     /* of the usual pace: a slower touch does not flash */
static double logo_flash[LOGO_SOLIDS];

/* Where body i's lamp is in the room. */
static void logo_lamp(int i, double *at)
{
    const logo_body *a = &logo_bodies[i];
    int k;
    for (k = 0; k < 3; ++k) at[k] = a->p[k] + a->way[3 * k + 1] * logo_lamp_up[i];
}

static int logo_flashes = 1;    /* 0 never, 1 a solid on a solid, 2 a solid on anything */

void xb_logo_flash(int flash)
{
    logo_flashes = flash < 0 ? 0 : flash > 2 ? 2 : flash;
}

static void logo_met(int a, int b, double speed, const double *at)
{
    xb_logo_hit *hit;
    /* As much of a flash as the two surfaces met fast, as the sound is as
     * loud: twice the speed is twice the flash. */
    double flash = speed / (LOGO_FLASH_FULL * LOGO_PACE);
    if (flash > 1) flash = 1;
    if (speed < LOGO_FLASH_SPEED * LOGO_PACE || !logo_flashes) flash = 0;
    if (logo_flashes < 2 && (a < 0 || a >= LOGO_SOLIDS || b < 0 || b >= LOGO_SOLIDS)) flash = 0;
    if (a >= 0 && a < LOGO_SOLIDS && flash > logo_flash[a]) logo_flash[a] = flash;
    if (b >= 0 && b < LOGO_SOLIDS && flash > logo_flash[b]) logo_flash[b] = flash;
    if (logo_hit_count >= (int)(sizeof(logo_hits) / sizeof(logo_hits[0]))) return;
    hit = &logo_hits[logo_hit_count++];
    hit->a = a; hit->b = b; hit->speed = (float)speed;
    hit->x = (float)at[0]; hit->y = (float)at[1]; hit->z = (float)at[2];
}

int xb_logo_hits(xb_logo_hit *hits, int most)
{
    int count;
    count = hits && most > 0 ? (most < logo_hit_count ? most : logo_hit_count) : 0;
    if (count) memcpy(hits, logo_hits, (size_t)count * sizeof(*hits));
    logo_hit_count = 0;
    return count;
}

/* The point of body i's core that lies furthest the way d, in the room. */
static void logo_furthest(int i, const double *d, double *out)
{
    const logo_shape *s = &logo_shapes[i];
    const logo_body *a = &logo_bodies[i];
    const double *m = a->way;
    double l[3], q[3], len;
    int j, k, best;
    for (k = 0; k < 3; ++k) l[k] = m[k] * d[0] + m[3 + k] * d[1] + m[6 + k] * d[2];
    if (s->kind == LOGO_POINTS) {
        best = 0;
        for (j = 1; j < 4; ++j)
            if (logo_dot(s->point[j], l) > logo_dot(s->point[best], l)) best = j;
        for (k = 0; k < 3; ++k) q[k] = s->point[best][k];
    } else if (s->kind == LOGO_BALL) {
        len = sqrt(logo_dot(l, l));
        for (k = 0; k < 3; ++k) q[k] = len > 0 ? s->ball * l[k] / len : 0;
        q[1] += s->middle;
        if (q[1] < s->floor) {
            /* Its flat side: the edge of that, round to where d leans. */
            len = sqrt(l[0] * l[0] + l[2] * l[2]);
            q[0] = len > 0 ? s->rim * l[0] / len : 0;
            q[1] = s->floor;
            q[2] = len > 0 ? s->rim * l[2] / len : 0;
        }
    } else {
        for (k = 0; k < 3; ++k) q[k] = l[k] < 0 ? -s->box[k] : s->box[k];
        j = (s->across + 1) % 3; k = (s->across + 2) % 3;
        len = sqrt(l[j] * l[j] + l[k] * l[k]);
        if (len > 0) { q[j] += s->disc * l[j] / len; q[k] += s->disc * l[k] / len; }
    }
    for (k = 0; k < 3; ++k)
        out[k] = a->p[k] + m[3 * k] * q[0] + m[3 * k + 1] * q[1] + m[3 * k + 2] * q[2];
}

/* The point nearest the origin on the simplex whose corners are y[0] to
 * y[n-1], n no more than four. part[] is each corner's share of it: nothing
 * for a corner it does not rest on. That point lies on one corner, or inside
 * one edge, one face or the whole, so each of those is tried: its nearest
 * point is found as if it had no end, and counts if it falls within. The
 * last corner is new, and part[] was the nearest point, `best` from the
 * origin squared, before it came: only what the new corner is part of can
 * be nearer. Says whether anything was. */
static int logo_nearest(double (*y)[3], int n, double *part, double best)
{
    double e[3][3], g[3][4], share[3], x[3], d, f;
    int pick[4], set, count, i, j, k, found;
    found = 0;
    for (set = 1 << (n - 1); set < 1 << n; ++set) {
        count = 0;
        for (i = 0; i < n; ++i) if (set >> i & 1) pick[count++] = i;
        /* y0 and so much of each edge from it: square to every such edge. */
        for (i = 1; i < count; ++i)
            for (k = 0; k < 3; ++k) e[i - 1][k] = y[pick[i]][k] - y[pick[0]][k];
        --count;
        for (i = 0; i < count; ++i) {
            for (j = 0; j < count; ++j) g[i][j] = logo_dot(e[i], e[j]);
            g[i][count] = -logo_dot(e[i], y[pick[0]]);
        }
        for (i = 0; i < count; ++i) {
            /* Edges that lie along each other span nothing new. */
            if (g[i][i] <= 1e-12 * logo_dot(e[i], e[i])) break;
            for (j = i + 1; j < count; ++j) {
                f = g[j][i] / g[i][i];
                for (k = i; k <= count; ++k) g[j][k] -= f * g[i][k];
            }
        }
        if (i < count) continue;
        f = 1;
        for (i = count - 1; i >= 0; --i) {
            share[i] = g[i][count];
            for (j = i + 1; j < count; ++j) share[i] -= g[i][j] * share[j];
            share[i] /= g[i][i];
            f -= share[i];
        }
        for (i = 0; i < count && share[i] >= 0; ++i) ;
        if (i < count || f < 0) continue;
        for (k = 0; k < 3; ++k) {
            x[k] = y[pick[0]][k];
            for (i = 0; i < count; ++i) x[k] += share[i] * e[i][k];
        }
        d = logo_dot(x, x);
        if (best >= 0 && d >= best) continue;
        best = d;
        found = 1;
        for (i = 0; i < n; ++i) part[i] = 0;
        part[pick[0]] = f;
        for (i = 0; i < count; ++i) part[pick[i + 1]] = share[i];
    }
    return found;
}

/* How far apart the cores of bodies a and b are, and in at[0] and at[1] the
 * point of each nearest the other: 0 if the cores themselves meet, and -1,
 * with no points, once they are known to be more than `limit` apart. This is
 * Gilbert, Johnson and Keerthi's way. Every point of a's core less every
 * point of b's makes one solid, and how near it comes to the origin is how
 * near the two come to each other. A simplex of its points is kept, and the
 * point of the solid lying furthest toward the origin from the simplex's
 * nearest is added to it, until none lies any nearer. It starts from the way
 * the two were found to lie last time: for two that are still well apart,
 * that way alone most often shows it. */
static double logo_gap(int a, int b, double limit, double (*at)[3])
{
    double y[4][3], ya[4][3], yb[4][3], part[4], v[3], back[3], w[3], wa[3], wb[3], vv, vw;
    double *last = logo_parted[a][b];
    int n, i, k, pass, count;
    for (k = 0; k < 3; ++k) v[k] = last[k];
    if (logo_dot(v, v) == 0)
        for (k = 0; k < 3; ++k) v[k] = logo_bodies[a].p[k] - logo_bodies[b].p[k];
    if (logo_dot(v, v) == 0) v[0] = 1;
    n = 0;
    for (pass = 0; pass < 32; ++pass) {
        for (k = 0; k < 3; ++k) back[k] = -v[k];
        logo_furthest(a, back, wa);
        logo_furthest(b, v, wb);
        for (k = 0; k < 3; ++k) w[k] = wa[k] - wb[k];
        vv = logo_dot(v, v); vw = logo_dot(v, w);
        /* Nothing of the solid is nearer the origin, the way v lies, than w. */
        if (vw > 0 && vw * vw > limit * limit * vv) {
            for (k = 0; k < 3; ++k) last[k] = v[k];
            return -1;
        }
        if (n && vv - vw <= 1e-8 * vv) break;
        for (k = 0; k < 3; ++k) { y[n][k] = w[k]; ya[n][k] = wa[k]; yb[n][k] = wb[k]; }
        part[n] = 0;
        count = n + 1;
        if (!logo_nearest(y, count, part, n ? vv : -1)) break;
        /* Only the corners the nearest point rests on are kept. */
        for (i = n = 0; i < count; ++i) {
            if (part[i] <= 0) continue;
            for (k = 0; k < 3; ++k) { y[n][k] = y[i][k]; ya[n][k] = ya[i][k]; yb[n][k] = yb[i][k]; }
            part[n++] = part[i];
        }
        for (k = 0; k < 3; ++k) {
            v[k] = 0;
            for (i = 0; i < n; ++i) v[k] += part[i] * y[i][k];
        }
        /* Four corners hold the origin among them: the cores meet. */
        if (n < 1 || n > 3 || logo_dot(v, v) < 1e-16) return 0;
    }
    for (k = 0; k < 3; ++k) {
        last[k] = v[k];
        at[0][k] = at[1][k] = 0;
        for (i = 0; i < n; ++i) { at[0][k] += part[i] * ya[i][k]; at[1][k] += part[i] * yb[i][k]; }
    }
    return sqrt(logo_dot(v, v));
}

/* Bodies a and b touch at c, a on the side n points to. If they are closing
 * there, each is sent back and set turning by as much as its weight, and how
 * far c is from its middle, make it: they part `spring` times as fast as
 * they closed. b under 0 is a wall, which nothing moves. Says how fast they
 * closed, or 0. */
static double logo_strike(int a, int b, const double *c, const double *n, double spring)
{
    logo_body *t[2];
    const logo_shape *s[2];
    double arm[3], lever[2][3], u[3], x[3], along, give, push;
    int i, k, count;
    count = b < 0 ? 1 : 2;
    t[0] = &logo_bodies[a]; s[0] = &logo_shapes[a];
    if (count == 2) { t[1] = &logo_bodies[b]; s[1] = &logo_shapes[b]; }
    give = 0;
    u[0] = u[1] = u[2] = 0;
    for (i = 0; i < count; ++i) {
        for (k = 0; k < 3; ++k) arm[k] = c[k] - t[i]->p[k];
        logo_cross(t[i]->turn, arm, x);
        for (k = 0; k < 3; ++k) u[k] += (i ? -1 : 1) * (t[i]->v[k] + x[k]);
        logo_cross(arm, n, lever[i]);
        give += 1 / s[i]->mass + logo_dot(lever[i], lever[i]) / s[i]->turning;
    }
    along = logo_dot(u, n);
    if (along >= 0) return 0;
    push = -(1 + spring) * along / give;
    for (i = 0; i < count; ++i) {
        for (k = 0; k < 3; ++k) {
            t[i]->v[k] += push * n[k] / s[i]->mass;
            t[i]->turn[k] += push * lever[i][k] / s[i]->turning;
        }
        push = -push;
    }
    return -along;
}

/* Body i against the walls and the open side, as it is shaped and turned.
 * What it touches a wall with is the middle of all that lies against the
 * wall, so a flat side come down flat is not sent spinning by one corner. A
 * wall gives back the speed it met. */
static void logo_wall(int i, double h)
{
    logo_body *a = &logo_bodies[i];
    const logo_shape *s = &logo_shapes[i];
    double d[3], x[3], c[3], n[3], edge, depth, closing;
    int j, k, m, side;
    for (k = 0; k < 3; ++k)
        for (side = 0; side < 2; ++side) {
            edge = k < 2 ? logo_room[k] : 1;
            edge = (side ? edge : -edge) + (k < 2 ? 0 : LOGO_EYE + 1);
            if (side ? a->p[k] + s->reach < edge : a->p[k] - s->reach > edge) continue;
            d[0] = d[1] = d[2] = 0;
            d[k] = side ? 1 : -1;
            logo_furthest(i, d, x);
            depth = side ? x[k] + s->round - edge : edge - x[k] + s->round;
            if (depth <= 0) continue;
            c[0] = c[1] = c[2] = 0;
            for (j = 0; j < 4; ++j) {
                d[(k + 1) % 3] = j & 1 ? .04 : -.04;
                d[(k + 2) % 3] = j & 2 ? .04 : -.04;
                logo_furthest(i, d, x);
                for (m = 0; m < 3; ++m) c[m] += x[m] / 4;
            }
            c[k] = edge;
            n[0] = n[1] = n[2] = 0;
            n[k] = side ? -1 : 1;
            closing = logo_strike(i, -1, c, n, 1);
            /* The open side is no wall: it turns things back without a sound. */
            if (closing > 0 && (k < 2 || side))
                logo_met(i < LOGO_SOLIDS ? i : XB_LOGO_SIGN, XB_LOGO_WALL, closing, c);
            a->p[k] += n[k] * (depth < LOGO_EASE * h ? depth : LOGO_EASE * h);
        }
}

/* Whether bodies a and b, a the lower numbered and b perhaps the logo,
 * touch: they do where their cores come within both their rounds of each
 * other. If they do, n is the way from b to a and c where, and it says how
 * far into each other they are; 0 if they do not touch. */
static double logo_touch(int a, int b, double *n, double *c)
{
    const logo_body *t = &logo_bodies[a], *o = &logo_bodies[b];
    const logo_shape *s = &logo_shapes[a], *r = &logo_shapes[b];
    double at[2][3], d[3], limit, gap;
    int k;
    for (k = 0; k < 3; ++k) d[k] = t->p[k] - o->p[k];
    gap = s->reach + r->reach;
    if (logo_dot(d, d) > gap * gap) return 0;
    if (b == LOGO_SOLIDS)
        /* The logo is wide and thin: a solid is seldom near all of it. */
        for (k = 0; k < 3; ++k) {
            gap = d[0] * o->way[k] + d[1] * o->way[3 + k] + d[2] * o->way[6 + k];
            if (fabs(gap) > r->box[k] + (k == r->across ? 0 : r->disc) + r->round + s->reach) return 0;
        }
    limit = s->round + r->round;
    gap = logo_gap(a, b, limit, at);
    if (gap < 0 || gap >= limit) return 0;
    if (gap > 0)
        for (k = 0; k < 3; ++k) {
            n[k] = (at[0][k] - at[1][k]) / gap;
            c[k] = (at[0][k] - s->round * n[k] + at[1][k] + r->round * n[k]) / 2;
        }
    else {
        /* One is well inside the other, as only the logo given back its
         * place, or another board, brings about: they part along the line
         * of their middles. */
        gap = sqrt(logo_dot(d, d));
        for (k = 0; k < 3; ++k) {
            n[k] = gap > 0 ? d[k] / gap : k == 0;
            c[k] = (t->p[k] + o->p[k]) / 2;
        }
        gap = 0;
    }
    return limit - gap;
}

/* Bodies a and b against each other, a the lower numbered and b perhaps the
 * logo. The logo is so much the heavier that a solid comes back from it
 * nearly as it went, and the logo is moved and turned a little. Two solids
 * part faster than they met: no physics says so. */
static void logo_meet(int a, int b, double h)
{
    logo_body *t = &logo_bodies[a], *o = &logo_bodies[b];
    double n[3], c[3], depth, closing, share;
    int k;
    depth = logo_touch(a, b, n, c);
    if (!(depth > 0)) return;
    closing = logo_strike(a, b, c, n, b == LOGO_SOLIDS ? 1 : LOGO_KICK);
    if (closing > 0) logo_met(a, b == LOGO_SOLIDS ? XB_LOGO_SIGN : b, closing, c);
    if (depth > LOGO_EASE * h) depth = LOGO_EASE * h;
    share = logo_shapes[b].mass / (logo_shapes[a].mass + logo_shapes[b].mass);
    for (k = 0; k < 3; ++k) {
        t->p[k] += n[k] * depth * share;
        o->p[k] -= n[k] * depth * (1 - share);
    }
}

/* What has just come into the logo's place may be where a solid is: the
 * logo is broader and thicker than either board. A solid in its way is sent
 * off from it as fast as a solid ever goes, and heard to be; the logo gives
 * a little, as heavy as it is. */
static void logo_oust(void)
{
    logo_body *t, *o = &logo_bodies[LOGO_SOLIDS];
    double n[3], c[3], along, push;
    int i, k;
    for (i = 0; i < LOGO_SOLIDS; ++i) {
        if (!(logo_touch(i, LOGO_SOLIDS, n, c) > 0)) continue;
        t = &logo_bodies[i];
        along = 0;
        for (k = 0; k < 3; ++k) along += (t->v[k] - o->v[k]) * n[k];
        push = LOGO_MOST * LOGO_PACE - along;
        if (push <= 0) continue;
        for (k = 0; k < 3; ++k) {
            t->v[k] += push * n[k];
            o->v[k] -= push * n[k] * logo_shapes[i].mass / logo_shapes[LOGO_SOLIDS].mass;
        }
        logo_met(i, XB_LOGO_SIGN, push, c);
    }
}

int xb_logo_card(int card)
{
    if (card != XB_LOGO_PGC && card != XB_LOGO_GX) card = 0;
    if (card == XB_LOGO_GX) {
        if (logo_model == XB_LOGO_GX || logo_model == XB_LOGO_GX + 1)
            card = 2 * XB_LOGO_GX + 1 - logo_model;
        else {
            if (!logo_seed) logo_seed = (unsigned long)time(NULL) | 1;
            card += logo_chance() < 0;
        }
    }
    if (card == logo_model) return 0;
    logo_model = card;
    return 1;
}

/* Everything drifts and turns for h seconds, and comes back from the walls,
 * the open side and each other; then each settles a little nearer to the
 * slow pace and the slow turning that are its own. */
static void logo_drift(double h)
{
    logo_body *a;
    double axis[3], x[3], y[3], angle, s, c, pace, spin, d;
    int i, j, k;
    for (i = 0; i <= LOGO_SOLIDS; ++i) {
        a = &logo_bodies[i];
        angle = sqrt(logo_dot(a->turn, a->turn));
        for (k = 0; k < 3; ++k) {
            a->p[k] += a->v[k] * h;
            axis[k] = angle > 0 ? a->turn[k] / angle : 0;
        }
        /* Each of its own three ways goes round the line it turns about. */
        s = sin(angle * h); c = cos(angle * h);
        for (j = 0; j < 3; ++j) {
            for (k = 0; k < 3; ++k) x[k] = a->way[3 * k + j];
            logo_cross(axis, x, y);
            d = logo_dot(axis, x) * (1 - c);
            for (k = 0; k < 3; ++k) a->way[3 * k + j] = x[k] * c + y[k] * s + axis[k] * d;
        }
    }
    for (i = 0; i <= LOGO_SOLIDS; ++i) logo_wall(i, h);
    for (i = 0; i < LOGO_SOLIDS; ++i)
        for (j = i + 1; j <= LOGO_SOLIDS; ++j) logo_meet(i, j, h);
    for (i = 0; i <= LOGO_SOLIDS; ++i) {
        a = &logo_bodies[i];
        pace = i < LOGO_SOLIDS ? LOGO_PACE : LOGO_FLOAT;
        spin = i < LOGO_SOLIDS ? LOGO_SPIN : LOGO_TUMBLE;
        d = sqrt(logo_dot(a->v, a->v));
        angle = sqrt(logo_dot(a->turn, a->turn));
        for (k = 0; k < 3; ++k) {
            if (d > LOGO_MOST * pace) a->v[k] *= LOGO_MOST * pace / d;
            else if (d > 0) a->v[k] *= 1 + (pace - d) / d * LOGO_SETTLE * h;
            if (angle > LOGO_MOST * spin) a->turn[k] *= LOGO_MOST * spin / angle;
            else if (angle > 0) a->turn[k] *= 1 + (spin - angle) / angle * LOGO_SETTLE * h;
        }
    }
}

void xb_logo_move(xb_logo *logo, double seconds)
{
    double m[9], roll[9], left, d;
    logo_body *a;
    float (*place)[4];
    int i, j, k;
    if (!logo || !(seconds >= 0)) return;
    if (seconds < logo_clock) logo_clock = -1;
    if (logo_clock < 0) {
        /* Everything starts where the picture has it. Each solid sets off
         * some way at its slow pace, turning a little about each axis, and
         * so does the logo, more slowly: which way is by chance, unless it
         * was asked to be the same every time. */
        if (!logo_seed) logo_seed = (unsigned long)time(NULL) | 1;
        logo_hit_count = 0;
        memset(logo_flash, 0, sizeof(logo_flash));
        memset(logo_parted, 0, sizeof(logo_parted));
        for (i = 0; i <= LOGO_SOLIDS; ++i) {
            a = &logo_bodies[i];
            if (i < LOGO_SOLIDS) {
                a->p[0] = logo_start[i][0]; a->p[1] = logo_start[i][1];
                a->p[2] = LOGO_EYE + logo_start[i][2];
                logo_rotation(a->way, logo_start[i][3], logo_start[i][4], logo_start[i][5]);
            } else {
                /* It is made square to its own axes, and turned in its own
                 * plane before it is leaned. Its middle is half its
                 * thickness behind its face's. */
                logo_rotation(m, LOGO_TILT, LOGO_LEAN, 0);
                logo_rotation(roll, 0, 0, -LOGO_ROLL);
                for (j = 0; j < 3; ++j)
                    for (k = 0; k < 3; ++k)
                        a->way[3 * j + k] = m[3 * j] * roll[k] + m[3 * j + 1] * roll[3 + k] +
                                            m[3 * j + 2] * roll[6 + k];
                a->p[0] = LOGO_X; a->p[1] = LOGO_Y; a->p[2] = LOGO_EYE + LOGO_Z;
                for (k = 0; k < 3; ++k) a->p[k] += m[3 * k + 2] * logo_thick;
            }
            if (logo_fixed) {
                for (k = 0; k < 3; ++k) { a->v[k] = logo_set[i][k]; a->turn[k] = logo_set[i][3 + k]; }
                continue;
            }
            do {
                for (k = 0; k < 3; ++k) a->v[k] = logo_chance();
                d = sqrt(logo_dot(a->v, a->v));
            } while (d < .1 || d > 1);
            for (k = 0; k < 3; ++k) {
                a->v[k] *= (i < LOGO_SOLIDS ? LOGO_PACE : LOGO_FLOAT) / d;
                a->turn[k] = logo_chance() * (i < LOGO_SOLIDS ? LOGO_SPIN : LOGO_TUMBLE);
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
    if (left > 0) {
        d = exp(-left / LOGO_FLASH_TIME);
        for (i = 0; i < LOGO_SOLIDS; ++i) {
            logo_flash[i] *= d;
            if (logo_flash[i] < LOGO_FLASH_LEAST) logo_flash[i] = 0;
        }
    }
    for (; left > 0; left -= LOGO_STEP)
        logo_drift(left > LOGO_STEP ? LOGO_STEP : left);
    for (i = 0; i < LOGO_SOLIDS; ++i) {
        logo->parts[2 + i].bright = (float)(1 + LOGO_FLASH_LAMP * logo_flash[i]);
        logo->parts[2 + i].glow = (float)(logo_gloss[2 + i][2] * (1 + LOGO_FLASH_GLOW * logo_flash[i]));
        d = logo_flash[i] * LOGO_FLASH_SOLID;
        logo->parts[2 + i].flashing = (float)(d < 1 ? d : 1);
        d = logo_flash[i] > 0 ? LOGO_FLASH_WHITE * logo_flash[i] : -1;
        logo->parts[2 + i].flash.r = d < 0 ? 0 : (float)(logo_color[2 + i][0] + (1 - logo_color[2 + i][0]) * d);
        logo->parts[2 + i].flash.g = d < 0 ? 0 : (float)(logo_color[2 + i][1] + (1 - logo_color[2 + i][1]) * d);
        logo->parts[2 + i].flash.b = d < 0 ? 0 : (float)(logo_color[2 + i][2] + (1 - logo_color[2 + i][2]) * d);
    }
    for (i = 0; i <= LOGO_SOLIDS; ++i) {
        a = &logo_bodies[i];
        place = logo->parts[i < LOGO_SOLIDS ? 2 + i : 1].place;
        /* XGL multiplies a row vector by its matrix: the turn goes in on its side. */
        for (k = 0; k < 3; ++k) {
            place[k][0] = (float)a->way[k]; place[k][1] = (float)a->way[3 + k];
            place[k][2] = (float)a->way[6 + k]; place[k][3] = 0;
            place[3][k] = (float)a->p[k];
        }
        place[3][3] = 1;
        if (i < LOGO_SOLIDS) {
            logo_lamp(i, m);
            for (k = 0; k < 3; ++k) logo->parts[2 + i].lamp_at[k] = (float)m[k];
        }
    }
    memcpy(logo->metal.place, logo->parts[1].place, sizeof(logo->metal.place));
}

/* Shadows. A wall is flat, so the shadow a thing throws on it from one
 * light is a flat shape, and where it falls the wall has every light but
 * that one. The processor finds the shape; XGL is given it as triangles
 * just off the wall and lights them with that light switched off. Where the
 * shadows of two lights cross, their crossing is given again with both off.
 * The solids and the logo throw shadows; only the walls receive them. Each
 * thing is taken for the rounded shape that it meets other things with: the
 * logo's slots are not cut out of its shadow. */
#define LOGO_SHADE_LIFT .0008       /* a shadow's height off its wall, and the next one's above it */
#define LOGO_SHADE_ROUND 28         /* the most corners a single shadow has */
#define LOGO_SHADE_MOST 32          /* the most corners anything cut has */
#define LOGO_SHADE_PATCH 20         /* the most corners a patch of a wall has */
#define LOGO_SHADE_PATCHES 128      /* and the most patches in one square of a wall */
#define LOGO_LIGHTS (LOGO_SOLIDS + 1)   /* the far light, then the lamp in each solid */
typedef struct {
    int wall, n;
    double at[LOGO_SHADE_ROUND][2], low[2], high[2];
    double edge[LOGO_SHADE_ROUND][3];       /* inside each edge: a*x + b*y <= c */
} logo_shade;
static logo_shade logo_shades[LOGO_SOLIDS + 1][5 * (LOGO_SOLIDS + 1)];
static int logo_shade_made[LOGO_SOLIDS + 1];
/* A patch of a wall and the lights that do not reach it; and a triangle
 * of one, as it is first found. */
typedef struct { unsigned int dark; int n; double at[LOGO_SHADE_PATCH][2]; } logo_patch;
typedef struct { float at[3][2]; unsigned char wall, dark; } logo_shade_found;
static logo_shade_found logo_shade_founds[XB_LOGO_SHADE_TRIANGLES];
static xb_logo_corner logo_shade_corners[XB_LOGO_SHADE_TRIANGLES * 3];
static int logo_shade_count, logo_fine;
/* How many points round a thing's outline: as the far light sees it, whose
 * shadows are the sharpest, and as a lamp does. */
#define LOGO_SHADE_POINTS (6 + 4 * logo_fine)
#define LOGO_LAMP_POINTS (6 + 2 * logo_fine)

/* The point of body i furthest the way d points, its rounding included. */
static void logo_edge(int i, const double *d, double *out)
{
    double len = sqrt(logo_dot(d, d));
    int k;
    logo_furthest(i, d, out);
    if (len > 0)
        for (k = 0; k < 3; ++k) out[k] += logo_shapes[i].round * d[k] / len;
}

/* Body i's edge as a light sees it, n points round: from a lamp at `from`,
 * or in light that travels the way `from` points. */
static int logo_outline(int i, const double *from, int far, double (*loop)[3], int n)
{
    double a[3], e1[3], e2[3], d[3], r[3], len, turn;
    int j, k;
    for (k = 0; k < 3; ++k) a[k] = far ? from[k] : logo_bodies[i].p[k] - from[k];
    len = sqrt(logo_dot(a, a));
    if (!(len > 1e-9)) return 0;
    for (k = 0; k < 3; ++k) a[k] /= len;
    j = fabs(a[0]) < fabs(a[1]) ? (fabs(a[0]) < fabs(a[2]) ? 0 : 2) : (fabs(a[1]) < fabs(a[2]) ? 1 : 2);
    d[0] = d[1] = d[2] = 0; d[j] = 1;
    logo_cross(a, d, e1);
    len = sqrt(logo_dot(e1, e1));
    for (k = 0; k < 3; ++k) e1[k] /= len;
    logo_cross(a, e1, e2);
    for (j = 0; j < n; ++j) {
        turn = 2 * LOGO_PI * j / n;
        for (k = 0; k < 3; ++k) d[k] = cos(turn) * e1[k] + sin(turn) * e2[k];
        logo_edge(i, d, loop[j]);
        if (!far) {
            /* A lamp near by sees a little round the side: the edge is
             * where the body turns from the line to the lamp. */
            for (k = 0; k < 3; ++k) r[k] = loop[j][k] - from[k];
            len = logo_dot(d, r) / logo_dot(r, r);
            for (k = 0; k < 3; ++k) d[k] -= len * r[k];
            logo_edge(i, d, loop[j]);
        }
    }
    return n;
}

/* A wall: which of x, y and z is across it, where it is, which way is into
 * the room, and how far it reaches along the other two. */
static void logo_side(int side, int *ax, double *c, double *s, double *low, double *high)
{
    double edge[3][2];
    edge[0][0] = -logo_room[0]; edge[0][1] = logo_room[0];
    edge[1][0] = -logo_room[1]; edge[1][1] = logo_room[1];
    edge[2][0] = LOGO_EYE; edge[2][1] = LOGO_EYE + 2;
    *ax = side / 2;
    *s = side == 4 || (side & 1) ? -1 : 1;
    *c = side == 4 ? edge[2][1] : edge[*ax][side & 1];
    low[0] = edge[(*ax + 1) % 3][0]; high[0] = edge[(*ax + 1) % 3][1];
    low[1] = edge[(*ax + 2) % 3][0]; high[1] = edge[(*ax + 2) % 3][1];
}

/* What is left of a flat shape where a*x + b*y <= c: its corners, none if
 * fewer than three are left. */
static int logo_cut(double (*p)[2], int n, int most, double a, double b, double c)
{
    double q[LOGO_SHADE_MOST][2], d[LOGO_SHADE_MOST], t;
    int i, j, m;
    for (i = m = 0; i < n; ++i) {
        d[i] = a * p[i][0] + b * p[i][1] - c;
        if (d[i] <= 0) ++m;
    }
    /* Most often all of it is left, or none. */
    if (m == n) return n;
    if (!m) return 0;
    for (i = m = 0; i < n; ++i) {
        j = i + 1 < n ? i + 1 : 0;
        if (d[i] <= 0 && m < most) { q[m][0] = p[i][0]; q[m++][1] = p[i][1]; }
        if ((d[i] <= 0) != (d[j] <= 0) && m < most) {
            t = d[i] / (d[i] - d[j]);
            q[m][0] = p[i][0] + t * (p[j][0] - p[i][0]);
            q[m++][1] = p[i][1] + t * (p[j][1] - p[i][1]);
        }
    }
    if (m < 3) return 0;
    memcpy(p, q, (size_t)m * sizeof(*q));
    return m;
}

/* A flat shape in two: what of it has a*x + b*y <= c, and the rest. Either
 * may come to nothing. */
static void logo_split(double (*p)[2], int n, const double *edge, double (*in)[2], int *in_count,
                       double (*out)[2], int *out_count)
{
    double d[LOGO_SHADE_PATCH], t, x, y;
    int i, j, a = 0, b = 0;
    for (i = 0; i < n; ++i) d[i] = edge[0] * p[i][0] + edge[1] * p[i][1] - edge[2];
    for (i = 0; i < n; ++i) {
        j = i + 1 < n ? i + 1 : 0;
        if (d[i] <= 0) { if (a < LOGO_SHADE_PATCH) { in[a][0] = p[i][0]; in[a++][1] = p[i][1]; } }
        else if (b < LOGO_SHADE_PATCH) { out[b][0] = p[i][0]; out[b++][1] = p[i][1]; }
        if ((d[i] <= 0) != (d[j] <= 0)) {
            t = d[i] / (d[i] - d[j]);
            x = p[i][0] + t * (p[j][0] - p[i][0]); y = p[i][1] + t * (p[j][1] - p[i][1]);
            if (a < LOGO_SHADE_PATCH) { in[a][0] = x; in[a++][1] = y; }
            if (b < LOGO_SHADE_PATCH) { out[b][0] = x; out[b++][1] = y; }
        }
    }
    *in_count = a < 3 ? 0 : a;
    *out_count = b < 3 ? 0 : b;
}

/* The corners of the smallest shape with no dents that holds all of p, in
 * order round it. */
static int logo_hull(double (*p)[2], int n)
{
    double q[LOGO_SHADE_ROUND + 1][2], t[2];
    int i, j, m, low, pass;
    for (i = 1; i < n; ++i) {                /* left to right, and up */
        t[0] = p[i][0]; t[1] = p[i][1];
        for (j = i; j > 0 && (p[j - 1][0] > t[0] || (p[j - 1][0] == t[0] && p[j - 1][1] > t[1])); --j) {
            p[j][0] = p[j - 1][0]; p[j][1] = p[j - 1][1];
        }
        p[j][0] = t[0]; p[j][1] = t[1];
    }
    /* Along the bottom, then back along the top, dropping every corner
     * that would turn the wrong way. */
    for (pass = m = 0, low = 2; pass < 2; ++pass, low = m + 1)
        for (i = pass ? n - 2 : 0; pass ? i >= 0 : i < n; i += pass ? -1 : 1) {
            while (m >= low && (q[m - 1][0] - q[m - 2][0]) * (p[i][1] - q[m - 2][1]) -
                               (q[m - 1][1] - q[m - 2][1]) * (p[i][0] - q[m - 2][0]) <= 1e-12) --m;
            q[m][0] = p[i][0]; q[m++][1] = p[i][1];
        }
    if (--m < 3) return 0;                   /* the last is the first again */
    memcpy(p, q, (size_t)m * sizeof(*q));
    return m;
}

/* Where a light throws an outline on a wall, cut to the wall. */
static int logo_cast(int side, const double *from, int far, double (*loop)[3], int n, double (*at)[2])
{
    double c, s, low[2], high[2], lit, d0, d1, t, q[3];
    int ax, u, v, i, j, k, m, cut;
    logo_side(side, &ax, &c, &s, low, high);
    u = (ax + 1) % 3; v = (ax + 2) % 3;
    /* What is wholly beyond a wall throws nothing on it. */
    for (i = 0; i < n && s * (loop[i][ax] - c) <= 0; ++i) {}
    if (i == n) return 0;
    if (far) {
        lit = -s * from[ax];                 /* how squarely it shines on the wall */
        if (lit < .05) return 0;
        for (i = 0; i < n; ++i) {
            t = s * (loop[i][ax] - c) / lit;
            at[i][0] = loop[i][u] + t * from[u]; at[i][1] = loop[i][v] + t * from[v];
        }
        m = n;
    } else {
        lit = s * (from[ax] - c);            /* how far the lamp is from the wall */
        if (lit < .01) return 0;
        /* Only what is nearer the wall than the lamp shades it: as a thing
         * comes level with the lamp its shadow runs off along the wall. */
        for (i = m = 0; i < n; ++i) {
            j = (i + 1) % n;
            d0 = s * (loop[i][ax] - c) - .97 * lit; d1 = s * (loop[j][ax] - c) - .97 * lit;
            for (cut = 0; cut < 2; ++cut) {
                if (cut ? (d0 <= 0) == (d1 <= 0) : d0 > 0) continue;
                t = cut ? d0 / (d0 - d1) : 0;
                for (k = 0; k < 3; ++k) q[k] = loop[i][k] + t * (loop[j][k] - loop[i][k]);
                t = lit / (lit - s * (q[ax] - c));
                if (m < LOGO_SHADE_ROUND - 4) {
                    at[m][0] = from[u] + t * (q[u] - from[u]); at[m++][1] = from[v] + t * (q[v] - from[v]);
                }
            }
        }
        /* Seen from near by, the points found are not all on the edge. */
        if (m < 3 || !(m = logo_hull(at, m))) return 0;
    }
    for (k = 0; k < 2 && m; ++k) {
        m = logo_cut(at, m, LOGO_SHADE_ROUND, k ? 0 : 1, k ? 1 : 0, high[k]);
        if (m) m = logo_cut(at, m, LOGO_SHADE_ROUND, k ? 0 : -1, k ? -1 : 0, -low[k]);
    }
    return m;
}

void xb_logo_shadows(xb_logo *logo)
{
    double loop[LOGO_SHADE_ROUND][3], from[3], len, turn, c, s, low[2], high[2], x0, x1, y0, y1;
    logo_shade *made, *on[5 * LOGO_LIGHTS];
    static logo_patch patch[LOGO_SHADE_PATCHES];
    logo_patch rest;
    logo_shade_found *t;
    xb_logo_corner *o;
    unsigned int dark, bit[5 * LOGO_LIGHTS];
    int light, body, side, ax, i, j, k, e, n, in, split, first, was, count, any, found, on_count;
    int cells = 3 * logo_fine, start[(1 << LOGO_LIGHTS) + 1], wall_ax[5];
    xb_logo_corner wall[5];
    double kept[LOGO_SHADE_PATCH][2];
    const double *cross[LOGO_SHADE_ROUND];
    int crossing;
    if (!logo) return;
    logo->shade_count = logo_shade_count = 0;
    logo->shade_corners = logo_shade_corners;
    if (logo_clock < 0) return;
    /* Each light's own shadows: of everything in its way, on every wall. */
    for (light = 0; light < LOGO_LIGHTS; ++light) {
        logo_shade_made[light] = 0;
        from[0] = logo->daylight_heading.x; from[1] = logo->daylight_heading.y;
        from[2] = logo->daylight_heading.z;
        len = sqrt(logo_dot(from, from));
        if (light) logo_lamp(light - 1, from);
        else for (k = 0; k < 3; ++k) from[k] /= len;
        for (body = 0; body <= LOGO_SOLIDS; ++body) {
            if (body == light - 1) continue;         /* a lamp is inside its own solid */
            n = logo_outline(body, from, !light, loop, light ? LOGO_LAMP_POINTS : LOGO_SHADE_POINTS);
            for (side = 0; n && side < 5; ++side) {
                made = &logo_shades[light][logo_shade_made[light]];
                made->n = logo_cast(side, from, !light, loop, n, made->at);
                if (!made->n) continue;
                made->wall = side;
                for (k = 0; k < 2; ++k) {
                    made->low[k] = made->high[k] = made->at[0][k];
                    for (i = 1; i < made->n; ++i) {
                        if (made->at[i][k] < made->low[k]) made->low[k] = made->at[i][k];
                        if (made->at[i][k] > made->high[k]) made->high[k] = made->at[i][k];
                    }
                }
                /* Inside it is to one hand of each of its edges: which
                 * hand, by the way its corners go round. */
                turn = 0;
                for (i = 0; i < made->n; ++i) {
                    k = i + 1 < made->n ? i + 1 : 0;
                    turn += made->at[i][0] * made->at[k][1] - made->at[k][0] * made->at[i][1];
                }
                turn = turn < 0 ? -1 : 1;
                for (i = 0; i < made->n; ++i) {
                    k = i + 1 < made->n ? i + 1 : 0;
                    made->edge[i][0] = turn * (made->at[k][1] - made->at[i][1]);
                    made->edge[i][1] = -turn * (made->at[k][0] - made->at[i][0]);
                    made->edge[i][2] = made->edge[i][0] * made->at[i][0] + made->edge[i][1] * made->at[i][1];
                }
                ++logo_shade_made[light];
            }
        }
    }
    /* Each wall is divided into the squares XGL lights it by. A square
     * any shadow touches is cut into patches, each out of exactly the
     * lights that do not reach it: a shadow cuts every patch it crosses
     * in two, the part in it and the part out of it. All of such a square
     * is drawn again, lit patches too, so that XGL lights both sides of a
     * shadow's edge at the same places and they differ only by the lights
     * that are off. */
    found = 0;
    for (side = 0; side < 5; ++side) {
        logo_side(side, &ax, &c, &s, low, high);
        for (light = on_count = 0; light < LOGO_LIGHTS; ++light)
            for (j = 0; j < logo_shade_made[light]; ++j)
                if (logo_shades[light][j].wall == side) {
                    on[on_count] = &logo_shades[light][j];
                    bit[on_count++] = 1u << light;
                }
        for (i = 0; on_count && i < cells * cells; ++i) {
            x0 = low[0] + (i % cells) * (high[0] - low[0]) / cells; x1 = x0 + (high[0] - low[0]) / cells;
            y0 = low[1] + (i / cells) * (high[1] - low[1]) / cells; y1 = y0 + (high[1] - low[1]) / cells;
            patch[0].dark = 0; patch[0].n = 4;
            patch[0].at[0][0] = x0; patch[0].at[0][1] = y0; patch[0].at[1][0] = x1; patch[0].at[1][1] = y0;
            patch[0].at[2][0] = x1; patch[0].at[2][1] = y1; patch[0].at[3][0] = x0; patch[0].at[3][1] = y1;
            count = 1; any = 0;
            for (j = 0; j < on_count; ++j) {
                made = on[j];
                if (made->low[0] >= x1 || made->high[0] <= x0 || made->low[1] >= y1 || made->high[1] <= y0) continue;
                /* The square as a whole first: most are all in a shadow
                 * or all out of it, and of the rest only a few of the
                 * shadow's edges cross the square. */
                for (e = 0, crossing = 0; e < made->n && crossing >= 0; ++e) {
                    in = (made->edge[e][0] * x0 + made->edge[e][1] * y0 <= made->edge[e][2]) +
                         (made->edge[e][0] * x1 + made->edge[e][1] * y0 <= made->edge[e][2]) +
                         (made->edge[e][0] * x1 + made->edge[e][1] * y1 <= made->edge[e][2]) +
                         (made->edge[e][0] * x0 + made->edge[e][1] * y1 <= made->edge[e][2]);
                    if (!in) crossing = -1;
                    else if (in < 4) cross[crossing++] = made->edge[e];
                }
                if (crossing < 0) continue;
                if (!crossing) {
                    for (k = 0; k < count; ++k) patch[k].dark |= bit[j];
                    any = 1;
                    continue;
                }
                for (k = 0, was = count; k < was; ++k) {
                    if (patch[k].dark & bit[j]) continue;        /* already out of this light */
                    /* All of it to the far side of one edge: untouched.
                     * All of it to the near side of every edge: in shadow. */
                    for (e = 0, split = 0; e < crossing && split >= 0; ++e) {
                        for (n = 0, in = 0; n < patch[k].n && (split < 1 || !in); ++n)
                            if (cross[e][0] * patch[k].at[n][0] + cross[e][1] * patch[k].at[n][1] <= cross[e][2]) ++in;
                        if (!in) split = -1;
                        else if (in < n) split = 1;
                    }
                    if (split < 0) continue;
                    if (!split) { patch[k].dark |= bit[j]; any = 1; continue; }
                    /* Edge by edge, what is beyond it is cut off as a patch
                     * of its own; what is left at the end is in shadow. */
                    rest.dark = patch[k].dark; rest.n = patch[k].n;
                    memcpy(rest.at, patch[k].at, (size_t)rest.n * sizeof(*rest.at));
                    for (e = 0, first = count; e < crossing && rest.n && count < LOGO_SHADE_PATCHES; ++e) {
                        logo_split(rest.at, rest.n, cross[e], kept, &rest.n, patch[count].at, &patch[count].n);
                        memcpy(rest.at, kept, (size_t)rest.n * sizeof(*kept));
                        if (patch[count].n) patch[count++].dark = rest.dark;
                    }
                    if (!rest.n) count = first;                  /* none of it was in shadow after all */
                    else {
                        if (e == crossing) { rest.dark |= bit[j]; any = 1; }
                        patch[k].dark = rest.dark; patch[k].n = rest.n;
                        memcpy(patch[k].at, rest.at, (size_t)rest.n * sizeof(*rest.at));
                    }
                }
            }
            for (k = 0; any && k < count; ++k)
                for (n = 1; n + 1 < patch[k].n && found < XB_LOGO_SHADE_TRIANGLES; ++n) {
                    turn = (patch[k].at[n][0] - patch[k].at[0][0]) * (patch[k].at[n + 1][1] - patch[k].at[0][1]) -
                           (patch[k].at[n][1] - patch[k].at[0][1]) * (patch[k].at[n + 1][0] - patch[k].at[0][0]);
                    if (fabs(turn) < 1e-10) continue;
                    /* Round the way that XGL's own normal for it is the wall's. */
                    e = turn * s < 0;
                    t = &logo_shade_founds[found++];
                    t->wall = (unsigned char)side; t->dark = (unsigned char)patch[k].dark;
                    t->at[0][0] = (float)patch[k].at[0][0]; t->at[0][1] = (float)patch[k].at[0][1];
                    t->at[1][0] = (float)patch[k].at[n + e][0]; t->at[1][1] = (float)patch[k].at[n + e][1];
                    t->at[2][0] = (float)patch[k].at[n + 1 - e][0]; t->at[2][1] = (float)patch[k].at[n + 1 - e][1];
                }
        }
    }
    /* Gathered by which lights they are out of, for XGL to be given each
     * set of lights once. */
    memset(start, 0, sizeof(start));
    for (i = 0; i < found; ++i) ++start[logo_shade_founds[i].dark + 1];
    for (dark = 0; dark < 1u << LOGO_LIGHTS; ++dark) {
        if (start[dark + 1]) {
            logo->shades[logo->shade_count].first = start[dark];
            logo->shades[logo->shade_count].triangles = start[dark + 1];
            logo->shades[logo->shade_count++].dark = dark;
        }
        start[dark + 1] += start[dark];
    }
    for (side = 0; side < 5; ++side) {
        logo_side(side, &wall_ax[side], &c, &s, low, high);
        memset(&wall[side], 0, sizeof(wall[side]));
        (&wall[side].x)[wall_ax[side]] = (float)(c + s * LOGO_SHADE_LIFT);
        (&wall[side].nx)[wall_ax[side]] = (float)s;
        wall[side].r = logo_color[0][0]; wall[side].g = logo_color[0][1]; wall[side].b = logo_color[0][2];
    }
    for (i = 0; i < found; ++i) {
        t = &logo_shade_founds[i];
        o = &logo_shade_corners[3 * start[t->dark]++];
        ax = wall_ax[t->wall];
        for (k = 0; k < 3; ++k, ++o) {
            *o = wall[t->wall];
            (&o->x)[ax == 2 ? 0 : ax + 1] = t->at[k][0]; (&o->x)[ax ? ax - 1 : 2] = t->at[k][1];
        }
    }
    logo_shade_count = 3 * found;
}

int xb_logo_build(xb_logo *logo, int width, int height, int detail)
{
    const float *gloss;
    double near, far;
    int i, k;
    if (!logo || width < 1 || height < 1) return 0;
    if (detail < 1) detail = 1;
    if (detail > 3) detail = 3;
    logo_fine = detail;
    logo_room[0] = width > height ? (float)width / height : 1;
    logo_room[1] = height > width ? (float)height / width : 1;
    memset(logo, 0, sizeof(*logo));
    logo_count = logo_sheet_count = logo_full = 0;
    for (i = 0; i < XB_LOGO_PARTS; ++i) {
        logo->parts[i].first = logo_count / 3;
        if (i == 0) logo_walls(detail);
        else if (i == 1) {
            /* The logo is always made: it says how thick its slab is, and
             * a board in its place is made over it. */
            logo_sun(detail);
            if (logo_model) {
                logo_count = logo->parts[1].first * 3;
                logo_card(logo_model - 1, detail);
            }
        } else logo_solid(i - 2, detail);
        logo->parts[i].triangles = logo_count / 3 - logo->parts[i].first;
        gloss = i == 1 && logo_model ? logo_card_gloss : logo_gloss[i];
        logo->parts[i].shine = gloss[0];
        logo->parts[i].power = gloss[1];
        logo->parts[i].glow = gloss[2];
        logo->parts[i].matte = gloss[3];
        logo->parts[i].sheen.r = i == 1 && !logo_model ? logo_steel[0] : 1;
        logo->parts[i].sheen.g = i == 1 && !logo_model ? logo_steel[1] : 1;
        logo->parts[i].sheen.b = i == 1 && !logo_model ? logo_steel[2] : 1;
        logo->parts[i].bright = 1;
        logo->parts[i].flash.r = logo->parts[i].flash.g = logo->parts[i].flash.b = 0;
        logo->parts[i].flashing = 0;
        for (k = 0; k < 4; ++k) logo->parts[i].place[k][k] = 1;
        if (i == 1) {
            logo->metal = logo->parts[1];
            logo->metal.triangles = !logo_model ? 0 :
                                    logo_metal(logo->parts[1].first, logo->parts[1].triangles);
            logo->parts[1].triangles -= logo->metal.triangles;
            logo->metal.first = logo->parts[1].first + logo->parts[1].triangles;
            logo->metal.shine = logo_metal_gloss[0]; logo->metal.power = logo_metal_gloss[1];
            logo->metal.glow = logo_metal_gloss[2]; logo->metal.matte = logo_metal_gloss[3];
            logo->metal.sheen.r = logo->metal.sheen.g = logo->metal.sheen.b = 1;
        }
        if (i >= 2) {
            logo->parts[i].lamp.r = logo_lamp_color[i - 2][0];
            logo->parts[i].lamp.g = logo_lamp_color[i - 2][1];
            logo->parts[i].lamp.b = logo_lamp_color[i - 2][2];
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
    logo->ambient = .50f;
    /* One white light over the right shoulder, and the solids' own. */
    logo->daylight.r = .525f; logo->daylight.g = .51f; logo->daylight.b = .47f;
    logo->daylight_heading.x = -.421f; logo->daylight_heading.y = .361f;
    logo->daylight_heading.z = .832f;
    logo->fade[0] = .36f; logo->fade[1] = 1.77f;
    logo->lamp_shade = .5f;
    /* Everything goes on from where it is: a wall that has moved inside a
     * solid brings it in at its next step, and what has come into the
     * logo's place sends off a solid in its way. */
    if (logo_clock >= 0 && logo_model != logo_built) logo_oust();
    logo_built = logo_model;
    xb_logo_move(logo, logo_clock < 0 ? 0 : logo_clock);
    return 1;
}
