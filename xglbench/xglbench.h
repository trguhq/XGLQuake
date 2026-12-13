/* XGLQuake standalone benchmark. GPL-2.0-or-later; see COPYING. */
#ifndef XGLBENCH_H
#define XGLBENCH_H

#include <stddef.h>
#include <stdio.h>

/* The version is in version.c, alone: a new version compiles that
 * file and no other. Every other source includes this header, so a change
 * here compiles them all. */
extern const char xb_version[];
/* The shortest minimum rest -rest accepts, in seconds; -norest is the only
 * way to rest less, and it asks first. */
#define XB_MIN_REST 1.0
#define XB_MAX_QUEUE 8
#define XB_MAX_LIGHTS 16
#define XB_STYLE_LAYERS 4
#define XB_MAX_RESULTS 576
#define XB_MAX_REPEATS 31
#define XB_METHODS 4
#define XB_TEXTURE_WIDTH 64
/* The opening image: how long it moves, the most triangles it has, and its
 * parts, which are the room, the Sun logo and four solids. */
#define XB_LOGO_SECONDS 5.0
#define XB_LOGO_TRIANGLES 6400
#define XB_LOGO_PARTS 6

typedef struct { float x, y, z; } xb_point;
typedef struct { float r, g, b; } xb_rgb;
typedef struct { float u, v, gain; } xb_texcoord;
typedef struct { size_t first_point, point_count, first_facet; } xb_strip;
typedef struct {
    size_t triangles, point_count, strip_point_count, strip_count;
    xb_point *points;                 /* independent triangle corners */
    xb_point *strip_points;           /* equivalent strip geometry */
    xb_rgb *colors;                   /* one color per triangle */
    xb_rgb *base_colors;
    xb_texcoord *texcoords;          /* unwrapped per-corner material coordinates */
    xb_rgb *vertex_materials;        /* optional immutable sampled corner RGB */
    xb_strip *strips;
    size_t bytes;
    /* Optional lighting data. By default material RGB is constant per facet;
     * vertex_material cases instead use independent texture samples at corners. */
    xb_point *facet_normals, *vertex_normals, *centers;
    xb_rgb *vertex_colors;
    float *facet_styles, *vertex_styles;
    float style_weights[XB_STYLE_LAYERS];
    int lighting_ready, style_cache_valid;
} xb_mesh;

enum xb_method { XB_POLYGON, XB_MULTI, XB_TLIST, XB_STRIP };
enum xb_work { XB_DRAW, XB_COLOR_CLEAR, XB_DEPTH_CLEAR, XB_SWAP,
               XB_UI, XB_FRAME, XB_PIPELINE,
               XB_SCENE_FRAME, XB_COLOR_DEPTH_CLEAR };
enum xb_ui { XB_UI_HUD, XB_UI_MENU, XB_UI_CONSOLE };
enum xb_update { XB_STATIC, XB_TRANSFORM, XB_COLORS, XB_REBUILD, XB_LIGHT_UPDATE };
enum xb_shade { XB_FLAT, XB_SMOOTH };
enum xb_light_model { XB_LIGHT_OFF, XB_LIGHT_BAKED, XB_LIGHT_LAMBERT, XB_LIGHT_QUAKE };
enum xb_texture_filter { XB_TEXTURE_OFF, XB_TEXTURE_POINT,
                         XB_TEXTURE_BILINEAR, XB_TEXTURE_TRILINEAR };
/* Hardware questions asked by probe/ cases. Each changes native state or runs
 * an untimed readback/measurement during configuration; see the README. */
enum xb_probe { XB_PROBE_NONE, XB_PROBE_LIT_NO_ILLUM, XB_PROBE_LIGHTS_OFF,
                XB_PROBE_STATE_GROUPED, XB_PROBE_STATE_ALTERNATE,
                XB_PROBE_PERSIST_DEPTH, XB_PROBE_PERSIST_VIEWPORT,
                XB_PROBE_SWAP, XB_PROBE_SWAP_THREAD, XB_PROBE_MESH, XB_PROBE_WATER,
                /* Which pixels on a view's outermost lines the board draws. */
                XB_PROBE_EDGE_WINDOW, XB_PROBE_EDGE_VIEW, XB_PROBE_EDGE_VIEW_HALF,
                XB_PROBE_EDGE_VIEWPORT_HALF, XB_PROBE_EDGE_FILL, XB_PROBE_EDGE_FILL_HALF };
enum xb_profile { XB_QUICK, XB_MEDIUM, XB_LONG, XB_EXTRALONG };
enum xb_failure { XB_FAILURE_NONE, XB_FAILURE_ERROR, XB_FAILURE_API,
                  XB_FAILURE_VALIDATION, XB_FAILURE_UNSUPPORTED,
                  XB_FAILURE_TIME_LIMIT, XB_FAILURE_NOT_RUN };

typedef struct {
    int count, directional;
    float ambient, attenuation1, attenuation2;
    xb_point direction, position[XB_MAX_LIGHTS];
    xb_rgb color[XB_MAX_LIGHTS];
    float radius[XB_MAX_LIGHTS];
} xb_light_state;

#define XB_UPDATE_COLORS 1
#define XB_UPDATE_LIGHTS 2

typedef struct {
    char name[80];
    enum xb_work work;
    enum xb_method method;
    enum xb_update update;
    enum xb_ui ui;
    int base_triangles; /* zero selects the global count until options are resolved */
    int batch, depth, zbuffer, overdraw, perspective, connected, retained, clipping, reverse;
    int streaming;
    int vertex_material, cull, mixed_winding, texture_compare;
    float size;
    double area, aspect; /* positive area requests calibrated projected geometry */
    enum xb_shade shade;
    enum xb_light_model lighting;
    enum xb_texture_filter texture_filter;
    int xgl_lighting, lights, directional, styles, moving;
    int sim_fps; /* zero selects the 15 FPS deterministic simulation default */
    int transparency, blend_zwrite;
    float opacity; /* 0..1; used only for blended transparency cases */
    enum xb_probe probe;
    double probe_busy; /* XB_PROBE_SWAP: CPU seconds between switch and wait */
} xb_case;

typedef struct {
    int width, height, force_size;
    int repeats, base_triangles, allow_fallback, list_only, queue, custom_timing, sim_fps;
    /* Leave XGL_SYS_ST_ERROR_DETECTION at FALSE, XGL's own default. */
    int no_error_detection;
    /* No rest after setup or between cases. The cases and their trials are
     * the profile's. */
    int norest;
    /* Print the summary sheet and nothing else; the CSV is as ever. */
    int summary_only;
    /* The benchmark's opening image not shown; and the picture shown alone,
     * as cgsixdemo shows it, with no tests. The rest are the demo's: the
     * benchmark's picture is made the same way every run. The picture kept
     * still, its pictures a second in a corner, how finely it is made, 1..3
     * or 0 for what suits the device, its shadows, flashes and glass. */
    int nologo, demo, noanimate, fps, detail, shadows, flash, glass;
    /* The minutes after which anything in the Sun logo's place gives way to
     * the logo again; 0 for never. */
    double autoreset;
    /* No sound, which a moving demo otherwise has. */
    int nosound;
    /* The solids seen through, or not, whatever the device. */
    int trans, notrans;
    enum xb_profile profile;
    double seconds, warmup, rest;
    const char *csv_path, *filter, *display;
} xb_options;

/* Logical color/light updates, not upload bytes or hardware work. Preparation
 * includes native conversion/copies even when a logical result is cached. */
typedef struct {
    unsigned long color_updates, light_updates, updated_items, cached_items;
    double updated_prepare, cached_prepare;
} xb_update_stats;

typedef struct {
    xb_case test;
    int width, height, passed, samples;
    enum xb_failure failure;
    unsigned long frames;
    size_t triangles, calls, bytes, native_current_bytes, native_peak_bytes;
    double total[XB_MAX_REPEATS];
    double prepare[XB_MAX_REPEATS];
    double render[XB_MAX_REPEATS];
    double present[XB_MAX_REPEATS];
    double cpu[XB_MAX_REPEATS];
    double drain[XB_MAX_REPEATS];
    double enqueue[XB_MAX_REPEATS];
    xb_update_stats updates[XB_MAX_REPEATS];
    double area_mean, area_min, area_max;
    size_t input_bytes;
    int queue_limit;
    unsigned long drains, max_outstanding;
    double median, low, high, prep_median, render_median, present_median;
    char reason[160];
} xb_result;

/* Portable geometry: no XGL/X11 dependency and no game assets. */
int xb_mesh_build(xb_mesh *mesh, int base_triangles, int depth,
                  float size, int overdraw);
int xb_mesh_build_connected(xb_mesh *mesh, int base_triangles, int depth);
int xb_mesh_build_calibrated(xb_mesh *mesh, int triangles, int width,
                            int height, double area, double aspect);
int xb_mesh_projected_area(const xb_mesh *mesh, int width, int height,
                           double *mean, double *minimum, double *maximum);
int xb_mesh_reverse_draw_order(xb_mesh *mesh);
/* Cache material samples before lighting init; also creates unlit vertex RGB.
 * Call once on a generated mesh. Rejected input leaves the mesh unchanged. */
int xb_mesh_vertex_materials(xb_mesh *mesh, int depth);
/* Texture-comparison controls share untinted RGB with the native texture.
 * Replaces facet colors and resets UV gains; vertex!=0 also caches corners.
 * Run once before lighting. Failure leaves all existing mesh data unchanged. */
int xb_mesh_texture_materials(xb_mesh *mesh, int depth, int vertex);
/* Copy the base image as row-major normalized RGB, beginning at UV (0,0).
 * Requires capacity for XB_TEXTURE_WIDTH squared pixels; extra space is untouched. */
int xb_texture_image(xb_rgb *pixels, size_t count);
void xb_mesh_free(xb_mesh *mesh);
void xb_mesh_colors(xb_mesh *mesh, unsigned long frame);
size_t xb_mesh_expected_triangles(int base_triangles, int depth);
const char *xb_method_name(enum xb_method method);

/* Lighting uses procedural samples, not BSP assets or XGL texture objects.
 * Init owns optional mesh arrays and builds phase-zero colors. Update returns
 * XB_UPDATE_* flags, zero for a cached result, or -1 on invalid input. */
int xb_lighting_init(xb_mesh *mesh, const xb_case *test);
int xb_lighting_update(xb_mesh *mesh, const xb_case *test,
                       unsigned long sequence, xb_light_state *state);
unsigned long xb_lighting_cycle_frames(const xb_case *test);
unsigned long xb_lighting_min_frames(const xb_case *test);
void xb_lighting_state(const xb_case *test, unsigned long sequence,
                       xb_light_state *state);
xb_rgb xb_lighting_evaluate(const xb_light_state *state, const xb_point *position,
                            const xb_point *normal, const xb_rgb *material);

/* The picture a Sun GX board was known by. logo.c makes triangles
 * and says where they, the eye and the lights are; XGL lights, places and
 * projects every one of them. A corner is XGL's point with a color and a
 * normal, field for field. */
typedef struct { float x, y, z, r, g, b, nx, ny, nz; } xb_logo_corner;
/* A group of shadow triangles and the lights that do not reach them: bit 0
 * is the far light, bits 1 to 4 the lamps of the cube, the bowl, the rod
 * and the four-cornered solid. A group for each set of lights that has any:
 * the set of none too, the lit patches beside the shadows. */
#define XB_LOGO_SHADES 32
#define XB_LOGO_SHADE_TRIANGLES 4096
typedef struct { int first, triangles; unsigned int dark; } xb_logo_shade;
typedef struct {
    int first, triangles;
    float shine, power;       /* highlights: XGL's specular coefficient and power */
    float glow;               /* its share of the ambient light: XGL's ambient coefficient */
    float matte;              /* its share of the other lights: XGL's diffuse coefficient */
    xb_rgb sheen;             /* the color of its highlights: XGL's specular color */
    float place[4][4];        /* XGL's model transform, for its row vectors */
    xb_rgb lamp;              /* the light inside it; black where there is none */
    /* Where that light is now, in the room: the solid's middle, but for
     * the bowl, whose dish passes through its middle. No light is on a
     * surface: lit from no distance at all, a corner has no direction to
     * its light, and a Sun ZX dropped the dish's middle for it at times. */
    float lamp_at[3];
    /* How many times as bright as usual that light is now: 1, but more for
     * a moment after its solid has bumped into something. XGL is given it
     * as a lamp that fades less with distance, so no color goes over 1. */
    float bright;
    /* The color all of its surface is drawn in while it flashes: its own
     * mixed toward white. Black when it is not flashing, and its corners'
     * colors are used. XGL lights either the same way. */
    xb_rgb flash;
    /* How much of a flash it has now, 0 to 1: a solid that is seen through
     * is seen through that much the less. */
    float flashing;
} xb_logo_part;
typedef struct {
    const xb_logo_corner *corners;    /* three a triangle; the module's own */
    xb_logo_part parts[XB_LOGO_PARTS];
    /* A board in the logo's place has its bare metal here, straight after
     * it: drawn next, placed as it is and polished as metal. The logo has
     * none. */
    xb_logo_part metal;
    float view[4][4];         /* XGL's view transform: the eye looks along z */
    int triangles;
    float ambient, fade[2];   /* fade: a lamp's two attenuation terms */
    /* How much of a lamp's light its shadow takes away: a lamp shines from
     * all of its solid and not from a point, so less than all. The far
     * light's shadow takes all of the far light. */
    float lamp_shade;
    xb_rgb daylight;          /* one light from far off, and the way it shines */
    xb_point daylight_heading;
    /* How much of what is behind a solid shows through it: 0, or .25 for
     * solids 75% opaque. The caller's: xb_logo_build leaves it 0. */
    float clear;
    /* Whether a solid seen through shows its far side through its near
     * side, as glass would. The caller's: xb_logo_build leaves it 0. */
    int glass;
    /* Shadows on the walls, when xb_logo_shadows has been asked for them:
     * triangles in the room's own place, a little off the wall, each group
     * to be lit as the room is but with some of the lights off. */
    const xb_logo_corner *shade_corners;
    xb_logo_shade shades[XB_LOGO_SHADES];
    int shade_count;
} xb_logo;
/* Make the picture for a window of this shape; detail is 1..3. Zero when it
 * cannot be made. The solids stay where xb_logo_move last put them. */
int xb_logo_build(xb_logo *logo, int width, int height, int detail);
/* Put the solids where they are `seconds` after the start: zero is the still
 * picture. Time that runs backwards starts them again. */
void xb_logo_move(xb_logo *logo, double seconds);
/* Work out the shadows the solids and the logo throw on the walls from
 * where they now are, for each light: call it after xb_logo_build or
 * xb_logo_move, for every picture that is to have them. The processor
 * finds their edges; XGL lights them. */
void xb_logo_shadows(xb_logo *logo);
/* How the motion sets off: by chance, differently each time, as it does
 * unless told; or, with 0, the one way that is written down, the same every
 * time. Either starts the motion again. */
void xb_logo_chance(int chance);
/* When a solid flashes: 0 never, 1 when it bumps into another solid, which
 * flashes too, 2 when it bumps into anything. It is 1 until told. */
void xb_logo_flash(int flash);
/* What is in the logo's place from the next xb_logo_build: 0 the logo, or
 * a graphics board, named in the demo by typing: IBM's PGC, or a Sun GX of
 * the kind this picture belongs to, by chance the first GX or the GX+, and
 * asked for again while either is there, the other. Each is inside the
 * logo's slab, turned as the logo is and going on as it went; a solid in
 * the way of whatever comes in is sent off from it. Says whether that
 * changes what is there. */
#define XB_LOGO_PGC 1
#define XB_LOGO_GX 2
int xb_logo_card(int card);
/* What met what while xb_logo_move moved things: a and b are 0 to 3 for the
 * cube, the bowl, the rod and the four-cornered solid, then the logo, then a
 * wall; how fast they closed, by the second; and where, in the room. Copies
 * at most `most`, forgets them all, and returns how many it copied. */
#define XB_LOGO_SIGN 4
#define XB_LOGO_WALL 5
typedef struct { int a, b; float speed, x, y, z; } xb_logo_hit;
int xb_logo_hits(xb_logo_hit *hits, int most);

/* sound.c: what those meetings sound like. Glass for the solids,
 * metal for the logo, wood for the walls, and the room's own echo: two
 * operator FM, worked out by the processor with adds, shifts and two small
 * tables, and played through Solaris's /dev/audio as the game plays its
 * sound. xb_sound_open returns 0 where there is no device to play it. */
#define XB_SOUND_RATE 11025
int xb_sound_open(int width, int height);
void xb_sound_room(int width, int height);   /* the echo is the room's shape */
/* a met b at `speed`; side is -1 at the left wall and 1 at the right. */
void xb_sound_hit(int a, int b, double speed, double side);
/* Give the device what it has room for. Call it at least once a picture. */
void xb_sound_run(double now);
void xb_sound_close(void);
/* The synthesizer alone: the next `frames` of left and right. */
void xb_sound_mix(short *out, int frames);

/* Time is elapsed wall time; gethrtime() on Solaris. CPU includes user+system. */
double xb_now(void);
double xb_cpu_now(void);
double xb_median(const double *values, int count);
/* Non-busy wall-time delay. Returns 1 on completion, 0 on invalid input or
 * error (including EINTR); callers can poll events before retrying. */
int xb_sleep(double seconds);
/* Independent SIGALRM watchdog: expiration requests cancellation, then a
 * ten-second grace timer forces _exit(124) without entering XGL from a signal. */
int xb_watchdog_start(unsigned int seconds);
void xb_watchdog_stop(void);
int xb_watchdog_expired(void);
/* Cheap cancellation query for native submission boundaries; no clock read. */
int xb_cancel_requested(void);
/* What a run shares with its opening image, in demo.c: whether it
 * has been told to stop, its time limit and whether that has been reached,
 * and -summary's quiet. */
extern int xb_quit, xb_budget_reached, xb_summary_only;
extern double xb_deadline;
int xb_budget_expired(void);
void xb_options_default(xb_options *o);
/* What follows an option that is a switch, argv[*i]: "off" or 0, "on" or 1,
 * or a number up to `most` where it has more settings than two. It is then
 * passed over. With none of those after it the option is on, 1: -shadows
 * is -shadows on is -shadows 1. Every -noX option is its -X with 0. */
int xb_option_switch(int argc, char **argv, int *i, int most);
double xb_option_minutes(int argc, char **argv, int *i);
/* The opening image, shown for `limit` seconds and timed into r, or until
 * Escape with no limit; and all of cgsixdemo and xglbench -demo. */
double xb_logo_show(const xb_options *o, double limit, int animate, xb_result *r);
int xb_demo(xb_options *o);

/* Backend owns all native arrays; these functions never retain mesh pointers. */
enum xb_failure xb_backend_failure(void);
/* Application-owned native buffers only; excludes opaque XGL/driver storage.
 * Reset before configuring a case; sample before releasing its pipeline slots. */
void xb_backend_memory(size_t *current, size_t *peak);
void xb_backend_memory_reset_peak(void);
int xb_backend_open(const xb_options *options, int width, int height);
void xb_backend_close(void);
int xb_backend_resize(int width, int height);
void xb_backend_dimensions(int *width, int *height);
void xb_backend_info(FILE *out);
int xb_backend_validate(enum xb_method method, char *reason, size_t size);
int xb_backend_configure(const xb_case *test, const xb_mesh *mesh,
                         char *reason, size_t size);
int xb_backend_upload(const xb_mesh *mesh);
void xb_backend_colors(const xb_mesh *mesh);
int xb_backend_lighting(const xb_light_state *state);
void xb_backend_transform(unsigned long frame);
void xb_backend_clear(int color, int depth);
size_t xb_backend_draw(enum xb_method method, int batch);
void xb_backend_sync(void);
void xb_backend_swap(void);
/* Native text/geometry UI. Formatting, layout and submission are included in
 * this call and measured as render time; failure rejects the work item. */
int xb_backend_ui(enum xb_ui kind, unsigned long sequence);
/* Draw the opening image into the cleared drawing buffer with XGL's own
 * lights and transforms; `fresh` says its triangles or its view are new.
 * Returns the drawing calls made, zero when it could not be drawn. The next
 * xb_backend_configure puts back all it changed. */
size_t xb_backend_logo(const xb_logo *logo, int fresh);
/* One line of XGL stroke text in the drawing buffer's top left corner, over
 * the picture. Zero when it cannot be drawn, as in a window under 320x200. */
int xb_backend_text(const char *text);
int xb_backend_blends(void);   /* 0 where XGL says the device cannot blend */
int xb_backend_events(void); /* 0 requests exit; -1 means resized/exposed */
int xb_backend_key(void);    /* the next letter typed, 'a' to 'z' whatever its case; 0 for none */
void xb_backend_label(const char *name);
int xb_backend_has_double_buffer(void);
int xb_backend_has_hardware(void);
const char *xb_backend_device(void); /* XGL's name for the device */
const char *xb_backend_error(void);
/* Native payload referenced by drawing calls, not measured SBus/DMA bytes. */
size_t xb_backend_input_bytes(enum xb_method method, int batch);
/* Bounded, same-context, no-swap stream. Every queued slot remains immutable
 * until a successful drain. Begin preallocates all native storage. */
int xb_backend_stream_begin(const xb_mesh *mesh, int slots, char *reason, size_t size);
int xb_backend_stream_prepare(int slot, const xb_mesh *mesh);
size_t xb_backend_stream_draw(int slot);
void xb_backend_post(void);
int xb_backend_stream_drain(void);
void xb_backend_stream_end(void);

#endif
