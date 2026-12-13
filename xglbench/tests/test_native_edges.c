/* Edge probe control-flow tests, GPL-2.0-or-later.
 * A model device keeps a small picture, maps and clips what it is given and
 * decides by a chosen rule whether a pixel lying exactly on an edge is
 * drawn. It is not an XGL implementation, ABI test or hardware result: it
 * only shows that the probes set the state they say, report what a device
 * drew on its outermost lines, and put the context back.
 */
#include <assert.h>
#include <stdarg.h>
#include "../xgl.c"

#define W 320
#define H 240
#define VIEW_H 192 /* the top four fifths */

/* What the device does with a pixel center exactly on a clip or rectangle
 * edge: draws it, draws it on the near edges only, or lets each triangle
 * decide, as rounding might. */
enum model_rule { RULE_INCLUSIVE, RULE_FAR_EXCLUSIVE, RULE_BY_TRIANGLE };

static int system_token, context_token, model_token, view_token, raster_token, ui_token;
static Xgl_color picture[H][W], background;
static Xgl_bounds_d3d vdc_window, clip_bounds, dc_viewport;
static float view[4][4];
static int map_mode, orientation, clip_planes, actions, color_selector, illumination;
static enum model_rule rule, fill_rule;
static int refuse_wide_clip, refuse_wide_viewport, clear_misses_top, clear_misses_bottom;
static int draw_nothing, view_at_bottom;
static int fill_clamped, hide_pixel;
static int ui_live, ui_creations, ui_destructions, ui_map, ui_flushes;
static unsigned long triangles, polygon_calls, rectangles, readbacks, clears;
static const char *error_message;

int xb_cancel_requested(void) { return 0; }
double xb_now(void) { assert(!"no clock is read here"); return 0; }
xb_rgb xb_lighting_evaluate(const xb_light_state *state, const xb_point *position,
                            const xb_point *normal, const xb_rgb *material)
{
    (void)state; (void)position; (void)normal;
    assert(!"lighting was not expected");
    return *material;
}
const char *xb_method_name(enum xb_method method) { (void)method; return "multi_polygon"; }

static void device_error(const char *message)
{
    error_message = message;
    (void)xgl_error(b.system);
}

Xgl_object xgl_object_create(Xgl_sys_state system, int type, Xgl_obj_desc *descriptor, ...)
{
    va_list args;
    int attribute;
    assert(system == b.system && type == XGL_2D_CTX && descriptor == NULL && !ui_live);
    va_start(args, descriptor);
    while ((attribute = va_arg(args, int)) != 0) {
        switch (attribute) {
        case XGL_CTX_DEVICE: assert(va_arg(args, Xgl_object) == b.raster); break;
        case XGL_CTX_RENDER_BUFFER: assert(va_arg(args, int) == XGL_RENDER_DRAW_BUFFER); break;
        case XGL_CTX_VDC_MAP: ui_map = va_arg(args, int); break;
        case XGL_CTX_VDC_ORIENTATION: assert(va_arg(args, int) == XGL_Y_DOWN_Z_AWAY); break;
        case XGL_CTX_SURF_FRONT_COLOR_SELECTOR:
            assert(va_arg(args, int) == XGL_SURF_COLOR_FACET); break;
        case XGL_CTX_DEFERRAL_MODE:
        case XGL_CTX_NEW_FRAME_ACTION:
        case XGL_CTX_GEOM_DATA_IS_VOLATILE:
        case XGL_CTX_SURF_FRONT_FILL_STYLE:
        case XGL_CTX_SURF_EDGE_FLAG:
            (void)va_arg(args, int); break;
        default: assert(!"unexpected 2D context attribute");
        }
    }
    va_end(args);
    ui_live = 1; ++ui_creations;
    return &ui_token;
}

void xgl_object_destroy(Xgl_object object)
{
    assert(object == &ui_token && ui_live);
    ui_live = 0; ++ui_destructions;
}

static int outside(const Xgl_bounds_d3d *inner, const Xgl_bounds_d3d *outer)
{
    return inner->xmin < outer->xmin || inner->xmax > outer->xmax ||
           inner->ymin < outer->ymin || inner->ymax > outer->ymax;
}

void xgl_object_set(Xgl_object object, ...)
{
    Xgl_bounds_d3d raster;
    va_list args;
    int attribute;
    assert(object == b.ctx);
    memset(&raster, 0, sizeof(raster));
    raster.xmax = W - 1; raster.ymax = H - 1;
    va_start(args, object);
    while ((attribute = va_arg(args, int)) != 0) {
        switch (attribute) {
        case XGL_CTX_NEW_FRAME_ACTION: actions = va_arg(args, int); break;
        case XGL_CTX_VDC_MAP: map_mode = va_arg(args, int); break;
        case XGL_CTX_VDC_ORIENTATION: orientation = va_arg(args, int); break;
        case XGL_CTX_CLIP_PLANES: clip_planes = va_arg(args, int); break;
        case XGL_CTX_VDC_WINDOW: vdc_window = *va_arg(args, Xgl_bounds_d3d *); break;
        case XGL_CTX_VIEW_CLIP_BOUNDS:
            clip_bounds = *va_arg(args, Xgl_bounds_d3d *);
            if (refuse_wide_clip && outside(&clip_bounds, &vdc_window))
                device_error("clip bounds outside the VDC window");
            break;
        case XGL_CTX_DC_VIEWPORT:
            dc_viewport = *va_arg(args, Xgl_bounds_d3d *);
            if (refuse_wide_viewport && outside(&dc_viewport, &raster))
                device_error("DC viewport outside the device");
            break;
        case XGL_CTX_BACKGROUND_COLOR: background = *va_arg(args, Xgl_color *); break;
        case XGL_3D_CTX_HLHSR_DATA: (void)va_arg(args, Xgl_hlhsr_data *); break;
        case XGL_CTX_SURF_FRONT_COLOR_SELECTOR: color_selector = va_arg(args, int); break;
        case XGL_3D_CTX_SURF_FRONT_ILLUMINATION: illumination = va_arg(args, int); break;
        case XGL_3D_CTX_SURF_FRONT_TRANSP:
        case XGL_3D_CTX_SURF_BACK_TRANSP:
            assert(va_arg(args, double) == 0.0); break;
        case XGL_3D_CTX_Z_BUFFER_WRITE_MASK: (void)va_arg(args, Xgl_usgn32); break;
        case XGL_CTX_GEOM_DATA_IS_VOLATILE:
        case XGL_3D_CTX_SURF_FACE_CULL:
        case XGL_3D_CTX_HLHSR_MODE:
        case XGL_3D_CTX_Z_BUFFER_COMP_METHOD:
        case XGL_3D_CTX_SURF_TRANSP_METHOD:
        case XGL_3D_CTX_SURF_TRANSP_BLEND_EQ:
        case XGL_3D_CTX_BLEND_FREEZE_Z_BUFFER:
        case XGL_3D_CTX_BLEND_DRAW_MODE:
            (void)va_arg(args, int); break;
        default: assert(!"unmodeled edge probe attribute");
        }
    }
    va_end(args);
}

void xgl_object_get(Xgl_object object, int attribute, void *value)
{
    Xgl_error_info *info;
    Xgl_bounds_d3d *bounds;
    Xgl_pt_d3d *maximum;
    if (object == b.system) {
        assert(attribute == XGL_SYS_ST_ERROR_INFO);
        info = (Xgl_error_info *)value;
        memset(info, 0, sizeof(*info));
        info->id = "test-edge"; info->msg = (char *)error_message;
        info->cur_op = "model operation";
    } else if (object == b.raster) {
        assert(attribute == XGL_DEV_MAXIMUM_COORDINATES);
        maximum = (Xgl_pt_d3d *)value;
        maximum->x = W - 1; maximum->y = H - 1; maximum->z = 16777215.0;
    } else {
        assert(object == b.ctx);
        if (attribute == XGL_CTX_GEOM_DATA_IS_VOLATILE) *(Xgl_boolean *)value = FALSE;
        else {
            assert(attribute == XGL_CTX_DC_VIEWPORT);
            bounds = (Xgl_bounds_d3d *)value;
            if (map_mode == XGL_VDC_MAP_OFF) *bounds = dc_viewport;
            else {
                memset(bounds, 0, sizeof(*bounds));
                bounds->xmax = W - 1; bounds->ymax = H - 1; bounds->zmax = 16777215.0;
            }
        }
    }
}

void xgl_transform_write(Xgl_trans transform, void *matrix)
{
    Xgl_matrix_f3d *values;
    int i, j;
    values = (Xgl_matrix_f3d *)matrix;
    if (transform == b.model) {
        for (i = 0; i < 4; ++i)
            for (j = 0; j < 4; ++j) assert((*values)[i][j] == (i == j ? 1.0f : 0.0f));
        return;
    }
    assert(transform == b.view);
    memcpy(view, *values, sizeof(view));
}

/* Where a VDC position lands, in pixels. */
static void to_device(double x, double y, double *px, double *py)
{
    double left, right, top, bottom;
    left = top = 0; right = W - 1; bottom = H - 1;
    if (map_mode == XGL_VDC_MAP_OFF) {
        left = dc_viewport.xmin; right = dc_viewport.xmax;
        top = dc_viewport.ymin; bottom = dc_viewport.ymax;
    }
    if (view_at_bottom) y = vdc_window.ymin + vdc_window.ymax - y;
    *px = left + (x - vdc_window.xmin) / (vdc_window.xmax - vdc_window.xmin) * (right - left);
    *py = top + (y - vdc_window.ymin) / (vdc_window.ymax - vdc_window.ymin) * (bottom - top);
}

/* Is a pixel center between two edges, by the device's rule? */
static int between(double p, double low, double high, enum model_rule how, unsigned long id)
{
    if (p < low - 1e-6 || p > high + 1e-6) return 0;
    if (fabs(p - low) <= 1e-6)
        return how != RULE_BY_TRIANGLE || !(id & 1);
    if (fabs(p - high) <= 1e-6)
        return how == RULE_INCLUSIVE || (how == RULE_BY_TRIANGLE && !(id & 1));
    return 1;
}

void xgl_context_new_frame(Xgl_ctx context)
{
    int x, y;
    assert(context == b.ctx);
    assert(!(actions & ~(XGL_CTX_NEW_FRAME_CLEAR | XGL_CTX_NEW_FRAME_HLHSR_ACTION)));
    if (!(actions & XGL_CTX_NEW_FRAME_CLEAR)) return;
    ++clears;
    for (y = 0; y < H; ++y) {
        for (x = 0; x < W; ++x) {
            if (map_mode == XGL_VDC_MAP_OFF &&
                (x < dc_viewport.xmin || x > dc_viewport.xmax ||
                 y < dc_viewport.ymin || y > dc_viewport.ymax)) continue;
            /* A clear that follows the stretched window and loses a row. */
            if (clear_misses_top && !y && vdc_window.ymax != 1) continue;
            /* A clear that never reaches the last row. */
            if (clear_misses_bottom && y == H - 1) continue;
            picture[y][x] = background;
        }
    }
}

void xgl_context_flush(Xgl_ctx context, Xgl_flush_action action)
{
    assert(action == XGL_FLUSH_SYNCHRONIZE);
    if (context == &ui_token) { assert(ui_live); ++ui_flushes; }
    else assert(context == b.ctx);
}

static double edge(const double *a, const double *c, double px, double py)
{
    return (c[0] - a[0]) * (py - a[1]) - (c[1] - a[1]) * (px - a[0]);
}

static void draw_triangle(const Xgl_pt_color_f3d *points, unsigned long id)
{
    double corner[3][2], clip[2][2], in[3], w, low_x, high_x, low_y, high_y, area;
    int i, x, y, x0, x1, y0, y1;
    for (i = 0; i < 3; ++i) {
        assert(points[i].color.rgb.r == 1 && points[i].color.rgb.g == 1 &&
               points[i].color.rgb.b == 1);
        w = points[i].x * view[0][3] + points[i].y * view[1][3] +
            points[i].z * view[2][3] + view[3][3];
        assert(w > 0);
        to_device((points[i].x * view[0][0] + points[i].y * view[1][0] +
                   points[i].z * view[2][0] + view[3][0]) / w,
                  (points[i].x * view[0][1] + points[i].y * view[1][1] +
                   points[i].z * view[2][1] + view[3][1]) / w,
                  &corner[i][0], &corner[i][1]);
    }
    to_device(clip_bounds.xmin, clip_bounds.ymin, &clip[0][0], &clip[0][1]);
    to_device(clip_bounds.xmax, clip_bounds.ymax, &clip[1][0], &clip[1][1]);
    low_x = clip[0][0] < clip[1][0] ? clip[0][0] : clip[1][0];
    high_x = clip[0][0] < clip[1][0] ? clip[1][0] : clip[0][0];
    low_y = clip[0][1] < clip[1][1] ? clip[0][1] : clip[1][1];
    high_y = clip[0][1] < clip[1][1] ? clip[1][1] : clip[0][1];
    area = edge(corner[0], corner[1], corner[2][0], corner[2][1]);
    if (area == 0) return;
    x0 = W; x1 = -1; y0 = H; y1 = -1;
    for (i = 0; i < 3; ++i) {
        if (floor(corner[i][0]) < x0) x0 = (int)floor(corner[i][0]);
        if (ceil(corner[i][0]) > x1) x1 = (int)ceil(corner[i][0]);
        if (floor(corner[i][1]) < y0) y0 = (int)floor(corner[i][1]);
        if (ceil(corner[i][1]) > y1) y1 = (int)ceil(corner[i][1]);
    }
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > W - 1) x1 = W - 1;
    if (y1 > H - 1) y1 = H - 1;
    for (y = y0; y <= y1; ++y) {
        for (x = x0; x <= x1; ++x) {
            in[0] = edge(corner[0], corner[1], x, y) / area;
            in[1] = edge(corner[1], corner[2], x, y) / area;
            in[2] = edge(corner[2], corner[0], x, y) / area;
            /* Triangles that share an edge both cover it: no cracks. */
            if (in[0] < -1e-9 || in[1] < -1e-9 || in[2] < -1e-9) continue;
            if (!between(x, low_x, high_x, rule, id) || !between(y, low_y, high_y, rule, id))
                continue;
            picture[y][x].rgb.r = picture[y][x].rgb.g = picture[y][x].rgb.b = 1;
        }
    }
}

static void draw_rectangle(const Xgl_pt_f2d *points, const Xgl_color *color)
{
    double low_x, high_x, low_y, high_y;
    int x, y;
    assert(ui_map == XGL_VDC_MAP_DEVICE);
    assert(points[0].x == points[3].x && points[1].x == points[2].x &&
           points[0].y == points[1].y && points[2].y == points[3].y);
    low_x = points[0].x; high_x = points[1].x; low_y = points[0].y; high_y = points[2].y;
    if (fill_clamped) {
        /* A device that first cuts the rectangle to its last pixel centers. */
        if (low_x < 0) low_x = 0;
        if (low_y < 0) low_y = 0;
        if (high_x > W - 1) high_x = W - 1;
        if (high_y > H - 1) high_y = H - 1;
    }
    for (y = 0; y < H; ++y)
        for (x = 0; x < W; ++x)
            if (between(x, low_x, high_x, fill_rule, 0) &&
                between(y, low_y, high_y, fill_rule, 0)) picture[y][x] = *color;
}

void xgl_polygon(Xgl_ctx context, Xgl_facet_type type, Xgl_facet *facet,
                 Xgl_bbox *bounds, Xgl_usgn32 count, Xgl_pt_list *lists)
{
    (void)context; (void)type; (void)facet; (void)bounds; (void)count; (void)lists;
    assert(!"single polygons are not part of the edge probes");
}
void xgl_triangle_strip(Xgl_ctx context, Xgl_facet_list *facets, Xgl_pt_list *points)
{
    (void)context; (void)facets; (void)points;
    assert(!"strips are not part of the edge probes");
}
void xgl_triangle_list(Xgl_ctx context, Xgl_facet_list *facets, Xgl_pt_list *points,
                       Xgl_tlist_flags flags)
{
    (void)context; (void)facets; (void)points; (void)flags;
    assert(!"triangle lists are not part of the edge probes");
}

void xgl_multi_simple_polygon(Xgl_ctx context, Xgl_facet_flags flags,
                              Xgl_facet_list *facets, Xgl_bbox *bounds,
                              Xgl_usgn32 count, Xgl_pt_list *lists)
{
    Xgl_usgn32 i;
    assert(!bounds && count > 0);
    if (context == &ui_token) {
        assert(ui_live && count == 1 && facets && facets->num_facets == 1);
        assert(flags == (XGL_FACET_FLAG_SIDES_ARE_4 | XGL_FACET_FLAG_SHAPE_CONVEX));
        assert(facets->facet_type == XGL_FACET_COLOR);
        assert(lists[0].pt_type == XGL_PT_F2D && lists[0].num_pts == 4);
        ++rectangles;
        draw_rectangle(lists[0].pts.f2d, &facets->facets.color_facets[0].color);
        return;
    }
    assert(context == b.ctx && !facets);
    assert(flags == (XGL_FACET_FLAG_SIDES_ARE_3 | XGL_FACET_FLAG_SHAPE_CONVEX));
    /* As XGLQuake's unlit walls are sent, with the scene's clip planes. */
    assert(color_selector == XGL_SURF_COLOR_VERTEX_ILLUM_DEP);
    assert(illumination == XGL_ILLUM_NONE_INTERP_COLOR);
    assert(orientation == XGL_Y_DOWN_Z_AWAY);
    assert(clip_planes == (XGL_CLIP_XMIN | XGL_CLIP_XMAX | XGL_CLIP_YMIN |
                           XGL_CLIP_YMAX | XGL_CLIP_ZMIN | XGL_CLIP_ZMAX));
    assert(view[2][3] == .75f && view[3][3] == 1.0f);
    ++polygon_calls;
    for (i = 0; i < count; ++i, ++triangles) {
        assert(lists[i].pt_type == XGL_PT_COLOR_F3D && lists[i].num_pts == 3);
        if (!draw_nothing) draw_triangle(lists[i].pts.color_f3d, triangles);
    }
}

Xgl_boolean xgl_context_get_pixel(Xgl_ctx context, Xgl_pt_i2d *point, Xgl_color *color)
{
    assert(context == b.ctx);
    assert(point->x >= 0 && point->x < W && point->y >= 0 && point->y < H);
    ++readbacks;
    *color = picture[point->y][point->x];
    return hide_pixel ? TRUE : FALSE;
}

static void reset_model(void)
{
    int x, y;
    memset(&b, 0, sizeof(b));
    b.system = &system_token; b.ctx = &context_token; b.raster = &raster_token;
    b.model = &model_token; b.view = &view_token;
    b.width = W; b.height = H; b.current_z = 1; b.buffers = 2;
    rule = fill_rule = RULE_INCLUSIVE;
    refuse_wide_clip = refuse_wide_viewport = clear_misses_top = clear_misses_bottom = 0;
    draw_nothing = 0;
    view_at_bottom = fill_clamped = hide_pixel = 0;
    ui_live = ui_creations = ui_destructions = ui_map = ui_flushes = 0;
    triangles = polygon_calls = rectangles = readbacks = clears = 0;
    memset(&background, 0, sizeof(background));
    /* What the last case left in the buffer is not the probe's to rely on. */
    for (y = 0; y < H; ++y)
        for (x = 0; x < W; ++x) {
            picture[y][x].rgb.r = .25f; picture[y][x].rgb.g = .75f; picture[y][x].rgb.b = .25f;
        }
    setup_view();
    assert(!b.errors);
}

static int run(enum xb_probe probe, char *note)
{
    xb_case test;
    memset(&test, 0, sizeof(test));
    test.work = XB_COLOR_DEPTH_CLEAR; test.probe = probe;
    return apply_probe(&test, note, 160);
}

/* The context is as a case finds it, the buffer black and no context left. */
static void assert_restored(void)
{
    int x, y;
    assert(map_mode == XGL_VDC_MAP_ALL && !b.viewport_reduced);
    assert(vdc_window.xmin == -1 && vdc_window.xmax == 1 &&
           vdc_window.ymin == -1 && vdc_window.ymax == 1);
    assert(clip_bounds.xmin == -1 && clip_bounds.xmax == 1 &&
           clip_bounds.ymin == -1 && clip_bounds.ymax == 1);
    assert(background.rgb.r == 0 && background.rgb.g == 0 && background.rgb.b == 0);
    assert(view[2][3] == 0 && !ui_live && ui_creations == ui_destructions);
    for (y = 0; y < H; ++y)
        for (x = 0; x < W; ++x)
            assert(picture[y][x].rgb.r == 0 && picture[y][x].rgb.g == 0 &&
                   picture[y][x].rgb.b == 0);
}

static void expect(enum xb_probe probe, const char *wanted)
{
    char note[160];
    if (!run(probe, note)) {
        fprintf(stderr, "probe failed: %s\n", b.error);
        assert(!"an edge probe failed");
    }
    if (strcmp(note, wanted)) {
        fprintf(stderr, "wanted: %s\n   got: %s\n", wanted, note);
        assert(!"an edge probe reported something else");
    }
    assert(strlen(note) < 159);
    assert_restored();
}

/* A device that draws every pixel on an edge: all four lines complete, in
 * every arrangement, and nothing under the view. */
static void test_inclusive_device(void)
{
    reset_model();
    expect(XB_PROBE_EDGE_WINDOW, "window 320x240, DC x 0..319 y 0..239: top 320/320 "
        "bottom 320/320 left 240/240 right 240/240 drawn; 2nd lines 1112/1112; clear missed 0");
    assert(triangles == 8192 && polygon_calls == 64 && clears == 3);
    assert(readbacks == 2 + 2 * 320 + 2 * 240 + 1112);
    reset_model();
    expect(XB_PROBE_EDGE_VIEW, "view 320x192: top 320/320 bottom 320/320 left 192/192 "
        "right 192/192 drawn; 2nd lines 1016/1016; below 0/320; clear missed 0");
    assert(triangles == 8192);
    reset_model();
    expect(XB_PROBE_EDGE_VIEW_HALF, "view 320x192: top 320/320 bottom 320/320 left 192/192 "
        "right 192/192 drawn; 2nd lines 1016/1016; below 0/320; clear missed 0");
    reset_model();
    expect(XB_PROBE_EDGE_VIEWPORT_HALF, "view 320x192, DC y -0.5..191.5: top 320/320 "
        "bottom 320/320 left 192/192 right 192/192 drawn; 2nd lines 1016/1016; below 0/320; "
        "clear missed 0");
    reset_model();
    expect(XB_PROBE_EDGE_FILL, "fill 0,0..320,240: top 320/320 bottom 320/320 left 240/240 "
        "right 240/240 drawn; 2nd lines 1112/1112; clear after missed 0");
    assert(rectangles == 1 && ui_creations == 1 && ui_flushes == 1 && !triangles);
    reset_model();
    expect(XB_PROBE_EDGE_FILL_HALF, "fill -0.5,-0.5..319.5,239.5: top 320/320 bottom 320/320 "
        "left 240/240 right 240/240 drawn; 2nd lines 1112/1112; clear after missed 0");
}

/* A device that leaves out a pixel on a far edge: the bottom line and the
 * right one are lost where the edge is on their centers, and kept where it
 * is half a pixel beyond them. */
static void test_far_exclusive_device(void)
{
    reset_model(); rule = RULE_FAR_EXCLUSIVE;
    expect(XB_PROBE_EDGE_WINDOW, "window 320x240, DC x 0..319 y 0..239: top 319/320 "
        "bottom 0/320 left 239/240 right 0/240 drawn; 2nd lines 1112/1112; clear missed 0");
    reset_model(); rule = RULE_FAR_EXCLUSIVE;
    expect(XB_PROBE_EDGE_VIEW, "view 320x192: top 319/320 bottom 0/320 left 191/192 "
        "right 0/192 drawn; 2nd lines 1016/1016; below 0/320; clear missed 0");
    reset_model(); rule = RULE_FAR_EXCLUSIVE;
    expect(XB_PROBE_EDGE_VIEW_HALF, "view 320x192: top 320/320 bottom 320/320 left 192/192 "
        "right 192/192 drawn; 2nd lines 1016/1016; below 0/320; clear missed 0");
    reset_model(); rule = RULE_FAR_EXCLUSIVE;
    expect(XB_PROBE_EDGE_VIEWPORT_HALF, "view 320x192, DC y -0.5..191.5: top 320/320 "
        "bottom 320/320 left 192/192 right 192/192 drawn; 2nd lines 1016/1016; below 0/320; "
        "clear missed 0");
    /* A rectangle that ends one past the last pixel loses nothing by that
     * rule alone; cut to the last pixel centers first, it does. */
    reset_model(); fill_rule = RULE_FAR_EXCLUSIVE;
    expect(XB_PROBE_EDGE_FILL, "fill 0,0..320,240: top 320/320 bottom 320/320 left 240/240 "
        "right 240/240 drawn; 2nd lines 1112/1112; clear after missed 0");
    reset_model(); fill_rule = RULE_FAR_EXCLUSIVE; fill_clamped = 1;
    expect(XB_PROBE_EDGE_FILL, "fill 0,0..320,240: top 319/320 bottom 0/320 left 239/240 "
        "right 0/240 drawn; 2nd lines 1112/1112; clear after missed 0");
}

/* A device where each triangle decides: the lines on an edge come out
 * partly drawn, the lines next to them whole. */
static void test_device_deciding_by_triangle(void)
{
    char note[160];
    int top, bottom, left, right, inner, below, missed;
    reset_model(); rule = RULE_BY_TRIANGLE;
    assert(run(XB_PROBE_EDGE_VIEW, note));
    assert(sscanf(note, "view 320x192: top %d/320 bottom %d/320 left %d/192 right %d/192 "
                  "drawn; 2nd lines %d/1016; below %d/320; clear missed %d",
                  &top, &bottom, &left, &right, &inner, &below, &missed) == 7);
    assert(top > 32 && top < 288 && bottom > 32 && bottom < 288);
    assert(left > 19 && left < 173 && right > 19 && right < 173);
    assert(inner == 1016 && !below && !missed);
    assert_restored();
    reset_model(); rule = RULE_BY_TRIANGLE;
    expect(XB_PROBE_EDGE_VIEW_HALF, "view 320x192: top 320/320 bottom 320/320 left 192/192 "
        "right 192/192 drawn; 2nd lines 1016/1016; below 0/320; clear missed 0");
}

/* A clear that does not reach a line is counted, apart from what was drawn
 * there: the top line is neither blue nor, where no triangle decides to
 * draw it, white. */
static void test_clear_that_misses_a_line(void)
{
    char note[160];
    int top, missed;
    reset_model(); rule = RULE_BY_TRIANGLE; clear_misses_top = 1;
    assert(run(XB_PROBE_EDGE_VIEW, note));
    assert(sscanf(note, "view 320x192: top %d/320", &top) == 1);
    assert(strstr(note, "; clear missed ") &&
           sscanf(strstr(note, "; clear missed "), "; clear missed %d", &missed) == 1);
    assert(top > 32 && top < 288 && missed == 320 - top);
    /* The 2D case reads a later clear back: nothing can hide a miss there. */
    reset_model(); clear_misses_top = 1;
    assert(run(XB_PROBE_EDGE_FILL, note));
    assert(strstr(note, "; clear after missed 0"));
    /* A clear that loses the last row with any mapping shows there: the
     * rectangle's white is still on that row after it. Its two end pixels
     * are also the last of the left and right lines, and count there too. */
    reset_model(); clear_misses_bottom = 1;
    assert(run(XB_PROBE_EDGE_FILL, note));
    assert(!strcmp(note, "fill 0,0..320,240: top 320/320 bottom 320/320 left 240/240 "
        "right 240/240 drawn; 2nd lines 1112/1112; clear after missed 322"));
}

/* XGL may refuse the two arrangements that reach outside: the case then
 * fails with XGL's own words, and the next case starts from standard state. */
static void test_refusals(void)
{
    char note[160];
    reset_model(); refuse_wide_clip = 1;
    assert(!run(XB_PROBE_EDGE_VIEW_HALF, note));
    assert(xb_backend_failure() == XB_FAILURE_API);
    assert(strstr(b.error, "clip box half a pixel outside the view") &&
           strstr(b.error, "clip bounds outside the VDC window"));
    assert(b.viewport_reduced && !triangles);
    reset_model(); refuse_wide_clip = 1;
    expect(XB_PROBE_EDGE_VIEW, "view 320x192: top 320/320 bottom 320/320 left 192/192 "
        "right 192/192 drawn; 2nd lines 1016/1016; below 0/320; clear missed 0");
    reset_model(); refuse_wide_viewport = 1;
    assert(!run(XB_PROBE_EDGE_VIEWPORT_HALF, note));
    assert(xb_backend_failure() == XB_FAILURE_API);
    assert(strstr(b.error, "DC viewport half a pixel outside the view") &&
           strstr(b.error, "DC viewport outside the device"));
    assert(b.viewport_reduced && !triangles);
}

/* Nothing to count is a failure, not a row of zeros; so is a view that is
 * not where XGLQuake puts it, and a window something covers. */
static void test_failures(void)
{
    char note[160];
    reset_model(); draw_nothing = 1;
    assert(!run(XB_PROBE_EDGE_VIEW, note));
    assert(xb_backend_failure() == XB_FAILURE_VALIDATION);
    assert(strstr(b.error, "the middle of the view was not drawn"));
    assert_restored();
    reset_model(); view_at_bottom = 1;
    assert(!run(XB_PROBE_EDGE_VIEW, note));
    assert(xb_backend_failure() == XB_FAILURE_VALIDATION);
    assert(strstr(b.error, "the view is not at the top of the window"));
    assert_restored();
    reset_model(); hide_pixel = 1;
    assert(!run(XB_PROBE_EDGE_FILL, note));
    assert(xb_backend_failure() == XB_FAILURE_VALIDATION && strstr(b.error, "obscured"));
    assert(!ui_live && ui_creations == 1 && ui_destructions == 1);
    reset_model(); b.width = 24;
    assert(!run(XB_PROBE_EDGE_WINDOW, note));
    assert(xb_backend_failure() == XB_FAILURE_UNSUPPORTED && !clears);
}

int main(void)
{
    assert(H - H / 5 == VIEW_H);
    test_inclusive_device();
    test_far_exclusive_device();
    test_device_deciding_by_triangle();
    test_clear_that_misses_a_line();
    test_refusals();
    test_failures();
    puts("native edge probe tests passed (model device; no graphics/SDK validation)");
    return 0;
}
