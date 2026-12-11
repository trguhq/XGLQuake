/* XGLQuake standalone benchmark: the opening image, shown and timed, and
 * cgsixdemo. GPL-2.0-or-later; see COPYING.
 *
 * xglbench links this for its opening image and for -demo. cgsixdemo is
 * this file with XB_DEMO, which gives it a main of its own, and none of the
 * benchmark's cases, profiles or reports. What the two share of a run's
 * state is here too, and is all of this file that xglbench built with
 * XB_NO_DEMO has: no picture, no demo. */
#include "xglbench.h"
#if defined(XB_DEMO) && defined(XB_NO_DEMO)
#error "cgsixdemo is the picture that XB_NO_DEMO=1 leaves out: build it without that setting"
#endif
#include <errno.h>
#include <stdlib.h>
#include <string.h>

int xb_quit;
int xb_budget_reached;
double xb_deadline;
/* -summary: the report goes nowhere and the progress lines are not shown. */
int xb_summary_only;

int xb_cancel_requested(void)
{
    return xb_budget_reached || xb_watchdog_expired();
}

/* Stop new work at completed phase boundaries. The independent watchdog
 * forces process exit after the grace period if an XGL call never returns. */
int xb_budget_expired(void)
{
    if (xb_watchdog_expired() || (xb_deadline > 0 && xb_now() >= xb_deadline))
        xb_budget_reached = 1;
    return xb_budget_reached;
}

/* An option set as it is before any option is read. */
int xb_option_switch(int argc, char **argv, int *i, int most)
{
    const char *next = *i + 1 < argc ? argv[*i + 1] : "";
    if (!strcmp(next, "on") || !strcmp(next, "off")) return !strcmp(argv[++*i], "on");
    if (next[0] >= '0' && next[0] <= '0' + most && !next[1]) return argv[++*i][0] - '0';
    return 1;
}

#ifndef XB_NO_DEMO
/* -autoreset: the minutes that follow it, 5 alone or with on, 0 with off;
 * -1 for a number that is not 0 to 100000. */
double xb_option_minutes(int argc, char **argv, int *i)
{
    const char *next = *i + 1 < argc ? argv[*i + 1] : "";
    char *end;
    double minutes;
    if (!strcmp(next, "on") || !strcmp(next, "off")) return !strcmp(argv[++*i], "on") ? 5 : 0;
    minutes = strtod(next, &end);
    if (end == next || *end) return 5;
    ++*i;
    return minutes >= 0 && minutes <= 100000 ? minutes : -1;
}
#endif

void xb_options_default(xb_options *o)
{
    memset(o, 0, sizeof(*o));
    o->width = 320; o->height = 240;
    o->seconds = o->warmup = o->rest = -1;
    o->profile = XB_QUICK;
    o->base_triangles = 512;
    o->queue = 2; o->sim_fps = 15;
    o->flash = 1;
    o->glass = 1;
#ifdef XB_NO_DEMO
    o->nologo = 1;
#endif
}

#ifndef XB_NO_DEMO

/* How finely the opening image is made: as asked, or by what the device is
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
 * 75% opaque, on every device unless it is refused: a ZX, a Creator3D and
 * an Elite3D have all been seen to blend them rightly. Nothing shows
 * through where XGL says the device cannot blend. With -glass, the default,
 * each solid is drawn twice, its far side and then its near, and each time
 * it is 55% opaque: with the two together about a fifth of what is behind it
 * shows through, near the quarter without, and a quarter of its far side. */
static float logo_clear(const xb_options *o)
{
    static int said;
    const char *device;
    device = xb_backend_device();
    if (o->notrans) return 0;
    if (xb_backend_blends()) return o->glass ? .45f : .25f;
    if (o->trans && !said) {
        fprintf(stderr, "-trans: XGL reports no transparency on %s; the solids are not seen through.\n", device);
        said = 1;
    }
    return 0;
}

/* Triangles XGL is given for a picture: with -glass the solids seen through
 * twice, their far faces and then their near. */
static size_t logo_triangles(const xb_logo *logo)
{
    size_t n = (size_t)logo->triangles;
    int i;
    if (logo->glass && logo->clear > 0)
        for (i = 2; i < XB_LOGO_PARTS; ++i) n += (size_t)logo->parts[i].triangles;
    return n;
}

/* The opening image and cgsixdemo are this one loop. With a limit the
 * picture is shown for that many seconds and its drawing is timed into r;
 * with none it is shown until Escape or the window closes. A picture in
 * motion is drawn again as soon as XGL has finished the last, and what is in
 * it is moved by the clock, so a slow device shows fewer pictures and the
 * same motion. A still one is drawn again only when the window needs it.
 * The caller says beforehand, with xb_logo_chance, whether the motion sets
 * off by chance or as written: the benchmark's does not go by chance.
 * The benchmark's picture is made the same way every run, whatever the
 * options: they are the demo's. What meets in a moving picture is heard in
 * the demo unless it is told not, and never in the benchmark's, for the
 * processor makes the sound and the time would not be the picture's alone.
 * In the demo, typing "priem" or "curtis", in either case, puts a graphics
 * board of Curtis Priem's in the logo's place, and "sun" the logo back; with
 * -autoreset the logo comes back by itself, so many minutes after a board
 * took its place.
 * Returns the seconds spent waiting, not drawing; r->triangles says whether
 * any picture was shown. */
double xb_logo_show(const xb_options *o, double limit, int animate, xb_result *r)
{
    static xb_logo logo;
    static const char *const words[3] = {"sun", "priem", "curtis"};   /* as XB_LOGO_PGC, XB_LOGO_GX */
    static int told;
    double start, begun, moved, drawn, shown, last, cpu, idle, since, rate, left, sum[5], placed;
    unsigned long timed, counted;
    size_t calls;
    int width, height, w, h, state, fresh, draw, text, spoiled, sound, hit, key, card, swapped, showing;
    xb_logo_hit hits[16];
    char label[32], seen[32], typed[8];
    xb_options fixed;
    memset(r, 0, sizeof(*r));
    if (limit > 0) {
        xb_options_default(&fixed);
        o = &fixed;
    }
    xb_backend_dimensions(&width, &height);
    xb_logo_flash(o->flash);
    if (!xb_logo_build(&logo, width, height, logo_detail(o))) return 0;
    logo.clear = logo_clear(o);
    logo.glass = o->glass;
    if (o->shadows) xb_logo_shadows(&logo);
    /* A first picture, not timed: XGL's first use of its lights and
     * transforms is in it, and it says whether the picture can be drawn. */
    xb_backend_clear(1, 1);
    calls = xb_backend_logo(&logo, 1);
    if (!calls) {
        if (*xb_backend_error()) fprintf(stderr, "Opening image not shown: %s\n", xb_backend_error());
        return 0;
    }
    xb_backend_swap();
    xb_backend_sync();
    /* Named as a case is, once it is known it can be drawn; the rest said once. */
    if (limit > 0 && !xb_summary_only) {
        fprintf(stderr, "[%dx%d] %s\n", width, height, animate ? "logo/animated" : "logo/still");
        if (!told++) fprintf(stderr, "Opening image: %g seconds (-nologo for none)\n", limit);
    }
    start = since = last = xb_now();
    memset(sum, 0, sizeof(sum));
    timed = counted = 0;
    idle = rate = 0;
    fresh = spoiled = 0;
    draw = 1;
    text = o->fps && !(limit > 0);
    sound = animate && !(limit > 0) && !o->nosound && xb_sound_open(width, height);
    r->triangles = (size_t)logo.triangles;
    memset(typed, ' ', sizeof(typed) - 1);
    typed[sizeof(typed) - 1] = 0;
    showing = 0;
    placed = 0;
    for (;;) {
        state = xb_backend_events();
        if (!state) { xb_quit = 1; break; }
        /* The last letters typed, and whether they end in a word. The
         * benchmark's picture is the same whatever is typed. */
        swapped = 0;
        while (!(limit > 0) && (key = xb_backend_key()) != 0) {
            memmove(typed, typed + 1, sizeof(typed) - 2);
            typed[sizeof(typed) - 2] = (char)key;
            for (card = 0; card < 3; ++card)
                if (!strcmp(typed + sizeof(typed) - 1 - strlen(words[card]), words[card]) &&
                    xb_logo_card(card)) {
                    swapped = 1;
                    showing = card;
                    placed = xb_now();
                }
        }
        if (showing && o->autoreset > 0 && xb_now() - placed >= o->autoreset * 60 && xb_logo_card(0))
            showing = 0, swapped = 1;
        begun = xb_now();
        if (limit > 0 && (begun - start >= limit || xb_budget_expired())) break;
        if (state < 0 || swapped) {
            xb_backend_dimensions(&w, &h);
            if (w != width || h != height || swapped) {
                width = w; height = h;
                if (!xb_logo_build(&logo, width, height, logo_detail(o))) break;
                logo.clear = logo_clear(o);
                logo.glass = o->glass;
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
                fprintf(stderr, "Opening image stopped: %s\n",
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
                /* A still image's rate is what its one drawing took; it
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
                if (!xb_sleep(left) && errno != EINTR) { perror("opening image"); break; }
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
    r->triangles = logo_triangles(&logo);
    r->test.base_triangles = (int)r->triangles;
    r->bytes = r->input_bytes = r->triangles * 3 * sizeof(xb_logo_corner);
    if (!timed || spoiled) {
        r->failure = XB_FAILURE_ERROR;
        strcpy(r->reason, timed ? "window exposed, covered or resized during the opening image; not timed" :
                                  "the opening image was stopped before it was timed");
        return idle;
    }
    r->passed = r->samples = 1;
    r->frames = timed;
    r->total[0] = r->median = r->low = r->high = sum[0] / timed;
    r->prepare[0] = r->prep_median = sum[1] / timed;
    r->render[0] = r->render_median = sum[2] / timed;
    r->present[0] = r->present_median = sum[3] / timed;
    r->cpu[0] = sum[4] / timed;
    if (logo.clear > 0) sprintf(seen, ", solids %d%% opaque", (int)((1 - logo.clear) * 100 + .5));
    else seen[0] = 0;
    sprintf(r->reason, "the opening image at detail %d, lit by XGL: 1 far light, 4 lamps, highlights%s%s%s; %s",
            logo_detail(o), seen, logo.clear > 0 && logo.glass ? ", glass" : "", o->shadows ? ", shadows" : "",
            animate ? "in motion" : "the second drawing of two");
    return idle;
}

/* cgsixdemo, and xglbench -demo: the picture and nothing else. */
int xb_demo(xb_options *o)
{
    static xb_result shown;
    const xb_result *r = &shown;
    const char *glass, *shade, *at;
    char clear[32];
    int opaque;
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
    xb_logo_show(o, 0, !o->noanimate, &shown);
    failed = !r->triangles || *xb_backend_error();
    clear[0] = 0;
    at = strstr(r->reason, ", solids ");
    if (at && sscanf(at, ", solids %d%% opaque", &opaque) == 1) sprintf(clear, ", solids %d%% opaque", opaque);
    glass = strstr(r->reason, ", glass") ? ", glass" : "";
    shade = strstr(r->reason, ", shadows") ? ", wall shadows" : "";
    if (r->passed && !o->noanimate)
        printf("%lu lit triangles a frame at detail %d%s%s%s, %dx%d: %.1f frames a second "
               "(%.2f ms to draw, %.2f ms to show), over the last %lu.\n",
               (unsigned long)r->triangles, logo_detail(o), clear, glass, shade, r->width, r->height, 1 / r->median,
               r->render_median * 1000, r->present_median * 1000, r->frames);
    else if (r->passed)
        printf("%lu lit triangles at detail %d%s%s%s, %dx%d: a still image, %.2f ms to draw and %.2f ms to show.\n",
               (unsigned long)r->triangles, logo_detail(o), clear, glass, shade, r->width, r->height,
               r->render_median * 1000, r->present_median * 1000);
    xb_backend_close();
    return failed;
}
#endif

#ifdef XB_DEMO
static void usage(FILE *f)
{
    fprintf(f,
        "cgsixdemo (xglbench %s) - the image a Sun GX board was known by, drawn,\n"
        "lit and moved by XGL; the same as xglbench -demo\n"
        "Usage: cgsixdemo [options]\n"
        "The image:\n"
        "  -noanimate         A still image\n"
        "  -nosound           No sound: glass, metal and wood as they meet, made by FM\n"
        "                     synthesis and played through /dev/audio (or AUDIODEV)\n"
        "  -fps               Frames a second, in a corner, in XGL stroke text\n"
        "  -detail N          1 coarse, 2 or 3 fine (default: by the XGL device)\n", xb_version);
    fprintf(f,
        "  -trans             The four solids seen through, blended by XGL:\n"
        "  -notrans           the default wherever XGL blends; or not\n"
        "  -glass             Each solid seen through shows its far side through its\n"
        "                     near side, as glass would: XGL draws it twice, each\n"
        "                     time 55%% opaque (the default; -noglass: once, 75%% opaque)\n"
        "  -shadows           Shadows on the walls from every light: the processor finds\n"
        "                     their edges, XGL lights them\n");
    fprintf(f,
        "  -flash [N]         When a solid flashes for an instant: 0 never, 1 when two\n"
        "                     solids meet, 2 when one bumps into anything (default 1)\n"
        "  -noflash           The same as -flash 0\n"
        "  -autoreset [M]     If anything takes the Sun logo's place, the logo comes\n"
        "                     back after M minutes (5 if none given; off by default)\n"
        "The window:\n"
        "  -winsize W H       Window size (default 512 512, or a smaller square if\n"
        "                     the display has no room); the window can be resized\n"
        "  -display DISPLAY   X display (default DISPLAY environment variable)\n"
        "  -allow-fallback    Permit non-DGA/software/single-buffer devices\n"
        "  -help              Show this help\n");
    fprintf(f,
        "An option that is a switch may be followed by on or 1, or by off or 0,\n"
        "and alone it is on: -shadows is -shadows on is -shadows 1. Each has a\n"
        "-no form, which is the switch with 0: -noshadows is -shadows 0, and so\n"
        "with -animate, -sound, -trans, -glass, -flash, -fps; and -no-allow-fallback.\n"
        "-autoreset alone or with on is 5 minutes; with 0 or off, or as\n"
        "-noautoreset, never.\n"
        "Escape or closing the window stops it.\n");
}

static int whole(const char *s, long lo, long hi, int *result)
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

/* cgsixdemo: the options that mean something to the picture, and no others. */
int main(int argc, char **argv)
{
    xb_options o;
    int i;
    xb_options_default(&o);
    o.demo = 1;
    for (i = 1; i < argc; ++i) {
        if (!strcmp(argv[i], "-help") || !strcmp(argv[i], "--help")) { usage(stdout); return 0; }
        else if (!strcmp(argv[i], "-demo")) xb_option_switch(argc, argv, &i, 1);
        else if (!strcmp(argv[i], "-animate")) o.noanimate = !xb_option_switch(argc, argv, &i, 1);
        else if (!strcmp(argv[i], "-noanimate")) o.noanimate = 1;
        else if (!strcmp(argv[i], "-sound")) o.nosound = !xb_option_switch(argc, argv, &i, 1);
        else if (!strcmp(argv[i], "-nosound")) o.nosound = 1;
        else if (!strcmp(argv[i], "-trans")) { o.trans = xb_option_switch(argc, argv, &i, 1); o.notrans = !o.trans; }
        else if (!strcmp(argv[i], "-notrans")) { o.notrans = 1; o.trans = 0; }
        else if (!strcmp(argv[i], "-shadows")) o.shadows = xb_option_switch(argc, argv, &i, 1);
        else if (!strcmp(argv[i], "-noshadows")) o.shadows = 0;
        else if (!strcmp(argv[i], "-glass")) o.glass = xb_option_switch(argc, argv, &i, 1);
        else if (!strcmp(argv[i], "-noglass")) o.glass = 0;
        else if (!strcmp(argv[i], "-nofps")) o.fps = 0;
        else if (!strcmp(argv[i], "-no-allow-fallback")) o.allow_fallback = 0;
        else if (!strcmp(argv[i], "-flash")) o.flash = xb_option_switch(argc, argv, &i, 2);
        else if (!strcmp(argv[i], "-noflash")) o.flash = 0;
        else if (!strcmp(argv[i], "-autoreset")) { if ((o.autoreset = xb_option_minutes(argc, argv, &i)) < 0) break; }
        else if (!strcmp(argv[i], "-noautoreset")) o.autoreset = 0;
        else if (!strcmp(argv[i], "-fps")) o.fps = xb_option_switch(argc, argv, &i, 1);
        else if (!strcmp(argv[i], "-allow-fallback")) o.allow_fallback = xb_option_switch(argc, argv, &i, 1);
        else if (!strcmp(argv[i], "-detail")) {
            if (i + 1 >= argc || !whole(argv[i + 1], 1, 3, &o.detail)) break;
            ++i;
        } else if (!strcmp(argv[i], "-winsize")) {
            if (i + 2 >= argc || !whole(argv[i + 1], 128, 4096, &o.width) ||
                !whole(argv[i + 2], 64, 4096, &o.height)) break;
            i += 2; o.force_size = 1;
        } else if (!strcmp(argv[i], "-display")) {
            if (i + 1 >= argc || !*argv[i + 1]) break;
            o.display = argv[++i];
        } else {
            fprintf(stderr, "Unknown option: %s\n", argv[i]);
            usage(stderr);
            return 2;
        }
    }
    if (i < argc) {
        fprintf(stderr, "Invalid or missing argument near %s\n", argv[i < argc ? i : argc - 1]);
        usage(stderr);
        return 2;
    }
    return xb_demo(&o);
}
#endif
