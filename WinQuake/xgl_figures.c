/*
Copyright (C) 1996-1997 Id Software, Inc.

This program is free software; you can redistribute it and/or
modify it under the terms of the GNU General Public License
as published by the Free Software Foundation; either version 2
of the License, or (at your option) any later version.

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.

See the GNU General Public License for more details.

You should have received a copy of the GNU General Public License
along with this program; if not, write to the Free Software
Foundation, Inc., 59 Temple Place - Suite 330, Boston, MA  02111-1307, USA.

*/
/* xgl_figures.c -- closed figures in a wall texture.
 *
 * xgl_shapes.c includes this file, once in each of its two compilations,
 * and carves what is found here into a texture's division: see
 * XGL_ShapeFigureCarve there. By itself it is compiled only for its test.
 *
 * The straight cuts of xgl_shapes.c divide a texture into panels, bars and
 * grooves, and can only box in a star, a disc or an arrow. This looks for
 * such things the way contours are commonly found in pictures: the
 * texture's colors are gathered into a few classes; texels of one class
 * that touch are a region; a region of fit size that stands out from what
 * lies about it, in one color, is a figure; its outline is followed along
 * the edges of its texels and brought down to a polygon of few corners,
 * the corner that costs the outline least going first (Visvalingam and
 * Whyatt's way), with each side then laid along the edges it stands for;
 * and the polygon is divided into triangles. A figure that is its own
 * mirror image, left to right or top to bottom, gets an outline that is
 * so exactly: its corners go and are placed two by two. One that is nearly
 * so, as a sign whose shading the art laid on one side, is mended into the
 * figure it and its image make together. A disc is told by its outline's
 * keeping one distance from its middle and gets a regular polygon; a
 * figure with nothing cut into it gets its hull.
 *
 * The texture repeats, and regions are followed across its borders.
 *
 * What is kept is kept narrowly. A figure is alone of its color in the
 * texture, or is a disc; rock, vines and machinery have patches of every
 * color and size and give none. Drawn in its one color on the ground about
 * it, it must account for most of what its box of the texture shows. And a
 * figure whose sides are upright or level, or whose hull's are, or that
 * fills its box, is left out: straight cuts draw a tile, a bar, a panel or
 * an upright cross exactly, and should go on doing so.
 *
 * A window's panes are several regions of one color, none of them alone
 * of it, with thin bars between. A color that gave no figure and lies
 * mostly in regions of a figure's size is looked at once more with its
 * regions joined across gaps of up to four texels: what holds most of the
 * color then is a figure if it is a disc or fills its hull, and is drawn
 * as that, bars and all. See XGL_FigureJoin.
 *
 * On the 314 wall textures of the shareware maps this finds 34 figures in
 * 31: the discs and diamonds of lights and buttons, the stars of the
 * shootable switches, the runes, the arrow, the arched doorways; and,
 * joined, the two oval windows. It takes about half as long as the
 * examination for straight cuts does. */
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include "xgl_figures.h"

/* Largest texture examined, along either side. */
#define XGL_FIG_SIDE 256
#define XGL_FIG_TEXELS (XGL_FIG_SIDE * XGL_FIG_SIDE)
/* A region is worked on in a grid of its own, with this much room about
 * it for what lies two texels off. */
#define XGL_FIG_MARGIN 3
#define XGL_FIG_GRID (XGL_FIG_SIDE + 2 * XGL_FIG_MARGIN + 2)
#define XGL_FIG_CELLS (XGL_FIG_GRID * XGL_FIG_GRID)
/* Classes of color: fewer in a small texture, which has fewer colors. */
#define XGL_FIG_CLASSES 6
#define XGL_FIG_CLASSES_SMALL 5
#define XGL_FIG_ROUNDS 8
#define XGL_FIG_NONE 255
/* Along a side of this many texels and more the classes are smoothed, a
 * texel going with five of the nine about it: the art is dithered. A
 * smaller texture's lines are too thin for that. */
#define XGL_FIG_SMOOTH_SIDE 64
/* A figure has at least this share of the repeat and this many texels, at
 * most this share, and fills this much of its box, which is at least so
 * many texels each way. */
#define XGL_FIG_LEAST_SHARE .012f
#define XGL_FIG_LEAST 12
#define XGL_FIG_MOST_SHARE .5f
#define XGL_FIG_FILL .2f
#define XGL_FIG_NARROWEST 3
/* It stands out by this much, of 255, in some one of red, green and blue,
 * and its own texels spread about their mean by no more than this share of
 * that. */
#define XGL_FIG_STEP 35.0f
/* A figure's color is its own: this share of all the texture's texels of
 * its class lie in regions fit to be figures, and not scattered through
 * the texture or spread as its ground. Rock, grain and marbling have
 * patches of every size and fail this. */
#define XGL_FIG_OWN .6f
/* Regions fit to be figures that one texture may have. */
#define XGL_FIG_REGIONS 64
#define XGL_FIG_SPREAD .8f
/* A hole has this many texels and this share of its figure, or is filled. */
#define XGL_FIG_HOLE_LEAST 8
#define XGL_FIG_HOLE_SHARE .03f
#define XGL_FIG_GROUPS 250
/* Corners an outline may have before it is straightened. */
#define XGL_FIG_POINTS 4096
/* How far, in texels, a roughly straightened side may lie from the
 * outline: this share of the square root of the figure's texels, between a
 * least and a most; by how much that grows, how many times, for an outline
 * of too many corners; and the most corners, and corners of a hole, that
 * is brought to. */
#define XGL_FIG_NEAR 1.0f
#define XGL_FIG_NEAR_SHARE .1f
#define XGL_FIG_NEAR_LEAST .5f
#define XGL_FIG_NEAR_GROWS 1.5f
#define XGL_FIG_NEAR_TRIES 6
#define XGL_FIG_ROUGH 24
#define XGL_FIG_ROUGH_HOLE 8
/* The rough outline is the one drawn when it leaves less than the careful
 * one by this much, of the share XGL_FIG_LEFT is about. */
#define XGL_FIG_ROUGH_BETTER .03f
/* The outline a figure is drawn with is made with more care. A corner's
 * cost is what the outline loses with it gone: the texels of the triangle
 * it makes with the corners kept on either side of it, or, if that is
 * more, the square of how far it stands from the line between them, which
 * keeps a thin point that has little area. Corners go, the cheapest first,
 * while one costs less than this, times the nearness above; and after that
 * until few enough are left. A step of one texel costs half a texel. */
#define XGL_FIG_WORTH 4.0f
/* An outline that comes to few enough corners only by losing one that
 * costs more than this keeps its rough corners. */
#define XGL_FIG_WORTH_MOST 40.0f
/* A corner is put where the sides that meet in it cross, each side laid
 * through the edges of the outline it stands for, but no farther than this
 * from where the outline had it, either way; texels. Sides that cross at
 * less than this, as a sine, are too nearly one line to cross anywhere
 * useful. */
#define XGL_FIG_MOVE .5f
#define XGL_FIG_CROSS .1f
/* A figure is meant as its own mirror image, though the art's shading
 * left one half short of the other, when this share of the texels of the
 * figure and its image together belong to both, across a line within
 * this share of its box's width of the middle of the box, and so many
 * texels at least. Each half is then given what the other has. */
#define XGL_FIG_MIRROR .65f
#define XGL_FIG_MIRROR_OFF .125f
#define XGL_FIG_MIRROR_OFF_LEAST 3
/* A disc: nearly all the corners of its outline lie within this of one
 * distance from its middle, as a share of that distance and at least so
 * many texels; and it has this many texels, fewer being too few to tell a
 * disc from a cross. */
#define XGL_FIG_ROUND_SHARE .12f
#define XGL_FIG_ROUND_LEAST 1.0f
#define XGL_FIG_ROUND_MOST .85f
#define XGL_FIG_ROUND_AREA 20
/* A figure with nothing cut into it fills this much of its hull. */
#define XGL_FIG_CONVEX .93f
/* Left to the straight cuts: this much of its outline upright or level, or
 * this much of its hull's, or a figure that fills this much of its box:
 * tiles, panels, bars and what is cut out of them. Sides shorter than a
 * few texels are not counted, and a side of the outline is upright or level
 * that leaves that by no more than the straightening may have moved it; a
 * side of the hull, only if it is so exactly. */
#define XGL_FIG_AXIS .9f
#define XGL_FIG_AXIS_SIDE 2.5f
#define XGL_FIG_AXIS_OFF 1.0f
#define XGL_FIG_AXIS_EXACT .01f
#define XGL_FIG_AXIS_HULL .6f
#define XGL_FIG_BOXED .88f
/* A figure is alone of its color: it has this share of all the texture's
 * texels of its class. One of several is kept only if it is a disc, which
 * fills this much of a box about as wide as high. */
#define XGL_FIG_ALONE .8f
#define XGL_FIG_DISC_LEAST .6f
#define XGL_FIG_DISC_MOST .92f
/* A color that is in several regions, none of them alone, may still be one
 * figure: the panes of a window that its leading parts. Its texels are
 * joined across gaps of up to twice XGL_FIG_JOIN texels, in textures of
 * XGL_FIG_JOIN_SIDE texels a side and more; in a smaller one things that
 * far apart are different things. What is joined is a figure only if it
 * has the share of its color that a figure alone has and has nothing cut
 * into it: it fills XGL_FIG_JOIN_CONVEX of its hull, and is drawn as its
 * hull or as a disc. It must stand out as any figure must, lines and all:
 * what is more line than pane does not. Lights in a row and the pieces of
 * a thin broken ring join into nothing of the kind and stay as they were. */
#define XGL_FIG_JOIN 2
#define XGL_FIG_JOIN_SIDE 64
#define XGL_FIG_JOIN_CONVEX .85f
/* Drawn, a figure leaves at most this share of the difference between its
 * box of the texture and the ground about it; a disc that is one of
 * several, this. */
#define XGL_FIG_LEFT .75f
#define XGL_FIG_LEFT_ROUND .5f
#define XGL_FIG_PI 3.14159265358979323846

static struct {
    unsigned char label[XGL_FIG_TEXELS], seen[XGL_FIG_TEXELS];
    /* The texels of the region in hand, and where each lies counted on
     * from the first without wrapping. */
    int queue[XGL_FIG_TEXELS];
    short at[XGL_FIG_TEXELS][2], queue_at[XGL_FIG_TEXELS][2];
    /* The region's own grid. */
    unsigned char mask[XGL_FIG_CELLS], near1[XGL_FIG_CELLS], group[XGL_FIG_CELLS];
    int stack[XGL_FIG_CELLS];
    short point[XGL_FIG_POINTS][2];
    /* Of the outline in hand: whether each corner is kept, the kept
     * corners before and after it, and what it costs. */
    unsigned char keep[XGL_FIG_POINTS];
    int span[XGL_FIG_POINTS][2];
    float cost[XGL_FIG_POINTS];
    /* Where each kept corner stands, which is not where the outline had
     * it once it has been joined with its image on the line they are
     * mirrored in (`on` says which lines it lies on); and the corners of
     * the outline at which the side that comes to it ends and the side
     * that leaves it begins. */
    float place[XGL_FIG_POINTS][2];
    int side[XGL_FIG_POINTS][2];
    unsigned char on[XGL_FIG_POINTS];
    const unsigned char *texels, *palette;
    int width, height;
} xgl_fig;

static int XGL_FigureWrap (int value, int size)
{
    if ((unsigned)value < (unsigned)size) return value;
    value %= size;
    return value < 0 ? value + size : value;
}

/* Gathers the texture's colors into at most `classes` classes: the classes
 * begin at the commonest color and then at whichever color lies farthest,
 * weighed by its texels, from those begun, and each color goes to the
 * class whose mean it is nearest, a few times over. */
static void XGL_FigureClasses (int texels, int classes, unsigned char *class_of)
{
    static int count[256];
    double centre[XGL_FIG_CLASSES][3], sum[XGL_FIG_CLASSES][3], weight[XGL_FIG_CLASSES];
    double distance, best, least[256], d;
    const unsigned char *color;
    int i, k, c, round, made, pick;
    memset(count, 0, sizeof(count));
    for (i = 0; i < texels; ++i) ++count[xgl_fig.texels[i]];
    pick = 0;
    for (i = 1; i < 256; ++i) if (count[i] > count[pick]) pick = i;
    for (i = 0; i < 256; ++i) least[i] = 1e30;
    made = 0;
    while (made < classes) {
        color = xgl_fig.palette + 3 * pick;
        for (c = 0; c < 3; ++c) centre[made][c] = color[c];
        ++made;
        best = 0; pick = -1;
        for (i = 0; i < 256; ++i) {
            if (!count[i]) continue;
            color = xgl_fig.palette + 3 * i;
            distance = 0;
            for (c = 0; c < 3; ++c) { d = color[c] - centre[made - 1][c]; distance += d * d; }
            if (distance < least[i]) least[i] = distance;
            if (least[i] * count[i] > best) { best = least[i] * count[i]; pick = i; }
        }
        if (pick < 0) break;
    }
    for (round = 0; round < XGL_FIG_ROUNDS; ++round) {
        memset(sum, 0, sizeof(sum)); memset(weight, 0, sizeof(weight));
        for (i = 0; i < 256; ++i) {
            if (!count[i]) continue;
            color = xgl_fig.palette + 3 * i;
            best = 1e30; pick = 0;
            for (k = 0; k < made; ++k) {
                distance = 0;
                for (c = 0; c < 3; ++c) { d = color[c] - centre[k][c]; distance += d * d; }
                if (distance < best) { best = distance; pick = k; }
            }
            class_of[i] = (unsigned char)pick;
            for (c = 0; c < 3; ++c) sum[pick][c] += (double)color[c] * count[i];
            weight[pick] += count[i];
        }
        for (k = 0; k < made; ++k)
            if (weight[k] > 0) for (c = 0; c < 3; ++c) centre[k][c] = sum[k][c] / weight[k];
    }
}

/* Every texel's class; smoothed, where asked, so that a texel has a class
 * only if five of the nine texels about it have that class. */
static void XGL_FigureLabels (const unsigned char *class_of, int smooth)
{
    const unsigned char *up, *mid, *down;
    unsigned char *raw;
    int x, y, k, w, h, votes[XGL_FIG_CLASSES], own, left, right, same;
    w = xgl_fig.width; h = xgl_fig.height;
    if (!smooth) {
        for (k = 0; k < w * h; ++k) xgl_fig.label[k] = class_of[xgl_fig.texels[k]];
        return;
    }
    /* Each texel takes the class that five of the nine about it have,
     * itself among them, or none. */
    raw = xgl_fig.seen;
    for (k = 0; k < w * h; ++k) raw[k] = class_of[xgl_fig.texels[k]];
    for (y = 0; y < h; ++y) {
        up = raw + (y ? y - 1 : h - 1) * w; mid = raw + y * w; down = raw + (y + 1 < h ? y + 1 : 0) * w;
        for (x = 0; x < w; ++x) {
            left = x ? x - 1 : w - 1; right = x + 1 < w ? x + 1 : 0;
            own = mid[x];
            same = 1 + (up[left] == own) + (up[x] == own) + (up[right] == own) + (mid[left] == own) + (mid[right] == own) +
                   (down[left] == own) + (down[x] == own) + (down[right] == own);
            if (same < 5) {
                memset(votes, 0, sizeof(votes));
                ++votes[up[left]]; ++votes[up[x]]; ++votes[up[right]]; ++votes[mid[left]]; ++votes[mid[right]];
                ++votes[down[left]]; ++votes[down[x]]; ++votes[down[right]];
                own = XGL_FIG_NONE;
                for (k = 0; k < XGL_FIG_CLASSES; ++k) if (votes[k] >= 5) own = k;
            }
            xgl_fig.label[y * w + x] = (unsigned char)own;
        }
    }
}

/* The region of one class that the texel at x, y belongs to, by the
 * classes in `labels`, into the queue from `first`: returns its texels, or 0 for a region that runs
 * right round the repeat and meets itself, which is ground and no figure.
 * box is its extent, counted on from the first texel without wrapping. */
static int XGL_FigureRegion (const unsigned char *labels, int x, int y, int first, int *box)
{
    static const int step[4][2] = {{1, 0}, {0, 1}, {-1, 0}, {0, -1}};
    int w, h, head, tail, k, index, next, ux, uy, wraps, label;
    w = xgl_fig.width; h = xgl_fig.height;
    index = y * w + x;
    label = labels[index];
    head = tail = first; wraps = 0;
    xgl_fig.seen[index] = 1;
    xgl_fig.at[index][0] = (short)x; xgl_fig.at[index][1] = (short)y;
    xgl_fig.queue[tail++] = index;
    box[0] = box[2] = x; box[1] = box[3] = y;
    while (head < tail) {
        index = xgl_fig.queue[head];
        ux = xgl_fig.at[index][0]; uy = xgl_fig.at[index][1];
        xgl_fig.queue_at[head][0] = (short)ux; xgl_fig.queue_at[head][1] = (short)uy;
        ++head;
        if (ux < box[0]) box[0] = ux;
        if (ux > box[2]) box[2] = ux;
        if (uy < box[1]) box[1] = uy;
        if (uy > box[3]) box[3] = uy;
        for (k = 0; k < 4; ++k) {
            next = XGL_FigureWrap(uy + step[k][1], h) * w + XGL_FigureWrap(ux + step[k][0], w);
            if (labels[next] != label) continue;
            if (xgl_fig.seen[next]) {
                if (xgl_fig.at[next][0] != ux + step[k][0] || xgl_fig.at[next][1] != uy + step[k][1]) wraps = 1;
                continue;
            }
            xgl_fig.seen[next] = 1;
            xgl_fig.at[next][0] = (short)(ux + step[k][0]); xgl_fig.at[next][1] = (short)(uy + step[k][1]);
            xgl_fig.queue[tail++] = next;
        }
    }
    return wraps ? 0 : tail - first;
}

/* Follows the outline of the cells of `grid` that hold `value`, from the
 * top left corner of the leftmost of the topmost of them, which is at
 * x, y, keeping them on the right hand; its corners, in the grid's cells,
 * go into xgl_fig.point. Cells that touch only corner to corner are not
 * joined. Returns the corners, or 0 when there are too many. */
static int XGL_FigureTrace (const unsigned char *grid, int value, int x, int y)
{
    static const int move[4][2] = {{1, 0}, {0, 1}, {-1, 0}, {0, -1}};
    /* The cells ahead of a corner on the right and on the left, for each
     * heading: east, south, west, north. */
    static const int right[4][2] = {{0, 0}, {-1, 0}, {-1, -1}, {0, -1}};
    static const int left[4][2] = {{0, -1}, {0, 0}, {-1, 0}, {-1, -1}};
    int vx, vy, heading, turned, count, guard;
    vx = x; vy = y; heading = 3; count = 0;
    for (guard = 0; guard < 4 * XGL_FIG_CELLS; ++guard) {
        if (grid[(vy + right[heading][1]) * XGL_FIG_GRID + vx + right[heading][0]] != value) turned = (heading + 1) & 3;
        else if (grid[(vy + left[heading][1]) * XGL_FIG_GRID + vx + left[heading][0]] == value) turned = (heading + 3) & 3;
        else turned = heading;
        if (turned != heading) {
            if (count == XGL_FIG_POINTS) return 0;
            xgl_fig.point[count][0] = (short)vx; xgl_fig.point[count][1] = (short)vy;
            ++count;
            heading = turned;
        }
        vx += move[heading][0]; vy += move[heading][1];
        if (vx == x && vy == y) return count;
    }
    return 0;
}

/* Marks, between the kept corners a and b of the outline in hand, the
 * corner farthest from the straight line through them, if it is farther
 * than `near`, and so on for each part: Douglas and Peucker. */
static void XGL_FigureStraighten (int a, int b, int count, float near)
{
    float ax, ay, dx, dy, length, distance, far;
    int top, i, pick, from, to;
    top = 0;
    xgl_fig.span[top][0] = a; xgl_fig.span[top][1] = b; ++top;
    while (top) {
        --top;
        from = xgl_fig.span[top][0]; to = xgl_fig.span[top][1];
        ax = xgl_fig.point[from % count][0]; ay = xgl_fig.point[from % count][1];
        dx = xgl_fig.point[to % count][0] - ax; dy = xgl_fig.point[to % count][1] - ay;
        length = (float)sqrt(dx * dx + dy * dy);
        far = near; pick = -1;
        for (i = from + 1; i < to; ++i) {
            if (length > 0)
                distance = (float)fabs((xgl_fig.point[i % count][0] - ax) * dy - (xgl_fig.point[i % count][1] - ay) * dx) / length;
            else
                distance = (float)sqrt((xgl_fig.point[i % count][0] - ax) * (xgl_fig.point[i % count][0] - ax) +
                                       (xgl_fig.point[i % count][1] - ay) * (xgl_fig.point[i % count][1] - ay));
            if (distance > far) { far = distance; pick = i; }
        }
        if (pick < 0) continue;
        xgl_fig.keep[pick % count] = 1;
        if (top + 2 > XGL_FIG_POINTS) continue;
        xgl_fig.span[top][0] = from; xgl_fig.span[top][1] = pick; ++top;
        xgl_fig.span[top][0] = pick; xgl_fig.span[top][1] = to; ++top;
    }
}

/* The outline in xgl_fig.point, of `count` corners, straightened roughly
 * into at most `most` corners: returns how many, or 0 when it will not
 * come to so few with sides near it. This is what tells whether a region
 * is a figure at all, and what a figure keeps if XGL_FigureOutline gives
 * it nothing better. */
static int XGL_FigureRough (int count, int most, float near, float (*corner)[2])
{
    float dx, dy, distance, far;
    int i, other, kept, attempt;
    if (count < 3) return 0;
    /* The outline is closed: it is halved at its first corner and the one
     * farthest from that. */
    far = -1; other = 0;
    for (i = 1; i < count; ++i) {
        dx = (float)(xgl_fig.point[i][0] - xgl_fig.point[0][0]); dy = (float)(xgl_fig.point[i][1] - xgl_fig.point[0][1]);
        distance = dx * dx + dy * dy;
        if (distance > far) { far = distance; other = i; }
    }
    for (attempt = 0; attempt < XGL_FIG_NEAR_TRIES; ++attempt) {
        memset(xgl_fig.keep, 0, (size_t)count);
        xgl_fig.keep[0] = xgl_fig.keep[other] = 1;
        XGL_FigureStraighten(0, other, count, near);
        XGL_FigureStraighten(other, count, count, near);
        kept = 0;
        for (i = 0; i < count; ++i) kept += xgl_fig.keep[i];
        if (kept <= most) break;
        near *= XGL_FIG_NEAR_GROWS;
    }
    if (kept > most || kept < 3) return 0;
    kept = 0;
    for (i = 0; i < count; ++i)
        if (xgl_fig.keep[i]) {
            corner[kept][0] = xgl_fig.point[i][0]; corner[kept][1] = xgl_fig.point[i][1];
            ++kept;
        }
    return kept;
}

/* What the outline in hand loses with corner i gone. */
static float XGL_FigureCost (int i)
{
    float bx, by, cross, base, area, far;
    int a, b;
    a = xgl_fig.span[i][0]; b = xgl_fig.span[i][1];
    bx = xgl_fig.place[b][0] - xgl_fig.place[a][0]; by = xgl_fig.place[b][1] - xgl_fig.place[a][1];
    base = bx * bx + by * by;
    if (!(base > 0)) {
        /* Out and back by one way: all its length stands out. */
        bx = xgl_fig.place[i][0] - xgl_fig.place[a][0]; by = xgl_fig.place[i][1] - xgl_fig.place[a][1];
        return bx * bx + by * by;
    }
    cross = (xgl_fig.place[i][0] - xgl_fig.place[a][0]) * by - (xgl_fig.place[i][1] - xgl_fig.place[a][1]) * bx;
    if (cross < 0) cross = -cross;
    area = .5f * cross; far = cross * cross / base;
    return area > far ? area : far;
}

/* The outline in hand, of `count` corners, is its own mirror image across
 * the upright line (axis 0) or the level one (axis 1) at half of `twice`
 * when corner i is the image of corner c - i, for one c and every i: an
 * image goes round the other way. Returns that c, or -1. */
static int XGL_FigureMirror (int count, int axis, int twice)
{
    int c, i, j;
    for (c = 0; c < count; ++c) {
        for (i = 0; i < count; ++i) {
            j = c - i; if (j < 0) j += count;
            if (xgl_fig.point[j][axis] != twice - xgl_fig.point[i][axis] ||
                xgl_fig.point[j][!axis] != xgl_fig.point[i][!axis]) break;
        }
        if (i == count) return c;
    }
    return -1;
}

/* The line that lies nearest the edges of the outline in hand from corner
 * `from` on to corner `to`, as a place on it and its direction. */
static void XGL_FigureSide (int from, int to, int count, double *line)
{
    double length, total, sx, sy, sxx, syy, sxy, px, py, qx, qy, angle;
    int i, j;
    j = from + 1 < count ? from + 1 : 0;
    line[0] = xgl_fig.point[from][0]; line[1] = xgl_fig.point[from][1];
    if (j == to) {
        /* One edge of the outline: the side is that edge exactly. */
        line[2] = xgl_fig.point[to][0] != xgl_fig.point[from][0];
        line[3] = xgl_fig.point[to][1] != xgl_fig.point[from][1];
        return;
    }
    total = sx = sy = sxx = syy = sxy = 0;
    for (i = from; i != to; i = j) {
        j = i + 1 < count ? i + 1 : 0;
        /* Measured from the side's first corner, to keep the sums small. */
        px = xgl_fig.point[i][0] - line[0]; py = xgl_fig.point[i][1] - line[1];
        qx = xgl_fig.point[j][0] - line[0]; qy = xgl_fig.point[j][1] - line[1];
        length = fabs(qx - px) + fabs(qy - py);
        total += length;
        sx += length * (px + qx) / 2; sy += length * (py + qy) / 2;
        sxx += length * (px * px + px * qx + qx * qx) / 3;
        syy += length * (py * py + py * qy + qy * qy) / 3;
        sxy += length * (2 * px * py + 2 * qx * qy + px * qy + qx * py) / 6;
    }
    sx /= total; sy /= total;
    sxx = sxx / total - sx * sx; syy = syy / total - sy * sy; sxy = sxy / total - sx * sy;
    angle = .5 * atan2(2 * sxy, sxx - syy);
    line[0] += sx; line[1] += sy;
    line[2] = cos(angle); line[3] = sin(angle);
}

/* The outline in xgl_fig.point, of `count` corners, brought down to at
 * most `most`: returns how many, or 0 when it will not come to so few.
 * `worth` is the cost under which a corner goes in any case. `middle` is
 * twice the middle of the figure's box, across and down, and `mirror`
 * says, for each of those, whether the figure is its own image across it,
 * and comes back saying whether this outline is: the corners of such an
 * outline go and are placed together with their images, so that what is
 * left is its own image too. A corner next to its own image does not go
 * with it, which would take off the point the two make between them: the
 * two become one corner on the line they are mirrored in. */
static int XGL_FigureOutline (int count, int most, float worth, const int *middle, int *mirror, float (*corner)[2])
{
    double before[4], after[4], cross, t, x, y, low, high;
    float key, pick_key;
    int turn[2], member[4], members, i, j, k, a, b, alive, pick, axis, kept, gone;
    if (count < 3) return 0;
    for (axis = 0; axis < 2; ++axis) {
        turn[axis] = mirror[axis] ? XGL_FigureMirror(count, axis, middle[axis]) : -1;
        mirror[axis] = turn[axis] >= 0;
    }
    for (i = 0; i < count; ++i) {
        xgl_fig.span[i][0] = i ? i - 1 : count - 1; xgl_fig.span[i][1] = i + 1 < count ? i + 1 : 0;
        xgl_fig.keep[i] = 1; xgl_fig.on[i] = 0;
        xgl_fig.side[i][0] = xgl_fig.side[i][1] = i;
        xgl_fig.place[i][0] = xgl_fig.point[i][0]; xgl_fig.place[i][1] = xgl_fig.point[i][1];
    }
    for (i = 0; i < count; ++i) xgl_fig.cost[i] = XGL_FigureCost(i);
    alive = count;
    for (;;) {
        /* The cheapest; of several, the one nearest the middle, which is
         * the same one in a figure and in its image. */
        pick = -1; pick_key = 0;
        for (i = 0; i < count; ++i) {
            if (!xgl_fig.keep[i] || (pick >= 0 && xgl_fig.cost[i] > xgl_fig.cost[pick])) continue;
            x = 2 * xgl_fig.place[i][0] - middle[0]; y = 2 * xgl_fig.place[i][1] - middle[1];
            key = (float)(x * x + y * y);
            if (pick >= 0 && xgl_fig.cost[i] == xgl_fig.cost[pick] && key >= pick_key) continue;
            pick = i; pick_key = key;
        }
        if (alive <= most && xgl_fig.cost[pick] >= worth) break;
        if (alive > most && xgl_fig.cost[pick] > XGL_FIG_WORTH_MOST) return 0;
        /* It and its images. */
        members = 0; member[members++] = pick;
        for (k = 0; k < 3; ++k) {
            if (k < 2 ? turn[k] < 0 : turn[0] < 0 || turn[1] < 0) continue;
            j = k < 2 ? turn[k] - pick : turn[0] - turn[1] + pick;
            j %= count; if (j < 0) j += count;
            for (i = 0; i < members; ++i) if (member[i] == j) break;
            if (i == members && xgl_fig.keep[j]) member[members++] = j;
        }
        if (alive - members < 3) {
            if (alive > most) return 0;
            break;
        }
        for (k = 0; k < members; ++k) {
            i = member[k];
            if (!xgl_fig.keep[i]) continue;
            a = xgl_fig.span[i][0]; b = xgl_fig.span[i][1];
            gone = i;
            for (axis = 0; axis < 2; ++axis) {
                if (turn[axis] < 0 || xgl_fig.on[i] & 1 << axis) continue;
                j = (turn[axis] - i) % count; if (j < 0) j += count;
                if (j != a && j != b) continue;
                /* Its image is next to it: the two become one, on the line. */
                gone = j;
                xgl_fig.place[i][axis] = .5f * middle[axis]; xgl_fig.on[i] |= (unsigned char)(1 << axis);
                xgl_fig.on[i] |= xgl_fig.on[j];
                if (xgl_fig.on[j] & 1 << !axis) xgl_fig.place[i][!axis] = xgl_fig.place[j][!axis];
                if (j == b) xgl_fig.side[i][1] = xgl_fig.side[j][1]; else xgl_fig.side[i][0] = xgl_fig.side[j][0];
                break;
            }
            a = xgl_fig.span[gone][0]; b = xgl_fig.span[gone][1];
            xgl_fig.keep[gone] = 0;
            xgl_fig.span[a][1] = b; xgl_fig.span[b][0] = a;
            xgl_fig.cost[a] = XGL_FigureCost(a); xgl_fig.cost[b] = XGL_FigureCost(b);
            if (gone != i) xgl_fig.cost[i] = XGL_FigureCost(i);
            --alive;
        }
    }
    /* Each corner kept goes where its two sides cross. */
    kept = 0;
    for (i = 0; i < count; ++i) {
        if (!xgl_fig.keep[i]) continue;
        a = xgl_fig.span[i][0]; b = xgl_fig.span[i][1];
        x = xgl_fig.place[i][0]; y = xgl_fig.place[i][1];
        if (xgl_fig.side[a][1] != xgl_fig.side[i][0] && xgl_fig.side[i][1] != xgl_fig.side[b][0]) {
            XGL_FigureSide(xgl_fig.side[a][1], xgl_fig.side[i][0], count, before);
            XGL_FigureSide(xgl_fig.side[i][1], xgl_fig.side[b][0], count, after);
            cross = before[2] * after[3] - before[3] * after[2];
            if (fabs(cross) >= XGL_FIG_CROSS) {
                t = ((after[0] - before[0]) * after[3] - (after[1] - before[1]) * after[2]) / cross;
                x = before[0] + t * before[2]; y = before[1] + t * before[3];
            }
        }
        for (axis = 0; axis < 2; ++axis) {
            double *value = axis ? &y : &x;
            low = xgl_fig.place[i][axis] - XGL_FIG_MOVE; high = xgl_fig.place[i][axis] + XGL_FIG_MOVE;
            /* And stays on the line it is mirrored in, or on its own side
             * of it. */
            if (xgl_fig.on[i] & 1 << axis) low = high = xgl_fig.place[i][axis];
            else if (turn[axis] >= 0) {
                if (2 * xgl_fig.place[i][axis] > middle[axis]) { if (low < .5 * middle[axis]) low = .5 * middle[axis]; }
                else if (high > .5 * middle[axis]) high = .5 * middle[axis];
            }
            if (*value < low) *value = low;
            if (*value > high) *value = high;
        }
        corner[kept][0] = (float)x; corner[kept][1] = (float)y;
        ++kept;
    }
    /* Where each lies among the corners kept; and the image of a corner
     * is that corner's place mirrored, exactly. */
    for (i = 0, k = 0; i < count; ++i) if (xgl_fig.keep[i]) xgl_fig.span[i][0] = k++;
    for (i = 0; i < count; ++i) {
        if (!xgl_fig.keep[i]) continue;
        for (k = 0; k < 3; ++k) {
            if (k < 2 ? turn[k] < 0 : turn[0] < 0 || turn[1] < 0) continue;
            j = k < 2 ? turn[k] - i : turn[0] - turn[1] + i;
            j %= count; if (j < 0) j += count;
            if (j <= i || !xgl_fig.keep[j]) continue;
            a = xgl_fig.span[i][0]; b = xgl_fig.span[j][0];
            corner[b][0] = k != 1 ? (float)middle[0] - corner[a][0] : corner[a][0];
            corner[b][1] = k != 0 ? (float)middle[1] - corner[a][1] : corner[a][1];
        }
    }
    /* Corners brought to one place are one corner. */
    for (i = 0, k = 0; i < kept; ++i) {
        j = k ? k - 1 : -1;
        if (j >= 0 && fabs(corner[i][0] - corner[j][0]) < 1e-3f && fabs(corner[i][1] - corner[j][1]) < 1e-3f) continue;
        if (k != i) { corner[k][0] = corner[i][0]; corner[k][1] = corner[i][1]; }
        ++k;
    }
    if (k > 1 && fabs(corner[0][0] - corner[k - 1][0]) < 1e-3f && fabs(corner[0][1] - corner[k - 1][1]) < 1e-3f) --k;
    return k >= 3 ? k : 0;
}

/* Twice the area of a polygon, more than nothing for one that goes round
 * as outlines are followed here. */
static float XGL_FigureArea2 (float (*corner)[2], int count)
{
    float area;
    int i, j;
    area = 0;
    for (i = 0; i < count; ++i) {
        j = i + 1 < count ? i + 1 : 0;
        area += corner[i][0] * corner[j][1] - corner[j][0] * corner[i][1];
    }
    return area;
}

/* Turns a polygon to go round as outlines are followed here. */
static void XGL_FigureForward (float (*corner)[2], int count)
{
    float swap[2];
    int i;
    if (XGL_FigureArea2(corner, count) >= 0) return;
    for (i = 0; i < count / 2; ++i) {
        memcpy(swap, corner[i], sizeof(swap)); memcpy(corner[i], corner[count - 1 - i], sizeof(swap));
        memcpy(corner[count - 1 - i], swap, sizeof(swap));
    }
}

static float XGL_FigureTurn (const float *a, const float *b, const float *c)
{
    return (b[0] - a[0]) * (c[1] - a[1]) - (b[1] - a[1]) * (c[0] - a[0]);
}

/* The hull of a polygon's corners, round the same way, in place: returns
 * its corners. */
static int XGL_FigureHull (float (*corner)[2], int count)
{
    float sorted[XGL_FIGURE_OUTLINE][2], hull[2 * XGL_FIGURE_OUTLINE][2], swap[2];
    int i, j, k, lower;
    memcpy(sorted, corner, (size_t)count * sizeof(sorted[0]));
    for (i = 1; i < count; ++i)
        for (j = i; j > 0 && (sorted[j][0] < sorted[j - 1][0] ||
                              (sorted[j][0] == sorted[j - 1][0] && sorted[j][1] < sorted[j - 1][1])); --j) {
            memcpy(swap, sorted[j], sizeof(swap)); memcpy(sorted[j], sorted[j - 1], sizeof(swap));
            memcpy(sorted[j - 1], swap, sizeof(swap));
        }
    k = 0;
    for (i = 0; i < count; ++i) {
        while (k >= 2 && XGL_FigureTurn(hull[k - 2], hull[k - 1], sorted[i]) <= 0) --k;
        memcpy(hull[k++], sorted[i], sizeof(swap));
    }
    lower = k + 1;
    for (i = count - 2; i >= 0; --i) {
        while (k >= lower && XGL_FigureTurn(hull[k - 2], hull[k - 1], sorted[i]) <= 0) --k;
        memcpy(hull[k++], sorted[i], sizeof(swap));
    }
    --k;
    if (k < 3) return 0;
    memcpy(corner, hull, (size_t)k * sizeof(swap));
    return k;
}

/* Whether the straight line from corner a to corner b crosses a side of
 * the ring of `count` corners numbered in `ring`. Sides that end at either
 * corner do not count. */
static int XGL_FigureCrosses (const xgl_figure_t *figure, int a, int b, const unsigned char *ring, int count)
{
    const float *p, *q, *s, *t;
    float d1, d2, d3, d4;
    int i, j;
    p = figure->corner[a]; q = figure->corner[b];
    for (i = 0; i < count; ++i) {
        j = i + 1 < count ? i + 1 : 0;
        if (ring[i] == a || ring[i] == b || ring[j] == a || ring[j] == b) continue;
        s = figure->corner[ring[i]]; t = figure->corner[ring[j]];
        d1 = XGL_FigureTurn(p, q, s); d2 = XGL_FigureTurn(p, q, t);
        d3 = XGL_FigureTurn(s, t, p); d4 = XGL_FigureTurn(s, t, q);
        if (((d1 >= 0 && d2 <= 0) || (d1 <= 0 && d2 >= 0)) && ((d3 >= 0 && d4 <= 0) || (d3 <= 0 && d4 >= 0))) return 1;
    }
    return 0;
}

/* Divides the figure into triangles: each hole is joined to the outline
 * by the shortest line that crosses nothing, and ears are cut from the
 * ring that makes until three corners are left. Returns nothing when that
 * cannot be done or does not come to the figure's area. */
static int XGL_FigureTriangles (xgl_figure_t *figure)
{
    unsigned char ring[XGL_FIGURE_CORNERS + 2 * XGL_FIGURE_HOLES + 2], hole_ring[XGL_FIGURE_HOLES][XGL_FIGURE_HOLE];
    unsigned char joined[XGL_FIGURE_CORNERS + 2 * XGL_FIGURE_HOLES + 2];
    const float *a, *b, *c, *p;
    float distance, best, dx, dy, area, wanted, turn;
    int count, i, j, k, h, first, at, to, ok, found, prev, next, done[XGL_FIGURE_HOLES], left, pick;
    count = figure->outline;
    for (i = 0; i < count; ++i) ring[i] = (unsigned char)i;
    wanted = XGL_FigureArea2(figure->corner, figure->outline);
    first = figure->outline;
    for (h = 0; h < figure->holes; ++h) {
        /* Holes go round the other way. */
        for (i = 0; i < figure->hole[h]; ++i) hole_ring[h][i] = (unsigned char)(first + figure->hole[h] - 1 - i);
        wanted -= XGL_FigureArea2(figure->corner + first, figure->hole[h]);
        first += figure->hole[h];
        done[h] = 0;
    }
    for (left = figure->holes; left > 0; --left) {
        best = 1e30f; at = to = pick = -1;
        for (h = 0; h < figure->holes; ++h) {
            if (done[h]) continue;
            for (i = 0; i < figure->hole[h]; ++i)
                for (j = 0; j < count; ++j) {
                    dx = figure->corner[hole_ring[h][i]][0] - figure->corner[ring[j]][0];
                    dy = figure->corner[hole_ring[h][i]][1] - figure->corner[ring[j]][1];
                    distance = dx * dx + dy * dy;
                    if (distance >= best) continue;
                    if (XGL_FigureCrosses(figure, hole_ring[h][i], ring[j], ring, count)) continue;
                    ok = 1;
                    for (k = 0; k < figure->holes && ok; ++k)
                        if (!done[k] && XGL_FigureCrosses(figure, hole_ring[h][i], ring[j], hole_ring[k], figure->hole[k])) ok = 0;
                    if (!ok) continue;
                    best = distance; at = i; to = j; pick = h;
                }
        }
        if (pick < 0) return 0;
        /* The ring up to the corner joined, round the hole and back. */
        k = 0;
        for (j = 0; j <= to; ++j) joined[k++] = ring[j];
        for (i = 0; i <= figure->hole[pick]; ++i) joined[k++] = hole_ring[pick][(at + i) % figure->hole[pick]];
        for (j = to; j < count; ++j) joined[k++] = ring[j];
        count = k;
        memcpy(ring, joined, (size_t)count);
        done[pick] = 1;
    }
    figure->triangles = 0; area = 0;
    while (count >= 3) {
        found = 0;
        for (i = 0; i < count && !found; ++i) {
            prev = ring[(i + count - 1) % count]; next = ring[(i + 1) % count];
            a = figure->corner[prev]; b = figure->corner[ring[i]]; c = figure->corner[next];
            turn = XGL_FigureTurn(a, b, c);
            if (turn <= 1e-4f) continue;
            ok = 1;
            for (j = 0; j < count && ok; ++j) {
                p = figure->corner[ring[j]];
                if ((p[0] == a[0] && p[1] == a[1]) || (p[0] == b[0] && p[1] == b[1]) || (p[0] == c[0] && p[1] == c[1])) continue;
                if (XGL_FigureTurn(a, b, p) > -1e-4f && XGL_FigureTurn(b, c, p) > -1e-4f && XGL_FigureTurn(c, a, p) > -1e-4f) ok = 0;
            }
            if (!ok) continue;
            if (figure->triangles == XGL_FIGURE_TRIANGLES) return 0;
            figure->triangle[figure->triangles][0] = (unsigned char)prev;
            figure->triangle[figure->triangles][1] = ring[i];
            figure->triangle[figure->triangles][2] = (unsigned char)next;
            ++figure->triangles;
            area += turn;
            found = 1;
            for (j = i; j + 1 < count; ++j) ring[j] = ring[j + 1];
            --count;
        }
        if (found) continue;
        /* A corner on the straight line between its neighbors has no ear
         * and no area: it goes. */
        for (i = 0; i < count && !found; ++i) {
            prev = ring[(i + count - 1) % count]; next = ring[(i + 1) % count];
            turn = XGL_FigureTurn(figure->corner[prev], figure->corner[ring[i]], figure->corner[next]);
            if (turn > 1e-4f || turn < -1e-4f) continue;
            for (j = i; j + 1 < count; ++j) ring[j] = ring[j + 1];
            --count; found = 1;
        }
        if (!found) return 0;
    }
    return figure->triangles > 0 && fabs(area - wanted) <= .02f * wanted + 1;
}

/* The share of a polygon's outline that is upright or level. */
static void XGL_FigureAxes (float (*corner)[2], int count, float off, float *straight, float *whole)
{
    float dx, dy, length;
    int i, j;
    for (i = 0; i < count; ++i) {
        j = i + 1 < count ? i + 1 : 0;
        dx = (float)fabs(corner[j][0] - corner[i][0]); dy = (float)fabs(corner[j][1] - corner[i][1]);
        length = (float)sqrt(dx * dx + dy * dy);
        /* A corner the straightening took off is no side. */
        if (length < XGL_FIG_AXIS_SIDE) continue;
        *whole += length;
        if (dx <= off || dy <= off) *straight += length;
    }
}

/* Whether the figure in the region's grid, of gw by gh cells, is its own
 * mirror image across the middle of its box: left to right for axis 0, top
 * to bottom for axis 1. */
static int XGL_FigureMirrored (int gw, int gh, int axis)
{
    int x, y, mx, my;
    for (y = 0; y < (axis ? gh / 2 : gh); ++y)
        for (x = 0; x < (axis ? gw : gw / 2); ++x) {
            mx = axis ? x : gw - 1 - x; my = axis ? gh - 1 - y : y;
            if (xgl_fig.mask[y * XGL_FIG_GRID + x] != xgl_fig.mask[my * XGL_FIG_GRID + mx]) return 0;
        }
    return 1;
}

/* The line, upright for axis 0 and level for axis 1, across which the
 * figure in the region's grid comes nearest to being its own mirror image:
 * twice where it lies, in the grid's cells, or -1 when across none near
 * the middle of its box do enough of its `count` texels have their like. */
static int XGL_FigureMirrorLine (int gw, int gh, int axis, int count)
{
    int x, y, m, twice, middle, best, most, both, off;
    middle = axis ? gh : gw;
    /* A half that is short puts the middle of the box off the line. */
    off = (int)(XGL_FIG_MIRROR_OFF * (middle - 2 * XGL_FIG_MARGIN));
    if (off < XGL_FIG_MIRROR_OFF_LEAST) off = XGL_FIG_MIRROR_OFF_LEAST;
    best = -1; most = 0;
    for (twice = middle - 2 * off; twice <= middle + 2 * off; ++twice) {
        both = 0;
        for (y = 0; y < gh; ++y)
            for (x = 0; x < gw; ++x) {
                if (!xgl_fig.mask[y * XGL_FIG_GRID + x]) continue;
                m = twice - 1 - (axis ? y : x);
                if (m < 0 || m >= (axis ? gh : gw)) continue;
                if (xgl_fig.mask[axis ? m * XGL_FIG_GRID + x : y * XGL_FIG_GRID + m]) ++both;
            }
        /* Of several as good, the one nearest the middle. */
        if (both > most || (both == most && best >= 0 && abs(twice - middle) < abs(best - middle))) { most = both; best = twice; }
    }
    /* Texels with their like, of all the figure and its image together. */
    if (best < 0 || most < XGL_FIG_MIRROR * (2 * count - most)) return -1;
    return best;
}

/* Divides the figure into triangles and finds what drawing it leaves, in
 * the region's grid of gw by gh cells whose first texel is `box`'s, of the
 * difference between the texture there and the ground, whose color is
 * `outside`. Returns nothing when it will not divide. */
static int XGL_FigureDrawn (xgl_figure_t *figure, int gw, int gh, const int *box, const double *inside, const double *outside)
{
    double plain, drawn, d;
    const unsigned char *color;
    float (*corner)[2] = figure->corner;
    int i, x, y, c, tw, th;
    tw = xgl_fig.width; th = xgl_fig.height;
    if (!XGL_FigureTriangles(figure)) {
        /* Without its holes, if it will not divide with them. */
        if (!figure->holes) return 0;
        figure->holes = 0;
        if (!XGL_FigureTriangles(figure)) return 0;
    }
    /* What drawing it leaves of the difference from the ground. */
    for (y = 0; y < gh; ++y) memset(xgl_fig.group + y * XGL_FIG_GRID, 0, (size_t)gw);
    for (i = 0; i < figure->triangles; ++i) {
        const float *a = corner[figure->triangle[i][0]], *b = corner[figure->triangle[i][1]], *e = corner[figure->triangle[i][2]];
        float px, py, s0, s1, s2;
        int low[2], high[2];
        low[0] = (int)floor(a[0] < b[0] ? (a[0] < e[0] ? a[0] : e[0]) : (b[0] < e[0] ? b[0] : e[0]));
        low[1] = (int)floor(a[1] < b[1] ? (a[1] < e[1] ? a[1] : e[1]) : (b[1] < e[1] ? b[1] : e[1]));
        high[0] = (int)ceil(a[0] > b[0] ? (a[0] > e[0] ? a[0] : e[0]) : (b[0] > e[0] ? b[0] : e[0]));
        high[1] = (int)ceil(a[1] > b[1] ? (a[1] > e[1] ? a[1] : e[1]) : (b[1] > e[1] ? b[1] : e[1]));
        if (low[0] < 1) low[0] = 1;
        if (low[1] < 1) low[1] = 1;
        if (high[0] > gw - 1) high[0] = gw - 1;
        if (high[1] > gh - 1) high[1] = gh - 1;
        for (y = low[1]; y < high[1]; ++y)
            for (x = low[0]; x < high[0]; ++x) {
                px = x + .5f; py = y + .5f;
                s0 = (b[0] - a[0]) * (py - a[1]) - (b[1] - a[1]) * (px - a[0]);
                s1 = (e[0] - b[0]) * (py - b[1]) - (e[1] - b[1]) * (px - b[0]);
                s2 = (a[0] - e[0]) * (py - e[1]) - (a[1] - e[1]) * (px - e[0]);
                if ((s0 >= 0 && s1 >= 0 && s2 >= 0) || (s0 <= 0 && s1 <= 0 && s2 <= 0)) xgl_fig.group[y * XGL_FIG_GRID + x] = 1;
            }
    }
    plain = drawn = 0;
    for (y = 1; y < gh - 1; ++y)
        for (x = 1; x < gw - 1; ++x) {
            color = xgl_fig.palette + 3 * xgl_fig.texels[XGL_FigureWrap(y - XGL_FIG_MARGIN + box[1], th) * tw +
                                                         XGL_FigureWrap(x - XGL_FIG_MARGIN + box[0], tw)];
            for (c = 0; c < 3; ++c) {
                d = color[c] - outside[c]; plain += d * d;
                if (xgl_fig.group[y * XGL_FIG_GRID + x]) d = color[c] - inside[c];
                drawn += d * d;
            }
        }
    figure->left = plain > 0 ? (float)(drawn / plain) : 1;
    return 1;
}

/* Looks at the region whose `count` texels lie in the queue from `first`
 * and whose extent is `region`: whether it is a figure, and what its
 * outline and triangles are. With `mend`, it is looked at as the figure it
 * would be with each half given what its mirror image has, and is none
 * unless it is nearly its own image already. One `joined` of several
 * regions of a class is a figure only as its hull or as a disc. */
static int XGL_FigureExamine (int first, int count, const int *region, int alone, int mend, int joined,
                              xgl_figure_t *figure)
{
    double inside[3], outside[3], spread, d, cx, cy;
    const unsigned char *color;
    float radius, distance, tolerance, straight, whole, hull_area, area2, angle, (*corner)[2];
    int bw, bh, gw, gh, i, k, c, x, y, cell, dx, dy, top, ring, groups, size[XGL_FIG_GROUPS + 2], seed[XGL_FIG_GROUPS + 2];
    int kept[XGL_FIGURE_HOLES], h, least, points, near, sides, w, tw, th, middle[2], mirror[2], hole_mirror[2];
    int box[4], line[2], low, high, rough_outline, rough_hole[XGL_FIGURE_HOLES], rough_holes, rough_all, convex, careful;
    float rough[XGL_FIGURE_CORNERS][2], hull[XGL_FIGURE_OUTLINE][2];
    static xgl_figure_t other;
    tw = xgl_fig.width; th = xgl_fig.height;
    memcpy(box, region, sizeof(box));
    bw = box[2] - box[0] + 1; bh = box[3] - box[1] + 1;
    if (bw >= tw || bh >= th || bw < XGL_FIG_NARROWEST || bh < XGL_FIG_NARROWEST) return 0;
    if (count < XGL_FIG_FILL * bw * bh) return 0;
    /* One of several of its color is kept only if it is a disc, which is
     * about as wide as high and fills its box as a disc does. */
    if (!alone) {
        k = bw > bh ? bw : bh;
        if (abs(bw - bh) > 1 + k / 8 || count < XGL_FIG_DISC_LEAST * bw * bh || count > XGL_FIG_DISC_MOST * bw * bh) return 0;
    }
    gw = bw + 2 * XGL_FIG_MARGIN; gh = bh + 2 * XGL_FIG_MARGIN;
    for (y = 0; y < gh; ++y) {
        memset(xgl_fig.mask + y * XGL_FIG_GRID, 0, (size_t)gw);
        memset(xgl_fig.group + y * XGL_FIG_GRID, 0, (size_t)gw);
    }
    memset(inside, 0, sizeof(inside));
    for (i = 0; i < count; ++i) {
        x = xgl_fig.queue_at[first + i][0] - box[0] + XGL_FIG_MARGIN;
        y = xgl_fig.queue_at[first + i][1] - box[1] + XGL_FIG_MARGIN;
        xgl_fig.mask[y * XGL_FIG_GRID + x] = 1;
        color = xgl_fig.palette + 3 * xgl_fig.texels[xgl_fig.queue[first + i]];
        for (c = 0; c < 3; ++c) inside[c] += color[c];
    }
    for (c = 0; c < 3; ++c) inside[c] /= count;
    if (mend) {
        /* The lines it mirrors in; its box grows to hold it and its image;
         * and its texels go in again, each with its images. */
        for (c = 0; c < 2; ++c) {
            line[c] = XGL_FigureMirrored(gw, gh, c) ? -1 : XGL_FigureMirrorLine(gw, gh, c, count);
            if (line[c] < 0) continue;
            /* From the grid to the texture's texels. */
            line[c] += 2 * (region[c] - XGL_FIG_MARGIN);
            low = line[c] - 1 - region[c + 2]; high = line[c] - 1 - region[c];
            if (low < box[c]) box[c] = low;
            if (high > box[c + 2]) box[c + 2] = high;
        }
        if (line[0] < 0 && line[1] < 0) return 0;
        bw = box[2] - box[0] + 1; bh = box[3] - box[1] + 1;
        if (bw >= tw || bh >= th) return 0;
        gw = bw + 2 * XGL_FIG_MARGIN; gh = bh + 2 * XGL_FIG_MARGIN;
        for (y = 0; y < gh; ++y) {
            memset(xgl_fig.mask + y * XGL_FIG_GRID, 0, (size_t)gw);
            memset(xgl_fig.group + y * XGL_FIG_GRID, 0, (size_t)gw);
        }
        for (i = 0; i < count; ++i)
            for (k = 0; k < 4; ++k) {
                if ((k & 1 && line[0] < 0) || (k & 2 && line[1] < 0)) continue;
                x = xgl_fig.queue_at[first + i][0]; y = xgl_fig.queue_at[first + i][1];
                if (k & 1) x = line[0] - 1 - x;
                if (k & 2) y = line[1] - 1 - y;
                xgl_fig.mask[(y - box[1] + XGL_FIG_MARGIN) * XGL_FIG_GRID + x - box[0] + XGL_FIG_MARGIN] = 1;
            }
    }
    middle[0] = 2 * XGL_FIG_MARGIN + bw; middle[1] = 2 * XGL_FIG_MARGIN + bh;
    for (c = 0; c < 2; ++c) mirror[c] = XGL_FigureMirrored(gw, gh, c);
    spread = 0;
    for (i = 0; i < count; ++i) {
        color = xgl_fig.palette + 3 * xgl_fig.texels[xgl_fig.queue[first + i]];
        for (c = 0; c < 3; ++c) { d = color[c] - inside[c]; spread += d * d; }
    }
    spread = sqrt(spread / (3.0 * count));
    /* What the region does not reach from outside it encloses. Group 1 is
     * the outside; each enclosed patch is a group of its own. */
    groups = 1;
    for (y = 0; y < gh; ++y)
        for (x = 0; x < gw; ++x) {
            static const int step[4][2] = {{1, 0}, {0, 1}, {-1, 0}, {0, -1}};
            cell = y * XGL_FIG_GRID + x;
            if (xgl_fig.mask[cell] || xgl_fig.group[cell]) continue;
            if (groups > 1 && groups - 1 > XGL_FIG_GROUPS) return 0;
            size[groups] = 0; seed[groups] = cell;
            top = 0;
            xgl_fig.group[cell] = (unsigned char)groups; xgl_fig.stack[top++] = cell;
            while (top) {
                cell = xgl_fig.stack[--top];
                ++size[groups];
                for (k = 0; k < 4; ++k) {
                    dx = cell % XGL_FIG_GRID + step[k][0]; dy = cell / XGL_FIG_GRID + step[k][1];
                    if (dx < 0 || dy < 0 || dx >= gw || dy >= gh) continue;
                    i = dy * XGL_FIG_GRID + dx;
                    if (xgl_fig.mask[i] || xgl_fig.group[i]) continue;
                    xgl_fig.group[i] = (unsigned char)groups; xgl_fig.stack[top++] = i;
                }
            }
            ++groups;
        }
    /* The largest of them that are large enough are its holes. What was
     * joined of several regions has none: the lines between them are
     * among what it encloses. */
    figure->holes = 0;
    least = (int)(XGL_FIG_HOLE_SHARE * count);
    if (least < XGL_FIG_HOLE_LEAST) least = XGL_FIG_HOLE_LEAST;
    for (h = 0; h < (joined ? 0 : XGL_FIGURE_HOLES); ++h) {
        kept[h] = 0;
        for (k = 2; k < groups; ++k)
            if (size[k] >= least && (!kept[h] || size[k] > size[kept[h]]) && (!h || k != kept[0])) kept[h] = k;
        if (!kept[h]) break;
        ++figure->holes;
    }
    for (y = 0; y < gh; ++y)
        for (x = 0; x < gw; ++x) {
            cell = y * XGL_FIG_GRID + x;
            k = xgl_fig.group[cell];
            if (k < 2) continue;
            for (h = 0; h < figure->holes; ++h) if (kept[h] == k) break;
            if (h == figure->holes) xgl_fig.mask[cell] = 1;
        }
    /* What lies about the figure: the texels two off, past the one next
     * to it, which the art often shades between the two. */
    for (y = 0; y < gh; ++y) memset(xgl_fig.near1 + y * XGL_FIG_GRID, 0, (size_t)gw);
    for (y = 1; y < gh - 1; ++y)
        for (x = 1; x < gw - 1; ++x) {
            cell = y * XGL_FIG_GRID + x;
            for (dy = -1; dy <= 1 && !xgl_fig.near1[cell]; ++dy)
                for (dx = -1; dx <= 1; ++dx)
                    if (xgl_fig.mask[cell + dy * XGL_FIG_GRID + dx]) { xgl_fig.near1[cell] = 1; break; }
        }
    memset(outside, 0, sizeof(outside)); ring = 0;
    for (y = 1; y < gh - 1; ++y)
        for (x = 1; x < gw - 1; ++x) {
            cell = y * XGL_FIG_GRID + x;
            if (xgl_fig.near1[cell]) continue;
            near = 0;
            for (dy = -1; dy <= 1 && !near; ++dy)
                for (dx = -1; dx <= 1; ++dx)
                    if (xgl_fig.near1[cell + dy * XGL_FIG_GRID + dx]) { near = 1; break; }
            if (!near) continue;
            color = xgl_fig.palette + 3 * xgl_fig.texels[XGL_FigureWrap(y - XGL_FIG_MARGIN + box[1], th) * tw +
                                                         XGL_FigureWrap(x - XGL_FIG_MARGIN + box[0], tw)];
            for (c = 0; c < 3; ++c) outside[c] += color[c];
            ++ring;
        }
    if (ring < 4) return 0;
    figure->step = 0;
    for (c = 0; c < 3; ++c) {
        outside[c] /= ring;
        if (fabs(inside[c] - outside[c]) > figure->step) figure->step = (float)fabs(inside[c] - outside[c]);
        figure->color[c] = (unsigned char)(inside[c] + .5);
    }
    if (figure->step < XGL_FIG_STEP || spread > XGL_FIG_SPREAD * figure->step) return 0;
    figure->area = count;
    figure->box[0] = box[0]; figure->box[1] = box[1]; figure->box[2] = box[2] + 1; figure->box[3] = box[3] + 1;
    /* The outline, from the first of its texels in reading order. */
    cell = -1;
    for (y = 0; y < gh && cell < 0; ++y)
        for (x = 0; x < gw; ++x) if (xgl_fig.mask[y * XGL_FIG_GRID + x]) { cell = y * XGL_FIG_GRID + x; break; }
    points = XGL_FigureTrace(xgl_fig.mask, 1, cell % XGL_FIG_GRID, cell / XGL_FIG_GRID);
    if (points < 3) return 0;
    /* A disc keeps one distance from its middle. */
    figure->kind = XGL_FIGURE_OTHER;
    figure->mirror = 0;
    cx = cy = 0; w = 0;
    for (y = 0; y < gh; ++y)
        for (x = 0; x < gw; ++x)
            if (xgl_fig.mask[y * XGL_FIG_GRID + x]) { cx += x + .5; cy += y + .5; ++w; }
    cx /= w; cy /= w;
    radius = (float)sqrt(w / XGL_FIG_PI);
    if (!figure->holes) {
        tolerance = XGL_FIG_ROUND_SHARE * radius;
        if (tolerance < XGL_FIG_ROUND_LEAST) tolerance = XGL_FIG_ROUND_LEAST;
        near = 0;
        for (i = 0; i < points; ++i) {
            distance = (float)sqrt((xgl_fig.point[i][0] - cx) * (xgl_fig.point[i][0] - cx) +
                                   (xgl_fig.point[i][1] - cy) * (xgl_fig.point[i][1] - cy));
            if (fabs(distance - radius) <= tolerance) ++near;
        }
        if (near >= XGL_FIG_ROUND_MOST * points && points >= 8 && count >= XGL_FIG_ROUND_AREA) figure->kind = XGL_FIGURE_ROUND;
    }
    if (figure->kind != XGL_FIGURE_ROUND && (!alone || count >= XGL_FIG_BOXED * bw * bh)) return 0;
    corner = figure->corner;
    rough_outline = rough_holes = 0;
    if (figure->kind == XGL_FIGURE_ROUND) {
        /* As many sides as its size shows, of the disc's own area, with a
         * side and not a corner uppermost. */
        sides = radius < 8 ? 8 : (radius < 20 ? 12 : 16);
        radius = (float)sqrt(2.0 * w / (sides * sin(2 * XGL_FIG_PI / sides)));
        for (i = 0; i < sides; ++i) {
            angle = (float)(2 * XGL_FIG_PI * (i + .5) / sides);
            corner[i][0] = (float)(cx + radius * cos(angle)); corner[i][1] = (float)(cy + radius * sin(angle));
        }
        figure->outline = sides;
    } else {
        /* A small figure's sides are held closer to its outline. */
        tolerance = XGL_FIG_NEAR_SHARE * (float)sqrt((double)count);
        if (tolerance < XGL_FIG_NEAR_LEAST) tolerance = XGL_FIG_NEAR_LEAST;
        if (tolerance > XGL_FIG_NEAR) tolerance = XGL_FIG_NEAR;
        /* Whether it is a figure is told from its rough outline; what it
         * is drawn with is made after, from the same corners. */
        rough_outline = XGL_FigureRough(points, XGL_FIG_ROUGH, tolerance, rough);
        if (!rough_outline) return 0;
        memcpy(hull, rough, (size_t)rough_outline * sizeof(hull[0]));
        k = XGL_FigureHull(hull, rough_outline);
        straight = whole = 0;
        if (k >= 3) XGL_FigureAxes(hull, k, XGL_FIG_AXIS_EXACT, &straight, &whole);
        if (!(whole > 0) || straight >= XGL_FIG_AXIS_HULL * whole) return 0;
        area2 = XGL_FigureArea2(rough, rough_outline);
        hull_area = k ? (float)fabs(XGL_FigureArea2(hull, k)) : 0;
        convex = !figure->holes && k >= 3 && area2 >= (joined ? XGL_FIG_JOIN_CONVEX : XGL_FIG_CONVEX) * hull_area;
        if (joined && !convex) return 0;
        figure->outline = XGL_FigureOutline(points, XGL_FIGURE_OUTLINE, XGL_FIG_WORTH * tolerance, middle, mirror, corner);
        if (!figure->outline) {
            memcpy(corner, rough, (size_t)rough_outline * sizeof(rough[0]));
            figure->outline = rough_outline;
            mirror[0] = mirror[1] = 0;
        }
        figure->mirror = (unsigned char)(mirror[0] | mirror[1] << 1);
        if (convex) {
            /* Nothing is cut into it: it is drawn as its hull, and is a
             * figure if its rough hull is. */
            XGL_FigureForward(hull, k);
            memcpy(rough, hull, (size_t)k * sizeof(hull[0]));
            rough_outline = k;
            memcpy(hull, corner, (size_t)figure->outline * sizeof(hull[0]));
            k = XGL_FigureHull(hull, figure->outline);
            if (k >= 3) {
                XGL_FigureForward(hull, k);
                memcpy(corner, hull, (size_t)k * sizeof(hull[0]));
                figure->outline = k;
            }
            figure->kind = XGL_FIGURE_CONVEX;
        }
        /* Its holes, each from its own first cell; one that will not come
         * to few corners roughly is not kept. */
        k = figure->outline; i = 0; rough_all = rough_outline;
        for (h = 0; h < figure->holes; ++h) {
            points = XGL_FigureTrace(xgl_fig.group, kept[h], seed[kept[h]] % XGL_FIG_GRID, seed[kept[h]] / XGL_FIG_GRID);
            rough_hole[i] = points >= 3 ? XGL_FigureRough(points, XGL_FIG_ROUGH_HOLE, tolerance, rough + rough_all) : 0;
            if (!rough_hole[i]) continue;
            /* A hole on the line its figure is mirrored in is mirrored in
             * it too; one to a side is not, and its like across the line
             * comes out its image by the order corners go in. */
            hole_mirror[0] = mirror[0]; hole_mirror[1] = mirror[1];
            figure->hole[i] = XGL_FigureOutline(points, XGL_FIGURE_HOLE, XGL_FIG_WORTH * tolerance, middle, hole_mirror, corner + k);
            if (!figure->hole[i]) {
                memcpy(corner + k, rough + rough_all, (size_t)rough_hole[i] * sizeof(rough[0]));
                figure->hole[i] = rough_hole[i];
            }
            k += figure->hole[i]; rough_all += rough_hole[i]; ++i;
        }
        figure->holes = rough_holes = i;
        straight = whole = 0;
        XGL_FigureAxes(rough, rough_outline, XGL_FIG_AXIS_OFF, &straight, &whole);
        k = rough_outline;
        for (h = 0; h < figure->holes; ++h) {
            XGL_FigureAxes(rough + k, rough_hole[h], XGL_FIG_AXIS_OFF, &straight, &whole);
            k += rough_hole[h];
        }
        if (!(whole > 0) || straight >= XGL_FIG_AXIS * whole) return 0;
    }
    if (!XGL_FigureDrawn(figure, gw, gh, box, inside, outside)) careful = 0;
    else careful = 1;
    if (rough_outline) {
        /* With its rough outline too: that is kept if it leaves clearly
         * less, and the careful one otherwise. */
        other = *figure;
        memcpy(other.corner, rough, sizeof(other.corner));
        other.outline = rough_outline; other.holes = rough_holes; other.mirror = 0;
        for (h = 0; h < rough_holes; ++h) other.hole[h] = rough_hole[h];
        if (XGL_FigureDrawn(&other, gw, gh, box, inside, outside) && (!careful || other.left < figure->left - XGL_FIG_ROUGH_BETTER)) {
            *figure = other; careful = 1;
        }
    }
    if (!careful) return 0;
    if (figure->left > (alone ? XGL_FIG_LEFT : XGL_FIG_LEFT_ROUND)) return 0;
    /* From the region's grid to the texture's texels. */
    k = figure->outline;
    for (h = 0; h < figure->holes; ++h) k += figure->hole[h];
    for (i = 0; i < k; ++i) {
        corner[i][0] += (float)(box[0] - XGL_FIG_MARGIN);
        corner[i][1] += (float)(box[1] - XGL_FIG_MARGIN);
    }
    return 1;
}

/* Puts a figure among those kept, which are in order of size, the largest
 * first, and are at most `most`. Returns how many are kept now. */
static int XGL_FigureKeep (xgl_figure_t *figures, int found, int most, const xgl_figure_t *figure)
{
    int i;
    if (found < most) i = found++;
    else if (figures[most - 1].area < figure->area) i = most - 1;
    else return found;
    for (; i > 0 && figures[i - 1].area < figure->area; --i) figures[i] = figures[i - 1];
    figures[i] = *figure;
    return found;
}

/* The texels of one class joined across gaps of up to twice XGL_FIG_JOIN:
 * every texel within XGL_FIG_JOIN of one of the class, across or down, is
 * taken in, and then every texel within XGL_FIG_JOIN of one not taken in
 * is given up again. What is left, 1 for each texel of it in
 * xgl_fig.near1, is the class with its narrow gaps and inlets filled and
 * nothing added to its outside. The texture repeats, and so does this. */
static void XGL_FigureJoin (int label)
{
    unsigned char *a = xgl_fig.near1, *b = xgl_fig.group;
    const unsigned char *from, *line;
    unsigned char *to;
    int w, h, k, pass, lines, length, along, across, l, p, sum, full, ahead, behind;
    w = xgl_fig.width; h = xgl_fig.height;
    for (k = 0; k < w * h; ++k) a[k] = (unsigned char)(xgl_fig.label[k] == label);
    full = 2 * XGL_FIG_JOIN + 1;
    /* Grown across, grown down, shrunk across, shrunk down. Along a row
     * or a column, how many of the texels within XGL_FIG_JOIN of one are
     * taken in is kept up from each texel to the next. */
    for (pass = 0; pass < 4; ++pass) {
        from = pass & 1 ? b : a; to = pass & 1 ? a : b;
        if (pass & 1) { lines = w; length = h; along = w; across = 1; }
        else { lines = h; length = w; along = 1; across = w; }
        for (l = 0; l < lines; ++l) {
            line = from + l * across;
            sum = 0;
            for (k = -XGL_FIG_JOIN; k <= XGL_FIG_JOIN; ++k) sum += line[(k < 0 ? k + length : k) * along];
            ahead = XGL_FIG_JOIN + 1; behind = length - XGL_FIG_JOIN;
            for (p = 0; p < length; ++p) {
                to[l * across + p * along] = (unsigned char)(pass < 2 ? sum > 0 : sum == full);
                sum += line[ahead * along] - line[behind * along];
                if (++ahead == length) ahead = 0;
                if (++behind == length) behind = 0;
            }
        }
    }
}

XGL_FIGURES_API int XGL_FiguresFind (const unsigned char *texels, int width, int height,
                                     const unsigned char *palette, xgl_figure_t *figures, int most)
{
    static xgl_figure_t figure, mended;
    static struct { int first, count, box[4], label; } region[XGL_FIG_REGIONS];
    unsigned char class_of[256];
    int x, y, count, found, first, box[4], i, r, regions, least, largest, classes, label;
    int all[XGL_FIG_CLASSES], fit[XGL_FIG_CLASSES], most_of[XGL_FIG_CLASSES], gave[XGL_FIG_CLASSES];
    if (!texels || !palette || !figures || most < 1) return 0;
    if (width < 8 || height < 8 || width > XGL_FIG_SIDE || height > XGL_FIG_SIDE) return 0;
    xgl_fig.texels = texels; xgl_fig.palette = palette;
    xgl_fig.width = width; xgl_fig.height = height;
    classes = width < XGL_FIG_SMOOTH_SIDE || height < XGL_FIG_SMOOTH_SIDE ? XGL_FIG_CLASSES_SMALL : XGL_FIG_CLASSES;
    memset(class_of, 0, sizeof(class_of));
    XGL_FigureClasses(width * height, classes, class_of);
    XGL_FigureLabels(class_of, width >= XGL_FIG_SMOOTH_SIDE && height >= XGL_FIG_SMOOTH_SIDE);
    memset(xgl_fig.seen, 0, (size_t)width * height);
    least = (int)(XGL_FIG_LEAST_SHARE * width * height);
    if (least < XGL_FIG_LEAST) least = XGL_FIG_LEAST;
    largest = (int)(XGL_FIG_MOST_SHARE * width * height);
    memset(all, 0, sizeof(all)); memset(fit, 0, sizeof(fit));
    memset(most_of, 0, sizeof(most_of)); memset(gave, 0, sizeof(gave));
    regions = 0; first = 0;
    for (y = 0; y < height; ++y)
        for (x = 0; x < width; ++x) {
            label = xgl_fig.label[y * width + x];
            if (label == XGL_FIG_NONE) continue;
            ++all[label];
            if (xgl_fig.seen[y * width + x]) continue;
            count = XGL_FigureRegion(xgl_fig.label, x, y, first, box);
            /* One that runs right round the repeat is ground: its class
             * is not looked at again for regions to join. */
            if (!count) most_of[label] = width * height;
            else if (count > most_of[label]) most_of[label] = count;
            if (count < least || count > largest) continue;
            if (box[2] - box[0] + 1 >= width || box[3] - box[1] + 1 >= height) continue;
            fit[label] += count;
            if (regions == XGL_FIG_REGIONS) continue;
            region[regions].first = first; region[regions].count = count; region[regions].label = label;
            memcpy(region[regions].box, box, sizeof(box));
            ++regions;
            first += count;
        }
    found = 0;
    for (r = 0; r < regions; ++r) {
        if (fit[region[r].label] < XGL_FIG_OWN * all[region[r].label]) continue;
        /* As it is, and as its own mirror image if it is nearly that: the
         * one that leaves less of its box unaccounted for. */
        i = XGL_FigureExamine(region[r].first, region[r].count, region[r].box,
                              region[r].count >= XGL_FIG_ALONE * all[region[r].label], 0, 0, &figure);
        if (i && XGL_FigureExamine(region[r].first, region[r].count, region[r].box,
                                   region[r].count >= XGL_FIG_ALONE * all[region[r].label], 1, 0, &mended) &&
            mended.left <= figure.left) figure = mended;
        if (!i) continue;
        gave[region[r].label] = 1;
        found = XGL_FigureKeep(figures, found, most, &figure);
    }
    /* Colors that gave nothing, and are in several regions none of which
     * is alone: joined across the thin lines between them, they are looked
     * at once more. The regions above are done with, and their room in
     * the queue is free. */
    if (width < XGL_FIG_JOIN_SIDE || height < XGL_FIG_JOIN_SIDE) return found;
    for (label = 0; label < classes; ++label) {
        if (gave[label] || !all[label] || most_of[label] >= XGL_FIG_ALONE * all[label]) continue;
        /* What holds a figure's share of the color must fit. And the
         * color must lie mostly in regions of a figure's size, as the
         * panes of a window do: one scattered in small patches, as in
         * rock, is not worth the joining, which every texel pays for. */
        if (XGL_FIG_ALONE * all[label] > largest || all[label] < least) continue;
        if (fit[label] < XGL_FIG_OWN * all[label]) continue;
        XGL_FigureJoin(label);
        memset(xgl_fig.seen, 0, (size_t)width * height);
        for (y = 0; y < height; ++y)
            for (x = 0; x < width; ++x) {
                if (!xgl_fig.near1[y * width + x] || xgl_fig.seen[y * width + x]) continue;
                count = XGL_FigureRegion(xgl_fig.near1, x, y, 0, box);
                /* One as wide or as high as the texture fails its examination. */
                if (count < least || count > largest) continue;
                r = 0;
                for (i = 0; i < count; ++i) if (xgl_fig.label[xgl_fig.queue[i]] == label) ++r;
                if (r < XGL_FIG_ALONE * all[label]) continue;
                /* It has most of its color: there is no other, and the
                 * grids the joining was done in can go to its examination. */
                if (XGL_FigureExamine(0, count, box, 1, 0, 1, &figure))
                    found = XGL_FigureKeep(figures, found, most, &figure);
                y = height; break;
            }
    }
    return found;
}
