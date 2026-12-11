/* What the opening image asks of XGL, GPL-2.0-or-later.
 * Mock calls record the state, the lights, the transforms and the triangles
 * submitted. It is not an XGL implementation and lights nothing: it checks
 * that XGL is handed the whole picture and is the one asked to light it.
 */
#include <assert.h>
#include <stdarg.h>
#include "../xgl.c"
#include "../logo.c"

#define MOCK_LIGHTS 10      /* ambient, far, four lamps and their dimmer seconds */
static int context_token, model_token, view_token, light_tokens[MOCK_LIGHTS];
static int light_num, light_num_sets, switches_on, depth_mode, cull, selector;
static int illumination, components, state_sets, lighting_flip;
static double ambient, diffuse, specular, power;
static Xgl_color specular_color, surface_color, light_color[MOCK_LIGHTS];
static int light_type[MOCK_LIGHTS], position_sets, color_sets, color_sets_before;
static Xgl_pt_d3d light_position[MOCK_LIGHTS];
static Xgl_pt_f3d light_heading;
static double fade[MOCK_LIGHTS][2];
static float model[4][4], view[4][4];
static unsigned int model_writes, view_writes, calls, triangles, largest;
static const xb_logo *shown;
static unsigned int part_triangles[XB_LOGO_PARTS + 1], shade_triangles, switch_mask;
static double part_shine[XB_LOGO_PARTS + 1], part_power[XB_LOGO_PARTS + 1], part_glow[XB_LOGO_PARTS + 1];
static double part_matte[XB_LOGO_PARTS + 1];
static Xgl_color part_sheen[XB_LOGO_PARTS + 1];
/* With -glass: how much of each solid's far side was drawn, and in all. */
static unsigned int part_far[XB_LOGO_PARTS + 1], far_triangles;
static float part_place[XB_LOGO_PARTS + 1][4][4];
/* How XGL was told to blend, and what it was told when each part was drawn. */
static int transp_method = XGL_TRANSP_NONE, blend_eq = XGL_BLEND_NONE, freeze, draw_mode = XGL_BLEND_DRAW_ALL;
static double front_transp, back_transp;
static int part_drawn[XB_LOGO_PARTS + 1], drawn, part_method[XB_LOGO_PARTS + 1], part_cull[XB_LOGO_PARTS + 1];
static int part_eq[XB_LOGO_PARTS + 1], part_freeze[XB_LOGO_PARTS + 1];
static double part_transp[XB_LOGO_PARTS + 1];

int xb_cancel_requested(void) { return 0; }

void xgl_object_set(Xgl_object object, ...)
{
    va_list args;
    int attribute, light, i;
    va_start(args, object);
    light = -1;
    for (i = 0; i < MOCK_LIGHTS; ++i) if (object == (Xgl_object)&light_tokens[i]) light = i;
    assert(light >= 0 || object == b.ctx);
    while ((attribute = va_arg(args, int)) != 0) {
        if (light >= 0) switch (attribute) {
        case XGL_LIGHT_TYPE: light_type[light] = va_arg(args, int); break;
        case XGL_LIGHT_COLOR: light_color[light] = *va_arg(args, Xgl_color *); ++color_sets; break;
        case XGL_LIGHT_DIRECTION: light_heading = *va_arg(args, Xgl_pt_f3d *); break;
        case XGL_LIGHT_POSITION:
            light_position[light] = *va_arg(args, Xgl_pt_d3d *); ++position_sets; break;
        case XGL_LIGHT_ATTENUATION_1: fade[light][0] = va_arg(args, double); break;
        case XGL_LIGHT_ATTENUATION_2: fade[light][1] = va_arg(args, double); break;
        default: assert(!"unmodeled light attribute");
        } else switch (attribute) {
        case XGL_3D_CTX_HLHSR_MODE: depth_mode = va_arg(args, int); ++state_sets; break;
        case XGL_3D_CTX_SURF_FACE_CULL: cull = va_arg(args, int); break;
        case XGL_3D_CTX_SURF_TRANSP_METHOD: transp_method = va_arg(args, int); break;
        case XGL_3D_CTX_SURF_TRANSP_BLEND_EQ: blend_eq = va_arg(args, int); break;
        case XGL_3D_CTX_SURF_FRONT_TRANSP: front_transp = va_arg(args, double); break;
        case XGL_3D_CTX_SURF_BACK_TRANSP: back_transp = va_arg(args, double); break;
        case XGL_3D_CTX_BLEND_FREEZE_Z_BUFFER: freeze = va_arg(args, int); break;
        case XGL_3D_CTX_BLEND_DRAW_MODE: draw_mode = va_arg(args, int); break;
        case XGL_3D_CTX_Z_BUFFER_WRITE_MASK: assert(va_arg(args, Xgl_usgn32) == 0xffffffffUL); break;
        case XGL_CTX_SURF_FRONT_COLOR_SELECTOR: selector = va_arg(args, int); break;
        case XGL_CTX_SURF_FRONT_COLOR: surface_color = *va_arg(args, Xgl_color *); break;
        case XGL_3D_CTX_SURF_FRONT_ILLUMINATION: illumination = va_arg(args, int); break;
        case XGL_3D_CTX_SURF_NORMAL_FLIP: assert(!va_arg(args, int)); break;
        case XGL_3D_CTX_SURF_LIGHTING_NORMAL_FLIP: lighting_flip = va_arg(args, int); break;
        case XGL_3D_CTX_SURF_FRONT_AMBIENT: ambient = va_arg(args, double); break;
        case XGL_3D_CTX_SURF_FRONT_DIFFUSE: diffuse = va_arg(args, double); break;
        case XGL_3D_CTX_SURF_FRONT_SPECULAR: specular = va_arg(args, double); break;
        case XGL_3D_CTX_SURF_FRONT_SPECULAR_POWER: power = va_arg(args, double); break;
        case XGL_3D_CTX_SURF_FRONT_SPECULAR_COLOR: specular_color = *va_arg(args, Xgl_color *); break;
        case XGL_3D_CTX_SURF_FRONT_LIGHT_COMPONENT: components = va_arg(args, int); break;
        case XGL_3D_CTX_LIGHT_NUM: light_num = (int)va_arg(args, Xgl_usgn32); ++light_num_sets; break;
        case XGL_3D_CTX_LIGHT_SWITCHES: {
            Xgl_boolean *on = va_arg(args, Xgl_boolean *);
            for (switches_on = 0, switch_mask = 0, i = 0; i < light_num; ++i) {
                switches_on += on[i] == TRUE;
                if (on[i] == TRUE) switch_mask |= 1u << i;
            }
            break;
        }
        default: assert(!"unmodeled context attribute");
        }
    }
    va_end(args);
}

void xgl_object_get(Xgl_object object, int attribute, void *value)
{
    int i;
    assert(object == b.ctx && attribute == XGL_3D_CTX_LIGHTS);
    assert(light_num > 0 && light_num <= MOCK_LIGHTS);
    for (i = 0; i < light_num; ++i) ((Xgl_light *)value)[i] = (Xgl_light)&light_tokens[i];
}

void xgl_transform_write(Xgl_trans transform, void *matrix)
{
    assert(transform == b.model || transform == b.view);
    if (transform == b.view) { memcpy(view, matrix, sizeof(view)); ++view_writes; }
    else { memcpy(model, matrix, sizeof(model)); ++model_writes; }
}

void xgl_multi_simple_polygon(Xgl_ctx context, Xgl_facet_flags flags,
                               Xgl_facet_list *facets, Xgl_bbox *bounds,
                               Xgl_usgn32 count, Xgl_pt_list *lists)
{
    const xb_logo_corner *first;
    Xgl_usgn32 i;
    const xb_logo_part *p;
    int part, at;
    assert(context == b.ctx && !facets && !bounds && count >= 1);
    assert(flags == (XGL_FACET_FLAG_SIDES_ARE_3 | XGL_FACET_FLAG_SHAPE_CONVEX));
    /* XGL is asked to light: lit state, lights and a view are in place. */
    assert(depth_mode == XGL_HLHSR_Z_BUFFER && illumination == XGL_ILLUM_PER_VERTEX);
    assert(view_writes && model_writes);
    /* A call of shadows is of one group of them: straight after the room,
     * placed and polished as the room is, and lit by every light but the
     * group's own. XGL's lights are the ambient one, the far one, the lamps. */
    first = (const xb_logo_corner *)lists[0].pts.color_normal_f3d;
    if (color_sets_before < 0) color_sets_before = color_sets;
    if (shown->shade_count > 0 && first >= shown->shade_corners &&
        first < shown->shade_corners + XB_LOGO_SHADE_TRIANGLES * 3) {
        at = (int)(first - shown->shade_corners) / 3;
        for (part = 0; part < shown->shade_count; ++part)
            if (at >= shown->shades[part].first &&
                at < shown->shades[part].first + shown->shades[part].triangles) break;
        assert(part < shown->shade_count && drawn == 1 && part_triangles[0] == (unsigned int)shown->parts[0].triangles);
        assert(at + (int)count <= shown->shades[part].first + shown->shades[part].triangles);
        /* Every light the group is out of is off. Where the lamps have
         * dimmer second lights, those of the lamps it is out of are on in
         * their stead and no others; and no light's color is touched while
         * a picture is drawn. */
        if (light_num == 6) assert(switch_mask == (0x3fu & ~(shown->shades[part].dark << 1)));
        else assert(light_num == 10 && switch_mask == ((0x3fu & ~(shown->shades[part].dark << 1)) |
                                                       (shown->shades[part].dark >> 1 & 0xfu) << 6));
        assert(color_sets == color_sets_before && selector == XGL_SURF_COLOR_VERTEX_ILLUM_DEP);
        assert(!memcmp(model, shown->parts[0].place, sizeof(model)));
        assert(specular == (double)shown->parts[0].shine && ambient == (double)shown->parts[0].glow);
        assert(transp_method == XGL_TRANSP_NONE && cull == XGL_CULL_OFF);
        for (i = 0; i < count; ++i) {
            assert(lists[i].pt_type == XGL_PT_COLOR_NORMAL_F3D && lists[i].num_pts == 3);
            assert((const xb_logo_corner *)lists[i].pts.color_normal_f3d == first + i * 3);
        }
        shade_triangles += count;
        if (count > largest) largest = count;
        ++calls;
        return;
    }
    /* A call is of one part: the one its first triangle is in. Every light
     * is on but the lamps' dimmer seconds. */
    assert(switches_on == (light_num == 10 ? 6 : light_num) && (switch_mask & 0x3fu) == 0x3fu);
    at = (int)((const xb_logo_corner *)lists[0].pts.color_normal_f3d - shown->corners) / 3;
    for (part = 0; part < XB_LOGO_PARTS; ++part)
        if (at >= shown->parts[part].first && at < shown->parts[part].first + shown->parts[part].triangles) break;
    /* A board's bare metal is drawn as a part of its own, after the board. */
    p = part < XB_LOGO_PARTS ? &shown->parts[part] : &shown->metal;
    assert(at >= p->first && at < p->first + p->triangles);
    /* Its corners' colors, unless it flashes: then one color from the context. */
    if (p->flash.r > 0 || p->flash.g > 0 || p->flash.b > 0)
        assert(selector == XGL_SURF_COLOR_CONTEXT && surface_color.rgb.r == p->flash.r &&
               surface_color.rgb.g == p->flash.g && surface_color.rgb.b == p->flash.b);
    else assert(selector == XGL_SURF_COLOR_VERTEX_ILLUM_DEP);
    /* With -glass a solid seen through shows its far side first: only its
     * faces turned from the eye, lit as seen from within, all of them, in
     * order, before any of its near side. */
    if (cull == XGL_CULL_FRONT) {
        assert(shown->glass && transp_method == XGL_TRANSP_BLENDED && lighting_flip == TRUE);
        assert(part >= 2 && part_triangles[part] == 0);
        for (i = 0; i < count; ++i)
            assert((const xb_logo_corner *)lists[i].pts.color_normal_f3d ==
                   shown->corners + (p->first + part_far[part] + i) * 3);
        part_far[part] += count;
        far_triangles += count;
        assert(part_far[part] <= (unsigned int)p->triangles);
        if (count > largest) largest = count;
        ++calls;
        return;
    }
    assert(lighting_flip == FALSE);
    if (shown->glass && transp_method == XGL_TRANSP_BLENDED)
        assert(part_far[part] == (unsigned int)p->triangles);
    for (i = 0; i < count; ++i) {
        assert(lists[i].pt_type == XGL_PT_COLOR_NORMAL_F3D && lists[i].num_pts == 3);
        first = (const xb_logo_corner *)lists[i].pts.color_normal_f3d;
        /* Each of the part's triangles once, in order, from the picture's own corners. */
        assert(first == shown->corners + (p->first + part_triangles[part] + i) * 3);
    }
    assert(part_triangles[part] + count <= (unsigned int)p->triangles);
    /* Placed, polished and blended as that part is; and when it was drawn. */
    if (!part_triangles[part]) part_drawn[part] = drawn++;
    else assert(part_drawn[part] == drawn - 1);
    part_triangles[part] += count;
    part_shine[part] = specular; part_power[part] = power; part_glow[part] = ambient;
    part_matte[part] = diffuse; part_sheen[part] = specular_color;
    memcpy(part_place[part], model, sizeof(model));
    part_method[part] = transp_method; part_cull[part] = cull; part_eq[part] = blend_eq;
    part_freeze[part] = freeze; part_transp[part] = front_transp;
    assert(front_transp == back_transp && draw_mode == XGL_BLEND_DRAW_ALL);
    triangles += count;
    if (count > largest) largest = count;
    ++calls;
}

static void draw(const xb_logo *logo, int fresh)
{
    int color_sets_at = color_sets;
    size_t said;
    int i;
    shown = logo;
    color_sets_before = -1;     /* taken at the picture's first triangles */
    calls = triangles = largest = shade_triangles = far_triangles = 0;
    drawn = 0;
    memset(part_triangles, 0, sizeof(part_triangles));
    memset(part_far, 0, sizeof(part_far));
    said = xb_backend_logo(logo, fresh);
    assert(fresh || color_sets == color_sets_at);
    assert(said && said == calls && triangles == (unsigned int)logo->triangles);
    assert(largest <= 256);
    for (i = 0; i < XB_LOGO_PARTS; ++i) {
        assert(part_triangles[i] == (unsigned int)logo->parts[i].triangles);
        assert(part_shine[i] == (double)logo->parts[i].shine && part_power[i] == (double)logo->parts[i].power);
        assert(part_glow[i] == (double)logo->parts[i].glow && part_matte[i] == (double)logo->parts[i].matte);
        assert(part_sheen[i].rgb.r == logo->parts[i].sheen.r && part_sheen[i].rgb.g == logo->parts[i].sheen.g &&
               part_sheen[i].rgb.b == logo->parts[i].sheen.b);
        assert(!memcmp(part_place[i], logo->parts[i].place, sizeof(model)));
    }
    /* A board's bare metal: all of it, straight after the board, placed as
     * it is and polished as metal. The logo has none. */
    assert(part_triangles[XB_LOGO_PARTS] == (unsigned int)logo->metal.triangles);
    if (logo->metal.triangles) {
        i = XB_LOGO_PARTS;
        assert(part_drawn[i] == part_drawn[1] + 1 && !memcmp(part_place[i], logo->parts[1].place, sizeof(model)));
        assert(part_shine[i] == (double)logo->metal.shine && part_power[i] == (double)logo->metal.power);
        assert(part_glow[i] == (double)logo->metal.glow && part_matte[i] == (double)logo->metal.matte);
        assert(part_sheen[i].rgb.r == logo->metal.sheen.r && part_sheen[i].rgb.b == logo->metal.sheen.b);
    }
    /* Every shadow there is was drawn, and every light is on again. */
    for (i = 0, said = 0; i < logo->shade_count; ++i) said += (size_t)logo->shades[i].triangles;
    assert(shade_triangles == said && switches_on == (light_num == 10 ? 6 : light_num));
    assert(selector == XGL_SURF_COLOR_VERTEX_ILLUM_DEP);
    /* Whatever was blended, XGL is left as it was: nothing blended or culled,
     * surfaces lit fully, with white highlights, and no normal turned. */
    assert(transp_method == XGL_TRANSP_NONE && blend_eq == XGL_BLEND_NONE && cull == XGL_CULL_OFF);
    assert(front_transp == 0 && back_transp == 0);
    assert(diffuse == 1 && lighting_flip == FALSE);
    assert(specular_color.rgb.r == 1 && specular_color.rgb.g == 1 && specular_color.rgb.b == 1);
    /* Far sides only with -glass, and then the whole of each solid seen through. */
    for (i = 2, said = 0; i < XB_LOGO_PARTS; ++i) said += (size_t)logo->parts[i].triangles;
    if (logo->glass && logo->clear > 0 && logo->clear < 1 && b.inquiry.transparency != XGL_INQ_NOT_SUPPORTED)
        assert(far_triangles == said);
    else assert(far_triangles == 0);
}

/* Every part drawn solid, in its own order. */
static void solid(void)
{
    int i;
    for (i = 0; i < XB_LOGO_PARTS; ++i)
        assert(part_drawn[i] == i && part_method[i] == XGL_TRANSP_NONE && part_cull[i] == XGL_CULL_OFF);
}

int main(void)
{
    static xb_logo logo;
    unsigned int before;
    int i, k;
    memset(&b, 0, sizeof(b));
    b.ctx = (Xgl_ctx)&context_token;
    b.model = (Xgl_trans)&model_token;
    b.view = (Xgl_trans)&view_token;
    b.inquiry.lighting = XGL_INQ_HARDWARE;
    b.inquiry.transparency = XGL_INQ_HARDWARE;
    assert(sizeof(Xgl_pt_color_normal_f3d) == sizeof(xb_logo_corner));
    logo_seed = 7;
    assert(xb_logo_build(&logo, 640, 480, 2));

    draw(&logo, 1);
    solid();
    assert(xb_backend_blends());
    assert(view_writes == 1 && !memcmp(view, logo.view, sizeof(view)));
    /* The room, the logo and four solids: each has its own place. */
    assert(model_writes == XB_LOGO_PARTS);
    assert(cull == XGL_CULL_OFF && diffuse == 1);
    assert(specular_color.rgb.r == 1 && specular_color.rgb.g == 1 && specular_color.rgb.b == 1);
    assert(components == (XGL_LIGHT_ENABLE_COMP_AMBIENT | XGL_LIGHT_ENABLE_COMP_DIFFUSE |
                          XGL_LIGHT_ENABLE_COMP_SPECULAR));
    /* One ambient light, one far light and a lamp in each solid. */
    assert(light_num == 6 && light_num_sets == 1 && switches_on == 6);
    assert(light_type[0] == XGL_LIGHT_AMBIENT && light_color[0].rgb.g == logo.ambient);
    assert(light_type[1] == XGL_LIGHT_DIRECTIONAL && light_heading.z == logo.daylight_heading.z);
    for (i = 2; i < XB_LOGO_PARTS; ++i) {
        assert(light_type[i] == XGL_LIGHT_POSITIONAL);
        assert(light_color[i].rgb.r == logo.parts[i].lamp.r && light_color[i].rgb.b == logo.parts[i].lamp.b);
        assert(fade[i][0] == (double)logo.fade[0] && fade[i][1] == (double)logo.fade[1]);
        assert(light_position[i].x == (double)logo.parts[i].lamp_at[0] &&
               light_position[i].y == (double)logo.parts[i].lamp_at[1] &&
               light_position[i].z == (double)logo.parts[i].lamp_at[2]);
    }

    /* The next picture, in motion: the lamps go with their solids, the parts
     * are placed again, and nothing that has not changed is set again. */
    xb_logo_move(&logo, 1.5);
    before = (unsigned int)state_sets;
    position_sets = 0;
    draw(&logo, 0);
    assert(view_writes == 1 && light_num_sets == 1 && (unsigned int)state_sets == before);
    assert(position_sets == 4 && model_writes == 2 * XB_LOGO_PARTS);
    for (i = 2; i < XB_LOGO_PARTS; ++i)
        for (k = 0; k < 1; ++k)
            assert(light_position[i].x == (double)logo.parts[i].lamp_at[0]);
    assert(light_position[2].x != (double)logo_start[0][0]);

    /* Solids seen through: the room and the logo first and solid, then the
     * four solids, the furthest first, each blended 75% opaque over what is
     * behind it, without writing depth, and only its faces toward the eye. */
    logo.clear = .25f;
    for (k = 0; k < 3; ++k) {
        xb_logo_move(&logo, 1.5 + 20 * k);
        before = model_writes;
        draw(&logo, 0);
        assert(model_writes == before + XB_LOGO_PARTS);
        assert(part_drawn[0] == 0 && part_drawn[1] == 1);
        for (i = 0; i < 2; ++i) assert(part_method[i] == XGL_TRANSP_NONE && part_cull[i] == XGL_CULL_OFF);
        for (i = 2; i < XB_LOGO_PARTS; ++i) {
            assert(part_drawn[i] >= 2 && part_method[i] == XGL_TRANSP_BLENDED && part_eq[i] == XGL_BLEND_ARBITRARY_BG);
            assert(part_transp[i] == .25 * (1.0 - logo.parts[i].flashing) && part_freeze[i] == FALSE && part_cull[i] == XGL_CULL_BACK);
            for (before = 2; before < XB_LOGO_PARTS; ++before)
                if (part_drawn[before] < part_drawn[i])
                    assert(logo.parts[before].place[3][2] >= logo.parts[i].place[3][2]);
        }
    }
    /* The logo is steel, with its own highlights, and less lit than painted. */
    assert(part_matte[1] < 1 && part_matte[0] == 1);
    assert(part_sheen[1].rgb.b > part_sheen[1].rgb.r && part_sheen[1].rgb.r < 1);
    for (i = 2; i < XB_LOGO_PARTS; ++i)
        assert(part_sheen[i].rgb.r == 1 && part_sheen[i].rgb.g == 1 && part_sheen[i].rgb.b == 1);
    /* Glass: each solid seen through shows its far side first, culling its
     * near faces and lit from within, then its near side as before, both
     * as much seen through as the caller says, 55% opaque with -glass.
     * Solid, or where nothing is seen through, there is no far side. */
    logo.glass = 1;
    logo.clear = .45f;
    for (k = 0; k < 2; ++k) {
        xb_logo_move(&logo, 31.5 + 9 * k);
        before = model_writes;
        draw(&logo, 0);
        assert(model_writes == before + XB_LOGO_PARTS);
        for (i = 2; i < XB_LOGO_PARTS; ++i) {
            assert(part_far[i] == (unsigned int)logo.parts[i].triangles && part_cull[i] == XGL_CULL_BACK &&
                   part_method[i] == XGL_TRANSP_BLENDED);
            assert(part_transp[i] == (double)logo.clear * (1.0 - logo.parts[i].flashing));
        }
    }
    logo.clear = 0;
    draw(&logo, 0);
    solid();
    logo.clear = .25f;
    logo.glass = 0;
    /* A device that cannot blend shows them solid, as does a picture that
     * asks for nothing to show through. */
    b.inquiry.transparency = XGL_INQ_NOT_SUPPORTED;
    assert(!xb_backend_blends());
    draw(&logo, 0);
    solid();
    b.inquiry.transparency = XGL_INQ_SOFTWARE;
    logo.clear = 0;
    draw(&logo, 0);
    solid();

    /* Shadows on the walls: with the solids solid, and seen through. */
    xb_logo_shadows(&logo);
    assert(logo.shade_count > 0 && logo.shade_count <= XB_LOGO_SHADES);
    draw(&logo, 0);
    assert(shade_triangles > 0 && light_num == 6);      /* no second lights were made: the lamps go off whole */
    solid();
    /* A picture begun with shadows gives each lamp a second light where it
     * is, half as bright as the lamp. */
    b.inquiry.transparency = XGL_INQ_HARDWARE;
    logo.clear = .25f;
    xb_logo_move(&logo, 75);
    xb_logo_shadows(&logo);
    assert(logo.lamp_shade == .5f);
    draw(&logo, 1);
    assert(shade_triangles > 0 && part_method[2] == XGL_TRANSP_BLENDED && light_num == 10);
    for (i = 2; i < 6; ++i) {
        assert(light_type[i + 4] == XGL_LIGHT_POSITIONAL);
        assert(light_color[i + 4].rgb.r == logo.parts[i].lamp.r * .5f && light_color[i + 4].rgb.g == logo.parts[i].lamp.g * .5f);
        assert(light_color[i].rgb.r == logo.parts[i].lamp.r && light_color[i].rgb.b == logo.parts[i].lamp.b);
        assert(light_position[i + 4].x == light_position[i].x && light_position[i + 4].z == light_position[i].z);
        assert(fade[i + 4][0] == fade[i][0] && fade[i + 4][1] == fade[i][1]);
    }
    xb_logo_move(&logo, 76);
    xb_logo_shadows(&logo);
    draw(&logo, 0);
    for (i = 2; i < 6; ++i)
        assert(light_position[i + 4].x == light_position[i].x && light_position[i + 4].y == light_position[i].y);
    /* A lamp that is brighter for a moment fades less with distance, and
     * its second light with it; no color is changed for it, and no other
     * lamp is touched. */
    for (i = 2; i < 6; ++i) logo.parts[i].bright = 1;
    draw(&logo, 0);
    logo.parts[2].bright = 1.5f;
    logo.parts[2].flash.r = .5f; logo.parts[2].flash.g = .8f; logo.parts[2].flash.b = 1;
    logo.parts[2].flashing = .5f;
    for (i = 3; i < 6; ++i) {
        logo.parts[i].flashing = 0;
        logo.parts[i].flash.r = logo.parts[i].flash.g = logo.parts[i].flash.b = 0;
    }
    draw(&logo, 0);
    /* Seen through, the one that flashes is seen through half as much, and
     * the others as they were. */
    assert(part_transp[2] == .125 && part_transp[3] == .25 && part_transp[5] == .25);
    assert(fade[2][0] == (double)logo.fade[0] / (double)1.5f && fade[2][1] == (double)logo.fade[1] / (double)1.5f);
    assert(fade[6][0] == fade[2][0] && fade[6][1] == fade[2][1]);
    assert(fade[3][0] == (double)logo.fade[0] && fade[7][1] == (double)logo.fade[1]);
    logo.parts[2].bright = 1;
    logo.parts[2].flash.r = logo.parts[2].flash.g = logo.parts[2].flash.b = 0;
    logo.parts[2].flashing = 0;
    draw(&logo, 0);
    assert(part_transp[2] == .25);
    assert(fade[2][0] == (double)logo.fade[0] && fade[6][1] == (double)logo.fade[1]);
    logo.clear = 0;
    /* Asked for no longer, none is drawn. */
    xb_logo_build(&logo, 640, 480, 2);
    assert(logo.shade_count == 0);
    draw(&logo, 1);
    assert(shade_triangles == 0);

    /* A board in the logo's place, moved: its bare metal drawn straight
     * after the rest of it, in the same place, shining more and more
     * broadly than the rest of it, which is painted. */
    xb_logo_card(XB_LOGO_GX);
    assert(xb_logo_build(&logo, 640, 480, 2) && logo.metal.triangles > 0);
    xb_logo_move(&logo, 2.5);
    before = model_writes;
    draw(&logo, 1);
    assert(model_writes == before + XB_LOGO_PARTS && part_drawn[XB_LOGO_PARTS] == 2);
    assert(part_shine[1] < part_shine[XB_LOGO_PARTS] && part_matte[1] == 1 && part_matte[XB_LOGO_PARTS] < 1);
    assert(part_power[XB_LOGO_PARTS] < part_power[1] && part_sheen[XB_LOGO_PARTS].rgb.r == 1);
    xb_logo_card(0);
    xb_logo_build(&logo, 640, 480, 2);

    /* A device that cannot light shows no picture and says why. */
    b.inquiry.lighting = XGL_INQ_NOT_SUPPORTED;
    before = calls;
    assert(!xb_backend_logo(&logo, 1) && calls == before);
    assert(xb_backend_failure() == XB_FAILURE_UNSUPPORTED && *xb_backend_error());
    puts("native opening-picture tests passed (mock XGL; nothing is lit or drawn)");
    return 0;
}
