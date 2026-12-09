/* Portable tests of the opening picture: what it is made of, and how it
 * moves. Never draws and never measures XGL. GPL-2.0-or-later; see COPYING.
 * The picture's source is included, not linked, so that a test can say how
 * the motion starts and look at what moves.
 */
#include "../xglbench_logo.c"
#include <stdio.h>
#include <stdlib.h>

static int failures;

static void check(int ok, const char *what)
{
    if (ok) return;
    fprintf(stderr, "logo test failed: %s\n", what);
    ++failures;
}

static double length(const float *v)
{
    return sqrt((double)v[0] * v[0] + (double)v[1] * v[1] + (double)v[2] * v[2]);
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
    double n, w, h, x, y;
    int i, k, sum, unit, colored, inside;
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
        sum += logo.parts[i].triangles;
    }
    check(sum == logo.triangles, "its parts are all of it");
    check(logo.clear == 0, "nothing shows through a solid unless the caller says");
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
    check(fabs(logo.view[0][0] * w - logo.view[1][1] * h) < 1e-4, "the picture is not stretched");
    for (k = 0; k < 3; ++k)
        check(fabs(logo.parts[2].place[3][k] - (k == 2 ? LOGO_EYE : 0) - logo_start[0][k]) < 1e-5,
              "before it moves, a solid is where the picture has it");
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

int main(void)
{
    static xb_logo logo, other;
    logo_body before[LOGO_SOLIDS + 1], *a;
    xb_logo_hit hits[16];
    int met[4], bad, told;
    float n[3], top, speed, sway, at[3];
    double apart, t, far;
    int count[4], i, k, moved;

    made(512, 512, 1, &count[1]);
    made(512, 512, 2, &count[2]);
    made(512, 512, 3, &count[3]);
    check(count[1] < count[2] && count[2] < count[3], "more detail is more triangles");
    check(count[1] < 1500, "the least detail is light enough for an SX");
    made(640, 480, 2, &count[0]);
    check(count[0] == count[2], "the window's shape does not change the count");
    made(480, 640, 2, &count[0]);
    made(1152, 900, 2, &count[0]);
    check(!xb_logo_build(&logo, 0, 480, 2) && !xb_logo_build(NULL, 640, 480, 2), "nonsense is refused");

    /* How it starts is by chance, and the same chance gives the same start. */
    run(&logo, 0, 1, 11);
    memcpy(before, logo_bodies, sizeof(before));
    run(&other, 0, 1, 11);
    check(!memcmp(before, logo_bodies, sizeof(before)), "one seed, one start");
    run(&other, 0, 1, 12);
    check(memcmp(before, logo_bodies, sizeof(before)) != 0, "another seed, another start");
    for (i = 0; i <= LOGO_SOLIDS; ++i) {
        a = &logo_bodies[i];
        speed = (float)length(a->v);
        check(fabs(speed - (i < LOGO_SOLIDS ? LOGO_PACE : LOGO_FLOAT)) < 1e-4, "each sets off at its slow pace");
        check(length(a->turn) > 0 && length(a->turn) < 2 * LOGO_SPIN, "each turns, and slowly");
    }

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
    check(far < .03, "76 pictures a second and 8 show the same motion");
    moved = 0;
    for (i = 0; i < LOGO_SOLIDS; ++i)
        if (fabs(logo.parts[2 + i].place[3][0] - logo_start[i][0]) > .02 ||
            fabs(logo.parts[2 + i].place[3][1] - logo_start[i][1]) > .02 ||
            fabs(logo.parts[2 + i].place[3][2] - LOGO_EYE - logo_start[i][2]) > .02) ++moved;
    check(moved == LOGO_SOLIDS, "two seconds are enough to see every solid move");
    check(memcmp(logo.parts[1].place, logo.parts[0].place, sizeof(logo.parts[0].place)) != 0,
          "the logo floats: it has a place of its own");

    /* A wall only turns a solid back; another solid sends it off faster,
     * and never faster than the most it may have. */
    memset(before, 0, sizeof(before));
    before[0].v[0] = -LOGO_PACE; n[0] = 1; n[1] = n[2] = 0;
    logo_bounce(&before[0], n, 0);
    check(before[0].v[0] == LOGO_PACE, "a wall gives back the speed it met");
    before[0].v[0] = -LOGO_PACE;
    logo_bounce(&before[0], n, 1);
    check(fabs(before[0].v[0] - LOGO_PACE * LOGO_KICK) < 1e-5, "another solid gives more");
    before[0].v[0] = -LOGO_FASTEST;
    logo_bounce(&before[0], n, 1);
    check(before[0].v[0] <= LOGO_FASTEST * 1.0001f, "and no more than the most");

    /* Ten minutes: everything stays in the room, slow, and the right way up;
     * a speed gained tapers off; the logo is the slowest thing there. */
    logo_seed = 3; logo_clock = -1;
    xb_logo_build(&logo, 640, 480, 1);
    top = sway = 0;
    moved = 0;
    for (k = 0; k < 3; ++k) at[k] = logo_bodies[LOGO_SOLIDS].p[k];
    apart = far = 0;
    memset(met, 0, sizeof(met));
    bad = 0;
    for (t = .05; t < 600; t += .05) {
        xb_logo_move(&logo, t);
        /* What met while it moved: which two, how fast and where. */
        told = xb_logo_hits(hits, 16);
        for (i = 0; i < told; ++i) {
            if (hits[i].a < 0 || hits[i].a > XB_LOGO_SIGN || hits[i].b <= hits[i].a) bad = 1;
            if (hits[i].b < 0 || hits[i].b > XB_LOGO_WALL || hits[i].a == hits[i].b) bad = 1;
            if (!(hits[i].speed > 0) || hits[i].speed > 2 * LOGO_FASTEST * 1.01f) bad = 2;
            if (fabs(hits[i].x) > 4.0 / 3 + 1e-3 || fabs(hits[i].y) > 1.001 ||
                hits[i].z < LOGO_EYE - 1e-3 || hits[i].z > LOGO_EYE + 2.001) bad = 3;
            ++met[hits[i].a == XB_LOGO_SIGN ? 3 : hits[i].b == XB_LOGO_WALL ? 0 : hits[i].b == XB_LOGO_SIGN ? 1 : 2];
        }
        if (xb_logo_hits(hits, 16)) bad = 4;
        for (i = 0; i <= LOGO_SOLIDS; ++i) {
            a = &logo_bodies[i];
            speed = (float)length(a->v);
            if (i < LOGO_SOLIDS) {
                if (speed > top) top = speed;
                apart += speed; ++moved;
                if (fabs(a->p[0]) > 4.0 / 3 || fabs(a->p[1]) > 1 ||
                    a->p[2] < LOGO_EYE || a->p[2] > LOGO_EYE + 2) far = 1;
            } else {
                if (speed > LOGO_PACE * 1.5f) far = 2;
                for (k = 0; k < 3; ++k) {
                    if (fabs(a->angle[k] - logo_lie[k]) > sway) sway = (float)fabs(a->angle[k] - logo_lie[k]);
                    if (fabs(a->p[k] - at[k]) > .05) at[k] = 99;
                }
            }
        }
    }
    check(far == 0, far == 1 ? "a solid left the room" : "the logo was sent flying");
    check(bad == 0, bad == 1 ? "a meeting names what cannot meet" : bad == 2 ? "a meeting has no speed, or too much" :
                    bad == 3 ? "a meeting is outside the room" : "meetings told once were told again");
    check(met[0] > 50 && met[1] > 10 && met[2] > 10 && met[3] > 0,
          "solids meet walls, the logo and one another, and the logo meets a wall");
    check(met[0] + met[1] + met[2] + met[3] < 6000, "and not at every step");
    check(top <= LOGO_FASTEST * 1.0001f, "no solid goes faster than the most");
    check(apart / moved > LOGO_PACE * .8 && apart / moved < LOGO_PACE * 1.5, "the solids keep near their slow pace");
    check(sway > .03 && sway < .35, "the logo sways, and never turns its back");
    check(at[0] == 99 && at[1] == 99 && at[2] == 99, "the logo drifts every way in a wide room");
    for (i = 0; i < XB_LOGO_PARTS; ++i) check(rigid(logo.parts[i].place), "a part is still placed without stretching");

    /* A window that changes shape goes on from where the motion was. */
    memcpy(before, logo_bodies, sizeof(before));
    xb_logo_build(&logo, 480, 640, 1);
    apart = 0;
    for (i = 0; i <= LOGO_SOLIDS; ++i)
        for (k = 0; k < 3; ++k)
            if (fabs(before[i].p[k] - logo_bodies[i].p[k]) > apart) apart = fabs(before[i].p[k] - logo_bodies[i].p[k]);
    check(apart < 1e-6 && logo_clock > 599, "a new shape of window does not start the motion again");
    /* Time that goes back starts it again; a long pause is not caught up. */
    xb_logo_move(&logo, 0);
    check(logo_clock == 0 && fabs(logo_bodies[0].p[0] - logo_start[0][0]) < 1e-6, "an earlier time starts again");
    check(xb_logo_hits(hits, 16) == 0 && xb_logo_hits(NULL, 0) == 0, "and nothing has met yet");
    xb_logo_move(&logo, 500);
    check(fabs(logo_bodies[0].p[0] - logo_start[0][0]) < LOGO_FASTEST * 1.01, "a long pause is one second of motion");

    if (failures) return 1;
    printf("logo tests passed\n");
    return 0;
}
