/* Mesh probe control-flow tests, GPL-2.0-or-later.
 * A model device keeps the triangles it is given and answers pixel readback
 * by interpolating their corner colors. It is not an XGL implementation,
 * rasterizer, ABI test, or hardware result: it only shows that the probe
 * submits what it says and rejects a device that draws something else.
 */
#include <assert.h>
#include <stdarg.h>
#include "../xgl.c"

enum mock_fault {
    MOCK_CORRECT, MOCK_STRIP_AS_LIST, MOCK_LIST_AS_STRIP, MOCK_FLAT_COLOR,
    MOCK_STRIP_NOT_DRAWN, MOCK_NOTHING_DRAWN,
    /* For the water probe: a device that draws blended surfaces opaque, one
     * that takes the transparency for the opacity, and one that draws
     * nothing once blending is on. */
    MOCK_BLEND_IGNORED, MOCK_BLEND_REVERSED, MOCK_BLEND_NOT_DRAWN
};

typedef struct { float x, y; Xgl_color color; } mock_corner;
/* Opacity is what the device made of the blend state when it drew. */
typedef struct { mock_corner corner[3]; double opacity; } mock_triangle;
static int blend_method, blend_equation, blend_freeze, blend_draw_mode;
static double blend_transparency, blend_back_transparency;
static Xgl_usgn32 blend_zmask;

static int system_token, context_token, model_token, view_token;
static enum mock_fault fault;
static int actions;
static mock_triangle drawn[4096];
static int drawn_count;
static unsigned int polygon_calls, strip_calls, list_calls, clears, readbacks;
static unsigned long strip_points, list_points;

int xb_cancel_requested(void) { return 0; }
/* Reached only by the buffer-switch probe, which these tests do not run. */
double xb_now(void) { assert(!"no clock is read here"); return 0; }
/* Only native lighting, which these draws do not use, would ask for this. */
xb_rgb xb_lighting_evaluate(const xb_light_state *state, const xb_point *position,
                            const xb_point *normal, const xb_rgb *material)
{
    (void)state; (void)position; (void)normal;
    assert(!"lighting was not expected");
    return *material;
}
const char *xb_method_name(enum xb_method method)
{
    return method == XB_STRIP ? "triangle_strip" :
           (method == XB_TLIST ? "triangle_list" : "multi_polygon");
}

void xgl_object_set(Xgl_object object, ...)
{
    va_list args;
    int attribute;
    assert(object == b.ctx);
    va_start(args, object);
    while ((attribute = va_arg(args, int)) != 0) {
        switch (attribute) {
        case XGL_CTX_NEW_FRAME_ACTION: actions = va_arg(args, int); break;
        case XGL_3D_CTX_HLHSR_MODE: (void)va_arg(args, int); break;
        case XGL_3D_CTX_SURF_TRANSP_METHOD: blend_method = va_arg(args, int); break;
        case XGL_3D_CTX_SURF_TRANSP_BLEND_EQ: blend_equation = va_arg(args, int); break;
        case XGL_3D_CTX_BLEND_FREEZE_Z_BUFFER: blend_freeze = va_arg(args, int); break;
        case XGL_3D_CTX_BLEND_DRAW_MODE: blend_draw_mode = va_arg(args, int); break;
        case XGL_3D_CTX_Z_BUFFER_WRITE_MASK: blend_zmask = va_arg(args, Xgl_usgn32); break;
        case XGL_3D_CTX_SURF_FRONT_TRANSP: blend_transparency = va_arg(args, double); break;
        case XGL_3D_CTX_SURF_BACK_TRANSP: blend_back_transparency = va_arg(args, double); break;
        default: assert(!"unmodeled mesh probe attribute");
        }
    }
    va_end(args);
}

/* Reached only by the edge probes, which these tests do not run. */
Xgl_object xgl_object_create(Xgl_sys_state system, int type, Xgl_obj_desc *descriptor, ...)
{
    (void)system; (void)type; (void)descriptor;
    assert(!"no object is created here");
    return NULL;
}
void xgl_object_destroy(Xgl_object object)
{
    (void)object;
    assert(!"no object is destroyed here");
}

void xgl_object_get(Xgl_object object, int attribute, void *value)
{
    assert(object == b.system && attribute == XGL_SYS_ST_ERROR_INFO);
    memset(value, 0, sizeof(Xgl_error_info));
}

void xgl_transform_write(Xgl_trans transform, void *matrix)
{
    Xgl_matrix_f3d *values;
    int i, j;
    assert(transform == b.model || transform == b.view);
    values = (Xgl_matrix_f3d *)matrix;
    for (i = 0; i < 4; ++i)
        for (j = 0; j < 4; ++j)
            assert((*values)[i][j] == (i == j ? 1.0f : 0.0f));
}

void xgl_context_new_frame(Xgl_ctx context)
{
    assert(context == b.ctx);
    ++clears;
    if (actions & XGL_CTX_NEW_FRAME_CLEAR) drawn_count = 0;
}

void xgl_context_flush(Xgl_ctx context, Xgl_flush_action action)
{
    assert(context == b.ctx && action == XGL_FLUSH_SYNCHRONIZE);
}

/* What a surface drawn now covers of what is behind it. */
static double mock_opacity(void)
{
    if (blend_method != XGL_TRANSP_BLENDED || fault == MOCK_BLEND_IGNORED) return 1;
    assert(blend_equation == XGL_BLEND_ARBITRARY_BG && blend_draw_mode == XGL_BLEND_DRAW_ALL);
    assert(blend_transparency == blend_back_transparency);
    return fault == MOCK_BLEND_REVERSED ? blend_transparency : 1 - blend_transparency;
}

static void keep(const Xgl_pt_color_f3d *a, const Xgl_pt_color_f3d *c1,
                 const Xgl_pt_color_f3d *c2)
{
    const Xgl_pt_color_f3d *points[3];
    mock_triangle *triangle;
    int i;
    assert(drawn_count < (int)(sizeof(drawn) / sizeof(drawn[0])));
    points[0] = a; points[1] = c1; points[2] = c2;
    triangle = &drawn[drawn_count++];
    for (i = 0; i < 3; ++i) {
        assert(points[i]->z == .5f);
        triangle->corner[i].x = points[i]->x;
        triangle->corner[i].y = points[i]->y;
        triangle->corner[i].color = fault == MOCK_FLAT_COLOR ? a->color : points[i]->color;
    }
    triangle->opacity = mock_opacity();
}

void xgl_polygon(Xgl_ctx context, Xgl_facet_type type, Xgl_facet *facet,
                 Xgl_bbox *bounds, Xgl_usgn32 count, Xgl_pt_list *lists)
{
    (void)context; (void)type; (void)facet; (void)bounds; (void)count; (void)lists;
    assert(!"single polygons are not part of the mesh probes");
}

void xgl_multi_simple_polygon(Xgl_ctx context, Xgl_facet_flags flags,
                              Xgl_facet_list *facets, Xgl_bbox *bounds,
                              Xgl_usgn32 count, Xgl_pt_list *lists)
{
    Xgl_usgn32 i;
    (void)flags;
    assert(context == b.ctx && !bounds && !facets && count > 0);
    ++polygon_calls;
    if (fault == MOCK_NOTHING_DRAWN) return;
    if (fault == MOCK_BLEND_NOT_DRAWN && blend_method == XGL_TRANSP_BLENDED) return;
    for (i = 0; i < count; ++i) {
        assert(lists[i].pt_type == XGL_PT_COLOR_F3D && lists[i].num_pts == 3);
        /* The reference path is the one the device already draws correctly:
         * no fault is modeled in it. */
        assert(drawn_count < (int)(sizeof(drawn) / sizeof(drawn[0])));
        drawn[drawn_count].corner[0].x = lists[i].pts.color_f3d[0].x;
        drawn[drawn_count].corner[0].y = lists[i].pts.color_f3d[0].y;
        drawn[drawn_count].corner[0].color = lists[i].pts.color_f3d[0].color;
        drawn[drawn_count].corner[1].x = lists[i].pts.color_f3d[1].x;
        drawn[drawn_count].corner[1].y = lists[i].pts.color_f3d[1].y;
        drawn[drawn_count].corner[1].color = lists[i].pts.color_f3d[1].color;
        drawn[drawn_count].corner[2].x = lists[i].pts.color_f3d[2].x;
        drawn[drawn_count].corner[2].y = lists[i].pts.color_f3d[2].y;
        drawn[drawn_count].corner[2].color = lists[i].pts.color_f3d[2].color;
        drawn[drawn_count].opacity = mock_opacity();
        ++drawn_count;
    }
}

void xgl_triangle_strip(Xgl_ctx context, Xgl_facet_list *facets, Xgl_pt_list *points)
{
    const Xgl_pt_color_f3d *p;
    Xgl_usgn32 i;
    assert(context == b.ctx && !facets);
    assert(points->pt_type == XGL_PT_COLOR_F3D && points->num_pts >= 3);
    ++strip_calls;
    strip_points += points->num_pts;
    p = points->pts.color_f3d;
    if (fault == MOCK_STRIP_NOT_DRAWN || fault == MOCK_NOTHING_DRAWN) return;
    if (fault == MOCK_STRIP_AS_LIST) {
        for (i = 0; i + 2 < points->num_pts; i += 3) keep(p + i, p + i + 1, p + i + 2);
        return;
    }
    for (i = 0; i + 2 < points->num_pts; ++i) keep(p + i, p + i + 1, p + i + 2);
}

void xgl_triangle_list(Xgl_ctx context, Xgl_facet_list *facets, Xgl_pt_list *points,
                       Xgl_tlist_flags flags)
{
    const Xgl_pt_color_f3d *p;
    Xgl_usgn32 i;
    assert(context == b.ctx && !facets && flags == XGL_TLIST_FLAG_TRI_RESTART);
    assert(points->pt_type == XGL_PT_COLOR_F3D && points->num_pts >= 3);
    assert(points->num_pts % 3 == 0);
    ++list_calls;
    list_points += points->num_pts;
    p = points->pts.color_f3d;
    if (fault == MOCK_NOTHING_DRAWN) return;
    if (fault == MOCK_LIST_AS_STRIP) {
        for (i = 0; i + 2 < points->num_pts; ++i) keep(p + i, p + i + 1, p + i + 2);
        return;
    }
    for (i = 0; i + 2 < points->num_pts; i += 3) keep(p + i, p + i + 1, p + i + 2);
}

/* The window shows VDC -1..1 on pixels 0..size-1, as the probes assume. */
Xgl_boolean xgl_context_get_pixel(Xgl_ctx context, Xgl_pt_i2d *point, Xgl_color *color)
{
    const mock_triangle *t;
    double x, y, area, w0, w1, w2;
    int i;
    assert(context == b.ctx);
    ++readbacks;
    memset(color, 0, sizeof(*color));
    x = 2.0 * point->x / (b.width - 1) - 1.0;
    y = 2.0 * point->y / (b.height - 1) - 1.0;
    /* In the order drawn, each over what was there: the background is black. */
    for (i = 0; i < drawn_count; ++i) {
        t = &drawn[i];
        area = (t->corner[1].x - t->corner[0].x) * (double)(t->corner[2].y - t->corner[0].y) -
               (t->corner[2].x - t->corner[0].x) * (double)(t->corner[1].y - t->corner[0].y);
        if (area == 0) continue;
        w1 = ((x - t->corner[0].x) * (t->corner[2].y - t->corner[0].y) -
              (t->corner[2].x - t->corner[0].x) * (y - t->corner[0].y)) / area;
        w2 = ((t->corner[1].x - t->corner[0].x) * (y - t->corner[0].y) -
              (x - t->corner[0].x) * (t->corner[1].y - t->corner[0].y)) / area;
        w0 = 1.0 - w1 - w2;
        if (w0 < -1e-9 || w1 < -1e-9 || w2 < -1e-9) continue;
        color->rgb.r = (float)(t->opacity * (w0 * t->corner[0].color.rgb.r +
            w1 * t->corner[1].color.rgb.r + w2 * t->corner[2].color.rgb.r) +
            (1 - t->opacity) * color->rgb.r);
        color->rgb.g = (float)(t->opacity * (w0 * t->corner[0].color.rgb.g +
            w1 * t->corner[1].color.rgb.g + w2 * t->corner[2].color.rgb.g) +
            (1 - t->opacity) * color->rgb.g);
        color->rgb.b = (float)(t->opacity * (w0 * t->corner[0].color.rgb.b +
            w1 * t->corner[1].color.rgb.b + w2 * t->corner[2].color.rgb.b) +
            (1 - t->opacity) * color->rgb.b);
    }
    return FALSE;
}

/* Rows of cells across the middle nine tenths of the view, as the bench's
 * connected mesh is laid out: each row is one strip, and the same triangles
 * are also stored corner by corner. Colors are the sharpest pattern smooth
 * shading can carry: each cell corner's color is unrelated to the next. */
#define ROWS 6
#define COLUMNS 16
#define TRIANGLES (ROWS * COLUMNS * 2)
static xb_point mesh_points[TRIANGLES * 3], mesh_strip_points[ROWS * 2 * (COLUMNS + 1)];
static xb_rgb mesh_colors[TRIANGLES * 3], mesh_facet_colors[TRIANGLES];
static xb_strip mesh_strips[ROWS];
static xb_mesh mesh;

static xb_rgb corner_color(const xb_point *point)
{
    xb_rgb color;
    int column, row;
    column = (int)floor((point->x + .9) / 1.8 * COLUMNS + .5);
    row = (int)floor((point->y + .9) / 1.8 * ROWS + .5);
    color.r = .15f + .8f * (float)((column * 5 + row * 3) % 7) / 6;
    color.g = .15f + .8f * (float)((column * 2 + row * 5) % 5) / 4;
    color.b = .15f + .8f * (float)((column + row * 2) % 3) / 2;
    return color;
}

static void build_mesh(void)
{
    size_t row, column, side, point, facet, triangle, start, a, b2, c, i;
    memset(&mesh, 0, sizeof(mesh));
    mesh.triangles = TRIANGLES; mesh.point_count = TRIANGLES * 3;
    mesh.strip_count = ROWS; mesh.strip_point_count = ROWS * 2 * (COLUMNS + 1);
    mesh.points = mesh_points; mesh.strip_points = mesh_strip_points;
    mesh.vertex_colors = mesh_colors; mesh.colors = mesh_facet_colors;
    mesh.strips = mesh_strips;
    point = facet = 0;
    for (row = 0; row < ROWS; ++row) {
        mesh_strips[row].first_point = start = point;
        mesh_strips[row].point_count = 2 * (COLUMNS + 1);
        mesh_strips[row].first_facet = facet;
        for (column = 0; column <= COLUMNS; ++column) {
            for (side = 0; side < 2; ++side, ++point) {
                mesh_strip_points[point].x = (float)(-.9 + 1.8 * column / COLUMNS);
                mesh_strip_points[point].y = (float)(-.9 + 1.8 * (row + 1 - side) / ROWS);
                mesh_strip_points[point].z = .5f;
            }
        }
        for (triangle = 0; triangle < 2 * COLUMNS; ++triangle, ++facet) {
            a = start + triangle; b2 = a + 1; c = a + 2;
            if (triangle & 1) { a = start + triangle + 1; b2 = a - 1; }
            mesh_points[facet * 3] = mesh_strip_points[a];
            mesh_points[facet * 3 + 1] = mesh_strip_points[b2];
            mesh_points[facet * 3 + 2] = mesh_strip_points[c];
        }
    }
    for (i = 0; i < TRIANGLES * 3; ++i) mesh_colors[i] = corner_color(&mesh_points[i]);
}

static void reset_mock(enum mock_fault injected, enum xb_method method, int batch)
{
    free_geometry();
    memset(&b, 0, sizeof(b));
    b.system = &system_token;
    b.ctx = &context_token;
    b.model = &model_token;
    b.view = &view_token;
    b.width = 320; b.height = 240;
    b.current_z = 1;
    b.shading = XB_SMOOTH;
    b.method = method; b.batch = batch;
    fault = injected;
    actions = 0;
    drawn_count = 0;
    polygon_calls = strip_calls = list_calls = clears = readbacks = 0;
    strip_points = list_points = 0;
    blend_method = XGL_TRANSP_NONE; blend_equation = XGL_BLEND_NONE;
    blend_freeze = 0; blend_draw_mode = XGL_BLEND_DRAW_ALL; blend_zmask = 0;
    blend_transparency = blend_back_transparency = 0;
}

static int run_probe(enum mock_fault injected, enum xb_method method, int batch, char *note)
{
    xb_case test;
    reset_mock(injected, method, batch);
    memset(&test, 0, sizeof(test));
    test.method = method; test.batch = batch; test.shade = XB_SMOOTH;
    test.work = XB_DRAW; test.update = XB_STATIC; test.probe = XB_PROBE_MESH;
    assert(xb_backend_upload(&mesh));
    return apply_probe(&test, note, 240);
}

static void test_correct_device(void)
{
    char note[240];
    /* The polygons the renderer submits now, in its batches of 256. */
    assert(run_probe(MOCK_CORRECT, XB_MULTI, 256, note));
    assert(strstr(note, "192 smooth triangles as 576 points in 1 multi_polygon call(s)"));
    assert(strstr(note, "picture matches independent polygons at 48 pixels"));
    /* Reference in chunks of 64, then the timed path once. */
    assert(polygon_calls == 3 + 1 && readbacks == 96 && clears == 3);
    assert(xb_backend_draw(XB_MULTI, 256) == 1 && drawn_count == TRIANGLES);
    /* One list of independent triangles for each batch. */
    assert(run_probe(MOCK_CORRECT, XB_TLIST, 64, note));
    assert(strstr(note, "192 smooth triangles as 576 points in 3 triangle_list call(s)"));
    assert(list_calls == 3 && list_points == 576 && !strip_calls);
    assert(xb_backend_input_bytes(XB_TLIST, 64) == 576 * sizeof(Xgl_pt_color_f3d));
    /* Strips of at most 8 triangles: a row of 32 is four calls of 10 points. */
    assert(run_probe(MOCK_CORRECT, XB_STRIP, 8, note));
    assert(strstr(note, "192 smooth triangles as 240 points in 24 triangle_strip call(s)"));
    assert(strip_calls == 24 && strip_points == 240 && !list_calls);
    assert(xb_backend_input_bytes(XB_STRIP, 8) == 240 * sizeof(Xgl_pt_color_f3d));
    assert(xb_backend_draw(XB_STRIP, 8) == 24 && drawn_count == TRIANGLES);
    /* A whole row at once. */
    assert(run_probe(MOCK_CORRECT, XB_STRIP, 32, note));
    assert(strstr(note, "192 smooth triangles as 204 points in 6 triangle_strip call(s)"));
    assert(strip_calls == 6 && strip_points == 204);
    /* The shortest strips measured: a row of 32 is sixteen calls of 4 points,
     * or eight of 6. Each call repeats the two points it continues from. */
    assert(run_probe(MOCK_CORRECT, XB_STRIP, 2, note));
    assert(strstr(note, "192 smooth triangles as 384 points in 96 triangle_strip call(s)"));
    assert(strip_calls == 96 && strip_points == 384 && !list_calls);
    assert(xb_backend_input_bytes(XB_STRIP, 2) == 384 * sizeof(Xgl_pt_color_f3d));
    assert(xb_backend_draw(XB_STRIP, 2) == 96 && drawn_count == TRIANGLES);
    assert(run_probe(MOCK_CORRECT, XB_STRIP, 4, note));
    assert(strstr(note, "192 smooth triangles as 288 points in 48 triangle_strip call(s)"));
    assert(strip_calls == 48 && strip_points == 288);
    assert(xb_backend_input_bytes(XB_STRIP, 4) == 288 * sizeof(Xgl_pt_color_f3d));
    /* The same triangles eight to a call, as polygons and as a list: what
     * the calls themselves cost is read from these against 256 to a call. */
    assert(run_probe(MOCK_CORRECT, XB_MULTI, 8, note));
    assert(strstr(note, "192 smooth triangles as 576 points in 24 multi_polygon call(s)"));
    assert(polygon_calls == 3 + 24 && !strip_calls && !list_calls);
    assert(xb_backend_draw(XB_MULTI, 8) == 24 && drawn_count == TRIANGLES);
    assert(run_probe(MOCK_CORRECT, XB_TLIST, 8, note));
    assert(strstr(note, "192 smooth triangles as 576 points in 24 triangle_list call(s)"));
    assert(list_calls == 24 && list_points == 576 && !strip_calls);
    assert(xb_backend_input_bytes(XB_TLIST, 8) == 576 * sizeof(Xgl_pt_color_f3d));
    assert(xb_backend_draw(XB_TLIST, 8) == 24 && drawn_count == TRIANGLES);
    /* Every strip point carries the color of the corner it is. */
    assert(run_probe(MOCK_CORRECT, XB_STRIP, 32, note));
    assert(b.strip_color_points && b.strip_corners && !b.strip_points);
    assert(b.strip_color_points[5].color.rgb.r == mesh_colors[b.strip_corners[5]].r);
    assert(b.strip_color_points[5].x == mesh_points[b.strip_corners[5]].x);
    /* A color update reaches the strip points as well as the corners. */
    mesh_colors[b.strip_corners[5]].r = .123f;
    xb_backend_colors(&mesh);
    assert(b.strip_color_points[5].color.rgb.r == .123f);
    build_mesh();
}

static void test_rejected_devices(void)
{
    static const struct { enum mock_fault fault; enum xb_method method; int batch; } wrong[] = {
        {MOCK_STRIP_AS_LIST, XB_STRIP, 8}, {MOCK_STRIP_AS_LIST, XB_STRIP, 32},
        {MOCK_STRIP_AS_LIST, XB_STRIP, 2}, {MOCK_STRIP_AS_LIST, XB_STRIP, 4},
        {MOCK_STRIP_NOT_DRAWN, XB_STRIP, 8}, {MOCK_STRIP_NOT_DRAWN, XB_STRIP, 2},
        {MOCK_LIST_AS_STRIP, XB_TLIST, 64},
        {MOCK_FLAT_COLOR, XB_STRIP, 8}, {MOCK_FLAT_COLOR, XB_TLIST, 64},
        {MOCK_FLAT_COLOR, XB_STRIP, 2}, {MOCK_FLAT_COLOR, XB_STRIP, 4},
        {MOCK_FLAT_COLOR, XB_TLIST, 8}
    };
    char note[240];
    size_t i;
    for (i = 0; i < sizeof(wrong) / sizeof(wrong[0]); ++i) {
        assert(!run_probe(wrong[i].fault, wrong[i].method, wrong[i].batch, note));
        assert(xb_backend_failure() == XB_FAILURE_VALIDATION);
        assert(strstr(b.error, "differs from independent polygons at pixel"));
    }
    /* A device that draws nothing cannot pass by matching an empty picture. */
    assert(!run_probe(MOCK_NOTHING_DRAWN, XB_STRIP, 8, note));
    assert(xb_backend_failure() == XB_FAILURE_VALIDATION);
    assert(strstr(b.error, "reference picture is mostly empty"));
    /* The probe is for unlit smooth colors only. */
    reset_mock(MOCK_CORRECT, XB_STRIP, 8);
    b.shading = XB_FLAT;
    assert(xb_backend_upload(&mesh));
    {
        xb_case test;
        memset(&test, 0, sizeof(test));
        test.method = XB_STRIP; test.probe = XB_PROBE_MESH; test.work = XB_DRAW;
        assert(!apply_probe(&test, note, sizeof(note)));
        assert(xb_backend_failure() == XB_FAILURE_UNSUPPORTED);
    }
    /* Strips that are not the mesh's triangles are refused at upload. */
    reset_mock(MOCK_CORRECT, XB_STRIP, 8);
    mesh_strip_points[3].x += .01f;
    assert(!xb_backend_upload(&mesh));
    assert(strstr(b.error, "strip points do not match"));
    build_mesh();
    reset_mock(MOCK_CORRECT, XB_STRIP, 8);
    mesh_strips[ROWS - 1].point_count += 2;
    assert(!xb_backend_upload(&mesh));
    assert(strstr(b.error, "strip description exceeds the mesh"));
    build_mesh();
}

static int run_water(enum mock_fault injected, float opacity, int inquiry, int fallback,
                     char *note)
{
    xb_case test;
    reset_mock(injected, XB_MULTI, 256);
    b.inquiry.transparency = inquiry; b.allow_fallback = fallback;
    memset(&test, 0, sizeof(test));
    test.method = XB_MULTI; test.batch = 256; test.shade = XB_SMOOTH;
    test.work = XB_DRAW; test.update = XB_STATIC; test.probe = XB_PROBE_WATER;
    test.opacity = opacity;
    assert(xb_backend_upload(&mesh));
    return apply_probe(&test, note, 240);
}

/* Translucent water: the mesh blended over black must show the opacity's
 * share of its opaque picture, and the blend stays on for the timing. */
static void test_water_probe(void)
{
    static const enum mock_fault wrong[] = {
        MOCK_BLEND_IGNORED, MOCK_BLEND_REVERSED, MOCK_BLEND_NOT_DRAWN
    };
    char note[240];
    xb_case test;
    size_t i;
    assert(run_water(MOCK_CORRECT, .4f, XGL_INQ_HARDWARE, 0, note));
    assert(strstr(note, "192 smooth triangles blended at opacity 0.4, Z frozen"));
    assert(strstr(note, "at 48 pixels") && !strstr(note, "not reported in hardware"));
    /* Once opaque and once blended, read at the same pixels each time. */
    assert(polygon_calls == 2 && readbacks == 96 && clears == 3 && !drawn_count);
    assert(blend_method == XGL_TRANSP_BLENDED && blend_equation == XGL_BLEND_ARBITRARY_BG);
    assert(fabs(blend_transparency - .6) < 1e-6 && blend_freeze == TRUE);
    assert(blend_zmask == (Xgl_usgn32)0xffffffffUL);
    assert(xb_backend_draw(XB_MULTI, 256) == 1 && drawn_count == TRIANGLES);
    assert(fabs(drawn[0].opacity - .4) < 1e-6);
    /* Another opacity is held to its own share. */
    assert(run_water(MOCK_CORRECT, .7f, XGL_INQ_HARDWARE, 0, note));
    assert(strstr(note, "opacity 0.7"));
    for (i = 0; i < sizeof(wrong) / sizeof(wrong[0]); ++i) {
        assert(!run_water(wrong[i], .4f, XGL_INQ_HARDWARE, 0, note));
        assert(xb_backend_failure() == XB_FAILURE_VALIDATION);
        assert(strstr(b.error, "water probe: blended at opacity 0.4 over black, pixel"));
    }
    /* At exactly one half the two shares are equal, and a device that takes
     * them the other way round draws the same picture as a correct one. */
    assert(run_water(MOCK_BLEND_REVERSED, .5f, XGL_INQ_HARDWARE, 0, note));
    assert(!run_water(MOCK_NOTHING_DRAWN, .4f, XGL_INQ_HARDWARE, 0, note));
    assert(xb_backend_failure() == XB_FAILURE_VALIDATION);
    assert(strstr(b.error, "nothing was submitted") ||
           strstr(b.error, "mostly dark or empty"));
    /* Blending that XGL does not report in hardware is not timed unasked. */
    assert(!run_water(MOCK_CORRECT, .4f, XGL_INQ_SOFTWARE, 0, note));
    assert(xb_backend_failure() == XB_FAILURE_UNSUPPORTED);
    assert(!polygon_calls && blend_method == XGL_TRANSP_NONE);
    assert(run_water(MOCK_CORRECT, .4f, XGL_INQ_SOFTWARE, 1, note));
    assert(strstr(note, "not reported in hardware"));
    assert(!run_water(MOCK_CORRECT, .4f, XGL_INQ_NOT_SUPPORTED, 1, note));
    assert(xb_backend_failure() == XB_FAILURE_UNSUPPORTED);
    /* Only smooth polygons with Z, and an opacity that is a blend at all. */
    assert(!run_water(MOCK_CORRECT, 1.0f, XGL_INQ_HARDWARE, 0, note));
    assert(xb_backend_failure() == XB_FAILURE_UNSUPPORTED);
    assert(!run_water(MOCK_CORRECT, 0.0f, XGL_INQ_HARDWARE, 0, note));
    reset_mock(MOCK_CORRECT, XB_STRIP, 8);
    b.inquiry.transparency = XGL_INQ_HARDWARE;
    assert(xb_backend_upload(&mesh));
    memset(&test, 0, sizeof(test));
    test.method = XB_STRIP; test.batch = 8; test.shade = XB_SMOOTH;
    test.work = XB_DRAW; test.probe = XB_PROBE_WATER; test.opacity = .4f;
    assert(!apply_probe(&test, note, sizeof(note)));
    assert(xb_backend_failure() == XB_FAILURE_UNSUPPORTED && !strip_calls);
    reset_mock(MOCK_CORRECT, XB_MULTI, 256);
    b.inquiry.transparency = XGL_INQ_HARDWARE; b.current_z = 0;
    assert(xb_backend_upload(&mesh));
    test.method = XB_MULTI; test.batch = 256;
    assert(!apply_probe(&test, note, sizeof(note)));
    assert(xb_backend_failure() == XB_FAILURE_UNSUPPORTED && !polygon_calls);
}

/* The single-triangle gate every smooth case passes first reads a mixture
 * of three primary corners; a strip of three points must show the same. */
static void test_interpolation_gate(void)
{
    reset_mock(MOCK_CORRECT, XB_STRIP, 8);
    assert(validate_lighting());
    assert(strip_calls == 2 && readbacks == 2);
    reset_mock(MOCK_CORRECT, XB_TLIST, 64);
    assert(validate_lighting());
    assert(list_calls == 2);
    reset_mock(MOCK_FLAT_COLOR, XB_STRIP, 8);
    assert(!validate_lighting());
    assert(xb_backend_failure() == XB_FAILURE_VALIDATION);
}

int main(void)
{
    build_mesh();
    test_correct_device();
    test_rejected_devices();
    test_interpolation_gate();
    test_water_probe();
    free_geometry();
    puts("native mesh and water probe tests passed (model device; no graphics/SDK validation)");
    return 0;
}
