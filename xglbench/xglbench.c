/* XGLQuake standalone benchmark. GPL-2.0-or-later; see COPYING. */
#include "xglbench.h"
#include <errno.h>
#include <limits.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <sys/utsname.h>
#include <fcntl.h>
#include <unistd.h>

#define XB_MAX_CASES 288
#define XB_TARGET_FRAME_SECONDS (1.0 / 15.0)
/* A case whose single frame takes longer than this is abandoned: it is not
 * interactive, and repeating it only spends the device's and the run's time. */
#define XB_SLOW_FRAME_SECONDS 1.0
#if XB_MAX_RESULTS < 2 * XB_MAX_CASES
#error Result capacity must cover both default resolutions
#endif
static int xb_quit;
static int xb_budget_reached;
static double xb_deadline;
/* -summary: the report goes nowhere and the progress lines are not shown. */
static int xb_summary_only;
/* How fast the opening picture was drawn: a result beside the cases', not
 * one of them. */
static xb_result xb_logo_result;

static const char *profile_name(enum xb_profile profile)
{
    static const char *names[] = {"quick", "medium", "long", "extralong"};
    return names[profile];
}

static double profile_budget(const xb_options *o)
{
    static const double budgets[] = {60, 180, 420, 2700};
    return budgets[o->profile];
}

int xb_cancel_requested(void)
{
    return xb_budget_reached || xb_watchdog_expired();
}

/* Stop new work at completed phase boundaries. The independent watchdog
 * forces process exit after the grace period if an XGL call never returns. */
static int budget_expired(void)
{
    if (xb_watchdog_expired() || (xb_deadline > 0 && xb_now() >= xb_deadline))
        xb_budget_reached = 1;
    return xb_budget_reached;
}

static void usage(FILE *f)
{
#ifdef XB_DEMO
    fprintf(f,
        "cgsixdemo (xglbench %s) - the picture a Sun GX board was known by, drawn,\n"
        "lit and moved by XGL; the same as xglbench -demo\n"
        "Usage: cgsixdemo [options]\n"
        "  -noanimate         A still picture\n"
        "  -nosound           No sound: glass, metal and wood as they meet, made by FM\n"
        "                     synthesis and played through /dev/audio (or AUDIODEV)\n"
        "  -fps               Pictures a second, in a corner, in XGL stroke text\n"
        "  -detail N          1 coarse, 2 or 3 fine (default: by the XGL device)\n"
        "  -trans             The four solids seen through, 75%% opaque, blended by XGL:\n"
        "  -notrans           the default on a Creator3D or an Elite3D; or not, anywhere\n"
        "  -shadows           Shadows on the walls from every light: the processor finds\n"
        "                     their edges, XGL lights them\n"
        "  -winsize W H       Window size (default 512 512, or a smaller square if\n"
        "                     the display has no room); the window can be resized\n"
        "  -display DISPLAY   X display (default DISPLAY environment variable)\n"
        "  -allow-fallback    Permit non-DGA/software/single-buffer devices\n"
        "  -help              Show this help\n"
        "Escape or closing the window stops it.\n", xb_version);
    return;
#endif
    fprintf(f,
        "xglbench %s - native Sun XGL geometry and lighting benchmark\n"
        "Usage: xglbench [options]\n"
        "  -quick             Default: a board's key numbers, about 1 minute, 320x240\n"
        "  -medium            The rest of the board questions at 320x240, about 3 minutes\n"
        "  -long              The medium cases at both sizes, about 7 minutes\n"
        "  -extralong         Full suite at both sizes; 45-minute maximum\n"
        "  -winsize W H       Run only this drawable size\n"
        "  -seconds S         Minimum elapsed time per trial (profile default)\n"
        "  -warmup S          Warm-up per case, outside measurements\n"
        "  -repeats N         Repeated trials, 1..31 (profile default)\n"
        "  -rest S            Minimum rest in seconds, 1 or more (always also >= 2x\n"
        "                     active time); for less, -norest and its question\n"
        "  -norest            No rest between cases, after a y/N question; the profile\n"
        "                     is otherwise as it is\n", xb_version);
    fprintf(f, "  -sim-fps N         Simulated FPS for 10 Hz lightstyles, 1..240 (default 15)\n");
    fprintf(f, "  -queue N           Streaming window, 1..8 work items (default 2)\n");
    fprintf(f,
        "  -triangles N       Base count, positive even number <=16384 (default 512)\n"
        "  -csv PATH          Write machine-readable per-trial and summary results\n"
        "  -summary           Print only the summary sheet (a -csv file is still complete)\n"
        "  -test TEXT[,TEXT]  Select names containing any TEXT from the complete registry\n"
        "  -display DISPLAY   X display (default DISPLAY environment variable)\n"
        "  -allow-fallback    Permit non-DGA/software/single-buffer investigation\n"
        "  -no-error-detection  Leave XGL's argument checking off, to time what it costs\n");
    fprintf(f,
        "  -nologo            No opening picture (it moves for 5 seconds, the same way\n"
        "                     every run, and is timed as logo/animated)\n"
        "  -noanimate         The opening picture kept still for 3 seconds (logo/still);\n"
        "                     -animate, the default, undoes it\n"
        "  -sound             The moving picture's sound too, which the processor makes:\n"
        "                     the time is then not the picture's alone\n"
        "  -detail N          How finely it is made: 1 coarse, 2 or 3 (default: by device)\n"
        "  -trans, -notrans   Its four solids seen through, 75%% opaque, or not\n"
        "                     (default: only on a Creator3D or an Elite3D)\n"
        "  -shadows           Shadows on its walls from every light: the processor finds\n"
        "                     their edges, XGL lights them. More work: its own result\n"
        "  -demo              Only the picture, moving, in a 512x512 window, until Escape:\n"
        "                     no tests. With it, -noanimate keeps it still, -nosound keeps\n"
        "                     it quiet and -fps shows pictures a second in XGL text.\n"
        "                     \"gmake demo\" builds it alone as cgsixdemo\n"
        "  -list              List selected cases without opening XGL\n"
        "  -help              Show this help\n"
        "Choose one profile. Explicit timing/repeat/rest options override its\n"
        "defaults regardless of argument order; the profile time limit still applies.\n"
        "Rests are outside measurements. A watchdog forces exit after 10 seconds\n"
        "of shutdown grace if a rendering call or cleanup does not return.\n"
        "Escape or closing the window stops the run. Keep the window unobscured.\n");
}

static int parse_long(const char *s, long lo, long hi, int *result)
{
    char *end;
    long value;
    if (!s || !*s) return 0;
    errno = 0;
    value = strtol(s, &end, 10);
    if (errno || *end || value < lo || value > hi) return 0;
    *result = (int)value;
    return 1;
}

static int parse_double(const char *s, double lo, double hi, double *result)
{
    char *end;
    double value;
    if (!s || !*s) return 0;
    errno = 0;
    value = strtod(s, &end);
    if (errno || *end || !(value >= lo && value <= hi)) return 0;
    *result = value;
    return 1;
}

static int options(int argc, char **argv, xb_options *o)
{
    int i, profile_seen;
    enum xb_profile profile;
    static const double seconds[] = {.2, .25, .4, .5};
    static const double warmup[] = {.02, .03, .05, .1};
    static const double rest[] = {1.5, 2.5, 3, 2};
    static const int repeats[] = {1, 2, 2, 3};
    memset(o, 0, sizeof(*o));
    o->width = 320; o->height = 240;
    o->seconds = o->warmup = o->rest = -1;
    o->profile = XB_QUICK;
    o->base_triangles = 512;
    o->queue = 2; o->sim_fps = 15;
#ifdef XB_DEMO
    o->demo = 1;
#endif
    profile_seen = 0;
    for (i = 1; i < argc; ++i) {
        if (!strcmp(argv[i], "-help") || !strcmp(argv[i], "--help")) {
            usage(stdout); return 2;
        } else if (!strcmp(argv[i], "-quick") || !strcmp(argv[i], "-medium") ||
                   !strcmp(argv[i], "-long") || !strcmp(argv[i], "-extralong")) {
            profile = !strcmp(argv[i], "-quick") ? XB_QUICK :
                      !strcmp(argv[i], "-medium") ? XB_MEDIUM :
                      !strcmp(argv[i], "-long") ? XB_LONG : XB_EXTRALONG;
            if (profile_seen && o->profile != profile) {
                fprintf(stderr, "Choose only one run profile.\n"); return 0;
            }
            o->profile = profile; profile_seen = 1;
        } else if (!strcmp(argv[i], "-norest")) {
            o->norest = 1;
        } else if (!strcmp(argv[i], "-nologo")) {
            o->nologo = 1;
        } else if (!strcmp(argv[i], "-animate")) {
            o->animate = 1; o->noanimate = 0;
        } else if (!strcmp(argv[i], "-noanimate")) {
            o->noanimate = 1; o->animate = 0;
        } else if (!strcmp(argv[i], "-trans")) {
            o->trans = 1; o->notrans = 0;
        } else if (!strcmp(argv[i], "-notrans")) {
            o->notrans = 1; o->trans = 0;
        } else if (!strcmp(argv[i], "-sound")) {
            o->sound = 1;
        } else if (!strcmp(argv[i], "-nosound")) {
            o->nosound = 1;
        } else if (!strcmp(argv[i], "-demo")) {
            o->demo = 1;
        } else if (!strcmp(argv[i], "-shadows")) {
            o->shadows = 1;
        } else if (!strcmp(argv[i], "-fps")) {
            o->fps = 1;
        } else if (!strcmp(argv[i], "-detail")) {
            if (++i >= argc || !parse_long(argv[i], 1, 3, &o->detail)) goto invalid;
        } else if (!strcmp(argv[i], "-summary")) {
            o->summary_only = 1;
        } else if (!strcmp(argv[i], "-list")) {
            o->list_only = 1;
        } else if (!strcmp(argv[i], "-allow-fallback")) {
            o->allow_fallback = 1;
        } else if (!strcmp(argv[i], "-no-error-detection")) {
            o->no_error_detection = 1;
        } else if (!strcmp(argv[i], "-winsize")) {
            if (i + 2 >= argc || !parse_long(argv[i + 1], 128, 4096, &o->width) ||
                !parse_long(argv[i + 2], 64, 4096, &o->height)) goto invalid;
            i += 2; o->force_size = 1;
        } else if (!strcmp(argv[i], "-seconds")) {
            if (++i >= argc || !parse_double(argv[i], .001, 3600, &o->seconds)) goto invalid;
            o->custom_timing = 1;
        } else if (!strcmp(argv[i], "-warmup")) {
            if (++i >= argc || !parse_double(argv[i], 0, 3600, &o->warmup)) goto invalid;
            o->custom_timing = 1;
        } else if (!strcmp(argv[i], "-repeats")) {
            if (++i >= argc || !parse_long(argv[i], 1, XB_MAX_REPEATS, &o->repeats)) goto invalid;
            o->custom_timing = 1;
        } else if (!strcmp(argv[i], "-rest")) {
            if (++i >= argc || !parse_double(argv[i], 0, 3600, &o->rest)) goto invalid;
            /* A shorter rest is next to none: that takes -norest, which asks. */
            if (o->rest < XB_MIN_REST) {
                fprintf(stderr, "-rest takes %g second or more. To run without rests "
                        "use -norest, which warns and asks first.\n", XB_MIN_REST);
                return 0;
            }
            o->custom_timing = 1;
        } else if (!strcmp(argv[i], "-queue")) {
            if (++i >= argc || !parse_long(argv[i], 1, XB_MAX_QUEUE, &o->queue)) goto invalid;
        } else if (!strcmp(argv[i], "-sim-fps")) {
            if (++i >= argc || !parse_long(argv[i], 1, 240, &o->sim_fps)) goto invalid;
        } else if (!strcmp(argv[i], "-triangles")) {
            if (++i >= argc || !parse_long(argv[i], 2, 16384, &o->base_triangles) ||
                (o->base_triangles & 1)) goto invalid;
        } else if (!strcmp(argv[i], "-csv")) {
            if (++i >= argc || !*argv[i]) goto invalid;
            o->csv_path = argv[i];
        } else if (!strcmp(argv[i], "-test")) {
            if (++i >= argc || !*argv[i]) goto invalid;
            o->filter = argv[i];
        } else if (!strcmp(argv[i], "-display")) {
            if (++i >= argc || !*argv[i]) goto invalid;
            o->display = argv[i];
        } else {
            fprintf(stderr, "Unknown option: %s\n", argv[i]); return 0;
        }
    }
    if (o->seconds < 0) o->seconds = seconds[o->profile];
    if (o->warmup < 0) o->warmup = warmup[o->profile];
    if (o->norest && o->rest >= 0) {
        fprintf(stderr, "Choose -norest or -rest, not both.\n"); return 0;
    }
    if (o->norest) o->rest = 0;
    if (o->rest < 0) o->rest = rest[o->profile];
    if (!o->repeats) o->repeats = repeats[o->profile];
    return 1;
invalid:
    fprintf(stderr, "Invalid or missing argument near %s\n", argv[i < argc ? i : argc - 1]);
    return 0;
}

static xb_case *add_case(xb_case *cases, int *count, const char *name)
{
    xb_case *c;
    if (*count >= XB_MAX_CASES) return NULL;
    c = &cases[(*count)++];
    memset(c, 0, sizeof(*c));
    strcpy(c->name, name);
    c->method = XB_MULTI; c->work = XB_DRAW;
    c->batch = 128; c->zbuffer = 1; c->size = .85f;
    return c;
}

static void add_lighting_case(xb_case *cases, int *count, const char *name,
                              int path, enum xb_light_model model, int lights,
                              int directional, int moving, int styles,
                              int depth, double area)
{
    xb_case *c;
    c = add_case(cases, count, name);
    c->shade = path & 1 ? XB_SMOOTH : XB_FLAT;
    c->xgl_lighting = path >= 2;
    c->lighting = model;
    c->lights = lights; c->directional = directional; c->moving = moving;
    c->styles = styles; c->depth = depth; c->area = area; c->aspect = 1;
    if (moving || styles) c->update = XB_LIGHT_UPDATE;
}

static int make_cases(xb_case *cases)
{
    int n, m, b, d, z, i, mode, update, path, styles, lights;
    int batches[4];
    int areas[6];
    char name[80];
    xb_case *c;
    const char *sizes[3];
    const char *paths[4];
    const char *texture_modes[5];
    float scale[3];
    n = 0;
    batches[0] = 8; batches[1] = 32; batches[2] = 128; batches[3] = 512;
    c = add_case(cases, &n, "submit/polygon/batch-1");
    c->method = XB_POLYGON; c->batch = 1;
    for (m = XB_MULTI; m <= XB_TLIST; ++m) {
        for (b = 0; b < 4; ++b) {
            sprintf(name, "submit/%s/batch-%d", xb_method_name((enum xb_method)m), batches[b]);
            c = add_case(cases, &n, name);
            c->method = (enum xb_method)m; c->batch = batches[b];
        }
    }
    c = add_case(cases, &n, "submit/strip/natural-length");
    c->method = XB_STRIP;
    c = add_case(cases, &n, "storage/multi_polygon/retained-arrays");
    c->retained = 1;
    for (m = XB_POLYGON; m <= XB_STRIP; ++m) {
        sprintf(name, "connected/%s/depth-1", xb_method_name((enum xb_method)m));
        c = add_case(cases, &n, name);
        c->method = (enum xb_method)m; c->connected = 1; c->depth = 1;
        if (m == XB_POLYGON) c->batch = 1;
    }
    sizes[0] = "small"; sizes[1] = "medium"; sizes[2] = "large";
    scale[0] = .25f; scale[1] = .85f; scale[2] = 3.0f;
    for (i = 0; i < 3; ++i) {
        for (z = 0; z <= 1; ++z) {
            sprintf(name, "fill/%s/z-%s", sizes[i], z ? "on" : "off");
            c = add_case(cases, &n, name); c->size = scale[i]; c->zbuffer = z;
        }
    }
    for (z = 0; z <= 1; ++z) {
        sprintf(name, "overdraw/z-%s", z ? "on" : "off");
        c = add_case(cases, &n, name); c->overdraw = 1; c->zbuffer = z;
    }
    c = add_case(cases, &n, "overdraw/far-to-near/z-on");
    c->overdraw = 1; c->reverse = 1;
    c = add_case(cases, &n, "transform/changing-model"); c->update = XB_TRANSFORM;
    c = add_case(cases, &n, "transform/perspective"); c->perspective = 1;
    c = add_case(cases, &n, "transform/perspective-changing");
    c->perspective = 1; c->update = XB_TRANSFORM;
    c = add_case(cases, &n, "clip/near-crossing"); c->clipping = 1;
    c = add_case(cases, &n, "clip/near-crossing-perspective");
    c->clipping = 1; c->perspective = 1;
    c = add_case(cases, &n, "colors/changing-light"); c->update = XB_COLORS;
    for (d = 0; d <= 2; ++d) {
        sprintf(name, "subdivide/cached/depth-%d", d);
        c = add_case(cases, &n, name); c->depth = d;
        sprintf(name, "subdivide/relight/depth-%d", d);
        c = add_case(cases, &n, name); c->depth = d; c->update = XB_COLORS;
        sprintf(name, "subdivide/rebuild/depth-%d", d);
        c = add_case(cases, &n, name); c->depth = d; c->update = XB_REBUILD;
        sprintf(name, "frame/cached/depth-%d", d);
        c = add_case(cases, &n, name); c->depth = d; c->work = XB_FRAME;
        sprintf(name, "frame/relight/depth-%d", d);
        c = add_case(cases, &n, name); c->depth = d; c->work = XB_FRAME; c->update = XB_COLORS;
    }
    c = add_case(cases, &n, "overhead/color-clear"); c->work = XB_COLOR_CLEAR;
    c = add_case(cases, &n, "overhead/depth-clear"); c->work = XB_DEPTH_CLEAR;
    c = add_case(cases, &n, "overhead/color-depth-clear"); c->work = XB_COLOR_DEPTH_CLEAR;
    c = add_case(cases, &n, "overhead/swap"); c->work = XB_SWAP;
    c = add_case(cases, &n, "ui/hud"); c->work = XB_UI; c->ui = XB_UI_HUD;
    c = add_case(cases, &n, "ui/menu"); c->work = XB_UI; c->ui = XB_UI_MENU;
    c = add_case(cases, &n, "ui/console"); c->work = XB_UI; c->ui = XB_UI_CONSOLE;
    areas[0] = 4; areas[1] = 16; areas[2] = 64;
    areas[3] = 100; areas[4] = 256; areas[5] = 1024;
    for (i = 0; i < 6; ++i) {
        sprintf(name, "area/%dpx", areas[i]);
        c = add_case(cases, &n, name); c->area = areas[i]; c->aspect = 1.0;
    }
    c = add_case(cases, &n, "shape/100px/horizontal-16x1");
    c->area = 100; c->aspect = 16;
    c = add_case(cases, &n, "shape/100px/vertical-1x16");
    c->area = 100; c->aspect = 1.0 / 16.0;
    for (mode = 0; mode <= 1; ++mode) {
        for (update = 0; update <= 1; ++update) {
            for (d = 0; d <= 2; ++d) {
                sprintf(name, "pipeline/%s/%s/depth-%d", mode ? "streaming" : "serialized",
                    update ? "relight" : "cached", d);
                c = add_case(cases, &n, name);
                c->work = XB_PIPELINE; c->streaming = mode; c->depth = d;
                c->update = update ? XB_COLORS : XB_STATIC;
            }
        }
    }
    paths[0] = "cpu-flat"; paths[1] = "cpu-smooth";
    paths[2] = "xgl-flat"; paths[3] = "xgl-smooth";
    for (path = 0; path < 2; ++path) {
        for (d = 0; d <= 2; ++d) {
            sprintf(name, "lighting/baked/%s/cached/depth-%d", paths[path], d);
            add_lighting_case(cases, &n, name, path, XB_LIGHT_BAKED, 0, 0, 0, 0, d, 0);
            for (styles = 1; styles <= 4; styles += 3) {
                sprintf(name, "lighting/baked/%s/styles-%d/depth-%d", paths[path], styles, d);
                add_lighting_case(cases, &n, name, path, XB_LIGHT_BAKED, 0, 0, 0, styles, d, 0);
            }
        }
    }
    for (path = 0; path < 4; ++path) {
        for (d = 0; d <= 2; ++d) {
            sprintf(name, "lighting/matched/%s/directional/depth-%d", paths[path], d);
            add_lighting_case(cases, &n, name, path, XB_LIGHT_LAMBERT, 1, 1, 1, 0, d, 0);
            sprintf(name, "lighting/matched/%s/point-1/depth-%d", paths[path], d);
            add_lighting_case(cases, &n, name, path, XB_LIGHT_LAMBERT, 1, 0, 1, 0, d, 0);
        }
        for (lights = 2; lights <= 4; lights += 2) {
            sprintf(name, "lighting/matched/%s/point-%d/depth-1", paths[path], lights);
            add_lighting_case(cases, &n, name, path, XB_LIGHT_LAMBERT, lights, 0, 1, 0, 1, 0);
        }
        sprintf(name, "lighting/static/%s/directional/depth-1", paths[path]);
        add_lighting_case(cases, &n, name, path, XB_LIGHT_LAMBERT, 1, 1, 0, 0, 1, 0);
        sprintf(name, "lighting/area-100/%s/point-1", paths[path]);
        add_lighting_case(cases, &n, name, path, XB_LIGHT_LAMBERT, 1, 0, 1, 0, 0, 100);
    }
    for (path = 0; path < 2; ++path) {
        for (lights = 1; lights <= 4; lights *= 2) {
            sprintf(name, "lighting/quake-like/%s/point-%d/depth-1", paths[path], lights);
            add_lighting_case(cases, &n, name, path, XB_LIGHT_QUAKE, lights, 0, 1, 0, 1, 0);
        }
    }
    /* Compare material interpolation separately from lighting interpolation.
     * Geometry and CPU texture image match; only the sampling policy changes. */
    for (path = 0; path < 2; ++path) {
        for (d = 0; d <= 2; ++d) {
            sprintf(name, "texture/%s/depth-%d", path ? "vertex-smooth" : "facet-flat", d);
            c = add_case(cases, &n, name); c->depth = d;
            c->shade = path ? XB_SMOOTH : XB_FLAT;
            c->vertex_material = path;
        }
    }
    /* Completed frames include moving lights, color/Z clear, HUD and swap.
     * The Quake-like model remains separate from the matched Lambert model. */
    for (path = 0; path < 4; ++path) {
        for (d = 0; d <= 2; ++d) {
            sprintf(name, "frame/lighting/%s/point-1/depth-%d", paths[path], d);
            add_lighting_case(cases, &n, name, path, XB_LIGHT_LAMBERT, 1, 0, 1, 0, d, 0);
            c = &cases[n - 1]; c->work = XB_FRAME; c->vertex_material = path & 1;
            if (path < 2) {
                sprintf(name, "frame/lighting/%s/quake-point-1/depth-%d", paths[path], d);
                add_lighting_case(cases, &n, name, path, XB_LIGHT_QUAKE, 1, 0, 1, 0, d, 0);
                c = &cases[n - 1]; c->work = XB_FRAME; c->vertex_material = path & 1;
            }
        }
    }
    /* One application thread, overlapping CPU relighting with device work.
     * Native light-state mutation is deliberately outside this experiment. */
    for (mode = 0; mode <= 1; ++mode) {
        for (path = 0; path < 2; ++path) {
            for (d = 0; d <= 2; ++d) {
                sprintf(name, "pipeline/%s/quake-%s/depth-%d",
                    mode ? "streaming" : "serialized", paths[path], d);
                add_lighting_case(cases, &n, name, path, XB_LIGHT_QUAKE, 1, 0, 1, 0, d, 0);
                c = &cases[n - 1]; c->work = XB_PIPELINE;
                c->streaming = mode; c->vertex_material = path & 1;
            }
        }
    }
    for (m = XB_POLYGON; m <= XB_MULTI; ++m) {
        for (path = 0; path < 4; ++path) {
            sprintf(name, "lighting/submit/%s/%s/point-1/depth-1",
                xb_method_name((enum xb_method)m), paths[path]);
            add_lighting_case(cases, &n, name, path, XB_LIGHT_LAMBERT, 1, 0, 1, 0, 1, 0);
            c = &cases[n - 1]; c->method = (enum xb_method)m;
            c->batch = m == XB_POLYGON ? 1 : 128; c->vertex_material = path & 1;
        }
    }
    for (path = 0; path < 2; ++path) {
        for (mode = 0; mode < 2; ++mode) {
            sprintf(name, "cull/%s/%s", path ? "mixed" : "all-front", mode ? "back" : "off");
            c = add_case(cases, &n, name);
            c->mixed_winding = path; c->cull = mode;
        }
    }
    texture_modes[0] = "facet-flat"; texture_modes[1] = "vertex-smooth";
    texture_modes[2] = "point"; texture_modes[3] = "bilinear";
    texture_modes[4] = "trilinear";
    for (mode = 0; mode < 5; ++mode) {
        for (path = 0; path < 2; ++path) {
            for (d = 0; d <= 2; ++d) {
                sprintf(name, "texture-map/%s/%s/depth-%d", texture_modes[mode],
                    path ? "frame" : "draw", d);
                c = add_case(cases, &n, name);
                c->depth = d; c->work = path ? XB_FRAME : XB_DRAW;
                c->texture_compare = 1;
                c->vertex_material = mode == 1;
                c->shade = mode == 1 ? XB_SMOOTH : XB_FLAT;
                c->texture_filter = mode < 2 ? XB_TEXTURE_OFF :
                                      (enum xb_texture_filter)(mode - 1);
            }
        }
        sprintf(name, "texture-map/%s/perspective-motion/depth-1", texture_modes[mode]);
        c = add_case(cases, &n, name);
        c->depth = 1; c->texture_compare = 1;
        c->perspective = 1; c->update = XB_TRANSFORM;
        c->vertex_material = mode == 1;
        c->shade = mode == 1 ? XB_SMOOTH : XB_FLAT;
        c->texture_filter = mode < 2 ? XB_TEXTURE_OFF :
                              (enum xb_texture_filter)(mode - 1);
    }
    /* Scene presentation is independent of the native text/geometry HUD path.
     * These controls otherwise match the corresponding full-frame cases. */
    for (path = 0; path < 2; ++path) {
        for (d = 0; d <= 1; ++d) {
            sprintf(name, "scene/texture/%s/depth-%d", path ? "vertex-smooth" : "facet-flat", d);
            c = add_case(cases, &n, name);
            c->work = XB_SCENE_FRAME; c->depth = d; c->texture_compare = 1;
            c->vertex_material = path; c->shade = path ? XB_SMOOTH : XB_FLAT;
        }
        sprintf(name, "scene/lighting/%s/quake-point-1/depth-1", paths[path]);
        add_lighting_case(cases, &n, name, path, XB_LIGHT_QUAKE, 1, 0, 1, 0, 1, 0);
        c = &cases[n - 1]; c->work = XB_SCENE_FRAME; c->vertex_material = path & 1;
    }
    /* Normal comparisons use four overlapping quads. The prior full-base
     * overdraw workload remains an explicit stress family, not default work. */
    for (path = 0; path < 2; ++path) {
        for (mode = 0; mode < 3; ++mode) {
            for (i = 0; i < 2; ++i) {
                sprintf(name, "%s/%s/%s", path ? "transparency-stress" : "transparency",
                        mode == 0 ? "opaque" :
                        (mode == 1 ? "blended-zfreeze" : "blended-zwrite"),
                        i ? "far-to-near" : "near-to-far");
                c = add_case(cases, &n, name);
                c->base_triangles = path ? 0 : 8;
                c->overdraw = 1; c->reverse = i;
                c->transparency = mode != 0; c->opacity = .5f;
                c->blend_zwrite = mode == 2;
            }
        }
    }
    /* Target-hardware questions. Every lighting/state case draws the same
     * depth-1 sampled-material mesh; only native state differs. */
    c = add_case(cases, &n, "probe/lighting/unlit-color-points");
    c->depth = 1; c->shade = XB_SMOOTH; c->vertex_material = 1;
    add_lighting_case(cases, &n, "probe/lighting/unlit-normal-points", 3,
                      XB_LIGHT_LAMBERT, 1, 0, 0, 0, 1, 0);
    c = &cases[n - 1]; c->vertex_material = 1; c->probe = XB_PROBE_LIT_NO_ILLUM;
    for (lights = 1; lights <= 4; lights += 3) {
        sprintf(name, "probe/lighting/lit-lights-off-%d", lights);
        add_lighting_case(cases, &n, name, 3, XB_LIGHT_LAMBERT, lights, 0, 0, 0, 1, 0);
        c = &cases[n - 1]; c->vertex_material = 1; c->probe = XB_PROBE_LIGHTS_OFF;
    }
    add_lighting_case(cases, &n, "probe/lighting/lit-directional-1", 3,
                      XB_LIGHT_LAMBERT, 1, 1, 0, 0, 1, 0);
    cases[n - 1].vertex_material = 1;
    for (lights = 1; lights <= 4; lights += 3) {
        sprintf(name, "probe/lighting/lit-point-%d", lights);
        add_lighting_case(cases, &n, name, 3, XB_LIGHT_LAMBERT, lights, 0, 0, 0, 1, 0);
        cases[n - 1].vertex_material = 1;
    }
    /* Past the four lights the renderer uses: does the device take more,
     * and at what price for each? */
    for (lights = 8; lights <= XB_MAX_LIGHTS; lights *= 2) {
        sprintf(name, "probe/lighting/lit-point-%d", lights);
        add_lighting_case(cases, &n, name, 3, XB_LIGHT_LAMBERT, lights, 0, 0, 0, 1, 0);
        cases[n - 1].vertex_material = 1;
    }
    for (mode = 0; mode < 2; ++mode) {
        add_lighting_case(cases, &n, mode ? "probe/state/lit-unlit-alternating" :
                          "probe/state/lit-unlit-grouped", 3,
                          XB_LIGHT_LAMBERT, 1, 0, 0, 0, 1, 0);
        c = &cases[n - 1]; c->vertex_material = 1;
        c->probe = mode ? XB_PROBE_STATE_ALTERNATE : XB_PROBE_STATE_GROUPED;
    }
    /* Would connected geometry pay? One smooth sampled-material mesh,
     * submitted as the renderer does now and three other ways. Then what
     * the calls themselves cost, and how short a strip still pays: the
     * same mesh as polygons and as a list eight triangles to a call, and
     * as strips of two and of four. */
    for (mode = 0; mode < 8; ++mode) {
        static const char *const mesh_names[8] = {
            "probe/mesh/polygons", "probe/mesh/triangle-list",
            "probe/mesh/strips-8", "probe/mesh/strips-32",
            "probe/mesh/polygons-8", "probe/mesh/triangle-list-8",
            "probe/mesh/strips-2", "probe/mesh/strips-4"
        };
        static const enum xb_method mesh_methods[8] = {
            XB_MULTI, XB_TLIST, XB_STRIP, XB_STRIP, XB_MULTI, XB_TLIST, XB_STRIP, XB_STRIP
        };
        static const int mesh_batches[8] = {256, 256, 8, 32, 8, 8, 2, 4};
        c = add_case(cases, &n, mesh_names[mode]);
        c->connected = 1; c->depth = 1; c->shade = XB_SMOOTH; c->vertex_material = 1;
        c->method = mesh_methods[mode];
        c->batch = mesh_batches[mode];
        c->probe = XB_PROBE_MESH;
    }
    /* Translucent water as the renderer draws it: the mesh and the calls of
     * probe/mesh/polygons, blended at the opacity the ultra tier uses. */
    c = add_case(cases, &n, "probe/water/blended-mesh");
    c->connected = 1; c->depth = 1; c->shade = XB_SMOOTH; c->vertex_material = 1;
    c->method = XB_MULTI; c->batch = 256;
    c->probe = XB_PROBE_WATER; c->opacity = .4f;
    c = add_case(cases, &n, "probe/persist/depth-only-clear");
    c->work = XB_DEPTH_CLEAR; c->probe = XB_PROBE_PERSIST_DEPTH;
    c = add_case(cases, &n, "probe/persist/viewport-clear");
    c->work = XB_COLOR_DEPTH_CLEAR; c->probe = XB_PROBE_PERSIST_VIEWPORT;
    c = add_case(cases, &n, "probe/swap/interval");
    c->work = XB_SWAP; c->probe = XB_PROBE_SWAP;
    c = add_case(cases, &n, "probe/swap/busy-6ms");
    c->work = XB_SWAP; c->probe = XB_PROBE_SWAP; c->probe_busy = .006;
    c = add_case(cases, &n, "probe/swap/thread");
    c->work = XB_SWAP; c->probe = XB_PROBE_SWAP_THREAD;
    return n;
}

/* -test accepts comma-separated substrings; a case matching any is selected. */
static int filter_matches(const char *name, const char *filter)
{
    const char *end;
    size_t length, i, name_length;
    name_length = strlen(name);
    while (*filter) {
        end = strchr(filter, ',');
        length = end ? (size_t)(end - filter) : strlen(filter);
        for (i = 0; length && i + length <= name_length; ++i)
            if (!strncmp(name + i, filter, length)) return 1;
        filter += length;
        if (*filter == ',') ++filter;
    }
    return 0;
}

/* The short profiles ask what is still open about a graphics board, in the
 * renderer's own terms: what a triangle and a call cost, what lights cost
 * and how many the board takes, what translucent water costs, whether
 * pixels or triangles hold it up, and what a frame costs apart from its
 * triangles. The comparisons that chose the rendering path (CPU against
 * XGL lighting, baked light, menus, sampled-texture controls) are settled;
 * they stay in the registry for -test and extralong. Order is priority: a
 * run that meets its time limit loses the last cases first.
 */
static int select_cases(const xb_case *cases, int count, const xb_options *o, int *order)
{
    static const char *quick[] = {
        "probe/mesh/polygons", "probe/mesh/polygons-8", "probe/mesh/strips-8",
        "probe/lighting/unlit-color-points", "probe/lighting/lit-lights-off-1",
        "probe/lighting/lit-point-1", "probe/lighting/lit-point-4",
        "probe/lighting/lit-point-8",
        "probe/water/blended-mesh",
        "transparency/opaque/far-to-near", "transparency/blended-zfreeze/far-to-near",
        "overhead/color-depth-clear", "overhead/swap",
        "frame/cached/depth-1",
        "fill/small/z-on", "fill/large/z-on"
    };
    static const char *long_extra[] = {
        "probe/mesh/strips-32", "probe/mesh/triangle-list",
        "probe/mesh/triangle-list-8", "probe/mesh/strips-2", "probe/mesh/strips-4",
        "probe/lighting/unlit-normal-points", "probe/lighting/lit-directional-1",
        "probe/lighting/lit-point-16",
        "probe/state/lit-unlit-grouped", "probe/state/lit-unlit-alternating",
        "probe/swap/interval", "probe/swap/busy-6ms",
        "probe/persist/depth-only-clear", "probe/persist/viewport-clear",
        "overhead/depth-clear",
        "area/16px", "area/100px", "area/1024px"
    };
    const char *name;
    int i, j, n, quick_count, wanted;
    n = 0;
    if (o->filter || o->profile == XB_EXTRALONG) {
        /* Native texture mapping ran in software on the Sun ZX, at seconds
         * per frame. It stays in the registry but runs only when named. So
         * does the threaded switch probe, which needs an XB_THREADS build. */
        for (i = 0; i < count; ++i)
            if (o->filter ? filter_matches(cases[i].name, o->filter) :
                            (cases[i].texture_filter == XB_TEXTURE_OFF &&
                             cases[i].probe != XB_PROBE_SWAP_THREAD)) order[n++] = i;
        return n;
    }
    quick_count = (int)(sizeof(quick) / sizeof(quick[0]));
    wanted = quick_count;
    if (o->profile >= XB_MEDIUM) wanted += (int)(sizeof(long_extra) / sizeof(long_extra[0]));
    for (i = 0; i < wanted; ++i) {
        name = i < quick_count ? quick[i] : long_extra[i - quick_count];
        for (j = 0; j < count && strcmp(cases[j].name, name); ++j) {}
        if (j == count) {
            fprintf(stderr, "Profile refers to missing case: %s\n", name);
            return -1;
        }
        order[n++] = j;
    }
    return n;
}

static int build_mesh(xb_mesh *mesh, const xb_options *o, const xb_case *c,
                      int width, int height)
{
    int ok, base_triangles;
    size_t i;
    xb_point point;
    base_triangles = c->base_triangles ? c->base_triangles : o->base_triangles;
    if (c->area > 0) ok = xb_mesh_build_calibrated(mesh, base_triangles,
                                                 width, height, c->area, c->aspect);
    else if (c->connected) ok = xb_mesh_build_connected(mesh, base_triangles, c->depth);
    else ok = xb_mesh_build(mesh, base_triangles, c->depth, c->size, c->overdraw);
    if (ok && c->reverse) ok = xb_mesh_reverse_draw_order(mesh);
    if (ok && !strncmp(c->name, "cull/", 5)) {
        /* Only unlit multi-polygon cases use this independent-corner fixture;
         * the strip representation is deliberately not submitted. Under the
         * XGL Y_DOWN_Z_AWAY view, -Z faces the viewer. The ordinary generator
         * produces +Z normals, so reverse all corners for all-front, or only
         * even facets to leave the odd half back-facing in the mixed fixture. */
        for (i = 0; i < mesh->triangles; i += c->mixed_winding ? 2 : 1) {
            point = mesh->points[i * 3 + 1];
            mesh->points[i * 3 + 1] = mesh->points[i * 3 + 2];
            mesh->points[i * 3 + 2] = point;
        }
    }
    if (ok && c->clipping) {
        for (i = 0; i < mesh->point_count; ++i)
            mesh->points[i].z = (mesh->points[i].x + .2f) * .8f;
        for (i = 0; i < mesh->strip_point_count; ++i)
            mesh->strip_points[i].z = (mesh->strip_points[i].x + .2f) * .8f;
    }
    if (ok && c->texture_compare && c->perspective) {
        /* A tilted plane varies W within each triangle: a front-parallel
         * rotating patch would not exercise perspective-correct UVs. */
        for (i = 0; i < mesh->point_count; ++i)
            mesh->points[i].z = .45f + .35f * mesh->points[i].x;
        for (i = 0; i < mesh->strip_point_count; ++i)
            mesh->strip_points[i].z = .45f + .35f * mesh->strip_points[i].x;
    }
    if (ok && c->texture_compare &&
        !xb_mesh_texture_materials(mesh, c->depth, c->vertex_material)) {
        xb_mesh_free(mesh);
        return 0;
    }
    if (ok && !c->texture_compare && c->vertex_material &&
        !xb_mesh_vertex_materials(mesh, c->depth)) {
        xb_mesh_free(mesh);
        return 0;
    }
    if (ok && c->lighting != XB_LIGHT_OFF && !xb_lighting_init(mesh, c)) {
        xb_mesh_free(mesh);
        return 0;
    }
    return ok;
}

static int presentation_case(const xb_case *c)
{
    return c->work == XB_FRAME || c->work == XB_SCENE_FRAME;
}

static int tracks_updates(const xb_case *c)
{
    return c->lighting != XB_LIGHT_OFF || c->update == XB_COLORS;
}

static void record_preparation(xb_update_stats *stats, int changes, double elapsed)
{
    if (changes & XB_UPDATE_COLORS) ++stats->color_updates;
    if (changes & XB_UPDATE_LIGHTS) ++stats->light_updates;
    if (changes) {
        ++stats->updated_items; stats->updated_prepare += elapsed;
    } else {
        ++stats->cached_items; stats->cached_prepare += elapsed;
    }
}

static void add_update_stats(xb_update_stats *to, const xb_update_stats *from)
{
    to->color_updates += from->color_updates;
    to->light_updates += from->light_updates;
    to->updated_items += from->updated_items;
    to->cached_items += from->cached_items;
    to->updated_prepare += from->updated_prepare;
    to->cached_prepare += from->cached_prepare;
}

static void capture_memory(xb_result *r)
{
    xb_backend_memory(&r->native_current_bytes, &r->native_peak_bytes);
}

typedef struct {
    double total, prepare, render, present;
    size_t calls;
    int changes;
} xb_frame;

static int one_frame(const xb_options *o, const xb_case *c, xb_mesh *mesh,
                     unsigned long sequence, xb_frame *f)
{
    double start, prepared, render_start, rendered, end;
    int width, height, changes;
    xb_light_state state;
    memset(f, 0, sizeof(*f));
    if (budget_expired()) return 0;
    start = xb_now();
    if (c->update == XB_REBUILD) {
        xb_backend_dimensions(&width, &height);
        if (!build_mesh(mesh, o, c, width, height) || !xb_backend_upload(mesh)) return 0;
    } else if (c->update == XB_COLORS) {
        xb_mesh_colors(mesh, sequence);
        xb_backend_colors(mesh);
        f->changes = XB_UPDATE_COLORS;
    } else if (c->update == XB_TRANSFORM) {
        xb_backend_transform(sequence);
    } else if (c->update == XB_LIGHT_UPDATE) {
        changes = xb_lighting_update(mesh, c, sequence, &state);
        if (changes < 0) return 0;
        f->changes = changes;
        if (changes & XB_UPDATE_COLORS) xb_backend_colors(mesh);
        if ((changes & XB_UPDATE_LIGHTS) && !xb_backend_lighting(&state)) return 0;
    }
    prepared = xb_now();
    if (budget_expired()) goto cancelled;
    if (c->work == XB_DRAW || c->work == XB_UI) {
        /* Identical depth history for every frame. Exclude this reset from render_ms. */
        xb_backend_clear(1, c->zbuffer);
        xb_backend_sync();
    }
    if (budget_expired()) goto cancelled;
    render_start = xb_now();
    switch (c->work) {
    case XB_DRAW:
        f->calls = xb_backend_draw(c->method, c->batch); break;
    case XB_FRAME:
    case XB_SCENE_FRAME:
        xb_backend_clear(1, c->zbuffer);
        if (budget_expired()) goto cancelled;
        f->calls = xb_backend_draw(c->method, c->batch);
        if (budget_expired()) goto cancelled;
        if (c->work == XB_FRAME && !xb_backend_ui(c->ui, sequence)) return 0;
        break;
    case XB_COLOR_CLEAR: xb_backend_clear(1, 0); break;
    case XB_DEPTH_CLEAR: xb_backend_clear(0, 1); break;
    case XB_COLOR_DEPTH_CLEAR: xb_backend_clear(1, 1); break;
    case XB_UI:
        if (!xb_backend_ui(c->ui, sequence)) return 0;
        break;
    case XB_SWAP: break;
    case XB_PIPELINE: return 0; /* has a separate bounded-window timing path */
    }
    if (c->work != XB_SWAP) xb_backend_sync();
    rendered = xb_now();
    if (budget_expired()) goto cancelled;
    if (c->work == XB_SWAP || presentation_case(c)) {
        xb_backend_swap();
        xb_backend_sync();
    }
    end = xb_now();
    if (budget_expired()) goto cancelled;
    f->prepare = prepared - start;
    f->render = c->work == XB_SWAP ? 0 : rendered - render_start;
    f->present = (c->work == XB_SWAP || presentation_case(c)) ? end - rendered : 0;
    f->total = end - start;
    return 1;
cancelled:
    /* Drain only what was already submitted. The watchdog remains armed
     * during this wait, native cleanup and output flushing. */
    xb_backend_sync();
    return 0;
}

static enum xb_failure backend_failure(void)
{
    enum xb_failure failure;
    failure = xb_backend_failure();
    return failure == XB_FAILURE_NONE ? XB_FAILURE_ERROR : failure;
}

static int events(xb_result *r)
{
    int result, width, height;
    result = xb_backend_events();
    if (!result) {
        r->failure = backend_failure();
        xb_quit = 1;
        if (*xb_backend_error()) {
            strncpy(r->reason, xb_backend_error(), sizeof(r->reason) - 1);
            r->reason[sizeof(r->reason) - 1] = '\0';
        } else strcpy(r->reason, "interrupted by user");
        return 0;
    }
    if (result < 0) {
        r->failure = backend_failure();
        xb_backend_dimensions(&width, &height);
        if (width != r->width || height != r->height) {
            strcpy(r->reason, "drawable changed size during trial; run stopped to preserve size labels");
            xb_quit = 1;
        } else if (*xb_backend_error()) {
            strncpy(r->reason, xb_backend_error(), sizeof(r->reason) - 1);
            r->reason[sizeof(r->reason) - 1] = '\0';
        } else strcpy(r->reason, "window exposed/obscured during trial; measurement discarded");
        return 0;
    }
    if (budget_expired()) {
        r->failure = XB_FAILURE_TIME_LIMIT;
        strcpy(r->reason, "profile time budget reached");
        return 0;
    }
    return 1;
}

/* How finely the opening picture is made: as asked, or by what the device is
 * known to manage. An SX draws a triangle in about four times a ZX's time;
 * a Creator3D or an Elite3D has time for more of them. */
static int logo_detail(const xb_options *o)
{
    const char *device;
    device = xb_backend_device();
    if (o->detail) return o->detail;
    if (!strncmp(device, "Sun:SX", 6)) return 1;
    if (!strncmp(device, "Sun:FFB", 7) || !strncmp(device, "Sun:AFB", 7)) return 3;
    return 2;
}

/* How much shows through the picture's solids: a quarter, which leaves them
 * 75% opaque, where it is asked for or the device is a Creator3D or an
 * Elite3D, which blend in hardware; and nothing where it is refused or XGL
 * says the device cannot blend. */
static float logo_clear(const xb_options *o)
{
    static int said;
    const char *device;
    device = xb_backend_device();
    if (o->notrans) return 0;
    if (!o->trans && strncmp(device, "Sun:FFB", 7) && strncmp(device, "Sun:AFB", 7)) return 0;
    if (xb_backend_blends()) return .25f;
    if (o->trans && !said) {
        fprintf(stderr, "-trans: XGL reports no transparency on %s; the solids are not seen through.\n", device);
        said = 1;
    }
    return 0;
}

/* The opening picture and cgsixdemo are this one loop. With a limit the
 * picture is shown for that many seconds and its drawing is timed into r;
 * with none it is shown until Escape or the window closes. A picture in
 * motion is drawn again as soon as XGL has finished the last, and what is in
 * it is moved by the clock, so a slow device shows fewer pictures and the
 * same motion. A still one is drawn again only when the window needs it.
 * The caller says beforehand, with xb_logo_chance, whether the motion sets
 * off by chance or as written: the benchmark's does not go by chance.
 * What meets in a moving picture is heard, in cgsixdemo unless it is told
 * not, and in the benchmark's picture only when asked, for the processor
 * makes the sound and the time would not be the picture's alone.
 * Returns the seconds spent waiting, not drawing; r->triangles says whether
 * any picture was shown. */
static double logo_show(const xb_options *o, double limit, int animate, xb_result *r)
{
    static xb_logo logo;
    double start, begun, moved, drawn, shown, last, cpu, idle, since, rate, left, sum[5];
    unsigned long timed, counted;
    size_t calls;
    int width, height, w, h, state, fresh, draw, text, spoiled, sound, hit;
    xb_logo_hit hits[16];
    char label[32];
    memset(r, 0, sizeof(*r));
    xb_backend_dimensions(&width, &height);
    if (!xb_logo_build(&logo, width, height, logo_detail(o))) return 0;
    logo.clear = logo_clear(o);
    if (o->shadows) xb_logo_shadows(&logo);
    /* A first picture, not timed: XGL's first use of its lights and
     * transforms is in it, and it says whether the picture can be drawn. */
    xb_backend_clear(1, 1);
    calls = xb_backend_logo(&logo, 1);
    if (!calls) {
        if (*xb_backend_error()) fprintf(stderr, "Opening picture not shown: %s\n", xb_backend_error());
        return 0;
    }
    xb_backend_swap();
    xb_backend_sync();
    if (limit > 0 && !xb_summary_only)
        fprintf(stderr, "Opening picture: %g seconds (-nologo for none)\n", limit);
    start = since = last = xb_now();
    memset(sum, 0, sizeof(sum));
    timed = counted = 0;
    idle = rate = 0;
    fresh = spoiled = 0;
    draw = 1;
    text = o->fps && !(limit > 0);
    sound = animate && (limit > 0 ? o->sound : !o->nosound) && xb_sound_open(width, height);
    r->triangles = (size_t)logo.triangles;
    for (;;) {
        state = xb_backend_events();
        if (!state) { xb_quit = 1; break; }
        begun = xb_now();
        if (limit > 0 && (begun - start >= limit || budget_expired())) break;
        if (state < 0) {
            xb_backend_dimensions(&w, &h);
            if (w != width || h != height) {
                width = w; height = h;
                if (!xb_logo_build(&logo, width, height, logo_detail(o))) break;
                logo.clear = logo_clear(o);
                if (o->shadows) xb_logo_shadows(&logo);
                if (sound) xb_sound_room(width, height);
                fresh = 1;
            }
            /* What an exposed, covered or resized window does to a time is
             * not this device's doing. The benchmark's picture is then not
             * timed; cgsixdemo's is timed again from here. */
            if (limit > 0) { if (animate || !timed) spoiled = 1; }
            else { memset(sum, 0, sizeof(sum)); timed = 0; last = begun; }
            draw = 1;
        }
        if (animate || draw) {
            cpu = xb_cpu_now();
            if (animate) {
                xb_logo_move(&logo, begun - start);
                /* The shadows move with what throws them: found again for
                 * every picture, and that is in the time it is given. */
                if (o->shadows) xb_logo_shadows(&logo);
            }
            if (sound) {
                /* What met is struck, and heard from the side it met on. */
                for (hit = xb_logo_hits(hits, 16); hit-- > 0;)
                    xb_sound_hit(hits[hit].a, hits[hit].b, hits[hit].speed,
                                 width > height ? hits[hit].x * height / width : hits[hit].x);
                xb_sound_run(xb_now());
            }
            moved = xb_now();
            xb_backend_clear(1, 1);
            calls = xb_backend_logo(&logo, fresh);
            if (text && rate > 0) {
                sprintf(label, "%.1f FPS", rate);
                if (!xb_backend_text(label)) text = 0;
            }
            xb_backend_sync();
            drawn = xb_now();
            xb_backend_swap();
            xb_backend_sync();
            shown = xb_now();
            if (sound) xb_sound_run(shown);
            if (!calls) {
                fprintf(stderr, "Opening picture stopped: %s\n",
                        *xb_backend_error() ? xb_backend_error() : "it could not be drawn");
                xb_quit = 1;
                break;
            }
            fresh = draw = 0;
            if (animate || !timed) {
                /* In motion a picture's time is from the last one shown to
                 * this one shown; a still one's is its own drawing. */
                ++timed;
                sum[0] += shown - (animate ? last : begun); sum[1] += moved - begun;
                sum[2] += drawn - moved; sum[3] += shown - drawn;
                sum[4] += xb_cpu_now() - cpu;
                r->calls = calls;
            }
            last = shown;
            ++counted;
            if (!animate) {
                /* A still picture's rate is what its one drawing took; it
                 * is drawn once more to say so. */
                if (text && !(rate > 0)) draw = 1;
                rate = 1 / (shown - begun);
            } else if (shown - since >= .5) {
                rate = counted / (shown - since);
                since = shown; counted = 0;
            }
        }
        if (!animate) {
            left = limit > 0 ? limit - (xb_now() - start) : .1;
            if (left > .1) left = .1;
            if (left > 0) {
                if (!xb_sleep(left) && errno != EINTR) { perror("opening picture"); break; }
                idle += left;
            }
        }
    }
    xb_backend_sync();
    if (sound) xb_sound_close();
    r->width = width; r->height = height;
    strcpy(r->test.name, animate ? "logo/animated" : "logo/still");
    r->test.work = XB_SCENE_FRAME; r->test.method = XB_MULTI; r->test.batch = 256;
    r->test.zbuffer = r->test.perspective = r->test.xgl_lighting = 1;
    r->test.shade = XB_SMOOTH; r->test.lighting = XB_LIGHT_LAMBERT;
    r->test.lights = 5; r->test.moving = animate;
    r->test.base_triangles = logo.triangles;
    r->triangles = (size_t)logo.triangles;
    r->bytes = r->input_bytes = r->triangles * 3 * sizeof(xb_logo_corner);
    if (!timed || spoiled) {
        r->failure = XB_FAILURE_ERROR;
        strcpy(r->reason, timed ? "window exposed, covered or resized during the opening picture; not timed" :
                                  "the opening picture was stopped before it was timed");
        return idle;
    }
    r->passed = r->samples = 1;
    r->frames = timed;
    r->total[0] = r->median = r->low = r->high = sum[0] / timed;
    r->prepare[0] = r->prep_median = sum[1] / timed;
    r->render[0] = r->render_median = sum[2] / timed;
    r->present[0] = r->present_median = sum[3] / timed;
    r->cpu[0] = sum[4] / timed;
    sprintf(r->reason, "the opening picture at detail %d, lit by XGL: 1 far light, 4 lamps, highlights%s%s; %s",
            logo_detail(o), logo.clear > 0 ? ", solids 75% opaque" : "", o->shadows ? ", shadows" : "",
            sound ? "in motion, and the processor making its sound" :
            animate ? "in motion" : "the second drawing of two");
    return idle;
}

/* cgsixdemo, and xglbench -demo: the picture and nothing else. */
static int demo(xb_options *o)
{
    const xb_result *r = &xb_logo_result;
    const char *clear, *shade;
    int failed;
    if (!o->force_size) o->width = o->height = 512;
    if (!xb_backend_open(o, o->width, o->height)) {
        fprintf(stderr, "XGL setup failed: %s\n", xb_backend_error());
        xb_backend_close();
        return 1;
    }
    printf("cgsixdemo (xglbench %s) on %s: Escape or closing the window stops it.\n",
           xb_version, xb_backend_device());
    fflush(stdout);
    logo_show(o, 0, !o->noanimate, &xb_logo_result);
    failed = !r->triangles || *xb_backend_error();
    clear = strstr(r->reason, "75% opaque") ? ", solids 75% opaque" : "";
    shade = strstr(r->reason, ", shadows") ? ", wall shadows" : "";
    if (r->passed && !o->noanimate)
        printf("%lu lit triangles a picture at detail %d%s%s, %dx%d: %.1f pictures a second "
               "(%.2f ms to draw, %.2f ms to show), over the last %lu.\n",
               (unsigned long)r->triangles, logo_detail(o), clear, shade, r->width, r->height, 1 / r->median,
               r->render_median * 1000, r->present_median * 1000, r->frames);
    else if (r->passed)
        printf("%lu lit triangles at detail %d%s%s, %dx%d: a still picture, %.2f ms to draw and %.2f ms to show.\n",
               (unsigned long)r->triangles, logo_detail(o), clear, shade, r->width, r->height,
               r->render_median * 1000, r->present_median * 1000);
    xb_backend_close();
    return failed;
}

/* Sleep after completed work, never inside a measured trial. Expose events
 * here do not invalidate an earlier sample. Resizing would invalidate the
 * next case's labels, so it stops the run; recoverable case errors are reset
 * by the next configure(), just as they are without rests.
 */
static void rest_device(double seconds, int width, int height)
{
    double until, left;
    int result, actual_width, actual_height;
    if (seconds <= 0 || xb_quit || budget_expired()) return;
    xb_backend_sync();
    if (!xb_summary_only) fprintf(stderr, "Rest: %.2f seconds\n", seconds);
    until = xb_now() + seconds;
    while (!xb_quit && !budget_expired()) {
        result = xb_backend_events();
        if (!result) {
            fprintf(stderr, "Run stopped during a rest: %s\n",
                *xb_backend_error() ? xb_backend_error() : "interrupted by user");
            xb_quit = 1;
            return;
        }
        xb_backend_dimensions(&actual_width, &actual_height);
        if (actual_width != width || actual_height != height) {
            fprintf(stderr, "Drawable changed size during a rest; run stopped.\n");
            xb_quit = 1;
            return;
        }
        left = until - xb_now();
        if (xb_deadline > 0 && left > xb_deadline - xb_now())
            left = xb_deadline - xb_now();
        if (left <= 0) break;
        if (left > .1) left = .1;
        if (!xb_sleep(left) && errno != EINTR) {
            perror("rest"); xb_quit = 1; return;
        }
    }
}

static void rest_after_work(const xb_options *o, double active, int width, int height)
{
    double rest;
    rest = active * 2;
    if (rest < o->rest || o->norest) rest = o->rest;
    rest_device(rest, width, height);
}

typedef struct {
    unsigned long items, drains, maximum;
    size_t calls;
    double prepare, enqueue, drain;
    xb_update_stats updates;
} xb_window;

static void backend_reason(xb_result *r, const char *fallback)
{
    const char *message;
    if (budget_expired()) {
        r->failure = XB_FAILURE_TIME_LIMIT;
        strcpy(r->reason, "profile time budget reached");
        return;
    }
    r->failure = backend_failure();
    message = xb_backend_error();
    if (!*message) message = fallback;
    strncpy(r->reason, message, sizeof(r->reason) - 1);
    r->reason[sizeof(r->reason) - 1] = '\0';
}

static int pipeline_window(xb_result *r, xb_mesh *mesh,
                           unsigned long *sequence, xb_window *window)
{
    int slot, okay, changes;
    xb_light_state state;
    size_t calls;
    double start, prepared;
    memset(window, 0, sizeof(*window));
    okay = 1;
    for (slot = 0; slot < r->queue_limit; ++slot) {
        if (!events(r)) { okay = 0; break; }
        start = xb_now();
        changes = 0;
        if (r->test.update == XB_COLORS) {
            xb_mesh_colors(mesh, *sequence);
            changes = XB_UPDATE_COLORS;
            if (!xb_backend_stream_prepare(slot, mesh)) {
                backend_reason(r, "stream color preparation failed"); okay = 0; break;
            }
        } else if (r->test.update == XB_LIGHT_UPDATE) {
            changes = xb_lighting_update(mesh, &r->test, *sequence, &state);
            if (changes < 0 || (changes & XB_UPDATE_LIGHTS)) {
                backend_reason(r, "stream lighting requires CPU-computed colors"); okay = 0; break;
            }
            /* Each reusable slot may contain an older sequence's colors,
             * including when a cached lightstyle did not change this item. */
            if (!xb_backend_stream_prepare(slot, mesh)) {
                backend_reason(r, "stream lighting color preparation failed"); okay = 0; break;
            }
        }
        prepared = xb_now() - start;
        window->prepare += prepared;
        if (tracks_updates(&r->test)) record_preparation(&window->updates, changes, prepared);
        if (budget_expired()) {
            backend_reason(r, "profile time budget reached"); okay = 0; break;
        }
        start = xb_now();
        calls = xb_backend_stream_draw(slot);
        if (!calls) {
            backend_reason(r, "stream submission failed"); okay = 0; break;
        }
        if (budget_expired()) {
            backend_reason(r, "profile time budget reached"); okay = 0; break;
        }
        xb_backend_post();
        window->enqueue += xb_now() - start;
        window->calls = calls;
        ++window->items;
        ++*sequence;
        window->maximum = window->items;
    }
    /* Always attempt the final drain, including interrupted/partial windows.
     * Neither FLUSH_BUFFERS nor a drawing call releases retained arrays. */
    start = xb_now();
    if (!xb_backend_stream_drain()) {
        if (okay) backend_reason(r, "stream completion drain failed");
        okay = 0;
    }
    window->drain = xb_now() - start;
    window->drains = 1;
    if (okay && !events(r)) okay = 0;
    return okay;
}

static int measure_pipeline(const xb_options *o, xb_result *r, xb_mesh *mesh)
{
    xb_window window;
    double start, cpu, elapsed, prepare, enqueue, drain;
    unsigned long sequence, items, drains, maximum, cycle, minimum;
    xb_update_stats updates;
    int trial, okay;
    r->queue_limit = r->test.streaming ? o->queue : 1;
    if (!xb_backend_stream_begin(mesh, r->queue_limit, r->reason, sizeof(r->reason))) {
        r->failure = backend_failure();
        return 0;
    }
    okay = 0;
    cycle = xb_lighting_cycle_frames(&r->test);
    minimum = xb_lighting_min_frames(&r->test);
    sequence = 0;
    start = xb_now();
    do {
        if (!pipeline_window(r, mesh, &sequence, &window)) goto done;
    } while (xb_now() - start < o->warmup);
    for (trial = 0; trial < o->repeats; ++trial) {
        sequence = 0; items = 0; drains = 0; maximum = 0;
        prepare = enqueue = drain = 0;
        memset(&updates, 0, sizeof(updates));
        cpu = xb_cpu_now();
        start = xb_now();
        do {
            if (!pipeline_window(r, mesh, &sequence, &window)) goto done;
            items += window.items; drains += window.drains;
            if (window.maximum > maximum) maximum = window.maximum;
            prepare += window.prepare; enqueue += window.enqueue; drain += window.drain;
            add_update_stats(&updates, &window.updates);
            r->calls = window.calls;
            elapsed = xb_now() - start;
        } while (items < minimum || elapsed < o->seconds || items % cycle);
        /* elapsed spans first preparation through final completion, including
         * window fill/drain and event polling. No queued work is counted early. */
        r->cpu[trial] = (xb_cpu_now() - cpu) / (double)items;
        r->total[trial] = elapsed / (double)items;
        r->prepare[trial] = prepare / (double)items;
        r->enqueue[trial] = enqueue / (double)items;
        r->drain[trial] = drain / (double)items;
        r->updates[trial] = updates;
        r->frames += items; r->drains += drains;
        if (maximum > r->max_outstanding) r->max_outstanding = maximum;
        ++r->samples;
    }
    okay = 1;
done:
    capture_memory(r);
    xb_backend_stream_end();
    if (okay && !events(r)) okay = 0;
    return okay;
}

static int slow_frame(xb_result *r, double seconds)
{
    if (!(seconds > XB_SLOW_FRAME_SECONDS)) return 0;
    r->failure = XB_FAILURE_TIME_LIMIT;
    sprintf(r->reason, "one frame took %.2f s (limit %.0f s); case abandoned",
            seconds, XB_SLOW_FRAME_SECONDS);
    return 1;
}

static void measure(const xb_options *o, xb_result *r, const int *valid,
                    const enum xb_failure *validation_failure,
                    char validation[XB_METHODS][160])
{
    xb_mesh mesh;
    xb_frame f;
    xb_light_state state;
    double start, cpu, sum, prep, render, present;
    unsigned long frames, sequence, cycle, minimum;
    xb_update_stats updates;
    int trial, uses_mesh, preview, style_changes, animated_styles;
    const xb_case *c;
    c = &r->test;
    r->failure = XB_FAILURE_ERROR;
    animated_styles = c->lighting == XB_LIGHT_BAKED && c->styles > 0;
    cycle = xb_lighting_cycle_frames(c);
    minimum = xb_lighting_min_frames(c);
    memset(&mesh, 0, sizeof(mesh));
    uses_mesh = c->work == XB_DRAW || presentation_case(c) || c->work == XB_PIPELINE;
    if (uses_mesh && !valid[c->method]) {
        r->failure = validation_failure[c->method];
        strcpy(r->reason, validation[c->method]); return;
    }
    if ((c->work == XB_SWAP || presentation_case(c)) && !xb_backend_has_double_buffer()) {
        r->failure = XB_FAILURE_UNSUPPORTED;
        strcpy(r->reason, "two hardware/window buffers not allocated"); return;
    }
    xb_backend_memory_reset_peak();
    if (uses_mesh && !build_mesh(&mesh, o, c, r->width, r->height)) {
        strcpy(r->reason, c->area > 0 ? "calibrated triangle does not fit, or allocation/input limit failure" :
                                      "geometry allocation or input limit failure"); return;
    }
    if (budget_expired()) {
        r->failure = XB_FAILURE_TIME_LIMIT;
        strcpy(r->reason, "profile time budget reached"); goto done;
    }
    if (!xb_backend_configure(c, &mesh, r->reason, sizeof(r->reason))) {
        r->failure = backend_failure();
        goto done;
    }
    if (budget_expired()) {
        r->failure = XB_FAILURE_TIME_LIMIT;
        strcpy(r->reason, "profile time budget reached"); goto done;
    }
    capture_memory(r);
    /* configure() owns the initial upload; updates upload inside one_frame(). */
    r->triangles = mesh.triangles;
    r->bytes = mesh.bytes;
    if (uses_mesh) {
        if (!xb_mesh_projected_area(&mesh, r->width, r->height,
                                   &r->area_mean, &r->area_min, &r->area_max)) {
            strcpy(r->reason, "invalid projected area in generated mesh"); goto done;
        }
        r->input_bytes = xb_backend_input_bytes(c->method, c->batch);
    }
    xb_backend_label(c->name);
    /* Show a representative image even for tests which exclude presentation.
     * This first complete draw is also the earliest point at which a case
     * too slow to be worth measuring can be recognised. */
    start = xb_now();
    xb_backend_clear(1, c->zbuffer);
    if (uses_mesh) xb_backend_draw(c->method, c->batch);
    if (c->work == XB_UI && !xb_backend_ui(c->ui, 0)) {
        backend_reason(r, "native UI preview failed"); goto done;
    }
    xb_backend_sync();
    if (slow_frame(r, xb_now() - start)) goto done;
    if (xb_backend_has_double_buffer()) xb_backend_swap();
    xb_backend_sync();
    preview = xb_backend_events();
    if (!preview) {
        r->failure = backend_failure();
        xb_quit = 1;
        if (*xb_backend_error()) {
            strncpy(r->reason, xb_backend_error(), sizeof(r->reason) - 1);
            r->reason[sizeof(r->reason) - 1] = '\0';
        } else strcpy(r->reason, "interrupted by user");
        goto done;
    }
    /* Resize/expose from setup are consumed before warm-up; later events invalidate. */
    if (c->work == XB_PIPELINE) {
        if (!measure_pipeline(o, r, &mesh)) goto done;
        goto summarize;
    }
    sequence = 0;
    start = xb_now();
    do {
        if (!events(r)) goto done;
        if (!one_frame(o, c, &mesh, sequence++, &f)) {
            backend_reason(r, "warm-up preparation/native submission failed"); goto done;
        }
        if (slow_frame(r, f.total)) goto done;
    } while (xb_now() - start < o->warmup);
    for (trial = 0; trial < o->repeats; ++trial) {
        if (c->lighting != XB_LIGHT_OFF) sequence = 0;
        if (animated_styles) {
            /* Every trial starts with the same style cache. Otherwise the
             * final warm-up/timed phase can add a spurious reset upload. */
            style_changes = xb_lighting_update(&mesh, c, 0, &state);
            if (style_changes < 0) {
                backend_reason(r, "resetting lightstyle cache failed"); goto done;
            }
            if (style_changes & XB_UPDATE_COLORS) xb_backend_colors(&mesh);
            xb_backend_sync();
            if (!events(r)) goto done;
        }
        frames = 0; sum = 0; prep = 0; render = 0; present = 0;
        memset(&updates, 0, sizeof(updates));
        cpu = xb_cpu_now(); start = xb_now();
        do {
            if (!events(r)) goto done;
            if (!one_frame(o, c, &mesh, sequence++, &f)) {
                backend_reason(r, "preparation/native submission failed"); goto done;
            }
            if (slow_frame(r, f.total)) goto done;
            ++frames;
            sum += f.total; prep += f.prepare; render += f.render; present += f.present;
            if (tracks_updates(c)) record_preparation(&updates, f.changes, f.prepare);
            r->calls = f.calls;
        } while (frames < minimum || xb_now() - start < o->seconds || frames % cycle);
        /* A fault in the final draw/flush must not turn into a successful trial. */
        if (!events(r)) goto done;
        r->cpu[trial] = (xb_cpu_now() - cpu) / (double)frames;
        r->total[trial] = sum / (double)frames;
        r->prepare[trial] = prep / (double)frames;
        r->render[trial] = render / (double)frames;
        r->present[trial] = present / (double)frames;
        r->updates[trial] = updates;
        r->frames += frames; ++r->samples;
    }
summarize:
    r->median = xb_median(r->total, r->samples);
    r->prep_median = xb_median(r->prepare, r->samples);
    r->render_median = xb_median(r->render, r->samples);
    r->present_median = xb_median(r->present, r->samples);
    r->low = r->high = r->total[0];
    for (trial = 1; trial < r->samples; ++trial) {
        if (r->total[trial] < r->low) r->low = r->total[trial];
        if (r->total[trial] > r->high) r->high = r->total[trial];
    }
    r->passed = 1;
    r->failure = XB_FAILURE_NONE;
done:
    if (c->work != XB_PIPELINE || !r->native_peak_bytes) capture_memory(r);
    xb_mesh_free(&mesh);
}

static void csv_text(FILE *f, const char *s)
{
    fputc('"', f);
    while (*s) { if (*s == '"') fputc('"', f); fputc(*s++, f); }
    fputc('"', f);
}

static const char *lighting_name(const xb_case *c)
{
    switch (c->lighting) {
    case XB_LIGHT_BAKED: return "baked";
    case XB_LIGHT_LAMBERT: return "lambert";
    case XB_LIGHT_QUAKE: return "quake-like";
    default: return "none";
    }
}

static const char *lighting_compute(const xb_case *c)
{
    return c->lighting == XB_LIGHT_OFF ? "none" : (c->xgl_lighting ? "xgl" : "cpu");
}

static const char *lighting_sample(const xb_case *c)
{
    if (c->lighting == XB_LIGHT_OFF) return "none";
    if (c->shade == XB_SMOOTH) return "vertices";
    return c->xgl_lighting ? "device-vertex" : "centroid";
}

static int style_layers(const xb_case *c)
{
    if (c->lighting == XB_LIGHT_BAKED) return c->styles ? c->styles : 1;
    return c->lighting == XB_LIGHT_QUAKE ? 1 : 0;
}

static const char *texture_filter_name(enum xb_texture_filter filter)
{
    switch (filter) {
    case XB_TEXTURE_POINT: return "point";
    case XB_TEXTURE_BILINEAR: return "bilinear";
    case XB_TEXTURE_TRILINEAR: return "trilinear";
    default: return "off";
    }
}

static const char *failure_name(enum xb_failure failure)
{
    static const char *names[] = {
        "none", "error", "api-error", "validation-failed", "unsupported", "time-limit", "not-run"
    };
    return names[failure];
}

static const char *failure_label(enum xb_failure failure)
{
    static const char *labels[] = {
        "PASS", "ERROR", "API ERROR", "VALIDATION FAILED", "UNSUPPORTED", "TIME LIMIT", "NOT RUN"
    };
    return labels[failure];
}

static const char *ui_name(const xb_case *c)
{
    if (c->work != XB_UI && c->work != XB_FRAME) return "none";
    if (c->ui == XB_UI_MENU) return "menu";
    if (c->ui == XB_UI_CONSOLE) return "console";
    return "hud";
}

static const char *frame_path(const xb_case *c)
{
    if (c->work == XB_FRAME) return "native-ui-swap";
    if (c->work == XB_UI) return "ui-only";
    if (c->work == XB_SCENE_FRAME) return "scene-swap";
    if (c->work == XB_PIPELINE) return "pipeline-no-swap";
    if (c->work == XB_DRAW) return "draw-only";
    return "none";
}

static void result_updates(const xb_result *r, int trial, xb_update_stats *stats)
{
    int i;
    memset(stats, 0, sizeof(*stats));
    if (trial > 0) *stats = r->updates[trial - 1];
    else for (i = 0; i < r->samples; ++i) add_update_stats(stats, &r->updates[i]);
}

static void csv_row(FILE *f, const xb_result *r, const char *record, int trial,
                    double total, double prep, double render, double present, double cpu)
{
    double rate, duration, enqueue, drain;
    xb_update_stats stats;
    int pipeline;
    if (!f) return;
    pipeline = r->test.work == XB_PIPELINE;
    duration = pipeline || r->test.lighting != XB_LIGHT_OFF ? total : render;
    rate = r->triangles && duration > 0 ? (double)r->triangles / duration : 0;
    enqueue = drain = 0;
    if (r->passed && pipeline) {
        enqueue = trial > 0 ? r->enqueue[trial - 1] : xb_median(r->enqueue, r->samples);
        drain = trial > 0 ? r->drain[trial - 1] : xb_median(r->drain, r->samples);
    }
    fprintf(f, "%s,%d,%d,", record, r->width, r->height);
    csv_text(f, r->test.name);
    fprintf(f, ",%s,%d,%s,%d,%d,%d,%d,%d,%lu,%lu,%lu,%lu,",
            r->passed ? "ok" : (r->failure == XB_FAILURE_NOT_RUN ? "not-run" : "skipped"), trial, xb_method_name(r->test.method),
            r->test.batch, r->test.depth, r->test.zbuffer, r->test.connected,
            pipeline || r->test.retained,
            (unsigned long)r->triangles, (unsigned long)r->calls,
            (unsigned long)r->bytes, r->frames);
    if (r->failure == XB_FAILURE_NOT_RUN) fputs(",,,,,,", f);
    else {
        fprintf(f, "%.9f,%.9f,", total * 1000, prep * 1000);
        if (!pipeline) fprintf(f, "%.9f", render * 1000);
        fprintf(f, ",%.9f,%.9f,%.3f,", present * 1000, cpu * 1000, rate);
    }
    csv_text(f, r->reason);
    fprintf(f, ",%s,%d,%lu,%lu,",
        pipeline ? (r->test.streaming ? "pipeline-streaming" : "pipeline-serialized") :
            (r->test.lighting != XB_LIGHT_OFF ? "lighting-serialized" : "serialized"),
        r->queue_limit, r->max_outstanding, r->drains);
    if (r->failure == XB_FAILURE_NOT_RUN) fputs(",,", f);
    else fprintf(f, "%.9f,%.9f,", enqueue * 1000, drain * 1000);
    fprintf(f, "%.6f,%.6f,%.6f,%lu,", r->area_mean, r->area_min,
            r->area_max, (unsigned long)r->input_bytes);
    fprintf(f, "%s,%s,%s,%d,%d,%d,%s,%s,%s,%s,", r->test.shade == XB_SMOOTH ? "smooth" : "flat",
        lighting_name(&r->test), lighting_compute(&r->test), r->test.lights,
        r->test.moving, style_layers(&r->test), lighting_sample(&r->test),
        r->test.texture_filter != XB_TEXTURE_OFF ? "texels" :
            (r->test.vertex_material ? "vertices" : "facet"),
        r->test.cull ? "back" : "off", r->test.mixed_winding ? "mixed" : "front");
    if (r->passed && presentation_case(&r->test))
        fprintf(f, "%.9f,%.9f", XB_TARGET_FRAME_SECONDS * 1000,
                total / XB_TARGET_FRAME_SECONDS);
    else fputc(',', f);
    fprintf(f, ",%s,%s,%s,",
        r->test.texture_filter != XB_TEXTURE_OFF ? "native-xgl" : "none",
        texture_filter_name(r->test.texture_filter),
        r->test.texture_filter != XB_TEXTURE_OFF ? "unclassified" : "none");
    if (r->test.texture_filter != XB_TEXTURE_OFF)
        fprintf(f, "%d,%d", XB_TEXTURE_WIDTH, XB_TEXTURE_WIDTH);
    else fputc(',', f);
    fprintf(f, ",%s,", failure_name(r->failure));
    if (r->passed) fprintf(f, "%.3f", r->triangles && total > 0 ? (double)r->triangles / total : 0);
    fprintf(f, ",%s,%d,", pipeline || r->test.lighting != XB_LIGHT_OFF ? "total_ms" : "render_ms",
            r->test.sim_fps);
    if (r->passed && tracks_updates(&r->test)) {
        result_updates(r, trial, &stats);
        fprintf(f, "%lu,%lu,%lu,%lu,", stats.color_updates, stats.light_updates,
                stats.updated_items, stats.cached_items);
        if (stats.updated_items) fprintf(f, "%.9f", stats.updated_prepare * 1000 / stats.updated_items);
        fputc(',', f);
        if (stats.cached_items) fprintf(f, "%.9f", stats.cached_prepare * 1000 / stats.cached_items);
        fputc(',', f);
    } else fputs(",,,,,,", f);
    if (r->failure != XB_FAILURE_NOT_RUN)
        fprintf(f, "%lu,%lu", (unsigned long)r->native_current_bytes, (unsigned long)r->native_peak_bytes);
    else fputc(',', f);
    fprintf(f, ",%s,%s,", frame_path(&r->test), r->test.transparency ? "blended" : "opaque");
    if (r->test.transparency) fprintf(f, "%.6f,%d", r->test.opacity, r->test.blend_zwrite);
    else fputc(',', f);
    fprintf(f, ",%s,%s,%d,%d\n", ui_name(&r->test),
            r->test.work == XB_UI || r->test.work == XB_FRAME ? "native-text-geometry" : "none",
            r->test.base_triangles, r->test.overdraw ? r->test.base_triangles / 2 : 0);
}

static void print_result(FILE *csv, const xb_result *r)
{
    int i;
    double rate;
    xb_update_stats stats;
    const char *unit;
    if (!r->passed) {
        printf("%-38s %s: %s\n", r->test.name, failure_label(r->failure), r->reason);
        csv_row(csv, r, "summary", -1, 0, 0, 0, 0, 0);
        return;
    }
    rate = r->triangles && r->median > 0 ? (double)r->triangles / r->median : 0;
    printf("%-38s %9.3f %9.3f ", r->test.name, r->median * 1000, r->prep_median * 1000);
    if (r->test.work == XB_PIPELINE) printf("%9s ", "n/a");
    else printf("%9.3f ", r->render_median * 1000);
    printf("%9.3f %10.0f %6lu\n", r->present_median * 1000, rate, (unsigned long)r->calls);
    if (*r->reason) printf("  note: %s\n", r->reason);
    unit = r->test.work == XB_PIPELINE ? "item" : "frame";
    printf("  trial-mean range %.3f..%.3f ms; %lu %ss, %lu facets/%s, "
           "%.1f KiB portable mesh, CPU %.3f ms/%s\n",
        r->low * 1000, r->high * 1000, r->frames, unit, (unsigned long)r->triangles, unit,
        (double)r->bytes / 1024, xb_median(r->cpu, r->samples) * 1000, unit);
    printf("  native app buffers: %lu bytes current, %lu bytes case peak; excludes opaque XGL/driver storage.\n",
            (unsigned long)r->native_current_bytes, (unsigned long)r->native_peak_bytes);
    if (tracks_updates(&r->test)) {
        result_updates(r, -1, &stats);
        printf("  logical updates: %lu color, %lu native-light, %lu cached items; ",
                stats.color_updates, stats.light_updates, stats.cached_items);
        if (stats.updated_items)
            printf("updated prep %.3f ms/item; ", stats.updated_prepare * 1000 / stats.updated_items);
        if (stats.cached_items)
            printf("cached prep %.3f ms/item; ", stats.cached_prepare * 1000 / stats.cached_items);
        printf("counts exclude setup/warm-up.\n");
        if (r->test.moving || r->test.styles)
            printf("  deterministic trial minimum %lu items, completion boundary %lu items; simulated FPS %d.\n",
                    xb_lighting_min_frames(&r->test), xb_lighting_cycle_frames(&r->test), r->test.sim_fps);
    }
    if (r->triangles)
        printf("  nominal area %.3f px/facet (%.3f..%.3f); input payload %lu bytes/%s\n",
            r->area_mean, r->area_min, r->area_max, (unsigned long)r->input_bytes, unit);
    if (r->test.work == XB_PIPELINE)
        printf("  host enqueue %.3f ms/item; drain %.3f ms/item; max queued %lu/%d; "
               "%lu timed drains; no swaps\n",
            xb_median(r->enqueue, r->samples) * 1000, xb_median(r->drain, r->samples) * 1000,
            r->max_outstanding, r->queue_limit, r->drains);
    if (r->test.lighting != XB_LIGHT_OFF) {
        printf("  %s %s lighting; %s; %d %s light(s)%s; %d style layer(s); samples %s\n",
            lighting_compute(&r->test), lighting_name(&r->test),
            r->test.shade == XB_SMOOTH ? "smooth vertex colors" : "flat facet colors",
            r->test.lights, r->test.moving ? "moving" : "fixed",
            r->test.lighting == XB_LIGHT_LAMBERT ? " + ambient" : "",
            style_layers(&r->test),
            lighting_sample(&r->test));
        printf("  completed throughput includes CPU preparation, reset and completed draw.\n");
    }
    if (r->test.vertex_material)
        printf("  Material RGB sampled at each corner; interpolation includes texture color.\n");
    if (r->test.texture_filter != XB_TEXTURE_OFF)
        printf("  Native XGL %s texture mapping, %dx%d RGB image; execution unclassified.\n"
               "  Software texturing is allowed; device acceleration reports do not classify it.\n"
               "  Texture upload/mipmap setup and readback are outside timing; completed draws are timed.\n",
               texture_filter_name(r->test.texture_filter), XB_TEXTURE_WIDTH, XB_TEXTURE_WIDTH);
    if (!strncmp(r->test.name, "cull/", 5))
        printf("  Backface culling %s; %s winding. Facet rate counts submitted triangles,\n"
               "  including rejected backfaces; this is not a CPU-culling comparison.\n",
               r->test.cull ? "on" : "off", r->test.mixed_winding ? "mixed" : "all-front");
    if (r->test.work == XB_UI || r->test.work == XB_FRAME)
        printf("  Native XGL %s: stroke text and geometry; formatting/layout/submission included in render_ms.\n",
                ui_name(&r->test));
    if (r->test.overdraw)
        printf("  Overlap workload: %d quads/layers, %d base triangles%s.\n",
                r->test.base_triangles / 2, r->test.base_triangles,
                !strncmp(r->test.name, "transparency-stress/", 20) ? " (explicit stress test)" : "");
    if (presentation_case(&r->test))
        printf("  Presentation path: %s.\n", r->test.work == XB_FRAME ?
                "scene + native text/geometry HUD + swap" : "scene + swap; UI deliberately excluded");
    if (r->test.transparency)
        printf("  Blended opacity %.2f; Z writes %s; submitted order %s.\n",
                r->test.opacity, r->test.blend_zwrite ? "enabled" : "frozen",
                r->test.reverse ? "far-to-near" : "near-to-far");
    if (presentation_case(&r->test))
        printf("  15 FPS reference: %.1f%% of 66.667 ms; %.3f ms budget remaining.\n"
               "  Synthetic render workload only; engine work and polling still need time.\n",
               100.0 * r->median / XB_TARGET_FRAME_SECONDS,
               (XB_TARGET_FRAME_SECONDS - r->median) * 1000);
    for (i = 0; i < r->samples; ++i)
        csv_row(csv, r, "trial", i + 1, r->total[i], r->prepare[i],
                r->render[i], r->present[i], r->cpu[i]);
    csv_row(csv, r, "summary", -1, r->median, r->prep_median,
            r->render_median, r->present_median, xb_median(r->cpu, r->samples));
}

/* The opening picture's time, as a row like a case's and in the CSV. */
static void print_logo(FILE *csv, const xb_result *r)
{
    if (!r->passed) {
        printf("%-38s %s: %s\n", r->test.name, failure_label(r->failure), r->reason);
        csv_row(csv, r, "summary", -1, 0, 0, 0, 0, 0);
        return;
    }
    printf("%-38s %9.3f %9.3f %9.3f %9.3f %10.0f %6lu\n", r->test.name, r->median * 1000,
           r->prep_median * 1000, r->render_median * 1000, r->present_median * 1000,
           (double)r->triangles / r->median, (unsigned long)r->calls);
    printf("  note: %s\n", r->reason);
    printf("  %lu picture(s), %.1f a second; %lu triangles each in %lu calls; CPU %.3f ms each;\n"
           "  prep_ms is the motion (none when still), render_ms clear and draw, swap_ms the\n"
           "  buffer switch. Not one of the planned cases: it is in none of the totals below.\n",
           r->frames, 1 / r->median, (unsigned long)r->triangles, (unsigned long)r->calls,
           r->cpu[0] * 1000);
    csv_row(csv, r, "trial", 1, r->total[0], r->prepare[0], r->render[0], r->present[0], r->cpu[0]);
    csv_row(csv, r, "summary", -1, r->median, r->prep_median, r->render_median,
            r->present_median, r->cpu[0]);
}

static const xb_result *find_result(const xb_result *r, int count,
                                   int width, int height, const char *name)
{
    int i;
    for (i = 0; i < count; ++i)
        if (r[i].passed && r[i].width == width && r[i].height == height &&
            !strcmp(r[i].test.name, name)) return &r[i];
    return NULL;
}

/* Render time for each triangle of a mesh probe case, in microseconds: the
 * median of its trials, with the quickest and the slowest of them. Zero
 * when the case did not run. */
static double mesh_microseconds(const xb_result *r, int count, int width, int height,
                                const char *name, double *quickest, double *slowest)
{
    const xb_result *found;
    double scale, value;
    int i;
    *quickest = *slowest = 0;
    found = find_result(r, count, width, height, name);
    if (!found || !found->triangles || found->samples < 1 || !(found->render_median > 0))
        return 0;
    scale = 1e6 / (double)found->triangles;
    *quickest = *slowest = found->render[0] * scale;
    for (i = 1; i < found->samples; ++i) {
        value = found->render[i] * scale;
        if (value < *quickest) *quickest = value;
        if (value > *slowest) *slowest = value;
    }
    return found->render_median * scale;
}

/* The least number of triangles in a strip which strips send quicker than
 * `other` microseconds a triangle; zero when no length up to the longest
 * measured does. Between two measured lengths the time of a triangle is
 * taken as a fixed part plus the call's cost shared among the triangles of
 * the strip; a strip shorter than the shortest measured follows the
 * shortest pair. */
static int mesh_strip_pays(const int *lengths, const double *time, int n, double other)
{
    double call, base;
    int length, i;
    if (n < 2 || !(other > 0)) return 0;
    for (length = 1; length <= lengths[n - 1]; ++length) {
        for (i = 0; i < n - 2 && length > lengths[i + 1]; ++i) {}
        call = (time[i] - time[i + 1]) / (1.0 / lengths[i] - 1.0 / lengths[i + 1]);
        base = time[i + 1] - call / lengths[i + 1];
        if (base + call / length < other) return length;
    }
    return 0;
}

/* What a call costs beyond its triangles, in microseconds, from the times
 * of a triangle sent `few` and `many` to a call. */
static double mesh_call_cost(double few_time, double many_time, int few, int many)
{
    double cost;
    cost = (few_time - many_time) / (1.0 / few - 1.0 / many);
    return cost > -.05 && cost < .05 ? 0 : cost;
}

static const char *mesh_from(int length, char *text)
{
    if (length) sprintf(text, "from %d", length);
    else strcpy(text, "at no length");
    return text;
}

/* One line: from how many triangles a strip is quicker than another way of
 * sending the same triangles, by that way's median and by its trials. */
static void mesh_strip_line(const char *other_name, const int *lengths, const double *time,
                            int n, double other, double quickest, double slowest)
{
    char first[32], second[32];
    int median, low, high;
    if (n < 2 || !(other > 0)) return;
    median = mesh_strip_pays(lengths, time, n, other);
    low = mesh_strip_pays(lengths, time, n, slowest);
    high = mesh_strip_pays(lengths, time, n, quickest);
    if (median)
        printf("  Strips are quicker than %s, 256 to a call, from %d triangle%s to a strip",
               other_name, median, median == 1 ? "" : "s");
    else
        printf("  No strip of up to %d triangles is quicker than %s, 256 to a call",
               lengths[n - 1], other_name);
    if (low != median || high != median)
        printf(" (%s by that case's slowest trial, %s by its quickest)",
               mesh_from(low, first), mesh_from(high, second));
    printf(".\n");
    if (median == 1 || low == 1 || high == 1)
        printf("  A strip of 1 is not measured: its time is carried down from strips of %d and %d.\n",
               lengths[0], lengths[1]);
}

/* What the mesh probes say when read together. The time of a triangle sent
 * k to a call is taken to be a fixed part plus the call's own cost shared
 * among the k, so two cases of one kind give both parts. A strip call's
 * cost includes the two points it repeats. These are fits through medians
 * of a few trials: read them with the trial ranges above. */
static void mesh_findings(const xb_result *r, int count, int width, int height)
{
    static const char *const names[8] = {
        "polygons", "polygons-8", "triangle-list", "triangle-list-8",
        "strips-2", "strips-4", "strips-8", "strips-32"
    };
    static const int strip_lengths[4] = {2, 4, 8, 32};
    char name[80];
    double time[8], quickest[8], slowest[8], strip_time[4];
    int lengths[4];
    int i, n, shown;
    shown = 0;
    for (i = 0; i < 8; ++i) {
        sprintf(name, "probe/mesh/%s", names[i]);
        time[i] = mesh_microseconds(r, count, width, height, name, &quickest[i], &slowest[i]);
        if (!(time[i] > 0)) continue;
        printf("%s%s %.2f", shown ? ", " :
               "  Mesh probe, render microseconds a triangle (medians of the trials): ",
               names[i], time[i]);
        ++shown;
    }
    if (!shown) return;
    printf(".\n");
    if (time[0] > 0 && time[1] > 0)
        printf("  A polygon call costs about %.1f microseconds beyond its triangles "
               "(8 against 256 to a call).\n", mesh_call_cost(time[1], time[0], 8, 256));
    if (time[2] > 0 && time[3] > 0)
        printf("  A triangle-list call costs about %.1f microseconds beyond its triangles "
               "(8 against 256 to a call).\n", mesh_call_cost(time[3], time[2], 8, 256));
    n = 0;
    for (i = 0; i < 4; ++i) {
        if (!(time[4 + i] > 0)) continue;
        lengths[n] = strip_lengths[i];
        strip_time[n++] = time[4 + i];
    }
    if (n < 2) return;
    printf("  A strip call costs about %.1f microseconds beyond its triangles "
           "(strips of %d against strips of %d)",
           mesh_call_cost(strip_time[0], strip_time[1], lengths[0], lengths[1]),
           lengths[0], lengths[1]);
    if (n > 3)
        printf(", and about %.1f among longer strips (%d against %d)",
               mesh_call_cost(strip_time[n - 2], strip_time[n - 1],
                              lengths[n - 2], lengths[n - 1]),
               lengths[n - 2], lengths[n - 1]);
    printf(".\n");
    mesh_strip_line("polygons", lengths, strip_time, n, time[0], quickest[0], slowest[0]);
    mesh_strip_line("a triangle list", lengths, strip_time, n, time[2], quickest[2], slowest[2]);
}

/* What lights and translucent water cost on this device: the questions the
 * short profiles put, read off the rows that answer them. */
static void board_findings(const xb_result *r, int count, int width, int height)
{
    static const char *const light_names[7] = {
        "unlit-color-points", "lit-lights-off-1", "lit-point-1", "lit-point-4",
        "lit-point-8", "lit-point-16", NULL
    };
    static const char *const light_labels[6] = {
        "unlit", "lit with no light on", "1 point light", "4 point lights",
        "8 point lights", "16 point lights"
    };
    static const int light_counts[6] = {0, 0, 1, 4, 8, 16};
    const xb_result *a, *b;
    char name[80];
    double time[6], quickest, slowest;
    int i, last, shown;
    shown = 0;
    for (i = 0; light_names[i]; ++i) {
        sprintf(name, "probe/lighting/%s", light_names[i]);
        time[i] = mesh_microseconds(r, count, width, height, name, &quickest, &slowest);
        if (!(time[i] > 0)) continue;
        printf("%s%s %.2f", shown ? ", " :
               "  Lights probe, render microseconds a triangle (medians of the trials): ",
               light_labels[i], time[i]);
        ++shown;
    }
    if (shown) printf(".\n");
    last = -1; shown = 0;
    for (i = 2; i < 6; ++i) {
        if (!(time[i] > 0)) continue;
        if (last >= 0) {
            printf("%sabout %.2f from %d to %d", shown ? ", " :
                   "  Each further point light adds, in microseconds a triangle: ",
                   (time[i] - time[last]) / (light_counts[i] - light_counts[last]),
                   light_counts[last], light_counts[i]);
            ++shown;
        }
        last = i;
    }
    if (shown) printf(".\n");
    a = find_result(r, count, width, height, "probe/mesh/polygons");
    b = find_result(r, count, width, height, "probe/water/blended-mesh");
    if (a && b && a->render_median > 0 && b->render_median > 0)
        printf("  Water probe: the same %lu small triangles take %.2fx as long blended as opaque\n"
               "    (%.3f against %.3f ms; probe/water/blended-mesh against probe/mesh/polygons).\n",
               (unsigned long)b->triangles, b->render_median / a->render_median,
               b->render_median * 1000, a->render_median * 1000);
    a = find_result(r, count, width, height, "transparency/opaque/far-to-near");
    b = find_result(r, count, width, height, "transparency/blended-zfreeze/far-to-near");
    if (a && b && a->render_median > 0 && b->render_median > 0)
        printf("  Four large layers, each over more than half the window, take %.2fx as long\n"
               "    blended as opaque (%.3f against %.3f ms): what blending costs in pixels.\n",
               b->render_median / a->render_median,
               b->render_median * 1000, a->render_median * 1000);
    a = find_result(r, count, width, height, "overhead/swap");
    if (a && a->median > 0)
        printf("  Buffer switches alone come one every %.2f ms, %.1f a second: no frame\n"
               "    rate on this display can be higher.\n", a->median * 1000, 1.0 / a->median);
}

static void findings(const xb_result *r, int count, int width, int height)
{
    int i, d, update, shade, lights;
    const xb_result *best, *poly, *connected, *a, *b;
    char name[80];
    double ratio;
    best = NULL; connected = NULL;
    printf("\nFindings for %dx%d (synthetic workload, not Quake FPS):\n", width, height);
    for (i = 0; i < count; ++i) {
        if (!r[i].passed || r[i].width != width || r[i].height != height) continue;
        if (!strncmp(r[i].test.name, "submit/", 7) && r[i].render_median > 0 &&
            (!best || r[i].render_median < best->render_median)) best = &r[i];
        if (!strncmp(r[i].test.name, "connected/", 10) && r[i].render_median > 0 &&
            (!connected || r[i].render_median < connected->render_median)) connected = &r[i];
        if (r[i].samples > 1 && r[i].median > 0 && (r[i].high - r[i].low) / r[i].median > .15)
            printf("  Variable timing: %s (trial-mean range exceeds 15%% of median).\n", r[i].test.name);
    }
    if (best) {
        printf("  Lowest measured independent-mesh render time: %s, %.3f ms.\n",
            best->test.name, best->render_median * 1000);
        poly = find_result(r, count, width, height, "submit/polygon/batch-1");
        if (poly && best->render_median > 0)
            printf("  %.2fx throughput relative to individual polygon calls.\n",
                poly->render_median / best->render_median);
        printf("  This is a candidate, not a statistically established universal winner.\n");
    }
    if (connected)
        printf("  Lowest measured connected-grid render time: %s, %.3f ms.\n",
            connected->test.name, connected->render_median * 1000);
    if (best || connected)
        printf("  Leo expands strips before geometry processing: compact input may save\n"
               "  input bandwidth/submission work, not downstream shared-vertex transforms.\n");
    a = find_result(r, count, width, height, "submit/multi_polygon/batch-128");
    b = find_result(r, count, width, height, "storage/multi_polygon/retained-arrays");
    if (a && b && a->render_median > 0)
        printf("  Retained/volatile native-array render-time ratio: %.2f (same mesh/batch).\n",
            b->render_median / a->render_median);
    a = find_result(r, count, width, height, "subdivide/cached/depth-0");
    if (a) {
        for (d = 1; d <= 2; ++d) {
            sprintf(name, "subdivide/cached/depth-%d", d);
            b = find_result(r, count, width, height, name);
            if (b && a->render_median > 0)
                printf("  Depth %d: %lu facets, %.2fx baseline render time.\n",
                    d, (unsigned long)b->triangles, b->render_median / a->render_median);
        }
    }
    a = find_result(r, count, width, height, "subdivide/cached/depth-1");
    b = find_result(r, count, width, height, "subdivide/rebuild/depth-1");
    if (a && b && a->median > 0)
        printf("  Rebuilding depth-1 geometry each frame costs %.2fx the cached total; "
               "rebuild preparation %.3f ms/frame.\n", b->median / a->median, b->prep_median * 1000);

    a = find_result(r, count, width, height, "overdraw/z-on");
    b = find_result(r, count, width, height, "overdraw/far-to-near/z-on");
    if (a && b && a->render_median > 0)
        printf("  Far-to-near/near-to-far overdraw time ratio: %.2f (same geometry).\n",
            b->render_median / a->render_median);
    a = find_result(r, count, width, height, "area/100px");
    if (a && a->render_median > 0) {
        b = find_result(r, count, width, height, "shape/100px/horizontal-16x1");
        if (b) printf("  Equal 100px area: wide/square render-time ratio %.2f.\n",
                      b->render_median / a->render_median);
        b = find_result(r, count, width, height, "shape/100px/vertical-1x16");
        if (b) printf("  Equal 100px area: tall/square render-time ratio %.2f.\n",
                      b->render_median / a->render_median);
    }
    for (update = 0; update <= 1; ++update) {
        for (d = 0; d <= 2; ++d) {
            sprintf(name, "pipeline/serialized/%s/depth-%d", update ? "relight" : "cached", d);
            a = find_result(r, count, width, height, name);
            sprintf(name, "pipeline/streaming/%s/depth-%d", update ? "relight" : "cached", d);
            b = find_result(r, count, width, height, name);
            if (a && b && b->median > 0)
                printf("  %s depth-%d: queue %d gives %.2fx completed throughput vs queue 1\n"
                       "    (same clear+mesh work, single thread, no swaps; %.3f vs %.3f ms/item).\n",
                    update ? "Relit" : "Cached", d, b->queue_limit, a->median / b->median,
                    b->median * 1000, a->median * 1000);
        }
    }
    a = find_result(r, count, width, height,
                    "pipeline/serialized/quake-cpu-smooth/depth-1");
    b = find_result(r, count, width, height,
                    "pipeline/streaming/quake-cpu-smooth/depth-1");
    if (a && b && b->median > 0)
        printf("  Quake-like smooth depth-1: queue %d gives %.2fx completed throughput vs queue 1\n"
               "    (%.3f vs %.3f ms/item; CPU light evaluation and completion included, no swaps).\n",
                b->queue_limit, a->median / b->median, b->median * 1000, a->median * 1000);
    a = find_result(r, count, width, height,
                    "lighting/submit/multi_polygon/cpu-smooth/point-1/depth-1");
    b = find_result(r, count, width, height,
                    "lighting/submit/multi_polygon/xgl-smooth/point-1/depth-1");
    if (a && b && b->median > 0)
        printf("  Sampled vertex materials, smooth Lambert point light: XGL %.2fx CPU total throughput\n"
               "    (%.3f vs %.3f ms; identical eight-position cycles, including preparation).\n",
                a->median / b->median, b->median * 1000, a->median * 1000);
    for (shade = 0; shade < 2; ++shade) {
        sprintf(name, "scene/texture/%s/depth-1", shade ? "vertex-smooth" : "facet-flat");
        a = find_result(r, count, width, height, name);
        sprintf(name, "texture-map/%s/frame/depth-1", shade ? "vertex-smooth" : "facet-flat");
        b = find_result(r, count, width, height, name);
        if (a && b)
            printf("  Sampled %s depth-1 scene+swap %.3f ms; scene+native-UI+swap %.3f ms.\n"
                   "    Difference includes any presentation timing variation; both paths validated.\n",
                    shade ? "smooth" : "flat", a->median * 1000, b->median * 1000);
    }
    for (shade = 0; shade < 2; ++shade) {
        for (lights = 0; lights <= 4; ++lights) {
            if (lights == 3) continue;
            if (lights == 0)
                sprintf(name, "lighting/matched/cpu-%s/directional/depth-1", shade ? "smooth" : "flat");
            else sprintf(name, "lighting/matched/cpu-%s/point-%d/depth-1", shade ? "smooth" : "flat", lights);
            a = find_result(r, count, width, height, name);
            if (lights == 0)
                sprintf(name, "lighting/matched/xgl-%s/directional/depth-1", shade ? "smooth" : "flat");
            else sprintf(name, "lighting/matched/xgl-%s/point-%d/depth-1", shade ? "smooth" : "flat", lights);
            b = find_result(r, count, width, height, name);
            if (a && b && b->median > 0) {
                printf("  Lambert %s, %d %s light(s), depth 1: XGL %.2fx CPU total throughput\n"
                       "    (%.3f vs %.3f ms, including light/color update costs).\n",
                    shade ? "smooth" : "flat", lights ? lights : 1,
                    lights ? "positional" : "directional", a->median / b->median,
                    b->median * 1000, a->median * 1000);
                if (lights && !shade)
                    printf("    Flat positional samples differ: CPU centroid, XGL device-selected vertex.\n");
            }
        }
        sprintf(name, "lighting/baked/cpu-%s/cached/depth-1", shade ? "smooth" : "flat");
        a = find_result(r, count, width, height, name);
        sprintf(name, "lighting/baked/cpu-%s/styles-4/depth-1", shade ? "smooth" : "flat");
        b = find_result(r, count, width, height, name);
        if (a && b && a->median > 0)
            printf("  Baked %s: animated four-layer/cached total-time ratio %.2f (different layer workloads).\n",
                shade ? "smooth" : "flat", b->median / a->median);
    }
    a = find_result(r, count, width, height, "lighting/baked/cpu-flat/cached/depth-1");
    b = find_result(r, count, width, height, "lighting/baked/cpu-smooth/cached/depth-1");
    if (a && b && a->median > 0)
        printf("  Cached baked smooth/flat total-time ratio %.2f; compare lighting gradients visually.\n",
            b->median / a->median);
    for (d = 0; d <= 2; ++d) {
        sprintf(name, "frame/relight/depth-%d", d);
        a = find_result(r, count, width, height, name);
        if (a && a->median > 0) {
            ratio = a->present_median / a->median;
            printf("  Relit depth-%d synthetic frame: %.3f ms; presentation %.0f%%.\n",
                d, a->median * 1000, ratio * 100);
            printf("    Leaves %.3f ms of a 15 FPS budget for game/visibility/audio "
                   "(this scene only).\n", 1000.0 / 15.0 - a->median * 1000);
        }
    }
    mesh_findings(r, count, width, height);
    board_findings(r, count, width, height);
    printf("  Choose depth 1 only if its measured frame budget leaves enough CPU time;\n"
           "  reserve depth 2 for selected surfaces and retain a complete coarse mesh.\n");
}

static void compare_sizes(const xb_result *r, int count)
{
    int i;
    const xb_result *large;
    printf("\nResolution comparison: 640x480 / 320x240 (4x window area)\n");
    for (i = 0; i < count; ++i) {
        if (!r[i].passed || r[i].width != 320 || r[i].height != 240) continue;
        large = find_result(r, count, 640, 480, r[i].test.name);
        if (!large || r[i].median <= 0) continue;
        printf("  %-38s ", r[i].test.name);
        if (r[i].test.work == XB_PIPELINE || r[i].render_median <= 0) printf("render    n/a; ");
        else printf("render %6.2fx; ", large->render_median / r[i].render_median);
        printf("total %6.2fx%s\n", large->median / r[i].median,
            r[i].test.area > 0 ? " (fixed triangle area/count)" : "");
    }
    printf("  Weak render-time scaling is consistent with geometry/CPU/dispatch limits;\n"
           "  stronger scaling indicates pixel-work sensitivity. Neither identifies a\n"
           "  unique bottleneck. Swap timing can be quantized by display refresh.\n"
           "  Calibrated area/shape cases keep triangle area/count fixed; clears still grow.\n"
           "  Native UI covers different areas at each size; its text/layout work need not scale by four.\n");
}

/* -norest keeps the device drawing for the whole run, so the person is told
 * and asked first. The question goes to the terminal: to stderr, and to the
 * controlling terminal as well when stderr has been sent to a file and the
 * answer is typed. Anything but y, or no answer, is no. */
static int norest_agreed(double drawing)
{
    static const char question[] =
        "-norest: the board will draw nonstop for the whole run, about %.0f seconds of\n"
        "drawing besides setup, with none of the rests xglbench takes between cases.\n"
        "Continue? [y/N] ";
    FILE *terminal;
    int c, answer;
    fprintf(stderr, question, drawing);
    fflush(stderr);
    if (isatty(0) && !isatty(2) && (terminal = fopen("/dev/tty", "w")) != NULL) {
        fprintf(terminal, question, drawing);
        fclose(terminal);
    }
    do c = getchar(); while (c == ' ' || c == '\t');
    answer = c;
    while (c != '\n' && c != EOF) c = getchar();
    /* A typed answer ends the line on the screen; a piped one does not. */
    if (!isatty(0)) fputc('\n', stderr);
    return answer == 'y' || answer == 'Y';
}

/* The summary sheet: what the board does in the units a reader thinks in,
 * beside a Sun ZX taken as 1.0x. The ZX's figures are measurements, not
 * specifications: xglbench runs of November 2026 on a SPARCstation 10 with
 * one 60 MHz SM61 in a 320x240 window, as docs/hardware.md records them.
 * What was not measured there has no figure here. */
#define XB_ZX_TRIANGLE_US 4.24     /* 2,048 unlit smooth triangles of 22 pixels in 8.69 ms */
#define XB_ZX_LIT_US 2.3           /* ambient light only, 13.3 to 13.6 ms, less the unlit time */
#define XB_ZX_LIGHT_US 1.84        /* one point light 15.7 ms, four 27.0 ms */
#define XB_ZX_CALL_US 33.0
#define XB_ZX_STATE_US 540.0
#define XB_ZX_CLEAR_MS .42         /* the board's fast clear: the same in a larger window */
#define XB_ZX_DEPTH_CLEAR_MPIXEL 27.4 /* 320x240 in 2.8 ms: grows with the window */
#define XB_ZX_SWITCH_MS 13.12

/* A whole number with commas: a rate to three figures, a count as it is. */
static const char *summary_number(double value, int exact, char *text)
{
    double unit;
    unsigned long n;
    unit = 1;
    while (!exact && value / unit >= 1000) unit *= 10;
    n = (unsigned long)(floor(value / unit + .5) * unit + .5);
    if (n >= 1000000000UL)
        sprintf(text, "%lu,%03lu,%03lu,%03lu", n / 1000000000UL, n / 1000000UL % 1000UL,
                n / 1000UL % 1000UL, n % 1000UL);
    else if (n >= 1000000UL)
        sprintf(text, "%lu,%03lu,%03lu", n / 1000000UL, n / 1000UL % 1000UL, n % 1000UL);
    else if (n >= 1000UL) sprintf(text, "%lu,%03lu", n / 1000UL, n % 1000UL);
    else sprintf(text, "%lu", n);
    return text;
}

/* How many times as fast as the ZX: above 1 is faster. */
static const char *summary_times(double zx, double here, char *text)
{
    double times;
    if (!(zx > 0) || !(here > 0)) { text[0] = '\0'; return text; }
    times = zx / here;
    sprintf(text, times >= 9.95 ? "%.0fx" : times >= .995 ? "%.1fx" : "%.2fx", times);
    return text;
}

/* The sheet is for an 80-column terminal: these columns come to 79, and the
 * texts put in them are worded to fit. */
#define XB_SUMMARY_ROW "%-33s %-20s %-18s %5s"

static void summary_row(int *rows, const char *measure, const char *here,
                        const char *zx, const char *beside)
{
    char line[256];
    size_t n;
    if (!(*rows)++) {
        sprintf(line, XB_SUMMARY_ROW, "Measure", "This board", "Sun ZX", "ZX=1x");
        puts(line);
    }
    sprintf(line, XB_SUMMARY_ROW, measure, here, zx ? zx : "not measured", beside);
    for (n = strlen(line); n && line[n - 1] == ' '; --n) line[n - 1] = '\0';
    puts(line);
}

static void summary(const xb_result *r, int count, int width, int height, const char *device)
{
    static const char *const strip_names[2] = {"probe/mesh/strips-32", "probe/mesh/strips-8"};
    static const int strip_lengths[2] = {32, 8};
    static const char *const point_names[4] = {
        "probe/lighting/lit-point-16", "probe/lighting/lit-point-8",
        "probe/lighting/lit-point-4", "probe/lighting/lit-point-1"
    };
    static const int point_counts[4] = {16, 8, 4, 1};
    const xb_result *a, *b;
    char here[96], zx[96], beside[32], n1[32], n2[32], measure[64];
    double unlit, lit, one, more, few, many, value, low, high, area;
    int rows, i;
    rows = 0;
    area = (double)width * height;
    printf("\nSummary for %dx%d on %s%s(synthetic tests, not Quake FPS)\n", width, height, device,
           strlen(device) > 28 ? "\n" : " ");
    printf("Sun ZX: in a SPARCstation 10 with one 60 MHz SM61, measured at 320x240.\n"
           "ZX=1x: how many times as fast as the ZX this board is; above 1 is faster.\n"
           "/s: in one second. us: microseconds. Mpixel: a million pixels.\n");
    if (width != 320 || height != 240)
        printf("This window has %.1f times the pixels of the ZX's, so its triangles are that\n"
               "much larger: the triangle rows are not like for like.\n", area / 76800.0);
    unlit = mesh_microseconds(r, count, width, height, "probe/lighting/unlit-color-points", &low, &high);
    if (unlit > 0) {
        sprintf(here, "%s/s, %.2f us", summary_number(1e6 / unlit, 0, n1), unlit);
        sprintf(zx, "%s/s, %.2f us", summary_number(1e6 / XB_ZX_TRIANGLE_US, 0, n2), XB_ZX_TRIANGLE_US);
        summary_row(&rows, "Small smooth triangles, unlit", here, zx,
                    summary_times(XB_ZX_TRIANGLE_US, unlit, beside));
    }
    for (i = 0; i < 2; ++i) {
        value = mesh_microseconds(r, count, width, height, strip_names[i], &low, &high);
        if (!(value > 0)) continue;
        sprintf(measure, "The same in strips of %d", strip_lengths[i]);
        sprintf(here, "%s/s, %.2f us", summary_number(1e6 / value, 0, n1), value);
        summary_row(&rows, measure, here, NULL, "");
        break;
    }
    few = mesh_microseconds(r, count, width, height, "probe/mesh/polygons-8", &low, &high);
    many = mesh_microseconds(r, count, width, height, "probe/mesh/polygons", &low, &high);
    if (few > 0 && many > 0) {
        value = mesh_call_cost(few, many, 8, 256);
        if (value > 0) sprintf(here, "%.1f us", value);
        else strcpy(here, "too small to measure");
        sprintf(zx, "%.0f us", XB_ZX_CALL_US);
        summary_row(&rows, "One drawing call", here, zx,
                    summary_times(XB_ZX_CALL_US, value, beside));
    }
    lit = mesh_microseconds(r, count, width, height, "probe/lighting/lit-lights-off-1", &low, &high);
    if (unlit > 0 && lit > 0) {
        sprintf(here, "%+.2f us a triangle", lit - unlit);
        sprintf(zx, "%+.1f us", XB_ZX_LIT_US);
        summary_row(&rows, "Illumination, no light on", here, zx,
                    summary_times(XB_ZX_LIT_US, lit - unlit, beside));
    }
    one = mesh_microseconds(r, count, width, height, point_names[3], &low, &high);
    more = 0;
    for (i = 0; i < 3 && !(more > 0); ++i)
        more = mesh_microseconds(r, count, width, height, point_names[i], &low, &high);
    if (one > 0 && (more > 0 || lit > 0)) {
        value = more > 0 ? (more - one) / (point_counts[i - 1] - 1) : one - lit;
        sprintf(here, "%+.2f us a triangle", value);
        sprintf(zx, "%+.2f us", XB_ZX_LIGHT_US);
        summary_row(&rows, "Each point light", here, zx,
                    summary_times(XB_ZX_LIGHT_US, value, beside));
    }
    a = find_result(r, count, width, height, "probe/state/lit-unlit-grouped");
    b = find_result(r, count, width, height, "probe/state/lit-unlit-alternating");
    if (a && b && a->render_median > 0 && b->render_median > 0) {
        value = (b->render_median - a->render_median) * 1e6 / 14;
        if (value >= .5) sprintf(here, "%.0f us", value);
        else strcpy(here, "too small to measure");
        sprintf(zx, "%.0f us", XB_ZX_STATE_US);
        summary_row(&rows, "Change between lit and unlit", here, zx,
                    summary_times(XB_ZX_STATE_US, value >= .5 ? value : 0, beside));
    }
    a = find_result(r, count, width, height, "fill/large/z-on");
    if (a && a->render_median > 0 && a->area_mean > 0) {
        value = a->triangles * a->area_mean / a->render_median / 1e6;
        if (value < 100) sprintf(here, "%.1f Mpixel/s", value);
        else sprintf(here, "%s Mpixel/s", summary_number(value, 0, n2));
        sprintf(measure, "Filling, %s-pixel triangles", summary_number(a->area_mean, 1, n1));
        summary_row(&rows, measure, here, NULL, "");
    }
    a = find_result(r, count, width, height, "overhead/color-depth-clear");
    if (a && a->median > 0) {
        sprintf(here, "%.2f ms", a->median * 1000);
        sprintf(zx, "%.2f ms", XB_ZX_CLEAR_MS);
        summary_row(&rows, "Clear, color and depth", here, zx,
                    summary_times(XB_ZX_CLEAR_MS, a->median * 1000, beside));
    }
    a = find_result(r, count, width, height, "overhead/depth-clear");
    if (a && a->median > 0) {
        value = area / XB_ZX_DEPTH_CLEAR_MPIXEL / 1000;
        /* The ZX's time is for this window's pixels at its 27 Mpixel a second. */
        sprintf(here, "%.2f ms", a->median * 1000);
        sprintf(zx, "%.2f ms", value);
        summary_row(&rows, "Clear, depth only", here, zx,
                    summary_times(value, a->median * 1000, beside));
    }
    a = find_result(r, count, width, height, "transparency/opaque/far-to-near");
    b = find_result(r, count, width, height, "transparency/blended-zfreeze/far-to-near");
    if (a && b && a->render_median > 0 && b->render_median > 0) {
        sprintf(here, "%.2fx opaque time", b->render_median / a->render_median);
        summary_row(&rows, "Blending, four large layers", here, NULL, "");
    }
    a = find_result(r, count, width, height, "frame/cached/depth-1");
    if (a && a->render_median > 0) {
        sprintf(here, "%.1f ms to draw", a->render_median * 1000);
        sprintf(measure, "Frame: %s triangles and HUD", summary_number((double)a->triangles, 1, n1));
        summary_row(&rows, measure, here, NULL, "");
    }
    a = &xb_logo_result;
    if (a->passed && a->width == width && a->height == height) {
        sprintf(measure, "Logo %s, %s lit triangles", a->test.moving ? "moving" : "picture",
                summary_number((double)a->triangles, 1, n1));
        sprintf(here, "%s/s, %.1f ms",
                summary_number((double)a->triangles / a->median, 0, n2), a->median * 1000);
        summary_row(&rows, measure, here, NULL, "");
    }
    a = find_result(r, count, width, height, "overhead/swap");
    if (a && a->median > 0) {
        sprintf(here, "%.1f/s, %.2f ms", 1 / a->median, a->median * 1000);
        sprintf(zx, "%.1f/s, %.2f ms", 1000 / XB_ZX_SWITCH_MS, XB_ZX_SWITCH_MS);
        summary_row(&rows, "Buffer switches (display's rate)", here, zx, "");
    }
    if (!rows) printf("None of the cases this sheet draws on completed at this size.\n");
}

int main(int argc, char **argv)
{
    xb_options o;
    xb_case cases[XB_MAX_CASES];
    xb_result *results, *r;
    FILE *csv;
    int parsed, count, selected, i, s, m, nresult, w, h, successes, sizes;
    int valid[XB_METHODS], order[XB_MAX_CASES], planned, attempted, failures[XB_FAILURE_NOT_RUN + 1];
    enum xb_failure validation_failure[XB_METHODS];
    double run_start, active_start, active, nominal, budget, logo_idle;
    char validation[XB_METHODS][160], device[80];
    struct utsname host;
    int report, quiet;
    parsed = options(argc, argv, &o);
    if (parsed == 2) return 0;
    if (!parsed) { usage(stderr); return 2; }
    if (o.demo) return demo(&o);
    count = make_cases(cases);
    for (i = 0; i < count; ++i) {
        cases[i].sim_fps = o.sim_fps;
        if (!cases[i].base_triangles) cases[i].base_triangles = o.base_triangles;
    }
    selected = select_cases(cases, count, &o, order);
    if (selected < 0) return 1;
    if (o.list_only)
        for (i = 0; i < selected; ++i) puts(cases[order[i]].name);
    if (!selected) { fprintf(stderr, "No test names match the filter.\n"); return 2; }
    if (o.list_only) return 0;
    /* With -summary everything but the sheet is written to nowhere: the
     * report is made as ever, so the run and its CSV are the same. */
    report = -1;
    if (o.summary_only) {
        fflush(stdout);
        report = dup(1);
        quiet = open("/dev/null", O_WRONLY);
        if (report < 0 || quiet < 0 || dup2(quiet, 1) < 0) { perror("-summary"); return 1; }
        close(quiet);
        xb_summary_only = 1;
    }
    sizes = o.force_size || o.profile <= XB_MEDIUM ? 1 : 2;
    planned = selected * sizes;
    active = o.warmup + o.seconds * o.repeats;
    nominal = active * 2;
    if (nominal < o.rest || o.norest) nominal = o.rest;
    nominal = planned * active + (planned - 1) * nominal;
    budget = profile_budget(&o);
    if (o.norest && !norest_agreed(nominal)) {
        fprintf(stderr, "Not run.\n");
        return 1;
    }
    printf("Profile: %s; %d selected cases x %d resolution(s) = %d planned\n",
        profile_name(o.profile), selected, sizes, planned);
    printf("Nominal active + minimum rest: %.1f seconds before setup, validation and slow-frame overhead.\n",
        nominal);
    if (budget > 0)
        printf("Time limit: %.0f seconds including setup and rests; incomplete tests are discarded.\n", budget);
    if (o.custom_timing) printf("Custom trial/rest settings; profile time limit is unchanged.\n");
    if (o.norest)
        printf("No rest after setup or between cases, with -norest: the device is not rested for\n"
               "twice the time it worked, as it is without. The cases and trials are the profile's.\n");
    else
        printf("Rest after setup and between cases: at least %.2f seconds or twice preceding active time.\n",
               o.rest);
    printf("Rest time is outside measurements; no temperature monitoring or thermal guarantee.\n"
           "Watchdog: force process exit after 10 seconds of shutdown grace.\n");
    fflush(stdout);
    csv = NULL;
    if (o.csv_path) {
        csv = fopen(o.csv_path, "w");
        if (!csv) { perror(o.csv_path); return 1; }
        fprintf(csv, "record,width,height,test,status,trial,method,batch,depth,zbuffer,connected,retained,"
                     "triangles,calls,mesh_bytes,frames_all_trials,total_ms,prepare_ms,render_ms,"
                     "present_ms,cpu_ms,triangles_per_second,reason,");
        fprintf(csv, "timing_mode,queue_limit,max_queued,drain_calls,enqueue_ms,drain_ms,"
                     "nominal_area_mean_px,nominal_area_min_px,nominal_area_max_px,input_payload_bytes,");
        fprintf(csv, "shading,lighting_model,lighting_compute,light_count,light_motion,style_layers,lighting_sample,"
                     "material_sample,cull,winding,frame_budget_ms,frame_budget_fraction,"
                     "texture_mapping,texture_filter,texture_execution,texture_width,texture_height,failure_kind,"
                     "completed_facets_sec,rate_basis,sim_fps,color_update_items,light_update_items,"
                     "updated_color_light_items,cached_color_light_items,updated_prepare_ms,cached_prepare_ms,"
                     "native_current_bytes,native_peak_bytes,frame_path,transparency,opacity,blend_zwrite,"
                     "ui_kind,ui_method,base_triangles,overlap_layers\n");
    }
    results = (xb_result *)calloc((size_t)planned, sizeof(*results));
    if (!results) { if (csv) fclose(csv); fprintf(stderr, "Out of memory.\n"); return 1; }
    run_start = xb_now();
    if (budget > 0) xb_deadline = run_start + budget;
    if (!xb_watchdog_start((unsigned int)budget)) {
        perror("cannot start run watchdog");
        free(results); if (csv) fclose(csv); return 1;
    }
    if (!xb_backend_open(&o, o.width, o.height)) {
        fprintf(stderr, "XGL setup failed: %s\n", xb_backend_error());
        xb_backend_close(); free(results); if (csv) fclose(csv);
        xb_watchdog_stop(); return 1;
    }
    device[0] = '\0';
    strncat(device, xb_backend_device(), sizeof(device) - 1);
    /* The opening picture: five seconds of the run's time in motion, set
     * off the same way every run so that its time can be compared; or
     * three seconds still, which are also three of the device's rest. */
    logo_idle = 0;
    if (!o.nologo) {
        xb_logo_chance(0);
        logo_idle = logo_show(&o, o.noanimate ? XB_LOGO_STILL_SECONDS : XB_LOGO_SECONDS, !o.noanimate,
                              &xb_logo_result);
    }
    printf("xglbench %s - native XGL geometry and lighting investigation\n", xb_version);
    if (uname(&host) == 0)
        printf("Host: %s %s %s %s\n", host.nodename, host.sysname, host.release, host.machine);
    printf("Build: %s %s; pointer %lu bytes; float %lu bytes\n", __DATE__, __TIME__,
        (unsigned long)sizeof(void *), (unsigned long)sizeof(float));
    xb_backend_info(stdout);
    printf("Settings: %d base triangles; %.3f seconds/trial; %d repeats; %.3f seconds warm-up; queue %d\n",
        o.base_triangles, o.seconds, o.repeats, o.warmup, o.queue);
    printf("Native UI uses XGL stroke text and geometry; no HUD/menu/console raster copies.\n"
           "Normal transparency cases use four overlapping quads (8 base triangles);\n"
           "transparency-stress/* retains the global base count for explicit stress tests.\n");
    printf("Simulation: %d FPS; styles tick at 10 Hz without wall-clock pacing.\n", o.sim_fps);
    printf("Sampled-color cases use CPU material RGB; texture-map cases also compare native XGL texturing.\n"
           "All timed rendering waits for completion. No result is a GPU-only timer.\n"
           "Totals include reset clears; draw render_ms excludes the reset. frame/* includes\n"
           "clear+draw+native UI in render_ms and swap in present_ms. scene/* excludes UI.\n"
           "UI formatting/layout and drawing are timed in render_ms; prep_ms covers scene preparation.\n"
           "Their event polling is untimed. done/sec always uses completed total_ms.\n"
           "CSV preserves the old triangles_per_second with rate_basis, and adds completed_facets_sec.\n");
    printf("Pipeline cases use one thread, retained slots and bounded post/drain windows.\n"
           "Their total includes clear+draw, preparation, event polling and final completion;\n"
           "done/sec uses this completed-item total, with render_ms empty (no swaps).\n"
           "Enqueue/drain are host intervals, not GPU-stage times. max_queued counts software\n"
           "submissions since a drain, not hardware occupancy. Queue 1 is the matched control.\n");
    printf(
           "Preparation includes native-array conversion/allocation where applicable.\n"
           "Rebuild cases also recreate portable list AND strip representations; this\n"
           "is harness preparation cost, not an optimized engine implementation.\n"
           "Statistics are medians/ranges of per-trial means, not frame-latency percentiles.\n"
           "Mesh bytes count portable arrays. Native current/case-peak bytes count application arrays,\n"
           "descriptors and queue slots; exclude opaque XGL objects, driver storage and allocator overhead.\n"
           "Native peak resets before configuration, including live allocations during case transitions.\n");
    printf("Nominal area is reference orthographic pixel area before transforms/clipping.\n"
           "Calibrated area/shape cases keep exact geometric area and count at both sizes;\n"
           "overlap is intentional when necessary, at equal Z with LEQUAL depth testing.\n"
           "Input payload estimates exclude descriptors/driver packing; they are not measured\n"
           "SBus or DMA traffic. Posting or retaining arrays does not prove DMA is active.\n");
    printf("Whitepaper context: 210K isolated 100px lit Gouraud/Z/depth-cued triangles/sec\n"
           "was a VRAM-limited historical result. These tests do not reproduce that exact\n"
           "workload; treat it as context, not an expected result or a pass/fail threshold.\n");
    printf("Lighting cases separate CPU flat/smooth colors from XGL facet/vertex illumination.\n"
           "Original smooth cases preserve facet material; vertex-material cases also interpolate texture color.\n"
           "Compare completed total_ms: XGL light-state changes and CPU recoloring are preparation.\n"
           "Point-lit flat pairs share equations but\n"
           "not sample locations (CPU centroid vs device-chosen XGL vertex).\n");
    printf("Lambert tests use ambient+diffuse only; Quake-like radius falloff is a separate model.\n"
           "Baked/style samples are procedural. No BSP loading or baked+XGL-light hybrid is implied.\n"
           "Lightstyles use deterministic 10 Hz ticks at the selected simulated FPS, not wall time.\n"
           "Normals and sample caches are built before timing; updated RGB/native light state is timed.\n");
    printf("Animated-style trials reset their cache before timing and cover at least four ticks;\n"
           "they finish a complete cadence boundary. Moving-light trials complete eight-position cycles.\n"
           "Logical update/cache counts and conditional preparation means exclude setup and warm-up.\n");
    printf("All cases use one application thread; no SMP or worker-thread tests are included.\n"
           "Full-frame budget reference is 15 FPS (66.667 ms), not a promised Quake frame rate.\n"
           "Allow time for engine logic, visibility, audio, input and workloads absent here.\n");
    printf("Native texturing is optional and may execute in software, even on a hardware DGA pipeline.\n"
           "Unsupported/incorrect mapping is skipped, never replaced by a timed untextured fallback.\n"
           "texture-map/* compares the same raw image without synthetic patch tint or lighting.\n");
    if (!xb_backend_has_hardware())
        printf("FALLBACK/TEST RUN: results do not establish the accelerated ZX performance path.\n");
    nresult = 0; successes = 0;
    for (s = 0; s < sizes && !xb_quit && !budget_expired(); ++s) {
        active_start = s ? xb_now() : run_start + logo_idle;
        w = o.force_size ? o.width : (s ? 640 : 320);
        h = o.force_size ? o.height : (s ? 480 : 240);
        if (s && !xb_backend_resize(w, h)) {
            fprintf(stderr, "Resize failed: %s\n", xb_backend_error()); xb_quit = 1; break;
        }
        xb_backend_dimensions(&w, &h);
        printf("\nDrawable: %dx%d\n", w, h);
        for (m = 0; m < XB_METHODS && !budget_expired(); ++m) {
            validation[m][0] = '\0';
            valid[m] = xb_backend_validate((enum xb_method)m, validation[m], sizeof(validation[m]));
            validation_failure[m] = valid[m] ? XB_FAILURE_NONE : xb_backend_failure();
            if (!valid[m] && validation_failure[m] == XB_FAILURE_NONE)
                validation_failure[m] = XB_FAILURE_VALIDATION;
            printf("Validation %-8s: %s %s\n", xb_method_name((enum xb_method)m),
                valid[m] ? "PASS" : "FAIL", validation[m]);
        }
        rest_after_work(&o, xb_now() - active_start, w, h);
        printf("%-38s %9s %9s %9s %9s %10s %6s\n", "Test", "total_ms", "prep_ms",
            "render_ms", "swap_ms", "done/sec", "calls");
        if (!s && xb_logo_result.triangles) print_logo(csv, &xb_logo_result);
        for (i = 0; i < selected && !xb_quit && !budget_expired(); ++i) {
            r = &results[nresult++]; r->test = cases[order[i]]; r->width = w; r->height = h;
            if (!xb_summary_only) fprintf(stderr, "[%dx%d] %s\n", w, h, r->test.name);
            active_start = xb_now();
            measure(&o, r, valid, validation_failure, validation);
            active = xb_now() - active_start;
            print_result(csv, r);
            if (r->passed) ++successes;
            fflush(stdout);
            if (csv && fflush(csv) != 0) {
                perror("writing CSV"); xb_quit = 1;
            }
            if (nresult < planned) rest_after_work(&o, active, w, h);
        }
        findings(results, nresult, w, h);
    }
    if (sizes > 1 && !xb_quit) compare_sizes(results, nresult);
    attempted = nresult;
    while (nresult < planned) {
        r = &results[nresult];
        r->test = cases[order[nresult % selected]];
        r->width = o.force_size ? o.width : (nresult / selected ? 640 : 320);
        r->height = o.force_size ? o.height : (nresult / selected ? 480 : 240);
        r->failure = XB_FAILURE_NOT_RUN;
        strcpy(r->reason, xb_budget_reached ? "not run: profile time budget reached" :
                                           "not run: run interrupted or setup failed");
        csv_row(csv, r, "summary", -1, 0, 0, 0, 0, 0);
        ++nresult;
    }
    memset(failures, 0, sizeof(failures));
    for (i = 0; i < nresult; ++i) ++failures[results[i].failure];
    if (xb_budget_reached)
        printf("\nProfile time budget reached; %d selected cases not run.\n", planned - attempted);
    printf("\nCompleted %d cases; %d skipped/failed. %s\n", successes, attempted - successes,
        xb_quit ? "Run interrupted or output/resize failed." :
        xb_budget_reached ? "Stopped at profile time limit." : "Run finished.");
    printf("Coverage: %d planned; %d passed; %d API errors; %d validation failures; "
           "%d unsupported; %d other errors; %d time-limit discards; %d not run.\n",
           planned, successes, failures[XB_FAILURE_API], failures[XB_FAILURE_VALIDATION],
           failures[XB_FAILURE_UNSUPPORTED], failures[XB_FAILURE_ERROR],
           failures[XB_FAILURE_TIME_LIMIT], failures[XB_FAILURE_NOT_RUN]);
    printf("Elapsed run time: %.1f seconds (including setup and rests).\n", xb_now() - run_start);
    if (o.summary_only) {
        fflush(stdout);
        if (dup2(report, 1) < 0) perror("-summary");
        close(report);
        printf("xglbench %s; profile %s\n", xb_version, profile_name(o.profile));
    }
    for (s = 0; s < sizes && s * selected < attempted; ++s)
        summary(results, attempted, results[s * selected].width, results[s * selected].height, device);
    printf("\n%d of %d planned cases completed%s\n", successes, planned,
        xb_quit ? "; the run was interrupted." :
        xb_budget_reached ? "; the run stopped at its time limit." : ".");
    xb_backend_close();
    free(results);
    if (csv && fclose(csv) != 0) { perror("closing CSV"); xb_watchdog_stop(); return 1; }
    if (fflush(stdout) != 0) { perror("writing report"); xb_watchdog_stop(); return 1; }
    xb_watchdog_stop();
    return xb_quit || !successes ? 1 : 0;
}
