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
/* xgl_shapes.c: wall textures divided into pieces of nearly one color.
 *
 * A wall is drawn as colored triangles, a few to each repeat of its texture.
 * Colors that run smoothly between vertices show a texture's grain but smear
 * its shapes: a panel, a light strip, a groove. Where a texture has such
 * shapes, the wall is cut along them instead and each piece drawn in one
 * color. This file finds the cuts, once for each texture.
 *
 * The repeat of the texture is divided by the straight cut that most reduces
 * the squared color error, then either part by its best cut, and so on. Cuts
 * along the texture's axes are tried at every texel, both singly and as the
 * two sides of a thin band. The best of them is then tilted if the edge it
 * found lies in different places in the two halves of the part, and kept if
 * the color really steps across the tilted line along its whole length. A
 * part with a tilted side is also tried with a cut parallel to that side,
 * since an outline is often a thin line of its own color. And once upright
 * and level cuts have boxed a round or chamfered shape in, each corner of
 * the box is tried cut off at 45 degrees: such a shape otherwise comes out
 * as a flight of steps.
 *
 * A texture is drawn this way only if as many pieces as a smooth mesh would
 * have triangles for describe it distinctly better than that mesh does. Most
 * rock, brick and rough metal does not qualify and is left alone.
 *
 * A small texture is examined at its own scale. A sign 32 texels square has
 * as much to show as a panel of 64, and a mesh with a vertex every 16
 * texels has four vertices to show it with: judged against that on the two
 * pieces those would pay for, no small texture has shapes. Along a side
 * shorter than XGL_SHAPE_FULL texels it is therefore looked at as the same
 * picture drawn that long: compared with a mesh of four cells along that
 * side, on the pieces such a mesh pays for. And a texture with fewer texels
 * than a square of XGL_SHAPE_FULL has is asked for as much less of a cut as
 * it has fewer, here and when a wall weighs the cut. */
#include "quakedef.h"
#include "xgl_render.h"
#include "xgl_audio.h"
#include "xgl_smp.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>
/* The finder of closed figures, a copy to each compilation of this file:
 * like the examination below it works in static scratch space. */
#define XGL_FIGURES_STATIC
#include "xgl_figures.c"

/* This file is compiled twice. The examination of a texture works in the
 * static scratch space below, and in more inside its functions, so one copy
 * of it can examine one texture at a time. On a machine with two processors
 * the textures of a map are shared out between the main thread and the
 * worker (XGL_ShapesExamineScheduled), and the worker has a copy of its
 * own: xgl_shapes_second.c is this file again with XGL_SHAPES_SECOND
 * defined, which leaves out everything but the examination and gives its
 * entry another name. Every static in the examination is then there twice
 * over, and nothing in it is shared but what is said to be. */
#ifdef XGL_SHAPES_SECOND
#define XGL_SHAPE_MAKE_TREE xgl_shape_tree_t *XGL_ShapeMakeTreeSecond
#else
#define XGL_SHAPE_MAKE_TREE static xgl_shape_tree_t *XGL_ShapeMakeTree
#endif
/* A texture's division, complete, from its texels; NULL for one with no
 * shapes or without memory. `picture` says how it is judged: see
 * XGL_ShapesSchedule. The worker's copy. */
xgl_shape_tree_t *XGL_ShapeMakeTreeSecond(const byte *texels, int width, int height, int picture);

/* Largest texture examined, along either side. */
#define XGL_SHAPE_SIDE 256
/* A texture with a longer side is examined in a copy with one texel for
 * every 2, 4 or 8 of its own each way, whichever first brings both sides
 * within that: a side of 2048 texels at most. */
#define XGL_SHAPE_REDUCE_MOST 8
#define XGL_SHAPE_NODES (2 * XGL_SHAPE_PIECES)
/* A texture is taken for its own mirror image, left to right, when the
 * mean colors of its blocks of four texels square differ from those of the
 * blocks opposite by no more than this share of how they differ from the
 * texture's mean, both squared: grain and a light from one side then do
 * not count against it. That is only a first look: such a texture is
 * divided both ways, and the mirrored division is kept when it is no more
 * than XGL_SHAPE_MIRROR_FIT times as far from the texture as the ordinary
 * one, in squared error summed over every number of pieces both come to
 * from four up, and no more than that with every cut each has. Mirrored
 * halves spend a cut on the middle, and two pieces on whatever lies across
 * it; that is nothing to a double door, whose leaves meet there, and too
 * much for a panel with one thing in its middle. The share is what the
 * shareware textures showed: within it the doors, faces and signs came out
 * better mirrored, and beyond it nothing did. */
#define XGL_SHAPE_MIRROR_NEAR .35
#define XGL_SHAPE_MIRROR_FIT 1.16
/* No part is cut thinner than this many texels along an axis. */
#define XGL_SHAPE_LEAST 2
/* A cut must remove this much squared error per texel of the repeat to be
 * considered at all, and, once the texture is known to have shapes, this
 * much in all: what the nearest wall asks of a cut at the default detail
 * settings, so nothing a mesh could use there is left out. */
#define XGL_SHAPE_STOP 1.0
#define XGL_SHAPE_STOP_GAIN 10000.0
/* The smooth mesh the pieces are compared with has a vertex every so many
 * texels, and a piece is reckoned to cost 3.3 of its triangles. Along a
 * side under XGL_SHAPE_FULL texels the mesh has as many cells as along one
 * of that length, though never cells under two texels. */
#define XGL_SHAPE_GRID 16
#define XGL_SHAPE_PIECE_TRIANGLES 3.3
#define XGL_SHAPE_FULL_CELLS (XGL_SHAPE_FULL / XGL_SHAPE_GRID)
/* Pieces must leave at most this share of the smooth mesh's error, and at
 * least one level of color less, for the texture to be drawn as pieces. */
#define XGL_SHAPE_BETTER .85
#define XGL_SHAPE_MARGIN 1.0
/* Tilted cuts are tried only if upright and level ones come this close. On
 * the shareware maps tilting never brings a texture more than four
 * hundredths nearer, so none that begins above this gets under the mark. */
#define XGL_SHAPE_HOPE .90
/* A picture, a texture the map shows whole, is drawn as pieces whenever
 * they leave no more error than the smooth mesh: see XGL_ShapeVerdict. Its
 * tilted cuts are tried when upright and level ones come as near that as
 * a wall material's must come to its own mark. */
#define XGL_SHAPE_PICTURE_HOPE (1 + XGL_SHAPE_HOPE - XGL_SHAPE_BETTER)
/* A texture with grain is judged a second way, when that is asked: see
 * XGL_ShapesJudge. Its grain is taken out of both errors, unless the smooth
 * mesh's is then under this, squared: next to nothing but grain is left,
 * and there is nothing to tell by. */
#define XGL_SHAPE_GRAIN_LEAST 4.0
/* The most that may be asked: at one, any texture would pass. */
#define XGL_SHAPE_GRAIN_MOST .95f
/* A thin band is at most this many texels across. */
#define XGL_SHAPE_BAND 12
/* A tilted cut must gain this much more than the best upright one, lie at
 * least this many texels differently in the two halves, and have the color
 * step this many levels across it. */
#define XGL_SHAPE_TILT_WORTH 1.10
#define XGL_SHAPE_TILT_LEAST 2
#define XGL_SHAPE_EDGE_STEP 14.0
#define XGL_SHAPE_EDGE_AGREE .35
/* How far in from a tilted side a parallel cut is looked for. */
#define XGL_SHAPE_SIDE_REACH 20
/* A corner cut off at 45 degrees has legs of at least this many texels and
 * at most half the part's box, or this many; the color must step this many
 * levels across the cut; and the corner's own texels must lie no farther
 * from their mean, by this factor, than that step. */
#define XGL_SHAPE_CORNER_LEAST 3
#define XGL_SHAPE_CORNER_MOST 32
#define XGL_SHAPE_CORNER_STEP 30.0
#define XGL_SHAPE_CORNER_FLAT 1.0
/* A round corner of a picture: a curve that cuts a corner of the picture
 * off, as the arch of a door does. It is followed by two or three cuts:
 * one at 45 degrees with legs of XGL_SHAPE_ARC_LEAST to XGL_SHAPE_ARC_MOST
 * texels, and one or both of those either side of it that lean one texel
 * across for two along. A smaller curve strays too little from the one
 * cut to need more. Where a cut touches the curve the color must step this
 * many levels; the corner's own texels must lie no farther from their
 * mean, by this factor, than that step; and where the curve has left the
 * cut, what lies beside it must be of the corner's color to within
 * XGL_SHAPE_ARC_CAP of the step. At most XGL_SHAPE_ARCS are followed. A
 * division with a round corner is kept though it describes the texture a
 * little worse than plain cuts did, by up to XGL_SHAPE_ARC_WORSE: the
 * curve is what the eye looks for. */
#define XGL_SHAPE_ARCS 4
#define XGL_SHAPE_ARC_LEAST 24
#define XGL_SHAPE_ARC_MOST 96
#define XGL_SHAPE_ARC_STEP 20.0
#define XGL_SHAPE_ARC_FLAT .4
#define XGL_SHAPE_ARC_CAP .5
#define XGL_SHAPE_ARC_WORSE 1.04
/* A picture's figures have the same allowance: a division with them carved
 * in is kept though it describes the picture a little worse than plain
 * cuts did. An arch's dark opening, cut along its curve, is worth more to
 * the eye than the steps that fit its texels a shade better. Wall material
 * has none: there the figure must pay for itself. */
#define XGL_SHAPE_PICTURE_WORSE 1.04
/* A step of detail may make cuts for up to twice the pieces it pays for to
 * end where it parts no set of matched pieces. */
#define XGL_SHAPE_RUN_OVER 2
/* Matched pieces: parts of the division, at any level of it, that are seen
 * as so many of one thing: the bars of a light, the gaps between the
 * letters of a sign. Each has at least this many texels and this share of
 * the repeat, and under one part in XGL_SHAPE_MATCH_MOST of it; differs in
 * some color by this many levels from the part it was cut out of, so that
 * it stands out; and has, with the others, a box of the same size, to
 * within one part in XGL_SHAPE_MATCH_BOX of the larger or a texel, and the
 * same color, to within this many levels. */
#define XGL_SHAPE_MATCH_LEAST 12
#define XGL_SHAPE_MATCH_SHARE .004
#define XGL_SHAPE_MATCH_MOST 3
#define XGL_SHAPE_MATCH_APART 24
#define XGL_SHAPE_MATCH_BOX 8
#define XGL_SHAPE_MATCH_COLOR 20
/* A part's color runs across it only if it has this many texels to tell
 * by; and as if its texels were spread this much wider than they are, in
 * square texels, so that a part one texel across is given no run across
 * and one two across runs from the color of one column to the other's and
 * not past them. */
#define XGL_SHAPE_SHADE_LEAST 12
#define XGL_SHAPE_SHADE_SPREAD .25
/* The share of a piece's darkest and of its brightest texels left out of
 * its color. */
#define XGL_SHAPE_TRIM .2
#define XGL_SHAPE_TEXTURES 2048
/* The most frames of one animated texture that are looked at. */
#define XGL_SHAPE_FRAMES 64

extern byte xgl_palette[768];

/* A part of the repeat while it is being divided. */
typedef struct {
    /* The cut chosen for it: a*x + b*y = d at texel centers, and for a band
     * the second cut at d2. gain is per piece added, total for the whole. */
    float a, b, d, d2, gain, total;
    /* Channel sums and the sum of squares over its texels; their number;
     * the columns and rows that bound it. */
    double sum[4];
    int n, x0, x1, y0, y1;
    /* The best gain of an upright and of a level cut, whichever was chosen. */
    double best[2];
    /* The tilted cuts that bound it, newest first. */
    float side[2][3];
    short child[2];
    byte axis, band, paired, second, rect, tilted, sides;
    byte color[3];
    /* For a cut along a side of a figure, the figure's number and one. */
    byte figure;
} xgl_shape_part_t;

/* A way to divide a part: one cut, or the two sides of a thin band. */
typedef struct {
    double gain, total;
    float d, d2;
    int band;
} xgl_shape_cut_t;

/* The share of a smooth mesh's error that the pieces of a texture with
 * grain may leave, the grain left out of both; zero to judge no texture
 * that way. Set by XGL_ShapesJudge, and never while a texture is being
 * examined: both compilations read the one setting. */
#ifdef XGL_SHAPES_SECOND
extern float xgl_shape_grain;
#else
float xgl_shape_grain;
#endif
/* Whether textures are looked over for closed figures: a disc, a star, a
 * rune. Set by XGL_ShapesFigures, and like the grain never while a texture
 * is being examined. */
#ifdef XGL_SHAPES_SECOND
extern int xgl_shape_figures;
#else
int xgl_shape_figures;
#endif

/* Whether a texture that is its own mirror image, left to right, is divided
 * in one half only and the cuts mirrored into the other. Set by
 * XGL_ShapesMirror, and like the grain never while a texture is being
 * examined. */
#ifdef XGL_SHAPES_SECOND
extern int xgl_shape_mirror;
#else
int xgl_shape_mirror = 1;
#endif

static struct {
    int width, height, count;
    /* Whether the texture in hand is judged as a picture. */
    int picture;
    /* Whether it is divided as two mirrored halves: the repeat is cut down
     * the middle first, part 1 is the near half and the only one cut
     * further, and part 2, the far half, has the same cuts mirrored when
     * the division is done. See XGL_ShapeMirrored. */
    int mirror;
    /* The grain of the texture, as a mean square: worked out only when
     * textures are judged by it. */
    double grain;
    /* Each texel from the chosen origin: red, green, blue, and the sum of
     * their squares. */
    unsigned int (*texel)[4];
    /* For each row, the sums of its first x texels. */
    unsigned int (*row)[4];
    /* The sums over the first x texels of the first y rows. */
    double (*table)[4];
    /* The columns of each row that belong to each part. */
    short (*span)[2];
    xgl_shape_part_t part[XGL_SHAPE_NODES];
    /* For every upright cut x = c, [0], and every level cut y = c, [1], of
     * the window last profiled: the sums over the far side. */
    double far_sum[2][XGL_SHAPE_SIDE + 2][4];
    int far_n[2][XGL_SHAPE_SIDE + 2];
    /* The texel the repeat begins at. */
    int origin[2];
    /* The squared error the division last made leaves. */
    double rest;
    /* Figures to be carved into the division, of those in xgl_shape_figure;
     * what each gains for a piece it adds, carved alone, and about how
     * many texels across it is; which are still to be carved; how many
     * were, and the first and last cut of each of those. */
    int figures, carved;
    /* How many of the figures, the last of them, are round corners of the
     * picture, and how many of those were carved. */
    int arcs, arcs_carved;
    float figure_gain[XGL_FIGURES + XGL_SHAPE_ARCS], figure_width[XGL_FIGURES + XGL_SHAPE_ARCS];
    byte figure_pending[XGL_FIGURES + XGL_SHAPE_ARCS];
    short figure_run[XGL_FIGURES + XGL_SHAPE_ARCS][2];
} xgl_shape;

#define XGL_SHAPE_TEXEL(x, y) xgl_shape.texel[(y) * xgl_shape.width + (x)]
#define XGL_SHAPE_ROW(x, y) xgl_shape.row[(y) * (xgl_shape.width + 1) + (x)]
#define XGL_SHAPE_TABLE(x, y) xgl_shape.table[(y) * (xgl_shape.width + 1) + (x)]
/* The spans of a part, one for each row of the texture. */
#define XGL_SHAPE_SPANS(part) (xgl_shape.span + (part) * xgl_shape.height)

#ifndef XGL_SHAPES_SECOND
typedef struct {
    /* The texture's revision when it was examined; zero for one that has
     * not been. */
    unsigned int revision;
    /* Its own division, and the one that walls of it are cut along: for an
     * animated texture, that of whichever frame has most to show. `wall` is
     * good while `resolved` is set. */
    xgl_shape_tree_t *tree, *wall;
    int resolved;
    /* Whether it was examined as a picture: see XGL_ShapesSchedule. */
    int picture;
    /* Its colors over a division made from another texture, and how they
     * run, with that division and its own revision when they were worked
     * out. */
    byte *colors;
    xgl_shape_shade_t *shades;
    const xgl_shape_tree_t *colors_tree;
    unsigned int colors_revision;
} xgl_shape_entry_t;

/* Indexed by texture number less one. */
static xgl_shape_entry_t *xgl_shape_entries;
static int xgl_shape_examined, xgl_shape_found;
/* How many textures are put down to be examined together: see
 * XGL_ShapesSchedule. */
static int xgl_shape_scheduled_count;
#endif

static int XGL_ShapeColorNodes(const xgl_shape_tree_t *tree, const byte *texels,
                               byte *colors, xgl_shape_shade_t *shades);

/* The texels a repeat of a texture counts as: see xgl_shape_tree_t. */
static int XGL_ShapeArea (int width, int height)
{
    return width * height > XGL_SHAPE_FULL * XGL_SHAPE_FULL ? width * height : XGL_SHAPE_FULL * XGL_SHAPE_FULL;
}

/* How many texels each way one texel of the copy that is examined stands
 * for: 1 for a texture examined as it is, 2, 4 or 8 for one with a side
 * longer than XGL_SHAPE_SIDE, and 0 for one that cannot be examined: a side
 * still too long at XGL_SHAPE_REDUCE_MOST, or not that many times a whole
 * number of texels. */
static int XGL_ShapeReduction (int width, int height)
{
    int by;
    if (width <= 0 || height <= 0) return 0;
    for (by = 1; width / by > XGL_SHAPE_SIDE || height / by > XGL_SHAPE_SIDE; by *= 2)
        if (by == XGL_SHAPE_REDUCE_MOST) return 0;
    return width % by || height % by ? 0 : by;
}

/* The cells of the smooth mesh along one side of the texture. */
static int XGL_ShapeCells (int side)
{
    int cells, least;
    cells = side / XGL_SHAPE_GRID;
    least = side / 2 < XGL_SHAPE_FULL_CELLS ? side / 2 : XGL_SHAPE_FULL_CELLS;
    if (cells < least) cells = least;
    return cells > 1 ? cells : 1;
}

static void XGL_ShapeBox (int x0, int y0, int x1, int y1, double *sum)
{
    const double *a = XGL_SHAPE_TABLE(x1, y1), *b = XGL_SHAPE_TABLE(x1, y0);
    const double *c = XGL_SHAPE_TABLE(x0, y1), *d = XGL_SHAPE_TABLE(x0, y0);
    sum[0] = a[0] - b[0] - c[0] + d[0]; sum[1] = a[1] - b[1] - c[1] + d[1];
    sum[2] = a[2] - b[2] - c[2] + d[2]; sum[3] = a[3] - b[3] - c[3] + d[3];
}

/* The squared error of n texels about their mean color. */
static double XGL_ShapeError (const double *sum, int n)
{
    if (n <= 0) return 0;
    return sum[3] - (sum[0] * sum[0] + sum[1] * sum[1] + sum[2] * sum[2]) / n;
}

/* The sums of every column and of every row of a texture, color by color
 * and of the squares, in one pass. A line of 256 texels comes to less than
 * fifty million, so whole numbers hold them exactly. */
static unsigned int xgl_shape_columns[XGL_SHAPE_SIDE][4], xgl_shape_rows[XGL_SHAPE_SIDE][4];

static void XGL_ShapeLines (const byte *texels, int width, int height)
{
    const byte *color;
    unsigned int red, green, blue, squares, sum[4], *column;
    int x, y;
    memset(xgl_shape_columns, 0, (size_t)width * sizeof(xgl_shape_columns[0]));
    for (y = 0; y < height; ++y) {
        sum[0] = sum[1] = sum[2] = sum[3] = 0;
        column = xgl_shape_columns[0];
        for (x = 0; x < width; ++x, column += 4) {
            color = xgl_palette + 3 * *texels++;
            red = color[0]; green = color[1]; blue = color[2];
            squares = red * red + green * green + blue * blue;
            sum[0] += red; sum[1] += green; sum[2] += blue; sum[3] += squares;
            column[0] += red; column[1] += green; column[2] += blue; column[3] += squares;
        }
        memcpy(xgl_shape_rows[y], sum, sizeof(sum));
    }
}

/* Where the repeat should begin along one axis. A repeating pattern has no
 * natural edge, and a border through the middle of a shape would cut it in
 * two for nothing. Given the sums of the `length` lines that lie across the
 * axis, each of `across` texels, finds the pair of cuts that best divides
 * the ring of them into two runs and begins at one of them; zero when no
 * pair explains even a fiftieth of the texture. */
static int XGL_ShapeOrigin (unsigned int (*sums)[4], int length, int across)
{
    static double line[XGL_SHAPE_SIDE + 1][4];
    double total[4], part[4], rest[4], whole, best, gain;
    int i, j, c, n1, n2, origin, other, step, pass, from, to, low, high;
    for (c = 0; c < 4; ++c) line[0][c] = 0;
    for (i = 0; i < length; ++i)
        for (c = 0; c < 4; ++c) line[i + 1][c] = line[i][c] + sums[i][c];
    for (c = 0; c < 4; ++c) total[c] = line[length][c];
    whole = XGL_ShapeError(total, length * across);
    if (!(whole > 0)) return 0;
    best = 0; origin = other = 0;
    /* Every second or fourth place first, then the places about the best. */
    step = length >= 128 ? 4 : (length >= 64 ? 2 : 1);
    for (pass = 0; pass < 2; ++pass) {
        if (pass && step == 1) break;
        from = pass ? origin - step + 1 : 0; to = pass ? origin + step - 1 : length - 1;
        if (from < 0) from = 0;
        if (to > length - 1) to = length - 1;
        for (i = from; i <= to; i += pass ? 1 : step) {
            low = i + XGL_SHAPE_LEAST; high = i + length - XGL_SHAPE_LEAST;
            if (high > length) high = length;
            if (pass) {
                if (low < other - step + 1) low = other - step + 1;
                if (high > other + step - 1) high = other + step - 1;
            }
            for (j = low; j <= high; j += pass ? 1 : step) {
                for (c = 0; c < 4; ++c) { part[c] = line[j][c] - line[i][c]; rest[c] = total[c] - part[c]; }
                n1 = (j - i) * across; n2 = (length - (j - i)) * across;
                if (n1 <= 0 || n2 <= 0) continue;
                gain = whole - XGL_ShapeError(part, n1) - XGL_ShapeError(rest, n2);
                if (gain > best) { best = gain; origin = i; other = j; }
            }
        }
    }
    return best >= whole * .02 ? origin : 0;
}

/* The error of the ordinary kind of mesh on this texture: vertices every
 * XGL_SHAPE_GRID texels, or nearer along a short side, each the mean of a
 * box three quarters as wide as their spacing, colors running smoothly
 * between them. Every second texel is compared, the other ones on the next
 * row, so that a striped texture is judged fairly. */
static double XGL_ShapeSmooth (void)
{
    static float grid[17][17][3];
    /* Where each column lies among the grid's: the same for every row. */
    static float along[XGL_SHAPE_SIDE];
    static short column[XGL_SHAPE_SIDE][2];
    const unsigned int *texel;
    double sum[4], part[4], error;
    float fx, fy, value, difference;
    int w, h, gw, gh, gx, gy, nx, ny, x, y, c, half_x, half_y, x0, y0, x1, y1, i, j, skip, taken;
    w = xgl_shape.width; h = xgl_shape.height;
    gw = XGL_ShapeCells(w); gh = XGL_ShapeCells(h);
    half_x = (w / gw < XGL_SHAPE_GRID ? w / gw : XGL_SHAPE_GRID) * 3 / 8;
    half_y = (h / gh < XGL_SHAPE_GRID ? h / gh : XGL_SHAPE_GRID) * 3 / 8;
    if (half_x < 1) half_x = 1;
    if (half_y < 1) half_y = 1;
    for (gy = 0; gy < gh; ++gy)
        for (gx = 0; gx < gw; ++gx) {
            sum[0] = sum[1] = sum[2] = 0;
            /* The box about a grid point may run over the border, into the
             * next repeat: up to four rectangles of this one. */
            for (j = 0; j < 2; ++j)
                for (i = 0; i < 2; ++i) {
                    x0 = gx * w / gw - half_x; x1 = gx * w / gw + half_x;
                    y0 = gy * h / gh - half_y; y1 = gy * h / gh + half_y;
                    if (x1 - x0 > w) { x0 = 0; x1 = w; }
                    if (y1 - y0 > h) { y0 = 0; y1 = h; }
                    if (i == 0) {
                        if (x0 < 0) { x0 += w; x1 = w; } else if (x1 > w) x1 = w;
                    } else {
                        if (x0 >= 0 && x1 <= w) continue;
                        if (x0 < 0) x0 = 0; else { x1 -= w; x0 = 0; }
                    }
                    if (j == 0) {
                        if (y0 < 0) { y0 += h; y1 = h; } else if (y1 > h) y1 = h;
                    } else {
                        if (y0 >= 0 && y1 <= h) continue;
                        if (y0 < 0) y0 = 0; else { y1 -= h; y0 = 0; }
                    }
                    if (x1 <= x0 || y1 <= y0) continue;
                    XGL_ShapeBox(x0, y0, x1, y1, part);
                    for (c = 0; c < 3; ++c) sum[c] += part[c];
                }
            x0 = 2 * half_x < w ? 2 * half_x : w; y0 = 2 * half_y < h ? 2 * half_y : h;
            for (c = 0; c < 3; ++c) grid[gy][gx][c] = (float)(sum[c] / (x0 * y0));
        }
    for (x = 0; x < w; ++x) {
        fx = (float)x * gw / w;
        gx = (int)fx;
        along[x] = fx - gx;
        column[x][0] = (short)gx; column[x][1] = (short)((gx + 1) % gw);
    }
    error = 0; taken = 0;
    skip = w >= 32 && h >= 32 ? 2 : 1;
    for (y = 0; y < h; ++y) {
        if ((y & 31) == 31) XGL_AudioUpdate();
        fy = (float)y * gh / h;
        gy = (int)fy; fy -= gy; ny = (gy + 1) % gh;
        for (x = skip == 2 ? (y & 1) : 0; x < w; x += skip, ++taken) {
            fx = along[x]; gx = column[x][0]; nx = column[x][1];
            texel = XGL_SHAPE_TEXEL(x, y);
            for (c = 0; c < 3; ++c) {
                value = (grid[gy][gx][c] * (1 - fx) + grid[gy][nx][c] * fx) * (1 - fy) +
                        (grid[ny][gx][c] * (1 - fx) + grid[ny][nx][c] * fx) * fy;
                difference = value - (float)texel[c];
                error += difference * difference;
            }
        }
    }
    return taken ? sqrt(error / (3.0 * taken)) : 0;
}

/* Where a line that is not level crosses row y: the first column whose
 * center is on the far side if a > 0, or one past the last if a < 0. The
 * rounding is done in integers: the mathematics library's was a call for
 * every row of every line tried, in the innermost loop of the examination.
 * A line with b == 0 crosses every row at the same column. */
static int XGL_ShapeCross (float a, float b, float d, int y)
{
    float cross;
    int k;
    cross = (d - b * (y + .5f)) / a - .5f;
    k = (int)cross;
    if (a > 0) {
        if ((float)k < cross) ++k;
    } else {
        if ((float)k > cross) --k;
        ++k;
    }
    return k;
}

/* The columns [*low, *high) of a row, among [xl, xr), on the far side of
 * such a line, given where it crosses the row. */
static void XGL_ShapeSideAt (float a, int k, int xl, int xr, int *low, int *high)
{
    if (k < xl) k = xl;
    if (k > xr) k = xr;
    if (a > 0) { *low = k; *high = xr; }
    else { *low = xl; *high = k; }
}

/* The columns [*low, *high) of row y, among [xl, xr), whose centers lie on
 * the side of a line where a*x + b*y >= d. */
static void XGL_ShapeSide (float a, float b, float d, int y, int xl, int xr, int *low, int *high)
{
    if (a == 0) {
        *low = xl;
        *high = b * (y + .5f) >= d ? xr : xl;
        return;
    }
    XGL_ShapeSideAt(a, XGL_ShapeCross(a, b, d, y), xl, xr, low, high);
}

/* Sums over the far side of a line within a window of a part. */
static void XGL_ShapeFar (int index, float a, float b, float d,
                          int ya, int yb, int xa, int xb, double *far_sum, int *far_n)
{
    const xgl_shape_part_t *part = &xgl_shape.part[index];
    const short (*span)[2] = XGL_SHAPE_SPANS(index);
    const unsigned int *high_row, *low_row;
    unsigned int sum[3];
    double squares;
    int y, low, high, n, xl, xr, upright, cross;
    sum[0] = sum[1] = sum[2] = 0; squares = 0; n = 0;
    if (ya < part->y0) ya = part->y0;
    if (yb > part->y1) yb = part->y1;
    /* An upright line, as most are, crosses every row alike. */
    upright = a != 0 && b == 0;
    cross = upright ? XGL_ShapeCross(a, b, d, 0) : 0;
    for (y = ya; y < yb; ++y) {
        xl = span[y][0] > xa ? span[y][0] : xa; xr = span[y][1] < xb ? span[y][1] : xb;
        if (xl >= xr) continue;
        if (upright) XGL_ShapeSideAt(a, cross, xl, xr, &low, &high);
        else XGL_ShapeSide(a, b, d, y, xl, xr, &low, &high);
        if (high <= low) continue;
        high_row = XGL_SHAPE_ROW(high, y); low_row = XGL_SHAPE_ROW(low, y);
        sum[0] += high_row[0] - low_row[0]; sum[1] += high_row[1] - low_row[1];
        sum[2] += high_row[2] - low_row[2]; squares += high_row[3] - low_row[3];
        n += high - low;
    }
    far_sum[0] = sum[0]; far_sum[1] = sum[1]; far_sum[2] = sum[2]; far_sum[3] = squares;
    *far_n = n;
}

/* The same over a window that may run off the repeat and on from its
 * opposite edge, as the repeat does on a wall. */
static void XGL_ShapeFarRound (int index, float a, float b, float d,
                               int ya, int yb, int xa, int xb, double *far_sum, int *far_n)
{
    double sum[4];
    int w = xgl_shape.width, h = xgl_shape.height, kx, ky, x0, x1, y0, y1, n, c;
    if (xa >= 0 && xb <= w && ya >= 0 && yb <= h) {
        XGL_ShapeFar(index, a, b, d, ya, yb, xa, xb, far_sum, far_n);
        return;
    }
    far_sum[0] = far_sum[1] = far_sum[2] = far_sum[3] = 0; *far_n = 0;
    for (ky = -1; ky <= 1; ++ky) {
        y0 = ya > ky * h ? ya : ky * h; y1 = yb < (ky + 1) * h ? yb : (ky + 1) * h;
        if (y0 >= y1) continue;
        for (kx = -1; kx <= 1; ++kx) {
            x0 = xa > kx * w ? xa : kx * w; x1 = xb < (kx + 1) * w ? xb : (kx + 1) * w;
            if (x0 >= x1) continue;
            /* The line as it lies in that copy of the repeat. */
            XGL_ShapeFar(index, a, b, d - a * kx * w - b * ky * h, y0 - ky * h, y1 - ky * h,
                         x0 - kx * w, x1 - kx * w, sum, &n);
            for (c = 0; c < 4; ++c) far_sum[c] += sum[c];
            *far_n += n;
        }
    }
}

/* What cutting a part along a line would gain. */
static double XGL_ShapeTry (int index, float a, float b, float d, double whole)
{
    const xgl_shape_part_t *part = &xgl_shape.part[index];
    double far_sum[4], near_sum[4];
    int n, c;
    XGL_ShapeFar(index, a, b, d, part->y0, part->y1, part->x0, part->x1, far_sum, &n);
    if (n < 2 * XGL_SHAPE_LEAST || part->n - n < 2 * XGL_SHAPE_LEAST) return 0;
    for (c = 0; c < 4; ++c) near_sum[c] = part->sum[c] - far_sum[c];
    return whole - XGL_ShapeError(far_sum, n) - XGL_ShapeError(near_sum, part->n - n);
}

/* What taking out the band between two parallel lines would gain, for each
 * of the two pieces that adds. */
static double XGL_ShapeTryBand (int index, float a, float b, float low, float high, double whole)
{
    const xgl_shape_part_t *part = &xgl_shape.part[index];
    double first[4], second[4], near_sum[4], between[4];
    int n1, n2, c;
    XGL_ShapeFar(index, a, b, low, part->y0, part->y1, part->x0, part->x1, first, &n1);
    XGL_ShapeFar(index, a, b, high, part->y0, part->y1, part->x0, part->x1, second, &n2);
    if (n1 - n2 < 2 || n2 < 2 * XGL_SHAPE_LEAST || part->n - n1 < 2 * XGL_SHAPE_LEAST) return 0;
    for (c = 0; c < 4; ++c) { near_sum[c] = part->sum[c] - first[c]; between[c] = first[c] - second[c]; }
    return (whole - XGL_ShapeError(near_sum, part->n - n1) - XGL_ShapeError(between, n1 - n2) -
            XGL_ShapeError(second, n2)) * .5;
}

/* Whether the color steps across a line along its length: the difference
 * between a strip three texels wide either side of it must point the same
 * way in each quarter of the stretch that lies within the part's box, in
 * every quarter when strict and in all but one otherwise. A line that only
 * balances two unlike corners has no such step. */
static int XGL_ShapeEdgeHolds (int index, int family, float a, float b, float d, int strict)
{
    const xgl_shape_part_t *part = &xgl_shape.part[index];
    double outer[4], middle[4], inner[4], step[4][3], mean[3], dot, length2;
    float width, at, low, high, end, swap;
    int q, c, n0, n1, n2, valid[4], count, agree, ya, yb, xa, xb, from, to;
    width = 3 * (float)sqrt(a * a + b * b);
    low = (float)(family == 0 ? part->y0 : part->x0); high = (float)(family == 0 ? part->y1 : part->x1);
    if (family == 0 ? b != 0 : a != 0) {
        /* The heights (or columns) between which the line crosses the box. */
        if (family == 0) { at = (d - a * part->x0) / b; end = (d - a * part->x1) / b; }
        else { at = (d - b * part->y0) / a; end = (d - b * part->y1) / a; }
        if (at > end) { swap = at; at = end; end = swap; }
        if (at > low) low = at;
        if (end < high) high = end;
    }
    from = (int)floor(low); to = (int)ceil(high);
    if (to - from < 8) return 0;
    count = 0;
    mean[0] = mean[1] = mean[2] = 0;
    for (q = 0; q < 4; ++q) {
        ya = part->y0; yb = part->y1; xa = part->x0; xb = part->x1;
        if (family == 0) { ya = from + (to - from) * q / 4; yb = from + (to - from) * (q + 1) / 4; }
        else { xa = from + (to - from) * q / 4; xb = from + (to - from) * (q + 1) / 4; }
        XGL_ShapeFar(index, a, b, d - width, ya, yb, xa, xb, outer, &n0);
        XGL_ShapeFar(index, a, b, d, ya, yb, xa, xb, middle, &n1);
        XGL_ShapeFar(index, a, b, d + width, ya, yb, xa, xb, inner, &n2);
        valid[q] = n0 - n1 >= 2 && n1 - n2 >= 2;
        if (!valid[q]) continue;
        for (c = 0; c < 3; ++c) {
            step[q][c] = (middle[c] - inner[c]) / (n1 - n2) - (outer[c] - middle[c]) / (n0 - n1);
            mean[c] += step[q][c];
        }
        ++count;
    }
    if (count < 3) return 0;
    length2 = 0;
    for (c = 0; c < 3; ++c) { mean[c] /= count; length2 += mean[c] * mean[c]; }
    if (length2 < XGL_SHAPE_EDGE_STEP * XGL_SHAPE_EDGE_STEP) return 0;
    agree = 0;
    for (q = 0; q < 4; ++q) {
        if (!valid[q]) continue;
        dot = step[q][0] * mean[0] + step[q][1] * mean[1] + step[q][2] * mean[2];
        if (dot >= XGL_SHAPE_EDGE_AGREE * length2) ++agree;
    }
    if (strict) return count == 4 && agree == 4;
    return agree >= 3 && agree >= count - 1;
}

/* The line through two places on opposite sides of a part's box: on its top
 * and bottom for a cut that began upright (family 0), on its left and right
 * for one that began level. */
static void XGL_ShapeLine (const xgl_shape_part_t *part, int family, float p, float q,
                           float *a, float *b, float *d)
{
    if (family == 0) {
        *a = (float)(part->y1 - part->y0); *b = p - q;
        *d = *a * p + *b * part->y0;
    } else {
        *a = p - q; *b = (float)(part->x1 - part->x0);
        *d = *a * part->x0 + *b * p;
    }
}

/* For every upright cut and every level cut of a window of a part, the sums
 * over the far side, left in xgl_shape.far_sum. */
static void XGL_ShapeProfiles (int index, int ya, int yb, int xa, int xb)
{
    static unsigned int column[XGL_SHAPE_SIDE + 1][4];
    static int column_n[XGL_SHAPE_SIDE + 1];
    const xgl_shape_part_t *part = &xgl_shape.part[index];
    const short (*span)[2] = XGL_SHAPE_SPANS(index);
    const unsigned int *texel, *high_row, *low_row;
    double (*far_sum)[4];
    int *far_n;
    int c, k, x, y, xl, xr;
    if (part->rect) {
        /* A rectangle's parts are rectangles: four lookups each. */
        for (c = xa; c <= xb; ++c) {
            XGL_ShapeBox(c, ya, xb, yb, xgl_shape.far_sum[0][c]);
            xgl_shape.far_n[0][c] = (xb - c) * (yb - ya);
        }
        for (c = ya; c <= yb; ++c) {
            XGL_ShapeBox(xa, c, xb, yb, xgl_shape.far_sum[1][c]);
            xgl_shape.far_n[1][c] = (xb - xa) * (yb - c);
        }
        return;
    }
    if (ya < part->y0) ya = part->y0;
    if (yb > part->y1) yb = part->y1;
    /* Column sums over the window, then running sums from the right. */
    for (c = xa; c <= xb; ++c) {
        column[c][0] = column[c][1] = column[c][2] = column[c][3] = 0;
        column_n[c] = 0;
    }
    for (y = ya; y < yb; ++y) {
        xl = span[y][0] > xa ? span[y][0] : xa; xr = span[y][1] < xb ? span[y][1] : xb;
        if (xl >= xr) continue;
        texel = XGL_SHAPE_TEXEL(xl, y);
        for (x = xl; x < xr; ++x, texel += 4) {
            column[x][0] += texel[0]; column[x][1] += texel[1];
            column[x][2] += texel[2]; column[x][3] += texel[3];
            ++column_n[x];
        }
    }
    far_sum = xgl_shape.far_sum[0]; far_n = xgl_shape.far_n[0];
    for (k = 0; k < 4; ++k) far_sum[xb][k] = 0;
    far_n[xb] = 0;
    for (c = xb - 1; c >= xa; --c) {
        for (k = 0; k < 4; ++k) far_sum[c][k] = far_sum[c + 1][k] + column[c][k];
        far_n[c] = far_n[c + 1] + column_n[c];
    }
    /* Row sums, running from the bottom. */
    far_sum = xgl_shape.far_sum[1]; far_n = xgl_shape.far_n[1];
    for (k = 0; k < 4; ++k) far_sum[yb][k] = 0;
    far_n[yb] = 0;
    for (y = yb - 1; y >= ya; --y) {
        xl = span[y][0] > xa ? span[y][0] : xa; xr = span[y][1] < xb ? span[y][1] : xb;
        for (k = 0; k < 4; ++k) far_sum[y][k] = far_sum[y + 1][k];
        far_n[y] = far_n[y + 1];
        if (xl >= xr) continue;
        high_row = XGL_SHAPE_ROW(xr, y); low_row = XGL_SHAPE_ROW(xl, y);
        for (k = 0; k < 4; ++k) far_sum[y][k] += (double)(high_row[k] - low_row[k]);
        far_n[y] += xr - xl;
    }
}

/* Among the cuts of one family that were last profiled, between low and
 * high: the best single cut, and the best pair with a thin band between. */
static void XGL_ShapeFamily (int family, int low, int high, xgl_shape_cut_t *single, xgl_shape_cut_t *band)
{
    static double far_error[XGL_SHAPE_SIDE + 2];
    double (*far_sum)[4] = xgl_shape.far_sum[family];
    const int *far_n = xgl_shape.far_n[family];
    double near_sum[4], middle[4], whole, gain, near_error;
    int c, w, k, n, other;
    single->gain = single->total = 0; single->band = 0; single->d = single->d2 = 0;
    band->gain = band->total = 0; band->band = 1; band->d = band->d2 = 0;
    n = far_n[low];
    if (n < 4 * XGL_SHAPE_LEAST) return;
    whole = XGL_ShapeError(far_sum[low], n);
    /* Every band that ends at a place asks for the error beyond it. */
    for (c = low + XGL_SHAPE_LEAST; c <= high - XGL_SHAPE_LEAST; ++c)
        far_error[c] = XGL_ShapeError(far_sum[c], far_n[c]);
    for (c = low + XGL_SHAPE_LEAST; c <= high - XGL_SHAPE_LEAST; ++c) {
        if (far_n[c] < 2 * XGL_SHAPE_LEAST || n - far_n[c] < 2 * XGL_SHAPE_LEAST) continue;
        for (k = 0; k < 4; ++k) near_sum[k] = far_sum[low][k] - far_sum[c][k];
        near_error = XGL_ShapeError(near_sum, n - far_n[c]);
        gain = whole - near_error - far_error[c];
        if (gain > single->total) { single->total = single->gain = gain; single->d = (float)c; }
        for (w = 2; w <= XGL_SHAPE_BAND; ++w) {
            other = c + w;
            if (other > high - XGL_SHAPE_LEAST) break;
            if (far_n[other] < 2 * XGL_SHAPE_LEAST || far_n[c] - far_n[other] < 2) continue;
            for (k = 0; k < 4; ++k) middle[k] = far_sum[c][k] - far_sum[other][k];
            gain = whole - near_error - XGL_ShapeError(middle, far_n[c] - far_n[other]) -
                   far_error[other];
            if (gain > band->total) {
                band->total = gain; band->gain = gain * .5;
                band->d = (float)c; band->d2 = (float)other;
            }
        }
    }
}

/* A part's best division by upright or level cuts. */
static void XGL_ShapeBest (int index)
{
    xgl_shape_part_t *part = &xgl_shape.part[index];
    xgl_shape_cut_t single[2], band[2], *cut;
    int family;
    part->gain = part->total = 0; part->axis = 0; part->band = 0;
    part->a = 1; part->b = 0; part->d = part->d2 = -1;
    part->best[0] = part->best[1] = 0;
    if (part->n < 4 * XGL_SHAPE_LEAST) return;
    XGL_ShapeProfiles(index, part->y0, part->y1, part->x0, part->x1);
    XGL_ShapeFamily(0, part->x0, part->x1, &single[0], &band[0]);
    XGL_ShapeFamily(1, part->y0, part->y1, &single[1], &band[1]);
    cut = NULL;
    for (family = 0; family < 2; ++family) {
        part->best[family] = single[family].gain > band[family].gain ? single[family].gain : band[family].gain;
        if (single[family].gain > 0 && (!cut || single[family].gain > cut->gain)) {
            cut = &single[family]; part->axis = (byte)family;
        }
        if (band[family].gain > 0 && (!cut || band[family].gain > cut->gain)) {
            cut = &band[family]; part->axis = (byte)family;
        }
    }
    if (!cut) return;
    part->gain = (float)cut->gain; part->total = (float)cut->total; part->band = (byte)cut->band;
    part->a = part->axis ? 0.0f : 1.0f; part->b = part->axis ? 1.0f : 0.0f;
    part->d = cut->d; part->d2 = cut->d2;
}

/* What a tilted cut through two places gains, or, for half > 0, a band of
 * that half width about the line, per piece. Gives back the line and how
 * far the band's sides lie either way of it. */
static double XGL_ShapeTilted (int index, int family, float p, float q, float half,
                               double whole, float *a, float *b, float *d, float *shift)
{
    XGL_ShapeLine(&xgl_shape.part[index], family, p, q, a, b, d);
    *shift = 0;
    if (!(half > 0)) return XGL_ShapeTry(index, *a, *b, *d, whole);
    *shift = half * (family == 0 ? *a : *b);
    return XGL_ShapeTryBand(index, *a, *b, *d - *shift, *d + *shift, whole);
}

/* Move the ends of a tilted cut or band two texels, then one, at a time
 * while that gains. Never steeper than one across for one along. */
static double XGL_ShapeClimb (int index, int family, float half, double whole, double gain, float *line)
{
    const xgl_shape_part_t *part = &xgl_shape.part[index];
    double trial, best;
    float p, q, tp, tq, bp, bq, a, b, d, shift, reach;
    int step, pass, move;
    reach = (float)(family == 0 ? part->y1 - part->y0 : part->x1 - part->x0);
    p = line[0]; q = line[1];
    for (step = 2; step >= 1; --step)
        for (pass = 0; pass < 6; ++pass) {
            best = gain; bp = p; bq = q;
            for (move = 0; move < 4; ++move) {
                tp = p + ((move == 0) - (move == 1)) * step;
                tq = q + ((move == 2) - (move == 3)) * step;
                if (fabs(tq - tp) > reach) continue;
                trial = XGL_ShapeTilted(index, family, tp, tq, half, whole, &a, &b, &d, &shift);
                if (trial > best) { best = trial; bp = tp; bq = tq; }
            }
            if (!(best > gain)) break;
            gain = best; p = bp; q = bq;
        }
    line[0] = p; line[1] = q;
    return gain;
}

/* Whether the color steps across a corner cut along the whole of it, and
 * the corner is of one color. The strips three texels deep either side of
 * the cut, over the rows ya to yb that the corner has, must differ by a
 * clear step, the same way in every stretch: four stretches of a long cut,
 * two of a short one. And the corner's texels must lie nearer their own
 * mean than that step is high: a vein across a marble tile steps too, but
 * what it cuts off is no corner. */
static int XGL_ShapeCornerHolds (int index, float a, float b, float d, int ya, int yb)
{
    const xgl_shape_part_t *part = &xgl_shape.part[index];
    double outer[4], middle[4], inner[4], step[4][3], mean[3], dot, length2;
    float width;
    int q, c, n0, n1, n2, from, to, stretches;
    width = 3 * (float)sqrt(a * a + b * b);
    if (yb - ya < XGL_SHAPE_CORNER_LEAST) return 0;
    stretches = yb - ya >= 8 ? 4 : (yb - ya >= 4 ? 2 : 1);
    mean[0] = mean[1] = mean[2] = 0;
    for (q = 0; q < stretches; ++q) {
        from = ya + (yb - ya) * q / stretches; to = ya + (yb - ya) * (q + 1) / stretches;
        XGL_ShapeFar(index, a, b, d - width, from, to, part->x0, part->x1, outer, &n0);
        XGL_ShapeFar(index, a, b, d, from, to, part->x0, part->x1, middle, &n1);
        XGL_ShapeFar(index, a, b, d + width, from, to, part->x0, part->x1, inner, &n2);
        if (n0 - n1 < 2 || n1 - n2 < 1) return 0;
        for (c = 0; c < 3; ++c) {
            step[q][c] = (middle[c] - inner[c]) / (n1 - n2) - (outer[c] - middle[c]) / (n0 - n1);
            mean[c] += step[q][c];
        }
    }
    length2 = 0;
    for (c = 0; c < 3; ++c) { mean[c] /= stretches; length2 += mean[c] * mean[c]; }
    if (length2 < XGL_SHAPE_CORNER_STEP * XGL_SHAPE_CORNER_STEP) return 0;
    for (q = 0; q < stretches; ++q) {
        dot = step[q][0] * mean[0] + step[q][1] * mean[1] + step[q][2] * mean[2];
        if (dot < XGL_SHAPE_EDGE_AGREE * length2) return 0;
    }
    XGL_ShapeFar(index, a, b, d, ya, yb, part->x0, part->x1, inner, &n2);
    if (n2 < 2 * XGL_SHAPE_LEAST ||
        XGL_ShapeError(inner, n2) / (3.0 * n2) > XGL_SHAPE_CORNER_FLAT * XGL_SHAPE_CORNER_FLAT * length2 / 3.0) return 0;
    return 1;
}

/* A round or chamfered shape, once upright and level cuts have boxed it in,
 * has corners of another color. Try cutting each corner of the part's box
 * off at 45 degrees, at every size from XGL_SHAPE_CORNER_LEAST texels a leg
 * to half the box, and take the best such cut in place of the part's
 * upright or level one if it gains more and holds. Only the corner's own
 * rows have texels beyond the cut, so only they are summed. */
static void XGL_ShapeCorner (int index)
{
    xgl_shape_part_t *part = &xgl_shape.part[index];
    double whole, trial, best, far_sum[4], near_sum[4];
    float a, b, d, best_a = 0, best_b = 0, best_d = 0;
    int corner, legs, reach, w, h, found, ya, yb, far_n, c;
    w = part->x1 - part->x0; h = part->y1 - part->y0;
    if (part->n < 24 || w < 2 * XGL_SHAPE_CORNER_LEAST || h < 2 * XGL_SHAPE_CORNER_LEAST) return;
    whole = XGL_ShapeError(part->sum, part->n);
    reach = (w < h ? w : h) / 2;
    if (reach > XGL_SHAPE_CORNER_MOST) reach = XGL_SHAPE_CORNER_MOST;
    best = part->gain * XGL_SHAPE_TILT_WORTH; found = 0;
    for (corner = 0; corner < 4; ++corner) {
        a = (corner & 1) ? 1.0f : -1.0f; b = (corner & 2) ? 1.0f : -1.0f;
        for (legs = XGL_SHAPE_CORNER_LEAST; legs <= reach; ++legs) {
            /* The far side is the corner: the texels whose centers lie
             * within `legs` texels of it along both sides of the box. */
            d = a * ((corner & 1) ? part->x1 : part->x0) + b * ((corner & 2) ? part->y1 : part->y0) - legs - .5f;
            ya = (corner & 2) ? part->y1 - legs : part->y0; yb = ya + legs;
            XGL_ShapeFar(index, a, b, d, ya, yb, part->x0, part->x1, far_sum, &far_n);
            if (far_n < 2 * XGL_SHAPE_LEAST || part->n - far_n < 2 * XGL_SHAPE_LEAST) continue;
            for (c = 0; c < 4; ++c) near_sum[c] = part->sum[c] - far_sum[c];
            trial = whole - XGL_ShapeError(far_sum, far_n) - XGL_ShapeError(near_sum, part->n - far_n);
            if (!(trial > best) || !XGL_ShapeCornerHolds(index, a, b, d, ya, yb)) continue;
            best = trial; best_a = a; best_b = b; best_d = d; found = 1;
        }
    }
    if (!found) return;
    part->gain = part->total = (float)best;
    part->axis = 2; part->band = 0;
    part->a = best_a; part->b = best_b; part->d = part->d2 = best_d;
}

/* A sloping outline shows as a middling upright or level cut. To find the
 * slope, the edge, or the thin band, is located separately in the two
 * halves of the part; if it lies in different places, the line through both
 * is tried and adjusted, and kept if it is worth more than the upright cut
 * and the color steps across it. Done only for a part about to be cut. */
static void XGL_ShapeTilt (int index)
{
    xgl_shape_part_t *part = &xgl_shape.part[index];
    const short (*span)[2] = XGL_SHAPE_SPANS(index);
    xgl_shape_cut_t single[2], band[2];
    double whole, gain, trial, cx, cy;
    float line[2], at[2], a, b, d, shift, slope, half, low_d, high_d, unit, other, lo, hi, best_d;
    int family, low, high, middle, half_index, banded, w, side, e, y, rows, found;
    part->tilted = 1;
    if (part->n < 64 || part->x1 - part->x0 < 6 || part->y1 - part->y0 < 6) return;
    whole = XGL_ShapeError(part->sum, part->n);
    for (family = 0; family < 2; ++family) {
        if (!(part->best[family] > 0)) continue;
        low = family == 0 ? part->y0 : part->x0; high = family == 0 ? part->y1 : part->x1;
        middle = (low + high) / 2;
        for (half_index = 0; half_index < 2; ++half_index) {
            if (family == 0) {
                XGL_ShapeProfiles(index, half_index ? middle : low, half_index ? high : middle, part->x0, part->x1);
                XGL_ShapeFamily(0, part->x0, part->x1, &single[half_index], &band[half_index]);
            } else {
                XGL_ShapeProfiles(index, part->y0, part->y1, half_index ? middle : low, half_index ? high : middle);
                XGL_ShapeFamily(1, part->y0, part->y1, &single[half_index], &band[half_index]);
            }
        }
        banded = band[0].gain > single[0].gain && band[1].gain > single[1].gain &&
                 fabs((band[0].d2 - band[0].d) - (band[1].d2 - band[1].d)) <= 3;
        if (banded) {
            at[0] = (band[0].d + band[0].d2) * .5f; at[1] = (band[1].d + band[1].d2) * .5f;
            half = ((band[0].d2 - band[0].d) + (band[1].d2 - band[1].d)) * .25f;
        } else {
            if (!(single[0].gain > 0) || !(single[1].gain > 0)) continue;
            at[0] = single[0].d; at[1] = single[1].d; half = 0;
        }
        if (fabs(at[1] - at[0]) < XGL_SHAPE_TILT_LEAST) continue;
        /* The two places are the line's at a quarter and three quarters. */
        slope = (at[1] - at[0]) * .5f;
        line[0] = at[0] - slope; line[1] = at[1] + slope;
        if (!banded) { line[0] = (float)floor(line[0] + .5f); line[1] = (float)floor(line[1] + .5f); }
        if (fabs(line[1] - line[0]) > (float)(high - low)) continue;
        gain = XGL_ShapeTilted(index, family, line[0], line[1], half, whole, &a, &b, &d, &shift);
        gain = XGL_ShapeClimb(index, family, half, whole, gain, line);
        if (line[0] == line[1] || !(gain > part->gain * XGL_SHAPE_TILT_WORTH)) continue;
        XGL_ShapeTilted(index, family, line[0], line[1], half, whole, &a, &b, &d, &shift);
        if (!XGL_ShapeEdgeHolds(index, family, a, b, d - shift, 1) ||
            (banded && !XGL_ShapeEdgeHolds(index, family, a, b, d + shift, 0))) continue;
        low_d = d - shift; high_d = d + shift;
        if (!banded) {
            /* One side of a thin band, perhaps: look for the other, parallel
             * to it and within a few texels either way. */
            unit = family == 0 ? a : b;
            for (side = -1; side <= 1; side += 2)
                for (w = 2; w <= XGL_SHAPE_BAND; ++w) {
                    other = d + side * w * unit;
                    lo = side < 0 ? other : d; hi = side < 0 ? d : other;
                    trial = XGL_ShapeTryBand(index, a, b, lo, hi, whole);
                    if (trial > gain && XGL_ShapeEdgeHolds(index, family, a, b, other, 0)) {
                        gain = trial; banded = 1; low_d = lo; high_d = hi;
                    }
                }
        }
        part->gain = (float)gain; part->total = (float)(banded ? gain * 2 : gain);
        part->axis = 2; part->band = (byte)banded;
        part->a = a; part->b = b; part->d = low_d; part->d2 = high_d;
    }
    if (!part->sides) return;
    /* An outline is often a thin line of its own color along the edge it
     * outlines: beside each tilted side of the part, try a cut parallel to
     * it a few texels in. */
    cx = cy = 0; rows = 0;
    for (y = part->y0; y < part->y1; ++y)
        if (span[y][0] < span[y][1]) { cx += (span[y][0] + span[y][1]) * .5; cy += y + .5; ++rows; }
    if (!rows) return;
    cx /= rows; cy /= rows;
    for (e = 0; e < part->sides; ++e) {
        a = part->side[e][0]; b = part->side[e][1]; d = part->side[e][2];
        unit = (float)sqrt(a * a + b * b);
        if (a * cx + b * cy < d) unit = -unit;
        gain = part->gain * XGL_SHAPE_TILT_WORTH; found = 0; best_d = d;
        for (w = 2; w <= XGL_SHAPE_SIDE_REACH; ++w) {
            other = d + w * unit;
            trial = XGL_ShapeTry(index, a, b, other, whole);
            if (trial > gain) { gain = trial; best_d = other; found = 1; }
        }
        if (!found || !XGL_ShapeEdgeHolds(index, fabs(a) >= fabs(b) ? 0 : 1, a, b, best_d, 0)) continue;
        part->gain = part->total = (float)gain;
        part->axis = 2; part->band = 0;
        part->a = a; part->b = b; part->d = part->d2 = best_d;
    }
}

/* The color a set of texels is drawn in, from their sums and number at
 * each level of brightness: the mean with the darkest and the brightest
 * fifth left out, or of all of them when they are few. */
static void XGL_ShapeTrimmedColor (unsigned int (*bins)[4], unsigned int n, byte *color)
{
    double sum[3], take;
    unsigned int skip, keep, seen, used, count;
    int c, level;
    if (!n) return;
    skip = n < 16 ? 0 : (unsigned int)(n * XGL_SHAPE_TRIM);
    keep = n - 2 * skip;
    sum[0] = sum[1] = sum[2] = 0; seen = used = 0;
    for (level = 0; level < 256 && used < keep; ++level) {
        count = bins[level][3];
        if (!count) continue;
        if (seen + count <= skip) { seen += count; continue; }
        /* The part of this level's texels that falls in the kept range. */
        take = (double)count;
        if (seen < skip) take -= skip - seen;
        if (used + take > keep) take = keep - used;
        for (c = 0; c < 3; ++c) sum[c] += bins[level][c] * (take / count);
        used += (unsigned int)(take + .5);
        seen += count;
    }
    if (used) for (c = 0; c < 3; ++c) color[c] = (byte)(sum[c] / used + .5);
}

/* The color a piece is drawn in: the mean of its texels with the darkest
 * and the brightest fifth left out. A thin line or a few bright specks that
 * no cut has yet taken out then do not tint the whole piece: it shows the
 * color of what mostly fills it. */
static void XGL_ShapeBodyColor (int index)
{
    static unsigned int bins[256][4];
    xgl_shape_part_t *part = &xgl_shape.part[index];
    const short (*span)[2] = XGL_SHAPE_SPANS(index);
    const unsigned int *texel;
    int x, y, level;
    if (part->n < 16) return;
    memset(bins, 0, sizeof(bins));
    for (y = part->y0; y < part->y1; ++y) {
        if (span[y][0] >= span[y][1]) continue;
        texel = XGL_SHAPE_TEXEL(span[y][0], y);
        for (x = span[y][0]; x < span[y][1]; ++x, texel += 4) {
            level = (int)((texel[0] * 77 + texel[1] * 150 + texel[2] * 29) >> 8);
            bins[level][0] += texel[0]; bins[level][1] += texel[1]; bins[level][2] += texel[2];
            ++bins[level][3];
        }
    }
    XGL_ShapeTrimmedColor(bins, (unsigned int)part->n, part->color);
}

/* Give a part the texels of its parent on one side of the parent's cut. */
static void XGL_ShapeTake (int index, int parent, int far)
{
    xgl_shape_part_t *part = &xgl_shape.part[index];
    const xgl_shape_part_t *from = &xgl_shape.part[parent];
    const short (*source)[2] = XGL_SHAPE_SPANS(parent);
    short (*span)[2] = XGL_SHAPE_SPANS(index);
    const unsigned int *high_row, *low_row;
    int y, low, high, c, upright, cross;
    memset(part, 0, sizeof(*part));
    part->child[0] = part->child[1] = -1;
    part->x0 = xgl_shape.width; part->y0 = xgl_shape.height;
    memset(span, 0, (size_t)xgl_shape.height * sizeof(span[0]));
    upright = from->a != 0 && from->b == 0;
    cross = upright ? XGL_ShapeCross(from->a, from->b, from->d, 0) : 0;
    for (y = from->y0; y < from->y1; ++y) {
        if (source[y][0] >= source[y][1]) continue;
        if (upright) XGL_ShapeSideAt(from->a, cross, source[y][0], source[y][1], &low, &high);
        else XGL_ShapeSide(from->a, from->b, from->d, y, source[y][0], source[y][1], &low, &high);
        if (!far) {
            /* The rest of the row: it lies wholly to one side of the far part. */
            if (high <= low) { low = source[y][0]; high = source[y][1]; }
            else if (low == source[y][0]) { low = high; high = source[y][1]; }
            else { high = low; low = source[y][0]; }
        }
        if (high <= low) continue;
        span[y][0] = (short)low; span[y][1] = (short)high;
        high_row = XGL_SHAPE_ROW(high, y); low_row = XGL_SHAPE_ROW(low, y);
        for (c = 0; c < 4; ++c) part->sum[c] += (double)(high_row[c] - low_row[c]);
        part->n += high - low;
        if (low < part->x0) part->x0 = low;
        if (high > part->x1) part->x1 = high;
        if (y < part->y0) part->y0 = y;
        part->y1 = y + 1;
    }
    if (!part->n) { part->x0 = part->x1 = from->x0; part->y0 = part->y1 = from->y0; }
    part->rect = (byte)(from->rect && from->axis < 2);
    for (c = 0; c < 3; ++c)
        part->color[c] = part->n ? (byte)(part->sum[c] / part->n + .5) : from->color[c];
    if (from->axis == 2) {
        part->side[0][0] = from->a; part->side[0][1] = from->b; part->side[0][2] = from->d;
        part->sides = 1;
    }
    for (c = 0; c < from->sides && part->sides < 2; ++c) {
        memcpy(part->side[part->sides], from->side[c], sizeof(part->side[0]));
        ++part->sides;
    }
}

/* For one row of the texture in hand: each texel and its two neighbors
 * along the row added together, in each color. The texture repeats. */
static void XGL_ShapeAcross (int y, unsigned short (*sums)[3])
{
    const unsigned int *texel, *left, *right;
    int x, w;
    w = xgl_shape.width;
    texel = XGL_SHAPE_TEXEL(0, y);
    left = texel + 4 * (w - 1);
    for (x = 0; x < w; ++x, left = texel, texel += 4) {
        right = x + 1 < w ? texel + 4 : XGL_SHAPE_TEXEL(0, y);
        sums[x][0] = (unsigned short)(left[0] + texel[0] + right[0]);
        sums[x][1] = (unsigned short)(left[1] + texel[1] + right[1]);
        sums[x][2] = (unsigned short)(left[2] + texel[2] + right[2]);
    }
}

/* The grain of the texture in hand: the mean square, over its texels and
 * the three colors, of what each texel differs by from the mean of the nine
 * about it, itself among them. Such a mean keeps a ninth of the grain it is
 * taken over, so what is left is eight ninths, and is scaled up for it. The
 * texture repeats, and so do the nine. In whole numbers: nine times the
 * texel less the sum of the nine, squared, is 81 times the square wanted. */
static double XGL_ShapeGrain (void)
{
    static unsigned short across[3][XGL_SHAPE_SIDE][3];
    unsigned short (*above)[3], (*level)[3], (*below)[3], (*spare)[3];
    const unsigned int *texel;
    double total;
    unsigned int row;
    int x, y, c, w, h, difference;
    w = xgl_shape.width; h = xgl_shape.height;
    above = across[0]; level = across[1]; below = across[2];
    XGL_ShapeAcross(h - 1, above);
    XGL_ShapeAcross(0, level);
    total = 0;
    for (y = 0; y < h; ++y) {
        if ((y & 63) == 63) XGL_AudioUpdate();
        XGL_ShapeAcross(y + 1 < h ? y + 1 : 0, below);
        texel = XGL_SHAPE_TEXEL(0, y);
        /* A row's squares come to under 2 to the 32nd: 256 texels, three
         * colors, and at most 9 times 255 squared in each. */
        row = 0;
        for (x = 0; x < w; ++x, texel += 4)
            for (c = 0; c < 3; ++c) {
                difference = 9 * (int)texel[c] - (above[x][c] + level[x][c] + below[x][c]);
                row += (unsigned int)(difference * difference);
            }
        total += row;
        spare = above; above = level; level = below; below = spare;
    }
    return total / (81.0 * 3.0 * w * h) * (9.0 / 8.0);
}

/* Whether pieces that leave so much error describe the texture distinctly
 * better than the smooth mesh, which leaves `smooth`: they leave under
 * `share` of it.
 *
 * Grain is error that neither can show, and where there is much of it the
 * one leaves hardly less than the other, however clear the texture's shapes
 * are: stone blocks, tiles and planks have their joints, and failed. When
 * textures are judged by it too, one also passes if, the grain left out of
 * both errors, the pieces leave under the share asked for that; by as much
 * more as `share` is more than XGL_SHAPE_BETTER. A texture that passes the
 * first way is never failed by the second. */
static int XGL_ShapeBetter (double pieces_error, double smooth, double share)
{
    double pieces2, smooth2, grain_share;
    if (pieces_error < smooth * share) return 1;
    if (!(xgl_shape_grain > 0)) return 0;
    smooth2 = smooth * smooth - xgl_shape.grain;
    if (smooth2 < XGL_SHAPE_GRAIN_LEAST) return 0;
    pieces2 = pieces_error * pieces_error - xgl_shape.grain;
    grain_share = xgl_shape_grain + (share - XGL_SHAPE_BETTER);
    return (pieces2 > 0 ? pieces2 : 0) < smooth2 * grain_share * grain_share;
}

/* Whether the texture in hand is drawn as pieces that leave so much error,
 * where the smooth mesh leaves `smooth`.
 *
 * A wall material is laid over a wall again and again, and what tells is
 * its color and its grain: it is drawn as pieces only if they describe it
 * distinctly better, and by a level of color at least. A picture is a
 * texture the map shows whole, a door, a sign, a switch, a window: what
 * tells there is its outlines, which pieces keep sharp and a smooth mesh
 * blurs, though the two leave much the same error. It is drawn as pieces
 * whenever they leave no more than the mesh does. Whatever passes as a
 * material passes as a picture. */
static int XGL_ShapeVerdict (double pieces_error, double smooth)
{
    if (xgl_shape.picture) return pieces_error <= smooth;
    return XGL_ShapeBetter(pieces_error, smooth, XGL_SHAPE_BETTER) && smooth - pieces_error >= XGL_SHAPE_MARGIN;
}

/* Whether upright and level cuts came near enough for tilted ones to be
 * worth trying. */
static int XGL_ShapeHopeful (double pieces_error, double smooth)
{
    if (xgl_shape.picture) return pieces_error <= smooth * XGL_SHAPE_PICTURE_HOPE;
    return XGL_ShapeBetter(pieces_error, smooth, XGL_SHAPE_HOPE);
}

/* Figures.
 *
 * Straight cuts across a part box a disc or a star in and leave it a flight
 * of steps. Where xgl_figures.c finds a closed figure in the texture, the
 * division is cut along the figure's own sides instead: each side is a
 * straight line like any tilted cut, and a part is cut along the sides that
 * cross it, one after another, until none does. What is left of the part
 * lies wholly inside the figure or wholly outside it. The cuts are made in
 * every part the figure reaches, all at one turn, and count as one thing:
 * each is given the gain of them all for a piece added and the figure's
 * width, so that a wall makes all of them or none, and a step of detail
 * does not end among them.
 *
 * A figure takes its turn among the other cuts by that gain, but no later
 * than the verdict: the texture is judged with its figures in. And the
 * division with figures is kept only if it leaves less error than the one
 * without, which is made as it always was. */
/* The sides of one figure, in every repeat of it that reaches the repeat
 * being divided. */
#define XGL_SHAPE_EDGES (4 * XGL_FIGURE_CORNERS)
/* Stretches of sides in hand while a figure is carved. */
#define XGL_SHAPE_STRETCHES 8192
/* A stretch of a side shorter than this, in texels, cuts nothing; a point
 * this near a line is on it; and one side splits another that passes this
 * far either way of it. */
#define XGL_SHAPE_STRETCH_LEAST .75f
#define XGL_SHAPE_STRETCH_ON .01f
#define XGL_SHAPE_STRETCH_SPLIT .25f

typedef struct {
    float from[2], along[2], length;
} xgl_shape_edge_t;
/* The stretch of a side from low to high, as shares of its length. */
typedef struct {
    float low, high;
    short edge;
} xgl_shape_stretch_t;

static xgl_figure_t xgl_shape_figure[XGL_FIGURES + XGL_SHAPE_ARCS];
static xgl_shape_part_t xgl_shape_kept[XGL_SHAPE_NODES];
static struct {
    xgl_shape_edge_t edge[XGL_SHAPE_EDGES];
    xgl_shape_stretch_t stretch[XGL_SHAPE_STRETCHES];
    int edges, used, figure, room, added;
    double gain;
} xgl_shape_carve;

/* How far the point of a side at share t of its length lies past a line. */
static float XGL_ShapeFigurePast (const xgl_shape_edge_t *edge, float t, float a, float b, float d)
{
    return a * (edge->from[0] + t * edge->along[0]) + b * (edge->from[1] + t * edge->along[1]) - d;
}

/* What of a stretch lies on one side of a line: where a*x + b*y >= d for
 * side 1. Returns 0 when too little does, or the stretch runs along it. */
static int XGL_ShapeFigureClip (xgl_shape_stretch_t *stretch, float a, float b, float d, int side)
{
    const xgl_shape_edge_t *edge = &xgl_shape_carve.edge[stretch->edge];
    float v0, v1, span;
    v0 = XGL_ShapeFigurePast(edge, stretch->low, a, b, d);
    v1 = XGL_ShapeFigurePast(edge, stretch->high, a, b, d);
    if (!side) { v0 = -v0; v1 = -v1; }
    if (v0 <= XGL_SHAPE_STRETCH_ON && v1 <= XGL_SHAPE_STRETCH_ON) return 0;
    span = stretch->high - stretch->low;
    if (v0 < 0) stretch->low += span * -v0 / (v1 - v0);
    else if (v1 < 0) stretch->high -= span * -v1 / (v0 - v1);
    return (stretch->high - stretch->low) * edge->length >= XGL_SHAPE_STRETCH_LEAST;
}

/* The line a side lies along: the part's own kind of cut where it is
 * upright or level, so that it is drawn as those are. */
static int XGL_ShapeFigureLine (const xgl_shape_edge_t *edge, float *a, float *b, float *d)
{
    *a = edge->along[1] / edge->length; *b = -edge->along[0] / edge->length;
    *d = *a * edge->from[0] + *b * edge->from[1];
    if (fabs(*b) < 1e-4f) { *d /= *a; *a = 1; *b = 0; return 0; }
    if (fabs(*a) < 1e-4f) { *d /= *b; *a = 0; *b = 1; return 1; }
    return 2;
}

/* Of the stretches in a part, the one to cut along first: the one whose
 * line splits the fewest of the others, and of those the longest. */
static int XGL_ShapeFigureChoose (int first, int count)
{
    const xgl_shape_stretch_t *stretch, *other;
    const xgl_shape_edge_t *edge;
    float a, b, d, v0, v1, length, best_length;
    int i, j, splits, best, best_splits;
    best = first; best_splits = count; best_length = -1;
    for (i = first; i < first + count; ++i) {
        stretch = &xgl_shape_carve.stretch[i];
        XGL_ShapeFigureLine(&xgl_shape_carve.edge[stretch->edge], &a, &b, &d);
        splits = 0;
        for (j = first; j < first + count; ++j) {
            if (j == i) continue;
            other = &xgl_shape_carve.stretch[j];
            edge = &xgl_shape_carve.edge[other->edge];
            v0 = XGL_ShapeFigurePast(edge, other->low, a, b, d);
            v1 = XGL_ShapeFigurePast(edge, other->high, a, b, d);
            if ((v0 > XGL_SHAPE_STRETCH_SPLIT && v1 < -XGL_SHAPE_STRETCH_SPLIT) ||
                (v0 < -XGL_SHAPE_STRETCH_SPLIT && v1 > XGL_SHAPE_STRETCH_SPLIT)) ++splits;
        }
        length = (stretch->high - stretch->low) * xgl_shape_carve.edge[stretch->edge].length;
        if (splits < best_splits || (splits == best_splits && length > best_length)) {
            best = i; best_splits = splits; best_length = length;
        }
    }
    return best;
}

/* Cut a part that has no cut along a side. Returns 1 when it is cut; 0 when
 * the line has all the part's texels to one side; -1 when there is no room
 * for more pieces. */
static int XGL_ShapeFigureCut (int index, const xgl_shape_edge_t *edge)
{
    xgl_shape_part_t *part = &xgl_shape.part[index], was;
    int first = xgl_shape.count;
    if (xgl_shape_carve.room < 1 || first + 2 > XGL_SHAPE_NODES) return -1;
    was = *part;
    part->axis = (byte)XGL_ShapeFigureLine(edge, &part->a, &part->b, &part->d);
    part->d2 = -1; part->band = part->paired = part->second = 0;
    XGL_ShapeTake(first, index, 0);
    XGL_ShapeTake(first + 1, index, 1);
    if (!xgl_shape.part[first].n || !xgl_shape.part[first + 1].n) {
        *part = was;
        return 0;
    }
    part->child[0] = (short)first; part->child[1] = (short)(first + 1);
    part->tilted = 1;
    part->figure = (byte)(xgl_shape_carve.figure + 1);
    part->total = (float)(XGL_ShapeError(part->sum, part->n) -
                          XGL_ShapeError(xgl_shape.part[first].sum, xgl_shape.part[first].n) -
                          XGL_ShapeError(xgl_shape.part[first + 1].sum, xgl_shape.part[first + 1].n));
    xgl_shape_carve.gain += part->total;
    xgl_shape.count += 2;
    --xgl_shape_carve.room; ++xgl_shape_carve.added;
    return 1;
}

/* Carve the stretches that lie in a part into it and into the parts it has
 * been cut into. Returns 0 when there is no room to finish. */
static int XGL_ShapeFigureWalk (int index, int first, int count)
{
    xgl_shape_part_t *part = &xgl_shape.part[index];
    xgl_shape_stretch_t *stretch;
    int side, i, n, start, pick, cut;
    if (part->child[0] < 0) {
        for (;;) {
            if (!count) return 1;
            pick = XGL_ShapeFigureChoose(first, count);
            cut = XGL_ShapeFigureCut(index, &xgl_shape_carve.edge[xgl_shape_carve.stretch[pick].edge]);
            if (cut < 0) return 0;
            if (cut) break;
            xgl_shape_carve.stretch[pick] = xgl_shape_carve.stretch[first + --count];
        }
    }
    for (side = 0; side < 2; ++side) {
        start = xgl_shape_carve.used; n = 0;
        for (i = 0; i < count; ++i) {
            if (xgl_shape_carve.used == XGL_SHAPE_STRETCHES) return 0;
            stretch = &xgl_shape_carve.stretch[xgl_shape_carve.used];
            *stretch = xgl_shape_carve.stretch[first + i];
            if (XGL_ShapeFigureClip(stretch, part->a, part->b, part->d, side)) { ++xgl_shape_carve.used; ++n; }
        }
        if (n && !XGL_ShapeFigureWalk(part->child[side], start, n)) return 0;
        xgl_shape_carve.used = start;
    }
    return 1;
}

/* Put the division back as it was before a figure was carved into it,
 * when it had so many parts. */
static void XGL_ShapeFigureUndo (int count)
{
    memcpy(xgl_shape.part, xgl_shape_kept, (size_t)count * sizeof(xgl_shape.part[0]));
    xgl_shape.count = count;
}

/* Carve a figure into the division as it stands, adding at most `room`
 * pieces. Returns the pieces added, with what they gain in all; 0 when the
 * figure cuts nothing or will not fit, and the division is as it was. */
static int XGL_ShapeFigureCarve (int number, int room, double *gain)
{
    static const float border[4][3] = {{1, 0, 0}, {1, 0, 0}, {0, 1, 0}, {0, 1, 0}};
    const xgl_figure_t *figure = &xgl_shape_figure[number];
    xgl_shape_edge_t *edge;
    xgl_shape_stretch_t *stretch;
    float sx, sy, d;
    int before, kx, ky, ring, rings, first, corners, i, j, k, n, w, h;
    w = xgl_shape.width; h = xgl_shape.height;
    before = xgl_shape.count;
    xgl_shape_carve.edges = 0;
    rings = 1 + figure->holes;
    for (ky = -1; ky <= 1; ++ky)
        for (kx = -1; kx <= 1; ++kx) {
            sx = (float)(kx * w - xgl_shape.origin[0]); sy = (float)(ky * h - xgl_shape.origin[1]);
            /* A disc's corners may lie a little outside its texels' box. */
            if (figure->box[2] + sx <= -2 || figure->box[0] + sx >= w + 2 ||
                figure->box[3] + sy <= -2 || figure->box[1] + sy >= h + 2) continue;
            first = 0;
            for (ring = 0; ring < rings; ++ring) {
                corners = ring ? figure->hole[ring - 1] : figure->outline;
                for (i = 0; i < corners; ++i) {
                    if (xgl_shape_carve.edges == XGL_SHAPE_EDGES) return 0;
                    j = i + 1 < corners ? i + 1 : 0;
                    edge = &xgl_shape_carve.edge[xgl_shape_carve.edges];
                    edge->from[0] = figure->corner[first + i][0] + sx;
                    edge->from[1] = figure->corner[first + i][1] + sy;
                    edge->along[0] = figure->corner[first + j][0] - figure->corner[first + i][0];
                    edge->along[1] = figure->corner[first + j][1] - figure->corner[first + i][1];
                    edge->length = (float)sqrt(edge->along[0] * edge->along[0] + edge->along[1] * edge->along[1]);
                    if (edge->length >= XGL_SHAPE_STRETCH_LEAST) ++xgl_shape_carve.edges;
                }
                first += corners;
            }
        }
    /* What of each side lies in the repeat. */
    n = 0;
    for (i = 0; i < xgl_shape_carve.edges; ++i) {
        stretch = &xgl_shape_carve.stretch[n];
        stretch->edge = (short)i; stretch->low = 0; stretch->high = 1;
        for (k = 0; k < 4; ++k) {
            d = k == 1 ? (float)w : (k == 3 ? (float)h : 0);
            if (!XGL_ShapeFigureClip(stretch, border[k][0], border[k][1], d, !(k & 1))) break;
        }
        if (k == 4) ++n;
    }
    if (!n) return 0;
    memcpy(xgl_shape_kept, xgl_shape.part, (size_t)before * sizeof(xgl_shape.part[0]));
    xgl_shape_carve.figure = number; xgl_shape_carve.room = room;
    xgl_shape_carve.added = 0; xgl_shape_carve.gain = 0;
    xgl_shape_carve.used = n;
    if (!XGL_ShapeFigureWalk(0, 0, n) || !xgl_shape_carve.added) {
        XGL_ShapeFigureUndo(before);
        return 0;
    }
    for (i = 0; i < xgl_shape.count; ++i)
        if (xgl_shape.part[i].figure == number + 1 && (i >= before || xgl_shape_kept[i].child[0] < 0))
            xgl_shape.part[i].gain = (float)(xgl_shape_carve.gain / xgl_shape_carve.added);
    *gain = xgl_shape_carve.gain;
    return xgl_shape_carve.added;
}

/* The figure still to be carved that gains most; -1 when there is none.
 * The round corners of the picture come before the others. */
static int XGL_ShapeFigureNext (void)
{
    int i, next = -1;
    for (i = xgl_shape.figures - xgl_shape.arcs; i < xgl_shape.figures; ++i)
        if (xgl_shape.figure_pending[i] && (next < 0 || xgl_shape.figure_gain[i] > xgl_shape.figure_gain[next]))
            next = i;
    if (next >= 0) return next;
    for (i = 0; i < xgl_shape.figures; ++i)
        if (xgl_shape.figure_pending[i] && (next < 0 || xgl_shape.figure_gain[i] > xgl_shape.figure_gain[next]))
            next = i;
    return next;
}

/* Look the texture over for figures. Returns how many there are to carve. */
static int XGL_ShapeFiguresFind (const byte *texels, int width, int height)
{
    const xgl_figure_t *figure;
    int i, count, longer;
    count = XGL_FiguresFind(texels, width, height, xgl_palette, xgl_shape_figure, XGL_FIGURES);
    for (i = 0; i < count; ++i) {
        figure = &xgl_shape_figure[i];
        longer = figure->box[2] - figure->box[0] > figure->box[3] - figure->box[1] ?
                 figure->box[2] - figure->box[0] : figure->box[3] - figure->box[1];
        xgl_shape.figure_width[i] = longer > 0 ? (float)figure->area / longer : 0;
    }
    return count;
}

/* The ways a cut round a curve leans: one texel across for two along, 45
 * degrees, and two across for one along. */
static const float xgl_shape_lean[3][2] = {{1, 2}, {1, 1}, {2, 1}};

/* Whether a cut across a corner of a picture lies along a curve there, and
 * the corner it cuts off is of one color. `window` is the corner's quarter
 * of the picture; the cut has texels beyond it in rows ya to yb and columns
 * xa to xb. The strips three texels deep either side of the cut are looked
 * at in four stretches along it: along its rows, or along its columns when
 * it lies nearer level than upright.
 *
 * A straight cut only touches a curve, so the color steps across it where
 * it touches: clearly, in two stretches or more that lie together. In the
 * others the curve has left the cut, and both strips are of the corner's
 * own color. A block with square corners steps at the ends of the cut and
 * not between, and does not hold. Nor does a corner whose texels lie
 * farther from their own mean than the step is high. */
static int XGL_ShapeArcHolds (int index, float a, float b, float d, int ya, int yb, int xa, int xb,
                              const int *window)
{
    double outer[4], middle[4], inner[4], cap[4], step[4][3], in[4][3], out[4][3], length2, far2, dot;
    float width;
    int q, c, n, n0, n1, n2, from, to, level, low, high, present[4], first, last, count, best;
    width = 3 * (float)sqrt(a * a + b * b);
    level = fabs(b) > fabs(a);
    low = level ? xa : ya; high = level ? xb : yb;
    if (high - low < 8) return 0;
    XGL_ShapeFarRound(index, a, b, d, ya, yb, window[0], window[1], cap, &n);
    if (n < 2 * XGL_SHAPE_LEAST) return 0;
    for (q = 0; q < 4; ++q) {
        from = low + (high - low) * q / 4; to = low + (high - low) * (q + 1) / 4;
        if (level) {
            XGL_ShapeFarRound(index, a, b, d - width, window[2], window[3], from, to, outer, &n0);
            XGL_ShapeFarRound(index, a, b, d, window[2], window[3], from, to, middle, &n1);
            XGL_ShapeFarRound(index, a, b, d + width, window[2], window[3], from, to, inner, &n2);
        } else {
            XGL_ShapeFarRound(index, a, b, d - width, from, to, window[0], window[1], outer, &n0);
            XGL_ShapeFarRound(index, a, b, d, from, to, window[0], window[1], middle, &n1);
            XGL_ShapeFarRound(index, a, b, d + width, from, to, window[0], window[1], inner, &n2);
        }
        /* A stretch with too little either side of the cut says nothing. */
        present[q] = n0 - n1 >= 2 && n1 - n2 >= 1;
        if (!present[q]) continue;
        /* Both strips as they differ from the corner's own color. */
        for (c = 0; c < 3; ++c) {
            in[q][c] = (middle[c] - inner[c]) / (n1 - n2) - cap[c] / n;
            out[q][c] = (outer[c] - middle[c]) / (n0 - n1) - cap[c] / n;
            step[q][c] = in[q][c] - out[q][c];
        }
    }
    /* The clearest step is the curve's, where the cut touches it. */
    best = -1; length2 = 0;
    for (q = 0; q < 4; ++q) {
        if (!present[q]) continue;
        far2 = step[q][0] * step[q][0] + step[q][1] * step[q][1] + step[q][2] * step[q][2];
        if (best < 0 || far2 > length2) { best = q; length2 = far2; }
    }
    if (length2 < XGL_SHAPE_ARC_STEP * XGL_SHAPE_ARC_STEP) return 0;
    first = 4; last = -1; count = 0;
    for (q = 0; q < 4; ++q) {
        if (!present[q]) continue;
        far2 = in[q][0] * in[q][0] + in[q][1] * in[q][1] + in[q][2] * in[q][2];
        if (far2 > XGL_SHAPE_ARC_CAP * XGL_SHAPE_ARC_CAP * length2) return 0;
        dot = step[q][0] * step[best][0] + step[q][1] * step[best][1] + step[q][2] * step[best][2];
        if (dot >= XGL_SHAPE_EDGE_AGREE * length2) {
            if (first > q) first = q;
            last = q; ++count;
            continue;
        }
        far2 = out[q][0] * out[q][0] + out[q][1] * out[q][1] + out[q][2] * out[q][2];
        if (far2 > XGL_SHAPE_ARC_CAP * XGL_SHAPE_ARC_CAP * length2) return 0;
    }
    if (count < 2 || last - first + 1 != count) return 0;
    return XGL_ShapeError(cap, n) / (3.0 * n) <= XGL_SHAPE_ARC_FLAT * XGL_SHAPE_ARC_FLAT * length2 / 3.0;
}

/* The best cut across one corner of a picture that leans one way: the one
 * that gains most of those that hold, with a longer leg of `least` to
 * `reach` texels. Returns that leg; 0 when none holds. `whole` is the
 * error of the part the corner is in, undivided. */
static int XGL_ShapeArcBest (int index, int corner, int k, const int *window, int least, int reach, double whole)
{
    const xgl_shape_part_t *part = &xgl_shape.part[index];
    double trial, best, far_sum[4], near_sum[4];
    float a, b, d;
    int legs, across, along, rows, columns, ya, yb, xa, xb, far_n, c, found;
    across = (int)xgl_shape_lean[k][0]; along = (int)xgl_shape_lean[k][1];
    a = (corner & 1) ? xgl_shape_lean[k][0] : -xgl_shape_lean[k][0];
    b = (corner & 2) ? xgl_shape_lean[k][1] : -xgl_shape_lean[k][1];
    best = 0; found = 0;
    for (legs = least; legs <= reach; ++legs) {
        /* The far side is the corner: the texels whose centers lie within
         * the legs of it. Only its own rows and columns have any. */
        d = a * window[corner & 1] + b * window[2 + ((corner >> 1) & 1)] - legs - .5f;
        rows = (legs + along - 1) / along; columns = (legs + across - 1) / across;
        ya = (corner & 2) ? window[3] - rows : window[2]; yb = ya + rows;
        xa = (corner & 1) ? window[1] - columns : window[0]; xb = xa + columns;
        XGL_ShapeFarRound(index, a, b, d, ya, yb, window[0], window[1], far_sum, &far_n);
        if (far_n < 2 * XGL_SHAPE_LEAST || part->n - far_n < 2 * XGL_SHAPE_LEAST) continue;
        for (c = 0; c < 4; ++c) near_sum[c] = part->sum[c] - far_sum[c];
        trial = whole - XGL_ShapeError(far_sum, far_n) - XGL_ShapeError(near_sum, part->n - far_n);
        if (!(trial > best) || !XGL_ShapeArcHolds(index, a, b, d, ya, yb, xa, xb, window)) continue;
        best = trial; found = legs;
    }
    return found;
}

/* Keep of a polygon what lies where a*u + b*v >= t. */
static int XGL_ShapeArcClip (float (*in)[2], int count, float a, float b, float t, float (*out)[2])
{
    float v0, v1, share;
    int i, j, n = 0;
    for (i = 0; i < count; ++i) {
        j = i + 1 < count ? i + 1 : 0;
        v0 = a * in[i][0] + b * in[i][1] - t; v1 = a * in[j][0] + b * in[j][1] - t;
        if (v0 >= 0) { out[n][0] = in[i][0]; out[n][1] = in[i][1]; ++n; }
        if ((v0 > 0 && v1 < 0) || (v0 < 0 && v1 > 0)) {
            share = v0 / (v0 - v1);
            out[n][0] = in[i][0] + share * (in[j][0] - in[i][0]);
            out[n][1] = in[i][1] + share * (in[j][1] - in[i][1]);
            ++n;
        }
    }
    return n;
}

/* The round corners of a picture: see XGL_SHAPE_ARC_LEAST. Each is put
 * after the `first` figures there are as a figure of its own, the corner of
 * the texture and the points where its cuts meet, to be carved as figures
 * are. Returns how many. The part looked at is the whole repeat, or the
 * near half of a mirrored one, as it was before any cut: its sums and rows
 * stay as they were through a division. */
static int XGL_ShapeArcs (int first)
{
    const xgl_shape_part_t *part;
    xgl_figure_t *figure;
    double whole;
    float offset[3], ring[2][12][2], chain[8][2], swap[2], u, v, x, y, area;
    int index, corner, k, n, i, j, lines, arcs, w, h, across, along, reach, from, to, window[4], px, py, legs[3];
    index = xgl_shape.mirror ? 1 : 0;
    part = &xgl_shape.part[index];
    whole = XGL_ShapeError(part->sum, part->n);
    /* Where the texture's own corners lie in the repeat as it is laid. */
    px = (xgl_shape.width - xgl_shape.origin[0]) % xgl_shape.width;
    py = (xgl_shape.height - xgl_shape.origin[1]) % xgl_shape.height;
    /* Each corner has its quarter of the picture, which may run off the
     * repeat as laid and on from its opposite edge. */
    w = xgl_shape.width / 2; h = xgl_shape.height / 2;
    if (w < XGL_SHAPE_ARC_LEAST || h < XGL_SHAPE_ARC_LEAST) return 0;
    arcs = 0;
    for (corner = 0; corner < 4 && arcs < XGL_SHAPE_ARCS; ++corner) {
        /* A mirrored picture's right-hand corners are in its far half,
         * which is the near half's mirror image, cut for cut. */
        if (xgl_shape.mirror && (corner & 1)) continue;
        window[0] = (corner & 1) ? px - w : px; window[1] = window[0] + w;
        window[2] = (corner & 2) ? py - h : py; window[3] = window[2] + h;
        offset[0] = offset[1] = offset[2] = 0;
        /* The cut at 45 degrees first: the others lie either side of it. */
        reach = w < h ? w : h;
        if (reach > XGL_SHAPE_ARC_MOST) reach = XGL_SHAPE_ARC_MOST;
        legs[1] = XGL_ShapeArcBest(index, corner, 1, window, XGL_SHAPE_ARC_LEAST, reach, whole);
        if (!legs[1]) continue;
        /* The cut lies between the texels it parts: those whose centers
         * are within the legs of the corner, and the next. */
        offset[1] = legs[1] + .5f;
        lines = 1;
        /* A cut that leans touches the curve further along one side: it
         * reaches further there than the first, and less far than would
         * leave the first nothing of the curve. */
        for (k = 0; k < 3; k += 2) {
            across = (int)xgl_shape_lean[k][0]; along = (int)xgl_shape_lean[k][1];
            reach = w * across < h * along ? w * across : h * along;
            if (reach > 2 * legs[1] - 1) reach = 2 * legs[1] - 1;
            if (reach > 2 * XGL_SHAPE_ARC_MOST) reach = 2 * XGL_SHAPE_ARC_MOST;
            legs[k] = XGL_ShapeArcBest(index, corner, k, window, legs[1] + legs[1] / 8 + 1, reach, whole);
            if (!legs[k]) continue;
            /* Leaning, the outermost texels the search took for the
             * corner have their centers on the line it tried. The cut is
             * put half a step nearer the corner, where it passes through
             * no center, and a mirrored half is parted as its twin is.
             * Nearer and not farther: placed where each alone gains most,
             * the cuts together take more than the curve cuts off. */
            offset[k] = (float)legs[k];
            ++lines;
        }
        /* Both together must leave the first its part of the curve. */
        if (lines == 3 && legs[0] + legs[2] > 3 * legs[1]) {
            offset[legs[0] > legs[2] ? 0 : 2] = 0;
            --lines;
        }
        if (lines < 2) continue;
        /* What is left of the quarter, from its corner, within every cut;
         * in texels from the corner along both sides. */
        ring[0][0][0] = 0; ring[0][0][1] = 0; ring[0][1][0] = (float)w; ring[0][1][1] = 0;
        ring[0][2][0] = (float)w; ring[0][2][1] = (float)h; ring[0][3][0] = 0; ring[0][3][1] = (float)h;
        n = 4; from = 0;
        for (k = 0; k < 3; ++k) {
            if (!(offset[k] > 0)) continue;
            to = !from;
            n = XGL_ShapeArcClip(ring[from], n, xgl_shape_lean[k][0], xgl_shape_lean[k][1], offset[k], ring[to]);
            from = to;
        }
        /* Its corners that lie on a cut follow the curve, from one side of
         * the picture round to the other. */
        j = 0;
        for (i = 0; i < n && j < 8; ++i) {
            u = ring[from][i][0]; v = ring[from][i][1];
            for (k = 0; k < 3; ++k)
                if (offset[k] > 0 && fabs(xgl_shape_lean[k][0] * u + xgl_shape_lean[k][1] * v - offset[k]) < .01f) break;
            if (k == 3) continue;
            chain[j][0] = u; chain[j][1] = v; ++j;
        }
        if (j < 3) continue;
        for (i = 1; i < j; ++i)
            for (k = i; k > 0 && chain[k][0] > chain[k - 1][0]; --k) {
                memcpy(swap, chain[k], sizeof(swap)); memcpy(chain[k], chain[k - 1], sizeof(swap));
                memcpy(chain[k - 1], swap, sizeof(swap));
            }
        /* The figure, in the texture's own texels as figures are. */
        figure = &xgl_shape_figure[first + arcs];
        memset(figure, 0, sizeof(*figure));
        figure->corner[0][0] = (float)((corner & 1) ? xgl_shape.width : 0);
        figure->corner[0][1] = (float)((corner & 2) ? xgl_shape.height : 0);
        for (i = 0; i < j; ++i) {
            figure->corner[1 + i][0] = (corner & 1) ? xgl_shape.width - chain[i][0] : chain[i][0];
            figure->corner[1 + i][1] = (corner & 2) ? xgl_shape.height - chain[i][1] : chain[i][1];
        }
        figure->outline = j + 1;
        figure->box[0] = figure->box[2] = (int)figure->corner[0][0];
        figure->box[1] = figure->box[3] = (int)figure->corner[0][1];
        for (i = 1; i <= j; ++i) {
            x = figure->corner[i][0]; y = figure->corner[i][1];
            if (x < figure->box[0]) figure->box[0] = (int)floor(x);
            if (x > figure->box[2]) figure->box[2] = (int)ceil(x);
            if (y < figure->box[1]) figure->box[1] = (int)floor(y);
            if (y > figure->box[3]) figure->box[3] = (int)ceil(y);
        }
        area = (float)fabs(XGL_FigureArea2(figure->corner, figure->outline)) * .5f;
        figure->area = (int)area;
        XGL_FigureForward(figure->corner, figure->outline);
        k = figure->box[2] - figure->box[0] > figure->box[3] - figure->box[1] ?
            figure->box[2] - figure->box[0] : figure->box[3] - figure->box[1];
        xgl_shape.figure_width[first + arcs] = k > 0 ? area / k : 0;
        ++arcs;
    }
    return arcs;
}

/* Divide the repeat, most telling cut first, and say whether the texture
 * has shapes. First with upright and level cuts only, as far as the verdict
 * looks: a texture nowhere near having shapes is left at that. One that may
 * have them is divided again from the start with tilted cuts and corners
 * cut off, and, if the verdict holds, all the way. But the most telling
 * cut at each turn is not always the best in the end, and tilting must not
 * lose what plain cuts had: if the pieces then describe the texture worse,
 * where the verdict looks, than the first go's did, it is divided a third
 * time as at first, to the end. */
static int XGL_ShapeDivide (double smooth)
{
    xgl_shape_part_t *part, *rest_part;
    double whole, rest, pieces_error, plain_error, texels, stop_gain, gained;
    int i, best, leaves, pass, tilt, worse, first, judged, structured, enough, w, h, figure, added, cut;
    int twice, nodes_most;
    w = xgl_shape.width; h = xgl_shape.height;
    /* Of mirrored halves only one is cut here: each cut made stands for
     * two, and gains twice, and there is room for half as many. leaves and
     * rest are of the whole repeat as it will be. */
    twice = xgl_shape.mirror ? 2 : 1;
    nodes_most = xgl_shape.mirror ? XGL_SHAPE_NODES / 2 + 1 : XGL_SHAPE_NODES;
    texels = 3.0 * w * h;
    /* As many pieces as the triangles of the smooth mesh would pay for. */
    enough = (int)(2 * XGL_ShapeCells(w) * XGL_ShapeCells(h) / XGL_SHAPE_PIECE_TRIANGLES);
    if (enough < 2) enough = 2;
    /* A cut removes less in all from a small texture, which has fewer
     * texels, than from the same picture at full size. */
    stop_gain = XGL_SHAPE_STOP_GAIN * w * h / XGL_ShapeArea(w, h);
    part = &xgl_shape.part[0];
    whole = XGL_ShapeError(part->sum, part->n);
    structured = worse = 0;
    plain_error = 0;
    for (pass = 0; pass < 3; ++pass) {
        tilt = pass == 1;
        xgl_shape.count = 1; leaves = 1; rest = whole; judged = 0;
        part = &xgl_shape.part[0];
        part->child[0] = part->child[1] = -1; part->tilted = part->paired = 0;
        part->figure = 0;
        XGL_ShapeBest(0);
        pieces_error = sqrt(whole / texels);
        /* Each figure is weighed by what it gains carved alone, and must
         * gain what any cut must. */
        xgl_shape.carved = xgl_shape.arcs_carved = 0;
        for (i = 0; i < xgl_shape.figures; ++i) {
            if (!pass) {
                added = XGL_ShapeFigureCarve(i, XGL_SHAPE_PIECES - 1, &gained);
                xgl_shape.figure_gain[i] = added ? (float)(gained / added) : 0;
                if (added) XGL_ShapeFigureUndo(1);
            }
            xgl_shape.figure_pending[i] = (byte)(xgl_shape.figure_gain[i] >= XGL_SHAPE_STOP * w * h &&
                                                 xgl_shape.figure_gain[i] >= stop_gain);
        }
        if (xgl_shape.mirror) {
            /* The cut between the halves, whatever it gains; the far half
             * is never cut. */
            part = &xgl_shape.part[0];
            part->a = 1; part->b = 0; part->d = (float)(w / 2); part->d2 = 0;
            part->axis = 0; part->band = 0; part->gain = part->total = 0;
            XGL_ShapeTake(1, 0, 0);
            XGL_ShapeTake(2, 0, 1);
            part->child[0] = 1; part->child[1] = 2;
            xgl_shape.count = 3; leaves = 2;
            rest = XGL_ShapeError(xgl_shape.part[1].sum, xgl_shape.part[1].n) +
                   XGL_ShapeError(xgl_shape.part[2].sum, xgl_shape.part[2].n);
            part->gain = part->total = (float)(whole - rest);
            pieces_error = sqrt((rest > 0 ? rest : 0) / texels);
            XGL_ShapeBest(1);
            if (tilt) XGL_ShapeCorner(1);
        }
        while (leaves + twice <= XGL_SHAPE_PIECES && xgl_shape.count + 2 <= nodes_most) {
            XGL_AudioUpdate();
            best = -1;
            for (i = 0; i < xgl_shape.count; ++i)
                if (xgl_shape.part[i].child[0] < 0 && xgl_shape.part[i].gain > 0 &&
                    (best < 0 || xgl_shape.part[i].gain > xgl_shape.part[best].gain)) best = i;
            cut = best >= 0 && xgl_shape.part[best].gain >= XGL_SHAPE_STOP * w * h &&
                  !(judged && xgl_shape.part[best].gain < stop_gain);
            figure = XGL_ShapeFigureNext();
            if (figure >= 0 && (!cut || xgl_shape.figure_gain[figure] >= xgl_shape.part[best].gain ||
                                figure >= xgl_shape.figures - xgl_shape.arcs ||
                                (!judged && leaves + 1 >= enough))) {
                /* A figure's turn: before the cut that gains less, and
                 * before the verdict in any case. A round corner of the
                 * picture has its turn before every cut: upright and
                 * level cuts made first would take the corner away in
                 * steps and leave the curve nothing to gain. */
                xgl_shape.figure_pending[figure] = 0;
                first = xgl_shape.count;
                added = XGL_ShapeFigureCarve(figure, (XGL_SHAPE_PIECES - leaves) / twice, &gained);
                if (added && (gained / added < XGL_SHAPE_STOP * w * h || gained / added < stop_gain)) {
                    /* Among the cuts made already it gains too little. */
                    XGL_ShapeFigureUndo(first);
                    added = 0;
                }
                if (!added) continue;
                xgl_shape.figure_run[xgl_shape.carved][0] = (short)((first - 1) / 2 + 1);
                xgl_shape.figure_run[xgl_shape.carved][1] = (short)((xgl_shape.count - 1) / 2);
                ++xgl_shape.carved;
                if (figure >= xgl_shape.figures - xgl_shape.arcs) ++xgl_shape.arcs_carved;
                leaves += twice * added; rest -= twice * gained;
                for (i = first; i < xgl_shape.count; ++i) {
                    if (xgl_shape.part[i].child[0] >= 0) continue;
                    XGL_ShapeBest(i);
                    if (tilt) XGL_ShapeCorner(i);
                }
                if (judged) continue;
                if (XGL_ShapeFigureNext() >= 0 && leaves + 1 >= enough) continue;
                cut = 0;
            } else if (!cut) break;
            if (cut) {
            part = &xgl_shape.part[best];
            if (tilt && !part->tilted) XGL_ShapeTilt(best);
            first = xgl_shape.count;
            XGL_ShapeTake(first, best, 0);
            XGL_ShapeTake(first + 1, best, 1);
            part->child[0] = (short)first; part->child[1] = (short)(first + 1);
            xgl_shape.count += 2; leaves += twice;
            rest -= twice * part->total;
            if (part->band && xgl_shape.count + 2 <= nodes_most) {
                /* The band's other side, cut from the far part at once. */
                rest_part = &xgl_shape.part[first + 1];
                rest_part->a = part->a; rest_part->b = part->b; rest_part->d = part->d2;
                rest_part->axis = part->axis; rest_part->gain = part->gain;
                rest_part->second = rest_part->tilted = 1;
                part->paired = 1;
                XGL_ShapeTake(xgl_shape.count, first + 1, 0);
                XGL_ShapeTake(xgl_shape.count + 1, first + 1, 1);
                rest_part->child[0] = (short)xgl_shape.count;
                rest_part->child[1] = (short)(xgl_shape.count + 1);
                XGL_ShapeBest(first);
                XGL_ShapeBest(xgl_shape.count); XGL_ShapeBest(xgl_shape.count + 1);
                if (tilt) {
                    XGL_ShapeCorner(first);
                    XGL_ShapeCorner(xgl_shape.count); XGL_ShapeCorner(xgl_shape.count + 1);
                }
                xgl_shape.count += 2; leaves += twice;
            } else {
                part->band = 0;
                XGL_ShapeBest(first); XGL_ShapeBest(first + 1);
                if (tilt) { XGL_ShapeCorner(first); XGL_ShapeCorner(first + 1); }
            }
            }
            if (judged) continue;
            pieces_error = sqrt((rest > 0 ? rest : 0) / texels);
            if (leaves < enough) continue;
            judged = 1;
            structured = XGL_ShapeVerdict(pieces_error, smooth);
            if (tilt && pieces_error > plain_error * (1 + 1e-9)) { worse = 1; break; }
            /* Tilting may yet win a near miss, so the first pass ends here. */
            if (!pass || !structured) break;
        }
        xgl_shape.rest = rest;
        if (!judged) {
            structured = XGL_ShapeVerdict(pieces_error, smooth);
            if (tilt && pieces_error > plain_error * (1 + 1e-9)) worse = 1;
        }
        if (!pass) {
            plain_error = pieces_error;
            if (!XGL_ShapeHopeful(pieces_error, smooth)) break;
        } else if (!worse) break;
    }
    return structured;
}

/* About how many texels across a part is: its area over its longer side. */
static float XGL_ShapeWidth (const xgl_shape_part_t *part)
{
    int longer = part->x1 - part->x0 > part->y1 - part->y0 ? part->x1 - part->x0 : part->y1 - part->y0;
    return longer > 0 ? (float)part->n / longer : 0;
}

/* Whether two parts are matched: see XGL_SHAPE_MATCH_LEAST. */
static int XGL_ShapeAlike (const xgl_shape_part_t *a, const xgl_shape_part_t *b)
{
    int c, size, other, slack;
    for (c = 0; c < 2; ++c) {
        size = c ? a->y1 - a->y0 : a->x1 - a->x0;
        other = c ? b->y1 - b->y0 : b->x1 - b->x0;
        slack = (size > other ? size : other) / XGL_SHAPE_MATCH_BOX;
        if (slack < 1) slack = 1;
        if (abs(size - other) > slack) return 0;
    }
    for (c = 0; c < 3; ++c)
        if (abs((int)a->color[c] - (int)b->color[c]) > XGL_SHAPE_MATCH_COLOR) return 0;
    return 1;
}

/* For each number of cuts, first found first, whether making just so many
 * would show some of a set of matched pieces and not the rest: parted[k]
 * for k cuts. A piece is shown when the cuts that bound it are all made.
 * The parts are those of the division just made, with their colors as they
 * will be drawn. */
static void XGL_ShapeMatched (byte *parted)
{
    static short parent[XGL_SHAPE_NODES], set[XGL_SHAPE_NODES], member[XGL_SHAPE_NODES];
    static byte shown[XGL_SHAPE_NODES];
    const xgl_shape_part_t *part, *from;
    int cuts, count, sets, members, i, j, k, m, c, apart, nested, seen, most, made;
    cuts = (xgl_shape.count - 1) / 2;
    if (cuts > XGL_SHAPE_PIECES - 1) cuts = XGL_SHAPE_PIECES - 1;
    /* The parts that so many cuts can make. */
    count = 2 * cuts + 1;
    memset(parted, 0, XGL_SHAPE_PIECES);
    parent[0] = -1;
    for (i = 0; i < count; ++i) {
        part = &xgl_shape.part[i];
        if (part->child[0] < 0 || part->child[1] >= count) continue;
        parent[part->child[0]] = parent[part->child[1]] = (short)i;
    }
    /* set: 0 for a part that may be one of a set, -1 for one that may not,
     * and then the number of its set. */
    set[0] = -1;
    for (i = 1; i < count; ++i) {
        part = &xgl_shape.part[i]; from = &xgl_shape.part[parent[i]];
        apart = 0;
        for (c = 0; c < 3; ++c)
            if (abs((int)part->color[c] - (int)from->color[c]) >= XGL_SHAPE_MATCH_APART) apart = 1;
        set[i] = (short)(apart && part->n >= XGL_SHAPE_MATCH_LEAST &&
            part->n >= XGL_SHAPE_MATCH_SHARE * xgl_shape.width * xgl_shape.height &&
            part->n * XGL_SHAPE_MATCH_MOST < xgl_shape.width * xgl_shape.height ? 0 : -1);
    }
    sets = 0;
    for (i = 1; i < count; ++i) {
        if (set[i]) continue;
        members = 0;
        member[members++] = (short)i;
        for (j = i + 1; j < count; ++j) {
            if (set[j] || !XGL_ShapeAlike(&xgl_shape.part[i], &xgl_shape.part[j])) continue;
            /* Not one inside another: those are one thing seen twice. */
            nested = 0;
            for (m = 0; m < members && !nested; ++m) {
                for (k = j; k > 0 && k != member[m]; k = parent[k]) {}
                if (k == member[m]) nested = 1;
                for (k = member[m]; k > 0 && k != j; k = parent[k]) {}
                if (k == j) nested = 1;
            }
            if (!nested) member[members++] = (short)j;
        }
        if (members < 2) continue;
        ++sets;
        for (m = 0; m < members; ++m) set[member[m]] = (short)sets;
    }
    if (!sets) return;
    for (k = 1; k < cuts; ++k) {
        most = 2 * k;
        shown[0] = 1;
        for (i = 1; i < count; ++i) {
            /* Its parent is there and cut: a band's two cuts are made
             * together or not at all. */
            from = &xgl_shape.part[parent[i]];
            made = from->child[1] <= most &&
                (!from->paired || xgl_shape.part[from->child[1]].child[1] <= most);
            shown[i] = (byte)(shown[parent[i]] && made);
        }
        for (j = 1; j <= sets && !parted[k]; ++j) {
            seen = members = 0;
            for (i = 1; i < count; ++i)
                if (set[i] == j) { ++members; seen += shown[i]; }
            if (seen && seen < members) parted[k] = 1;
        }
    }
}

/* Whether a texture is nearly its own mirror image, left to right: see
 * XGL_SHAPE_MIRROR_NEAR. Its sides must divide into blocks. */
static int XGL_ShapeMirrored (const byte *texels, int width, int height)
{
    static unsigned int block[(XGL_SHAPE_SIDE / 4) * (XGL_SHAPE_SIDE / 4)][3];
    const unsigned int *near, *far;
    const byte *rgb;
    unsigned int *sum;
    double mean[3], apart, spread, off;
    int across, down, x, y, c;
    if (width < 32 || (width & 7) || (height & 3) || width > XGL_SHAPE_SIDE || height > XGL_SHAPE_SIDE) return 0;
    across = width / 4; down = height / 4;
    memset(block, 0, (size_t)across * down * sizeof(block[0]));
    mean[0] = mean[1] = mean[2] = 0;
    for (y = 0; y < height; ++y)
        for (x = 0; x < width; ++x) {
            rgb = xgl_palette + 3 * texels[y * width + x];
            sum = block[(y >> 2) * across + (x >> 2)];
            sum[0] += rgb[0]; sum[1] += rgb[1]; sum[2] += rgb[2];
            mean[0] += rgb[0]; mean[1] += rgb[1]; mean[2] += rgb[2];
        }
    for (c = 0; c < 3; ++c) mean[c] /= across * down;
    apart = spread = 0;
    for (y = 0; y < down; ++y)
        for (x = 0; x < across / 2; ++x) {
            near = block[y * across + x]; far = block[y * across + across - 1 - x];
            for (c = 0; c < 3; ++c) {
                off = (double)near[c] - far[c]; apart += off * off;
                off = near[c] - mean[c]; spread += off * off;
                off = far[c] - mean[c]; spread += off * off;
            }
        }
    return spread > 0 && apart <= XGL_SHAPE_MIRROR_NEAR * spread;
}

/* The figures found in a texture that is to be divided as mirrored halves:
 * those of the near half are kept, and their number returned; those of
 * the far half are their mirror images and come of themselves. -1, and
 * every figure as it was, when the texture cannot be divided so for its
 * figures: one lies across the middle or the border, where the halves
 * meet, or one of the far half has none like it in the near half. */
static int XGL_ShapeMirrorFigures (int count, int width)
{
    const xgl_figure_t *figure, *other;
    float middle, place, level;
    int i, j, k, kept;
    for (i = 0; i < count; ++i) {
        figure = &xgl_shape_figure[i];
        for (k = -1; k <= 3; ++k)
            if (figure->box[0] < k * width * .5f && figure->box[2] > k * width * .5f) return -1;
    }
    for (i = 0; i < count; ++i) {
        figure = &xgl_shape_figure[i];
        middle = (figure->box[0] + figure->box[2]) * .5f;
        middle -= width * (float)floor(middle / width);
        if (middle < width * .5f) continue;
        level = (figure->box[1] + figure->box[3]) * .5f;
        for (j = 0; j < count; ++j) {
            other = &xgl_shape_figure[j];
            place = (other->box[0] + other->box[2]) * .5f;
            place -= width * (float)floor(place / width);
            if (place < width * .5f && fabs(width - middle - place) <= 2 &&
                fabs((other->box[1] + other->box[3]) * .5f - level) <= 2) break;
        }
        if (j == count) return -1;
    }
    kept = 0;
    for (i = 0; i < count; ++i) {
        figure = &xgl_shape_figure[i];
        middle = (figure->box[0] + figure->box[2]) * .5f;
        middle -= width * (float)floor(middle / width);
        if (middle >= width * .5f) continue;
        if (kept != i) {
            xgl_shape_figure[kept] = xgl_shape_figure[i];
            xgl_shape.figure_width[kept] = xgl_shape.figure_width[i];
        }
        ++kept;
    }
    return kept;
}

/* How far the division just made is from the texture with each number of
 * pieces, 1 to XGL_SHAPE_PIECES, as its cuts were made: the squared error
 * of the pieces each in its mean color, and less than nothing for a number
 * it does not come to. A mirrored division comes only to even numbers, a
 * cut and its mirror image at a time, and its far half is measured as it
 * is, not as the near half would have it. */
static void XGL_ShapeCurve (double *curve)
{
    static double near[XGL_SHAPE_NODES], far[XGL_SHAPE_NODES], gained[XGL_SHAPE_NODES];
    const xgl_shape_part_t *part;
    const short (*span)[2];
    const unsigned int *from, *to;
    double sum[4];
    int i, y, c, n, first, pieces, w = xgl_shape.width;
    for (i = 0; i <= XGL_SHAPE_PIECES; ++i) curve[i] = -1;
    for (i = 0; i < xgl_shape.count; ++i) {
        part = &xgl_shape.part[i];
        near[i] = XGL_ShapeError(part->sum, part->n);
        far[i] = 0;
        if (!xgl_shape.mirror || i == 0 || i == 2) continue;
        /* The same texels, mirrored. */
        span = XGL_SHAPE_SPANS(i);
        sum[0] = sum[1] = sum[2] = sum[3] = 0; n = 0;
        for (y = part->y0; y < part->y1; ++y) {
            if (span[y][0] >= span[y][1]) continue;
            from = XGL_SHAPE_ROW(w - span[y][1], y); to = XGL_SHAPE_ROW(w - span[y][0], y);
            for (c = 0; c < 4; ++c) sum[c] += to[c] - from[c];
            n += span[y][1] - span[y][0];
        }
        far[i] = XGL_ShapeError(sum, n);
    }
    first = xgl_shape.mirror ? 3 : 1;
    for (i = 0; i < xgl_shape.count; ++i) {
        part = &xgl_shape.part[i];
        if (part->child[0] < first) continue;
        gained[(part->child[0] - first) / 2] = near[i] - near[part->child[0]] - near[part->child[1]] +
                                               far[i] - far[part->child[0]] - far[part->child[1]];
    }
    curve[1] = near[0];
    pieces = 1;
    if (xgl_shape.mirror) {
        if (xgl_shape.count < 3) return;
        curve[2] = near[1] + near[2];
        pieces = 2;
    }
    for (i = 0; first + 2 * i + 1 < xgl_shape.count; ++i) {
        n = pieces + (xgl_shape.mirror ? 2 : 1);
        if (n > XGL_SHAPE_PIECES) break;
        curve[n] = curve[pieces] - gained[i];
        pieces = n;
    }
}

/* A part as a node of the division. */
static void XGL_ShapeNode (xgl_shape_node_t *node, int index)
{
    const xgl_shape_part_t *part = &xgl_shape.part[index];
    float near_width, far_width;
    node->a = part->a; node->b = part->b; node->d = part->d;
    node->gain = part->gain; node->width = 0;
    node->child[0] = part->child[0]; node->child[1] = part->child[1];
    node->flags = part->axis;
    if (part->child[0] < 0) return;
    if (part->paired) node->flags |= XGL_SHAPE_PAIRED;
    if (part->second) node->flags |= XGL_SHAPE_SECOND;
    near_width = XGL_ShapeWidth(&xgl_shape.part[part->child[0]]);
    far_width = XGL_ShapeWidth(&xgl_shape.part[part->child[1]]);
    if (far_width < near_width) { node->flags |= XGL_SHAPE_THIN_FAR; node->width = far_width; }
    else node->width = near_width;
    /* A figure's cuts are all as wide as the figure: where it is
     * too small to see, none of them is made. */
    if (part->figure && xgl_shape.figures) node->width = xgl_shape.figure_width[part->figure - 1];
}

/* A mirrored division is made from the parts of one that cut the near half
 * only. Its first node is the cut between the halves, with a half either
 * side; then every cut of the near half is followed by its mirror image in
 * the far half, so that no number of cuts shows more of one half than a
 * cut more of the other. This is where the node of a part goes, in the
 * near half or as its mirror image in the far one. */
static int XGL_ShapeMirrorSlot (int index, int far)
{
    if (index < 3) return far ? 2 : 1;
    return 3 + 4 * ((index - 3) >> 1) + ((index - 3) & 1) + (far ? 2 : 0);
}

static struct {
    xgl_shape_node_t *nodes;
    byte *colors;
} xgl_shape_mirrored;

/* The width of a cut whose two parts are this wide, and which is thinner;
 * a figure's cut keeps the figure's width. */
static void XGL_ShapeMirrorWidth (xgl_shape_node_t *node, float near_width, float far_width, int figure)
{
    node->flags &= ~XGL_SHAPE_THIN_FAR;
    if (far_width < near_width) node->flags |= XGL_SHAPE_THIN_FAR;
    if (!figure) node->width = far_width < near_width ? far_width : near_width;
}

/* Put a part's node, and those of all it is cut into, in their places in
 * a mirrored division: as they are for the near half, mirrored for the far
 * one. A level cut is its own mirror image. A tilted one leans the other
 * way. An upright one stays upright, at the mirrored place, and its parts
 * change sides, since the far part of any cut is the one at the greater
 * place: with a band, that turns the two cuts about, so that the first
 * cuts off what was the far part and the second parts band and near part.
 * (A band too thin to see is then drawn with the part beyond it in one half
 * and with the part before it in the other: out by its own width, which is
 * what cannot be seen.) */
static void XGL_ShapeMirrorCopy (int from, int to, int far)
{
    const xgl_shape_part_t *part = &xgl_shape.part[from], *second, *one, *two;
    xgl_shape_node_t *node = &xgl_shape_mirrored.nodes[to], *other;
    float w = (float)xgl_shape.width, width;
    int first, band, x0, x1, y0, y1, longer, figure;
    XGL_ShapeNode(node, from);
    memcpy(xgl_shape_mirrored.colors + 3 * to, part->color, 3);
    if (part->child[0] < 0) return;
    first = XGL_ShapeMirrorSlot(part->child[0], far);
    node->child[0] = (short)first; node->child[1] = (short)(first + 1);
    if (!far || part->axis) {
        if (far && part->axis == 2) { node->a = -part->a; node->d = part->d - part->a * w; }
        XGL_ShapeMirrorCopy(part->child[0], first, far);
        XGL_ShapeMirrorCopy(part->child[1], first + 1, far);
        return;
    }
    figure = part->figure && xgl_shape.figures;
    if (!part->paired) {
        node->d = w - part->d;
        XGL_ShapeMirrorCopy(part->child[1], first, 1);
        XGL_ShapeMirrorCopy(part->child[0], first + 1, 1);
        XGL_ShapeMirrorWidth(node, XGL_ShapeWidth(&xgl_shape.part[part->child[1]]),
                             XGL_ShapeWidth(&xgl_shape.part[part->child[0]]), figure);
        return;
    }
    second = &xgl_shape.part[part->child[1]];
    band = XGL_ShapeMirrorSlot(second->child[0], 1);
    one = &xgl_shape.part[second->child[0]]; two = &xgl_shape.part[part->child[0]];
    /* The band and the near part together, which the first cut now leaves
     * on its far side. */
    x0 = one->x0 < two->x0 ? one->x0 : two->x0; x1 = one->x1 > two->x1 ? one->x1 : two->x1;
    y0 = one->y0 < two->y0 ? one->y0 : two->y0; y1 = one->y1 > two->y1 ? one->y1 : two->y1;
    longer = x1 - x0 > y1 - y0 ? x1 - x0 : y1 - y0;
    width = longer > 0 ? (float)(one->n + two->n) / longer : 0;
    node->d = w - second->d;
    XGL_ShapeMirrorCopy(second->child[1], first, 1);
    XGL_ShapeMirrorWidth(node, XGL_ShapeWidth(&xgl_shape.part[second->child[1]]), width, figure);
    other = &xgl_shape_mirrored.nodes[first + 1];
    XGL_ShapeNode(other, part->child[1]);
    memcpy(xgl_shape_mirrored.colors + 3 * (first + 1), part->color, 3);
    other->d = w - part->d;
    other->child[0] = (short)band; other->child[1] = (short)(band + 1);
    XGL_ShapeMirrorCopy(second->child[0], band, 1);
    XGL_ShapeMirrorCopy(part->child[0], band + 1, 1);
    XGL_ShapeMirrorWidth(other, XGL_ShapeWidth(one), XGL_ShapeWidth(two), second->figure && xgl_shape.figures);
}

/* Divide one texture, as a whole or, with mirror, as two mirrored halves.
 * Returns its division, or NULL when it has no shapes worth following,
 * when it cannot be divided as halves for its figures, or when there was
 * no memory to look. parted, for XGL_SHAPE_PIECES numbers of cuts, says
 * where a step of detail may not end: see XGL_ShapeMatched. curve is
 * XGL_ShapeCurve's account of the division. *figures is how many figures
 * the texture was found to have: dividing it as a whole says, and dividing
 * it as halves, which must come second, is told, so that they are looked
 * for once. The colors of a mirrored division are only near what they
 * should be, those of the near half for both. */
static xgl_shape_node_t *XGL_ShapeAnalyseAs (const byte *texels, int width, int height, int picture, int mirror,
                                             int *origin, int *count, byte **colors, byte *parted, double *curve,
                                             int *figures)
{
    xgl_shape_part_t *part;
    xgl_shape_node_t *nodes, *node;
    const byte *color;
    unsigned int *texel, *row;
    double *table, *above;
    void *memory;
    double smooth, plain_rest, allowed;
    size_t texel_bytes, row_bytes, table_bytes, span_bytes;
    int x, y, c, i, k, sx, sy, structured, plain, found, kept_count, cuts, arcs;
    void *kept;
    size_t part_bytes, kept_bytes;
    byte inner[XGL_SHAPE_PIECES];
    /* Mirrored halves only if the figures allow. They are where the
     * division as a whole left them. */
    xgl_shape.mirror = mirror != 0;
    found = -1;
    if (xgl_shape.mirror) {
        found = *figures ? XGL_ShapeMirrorFigures(*figures, width) : 0;
        if (found < 0) return NULL;
    }
    texel_bytes = (size_t)width * height * sizeof(xgl_shape.texel[0]);
    row_bytes = (size_t)(width + 1) * height * sizeof(xgl_shape.row[0]);
    table_bytes = (size_t)(width + 1) * (height + 1) * sizeof(xgl_shape.table[0]);
    span_bytes = (size_t)XGL_SHAPE_NODES * height * sizeof(xgl_shape.span[0]);
    /* The table of doubles first, for its alignment. */
    memory = malloc(table_bytes + texel_bytes + row_bytes + span_bytes);
    if (!memory) return NULL;
    xgl_shape.table = (double (*)[4])memory;
    xgl_shape.texel = (unsigned int (*)[4])((byte *)memory + table_bytes);
    xgl_shape.row = (unsigned int (*)[4])((byte *)memory + table_bytes + texel_bytes);
    xgl_shape.span = (short (*)[2])((byte *)memory + table_bytes + texel_bytes + row_bytes);
    xgl_shape.width = width; xgl_shape.height = height;
    xgl_shape.picture = picture != 0;
    XGL_ShapeLines(texels, width, height);
    /* Mirrored halves meet at the middle and at the border as it is. */
    origin[0] = xgl_shape.mirror ? 0 : XGL_ShapeOrigin(xgl_shape_columns, width, height);
    origin[1] = XGL_ShapeOrigin(xgl_shape_rows, height, width);
    xgl_shape.origin[0] = origin[0]; xgl_shape.origin[1] = origin[1];
    part = &xgl_shape.part[0];
    memset(part, 0, sizeof(*part));
    table = XGL_SHAPE_TABLE(0, 0);
    for (x = 0; x <= width; ++x, table += 4) table[0] = table[1] = table[2] = table[3] = 0;
    for (y = 0; y < height; ++y) {
        if ((y & 31) == 31) XGL_AudioUpdate();
        sy = (y + origin[1]) % height;
        texel = XGL_SHAPE_TEXEL(0, y); row = XGL_SHAPE_ROW(0, y);
        table = XGL_SHAPE_TABLE(0, y + 1); above = XGL_SHAPE_TABLE(0, y);
        row[0] = row[1] = row[2] = row[3] = 0;
        table[0] = table[1] = table[2] = table[3] = 0;
        sx = origin[0];
        for (x = 0; x < width; ++x, texel += 4, row += 4, table += 4, above += 4) {
            color = xgl_palette + 3 * texels[sy * width + sx];
            if (++sx == width) sx = 0;
            texel[0] = color[0]; texel[1] = color[1]; texel[2] = color[2];
            texel[3] = (unsigned int)color[0] * color[0] + (unsigned int)color[1] * color[1] +
                       (unsigned int)color[2] * color[2];
            /* The row so far is a whole number; the table adds it to the
             * rows above. */
            for (c = 0; c < 4; ++c) {
                row[4 + c] = row[c] + texel[c];
                table[4 + c] = above[4 + c] + row[4 + c];
            }
        }
        XGL_SHAPE_SPANS(0)[y][0] = 0; XGL_SHAPE_SPANS(0)[y][1] = (short)width;
        /* row has come to the whole row's sums. */
        for (c = 0; c < 4; ++c) part->sum[c] += row[c];
    }
    part->n = width * height;
    part->x1 = width; part->y1 = height; part->rect = 1;
    part->child[0] = part->child[1] = -1;
    for (c = 0; c < 3; ++c) part->color[c] = (byte)(part->sum[c] / part->n + .5);
    xgl_shape.grain = xgl_shape_grain > 0 ? XGL_ShapeGrain() : 0;
    nodes = NULL;
    smooth = XGL_ShapeSmooth();
    xgl_shape.figures = xgl_shape.arcs = 0;
    structured = XGL_ShapeDivide(smooth) && xgl_shape.count >= (xgl_shape.mirror ? 5 : 3);
    if (found < 0) *figures = found = xgl_shape_figures ? XGL_ShapeFiguresFind(texels, width, height) : 0;
    /* A picture's round corners are carved as figures are, after them. */
    arcs = xgl_shape_figures && xgl_shape.picture ? XGL_ShapeArcs(found) : 0;
    if (found + arcs) {
        /* Again with its figures carved in; and if that is no nearer the
         * texture, as it was: the division just made is put by for that,
         * so that it need not be made a second time. */
        plain = structured; plain_rest = xgl_shape.rest;
        kept = NULL; kept_count = xgl_shape.count;
        part_bytes = (size_t)kept_count * sizeof(xgl_shape.part[0]);
        kept_bytes = (size_t)kept_count * height * sizeof(xgl_shape.span[0]);
        if (plain && (kept = malloc(part_bytes + kept_bytes)) != NULL) {
            memcpy(kept, xgl_shape.part, part_bytes);
            memcpy((byte *)kept + part_bytes, xgl_shape.span, kept_bytes);
        }
        xgl_shape.figures = found + arcs; xgl_shape.arcs = arcs;
        structured = XGL_ShapeDivide(smooth) && xgl_shape.count >= (xgl_shape.mirror ? 5 : 3);
        allowed = xgl_shape.arcs_carved ? XGL_SHAPE_ARC_WORSE : (xgl_shape.picture ? XGL_SHAPE_PICTURE_WORSE : 1.0);
        if (!structured || !xgl_shape.carved || (plain && xgl_shape.rest >= plain_rest * allowed)) {
            xgl_shape.figures = xgl_shape.arcs = 0;
            xgl_shape.carved = xgl_shape.arcs_carved = 0;
            if (!plain) structured = 0; /* As it was, it had no shapes. */
            else if (kept) {
                memcpy(xgl_shape.part, kept, part_bytes);
                memcpy(xgl_shape.span, (byte *)kept + part_bytes, kept_bytes);
                xgl_shape.count = kept_count;
                xgl_shape.rest = plain_rest;
                structured = 1;
            } else structured = XGL_ShapeDivide(smooth) && xgl_shape.count >= (xgl_shape.mirror ? 5 : 3);
        }
        free(kept);
    }
    if (structured) XGL_ShapeCurve(curve);
    /* Mirrored, every node of the near half but its first has another in
     * the far half, and the cut between the halves comes before both. */
    cuts = (xgl_shape.count - 3) / 2;
    *count = xgl_shape.mirror ? 3 + 4 * cuts : xgl_shape.count;
    if (structured) {
        nodes = (xgl_shape_node_t *)malloc((size_t)*count * sizeof(*nodes));
        *colors = (byte *)malloc((size_t)*count * 3);
        if (!nodes || !*colors) {
            free(nodes); free(*colors);
            nodes = NULL; *colors = NULL;
        }
    }
    if (nodes) {
        for (i = 1; i < xgl_shape.count; ++i) {
            if ((i & 15) == 15) XGL_AudioUpdate();
            XGL_ShapeBodyColor(i);
        }
        if (!xgl_shape.mirror) {
            for (i = 0; i < xgl_shape.count; ++i) {
                XGL_ShapeNode(&nodes[i], i);
                memcpy(*colors + 3 * i, xgl_shape.part[i].color, 3);
            }
        } else {
            node = &nodes[0];
            XGL_ShapeNode(node, 0);
            memcpy(*colors, xgl_shape.part[0].color, 3);
            /* Whatever is cut, the halves are cut apart first. */
            for (i = 1; i < xgl_shape.count; ++i)
                if (xgl_shape.part[i].child[0] >= 0 && xgl_shape.part[i].gain > node->gain)
                    node->gain = xgl_shape.part[i].gain;
            xgl_shape_mirrored.nodes = nodes; xgl_shape_mirrored.colors = *colors;
            XGL_ShapeMirrorCopy(1, 1, 0);
            XGL_ShapeMirrorCopy(1, 2, 1);
        }
        XGL_ShapeMatched(inner);
        /* And no step of detail ends among a figure's cuts. */
        if (xgl_shape.figures)
            for (i = 0; i < xgl_shape.carved; ++i)
                for (k = xgl_shape.figure_run[i][0]; k < xgl_shape.figure_run[i][1]; ++k)
                    if (k < XGL_SHAPE_PIECES) inner[k] = 1;
        if (!xgl_shape.mirror) memcpy(parted, inner, sizeof(inner));
        else {
            /* Nor after the cut between the halves alone, which shows
             * nothing, nor between a cut and its mirror image. After
             * both it may end where it might have in the near half. */
            memset(parted, 1, XGL_SHAPE_PIECES);
            parted[0] = 0;
            for (k = 1; k <= cuts && 2 * k + 1 < XGL_SHAPE_PIECES; ++k) parted[2 * k + 1] = inner[1 + k];
        }
    }
    free(memory);
    xgl_shape.table = NULL; xgl_shape.texel = NULL; xgl_shape.row = NULL; xgl_shape.span = NULL;
    return nodes;
}

/* Whether a mirrored division is near enough the texture beside the
 * ordinary one, by their curves: see XGL_SHAPE_MIRROR_FIT. */
static int XGL_ShapeMirrorFits (const double *mirrored, const double *whole)
{
    double sum, other, last, other_last;
    int pieces, steps;
    sum = other = 0; steps = 0;
    for (pieces = 4; pieces <= XGL_SHAPE_PIECES; pieces += 2) {
        if (mirrored[pieces] < 0 || whole[pieces] < 0) break;
        sum += mirrored[pieces]; other += whole[pieces];
        ++steps;
    }
    if (!steps || sum > XGL_SHAPE_MIRROR_FIT * other) return 0;
    /* And with every cut each has: it must not end plainer for giving up
     * sooner. */
    last = other_last = 0;
    for (pieces = 1; pieces <= XGL_SHAPE_PIECES; ++pieces) {
        if (mirrored[pieces] >= 0) last = mirrored[pieces];
        if (whole[pieces] >= 0) other_last = whole[pieces];
    }
    return last <= XGL_SHAPE_MIRROR_FIT * other_last;
}

/* Examine one texture. Returns its division, or NULL when it has no shapes
 * worth following or there was no memory to look. parted is as for
 * XGL_ShapeAnalyseAs. mirror says whether a texture that is its own mirror
 * image may be divided as two mirrored halves, and *mirrored whether this
 * one was. It is first divided as any other; then, if it has shapes and
 * looks its own mirror image, as halves, and that is kept if it is near
 * enough the texture: see XGL_SHAPE_MIRROR_FIT. */
static xgl_shape_node_t *XGL_ShapeAnalyse (const byte *texels, int width, int height, int picture, int mirror,
                                           int *origin, int *count, byte **colors, byte *parted, int *mirrored)
{
    static double whole[XGL_SHAPE_PIECES + 1], halves[XGL_SHAPE_PIECES + 1];
    xgl_shape_node_t *nodes, *other;
    byte *other_colors;
    byte other_parted[XGL_SHAPE_PIECES];
    int other_origin[2], other_count, figures;
    *mirrored = 0;
    figures = 0;
    nodes = XGL_ShapeAnalyseAs(texels, width, height, picture, 0, origin, count, colors, parted, whole, &figures);
    if (!nodes || !mirror || !XGL_ShapeMirrored(texels, width, height)) return nodes;
    other_colors = NULL;
    other = XGL_ShapeAnalyseAs(texels, width, height, picture, 1, other_origin, &other_count, &other_colors,
                               other_parted, halves, &figures);
    if (!other) return nodes;
    if (!XGL_ShapeMirrorFits(halves, whole)) {
        free(other); free(other_colors);
        return nodes;
    }
    free(nodes); free(*colors);
    *colors = other_colors;
    origin[0] = other_origin[0]; origin[1] = other_origin[1];
    *count = other_count;
    memcpy(parted, other_parted, sizeof(other_parted));
    *mirrored = 1;
    return other;
}

/* Where the steps of detail end among a division's cuts: see `cuts` in
 * xgl_shape_tree_t. A step may end after any number of cuts but one that
 * would part a set of matched pieces; one that pays for n pieces ends at
 * the place whose pieces are nearest n in proportion, and no more than
 * XGL_SHAPE_RUN_OVER times n. With no cut made, and with every cut, nothing
 * is parted. */
static void XGL_ShapeRuns (xgl_shape_tree_t *tree, const byte *parted)
{
    float off, nearest;
    int cuts, k, pieces, best;
    cuts = (tree->count - 1) / 2;
    if (cuts > XGL_SHAPE_PIECES - 1) cuts = XGL_SHAPE_PIECES - 1;
    tree->cuts[0] = 0;
    for (pieces = 1; pieces <= XGL_SHAPE_PIECES; ++pieces) {
        best = 0; nearest = 0;
        for (k = 0; k <= cuts && k + 1 <= XGL_SHAPE_RUN_OVER * pieces; ++k) {
            if (k && k < cuts && parted[k]) continue;
            /* How far from the pieces paid for, as a proportion either way. */
            off = k + 1 > pieces ? (float)(k + 1) / pieces : (float)pieces / (k + 1);
            if (!k || off < nearest) { nearest = off; best = k; }
        }
        tree->cuts[pieces] = (byte)best;
    }
}

#ifndef XGL_SHAPES_SECOND
static xgl_shape_tree_t *XGL_ShapeMakeTree(const byte *texels, int width, int height, int picture);

/* A division is going away: nothing may point at it any longer. Which
 * division each animated texture is cut along is worked out again. */
static void XGL_ShapeForget (xgl_shape_entry_t *entry)
{
    xgl_shape_entry_t *other;
    int i;
    /* The worker may be cutting a wall along it. */
    if (entry->tree) XGL_WorldBuildsStop();
    for (i = 0, other = xgl_shape_entries; i < XGL_SHAPE_TEXTURES; ++i, ++other) {
        other->resolved = 0;
        other->wall = NULL;
        if (entry->tree && other->colors_tree == entry->tree) {
            free(other->colors); free(other->shades);
            other->colors = NULL; other->shades = NULL; other->colors_tree = NULL;
        }
    }
    if (entry->tree) {
        free(entry->tree->colors);
        free(entry->tree->shades);
        free(entry->tree->nodes);
        free(entry->tree);
        entry->tree = NULL;
    }
    /* Its own colors over another division are of its old texels. */
    free(entry->colors); free(entry->shades);
    entry->colors = NULL; entry->shades = NULL; entry->colors_tree = NULL;
}

void XGL_ShapesClear (void)
{
    xgl_shape_entry_t *entry;
    int i;
    /* The worker may be cutting a wall along one of them. */
    XGL_WorldBuildsStop();
    if (xgl_shape_entries)
        for (i = 0, entry = xgl_shape_entries; i < XGL_SHAPE_TEXTURES; ++i, ++entry) {
            if (entry->tree) {
                free(entry->tree->colors);
                free(entry->tree->shades);
                free(entry->tree->nodes);
                free(entry->tree);
            }
            free(entry->colors);
            free(entry->shades);
        }
    free(xgl_shape_entries);
    xgl_shape_entries = NULL;
    xgl_shape_examined = xgl_shape_found = 0;
    /* What was put down to be examined named those records. */
    xgl_shape_scheduled_count = 0;
}

/* How textures with grain are judged from now on: see XGL_ShapeBetter. At
 * zero or less, none is judged with its grain left out. */
void XGL_ShapesJudge (float grain)
{
    if (!(grain > 0)) grain = 0;
    if (grain > XGL_SHAPE_GRAIN_MOST) grain = XGL_SHAPE_GRAIN_MOST;
    if (grain == xgl_shape_grain) return;
    /* Which textures have shapes was settled under the other judgement. */
    XGL_ShapesClear();
    xgl_shape_grain = grain;
}

/* Whether a texture that is its own mirror image is divided as two
 * mirrored halves from now on. */
void XGL_ShapesMirror (int on)
{
    on = on != 0;
    if (on == xgl_shape_mirror) return;
    /* Every division was made the other way. */
    XGL_ShapesClear();
    xgl_shape_mirror = on;
}

/* Whether textures are looked over for closed figures from now on. */
void XGL_ShapesFigures (int on)
{
    on = on != 0;
    if (on == xgl_shape_figures) return;
    /* Every division was made the other way. */
    XGL_ShapesClear();
    xgl_shape_figures = on;
}

/* The textures of a new map are loaded. What is known of a texture that
 * is still what it was stays; what is known of one that has gone, or whose
 * place another has, goes. Which division each animated texture is cut
 * along is worked out again in any case: the new map's frames may be linked
 * differently. */
void XGL_ShapesSweep (void)
{
    xgl_shape_entry_t *entry;
    int i;
    if (!xgl_shape_entries) return;
    for (i = 0, entry = xgl_shape_entries; i < XGL_SHAPE_TEXTURES; ++i, ++entry) {
        if (entry->revision && XGL_TextureRevision(i + 1) != entry->revision) {
            XGL_ShapeForget(entry);
            entry->revision = 0;
        }
    }
    for (i = 0, entry = xgl_shape_entries; i < XGL_SHAPE_TEXTURES; ++i, ++entry) {
        entry->resolved = 0;
        entry->wall = NULL;
    }
}

void XGL_ShapesCount (int *examined, int *shaped)
{
    if (examined) *examined = xgl_shape_examined;
    if (shaped) *shaped = xgl_shape_found;
}

/* A texture that is to be examined: its record, its texels, and the
 * division when that has been made. */
typedef struct {
    xgl_shape_entry_t *entry;
    const byte *texels;
    int width, height, picture;
    xgl_shape_tree_t *tree;
} xgl_shape_work_t;

/* A texture's record, up to date but for its own division if it has not
 * been examined, or has been loaded again since, or is now to be judged
 * the other way: `work` then says what is to be examined, and has no
 * record otherwise. `picture` is how it is to be judged, or less than zero
 * for as it was: a texture never examined is then judged as a wall
 * material. NULL for one that is no texture. */
static xgl_shape_entry_t *XGL_ShapeEntryBegin (texture_t *texture, int picture, xgl_shape_work_t *work)
{
    xgl_shape_entry_t *entry;
    const byte *texels;
    unsigned int revision;
    int id, width, height, by;
    memset(work, 0, sizeof(*work));
    if (!texture) return NULL;
    id = texture->gl_texturenum;
    if (id <= 0 || id > XGL_SHAPE_TEXTURES) return NULL;
    revision = XGL_TextureRevision(id);
    if (!revision) return NULL;
    if (!xgl_shape_entries) {
        xgl_shape_entries = (xgl_shape_entry_t *)calloc(XGL_SHAPE_TEXTURES, sizeof(*xgl_shape_entries));
        if (!xgl_shape_entries) return NULL;
    }
    entry = &xgl_shape_entries[id - 1];
    if (picture < 0) picture = entry->revision == revision ? entry->picture : 0;
    picture = picture != 0;
    if (entry->revision == revision && entry->picture == picture) return entry;
    if (entry->revision) XGL_ShapeForget(entry);
    entry->revision = revision;
    entry->picture = picture;
    entry->resolved = 0;
    texels = XGL_TextureTexels(id, &width, &height);
    by = texels ? XGL_ShapeReduction(width, height) : 0;
    if (!by || width / by < 4 * XGL_SHAPE_LEAST || height / by < 4 * XGL_SHAPE_LEAST) return entry;
    ++xgl_shape_examined;
    work->entry = entry;
    work->texels = texels; work->width = width; work->height = height;
    work->picture = picture;
    return entry;
}

/* The division made for it, if any, is the texture's from now. */
static void XGL_ShapeEntryEnd (xgl_shape_work_t *work)
{
    if (!work->entry || !work->tree) return;
    work->entry->tree = work->tree;
    ++xgl_shape_found;
}

/* A texture's record with its own division up to date, examining it if it
 * has not been or has been loaded again since; NULL for one that is no
 * texture. */
static xgl_shape_entry_t *XGL_ShapeEntry (texture_t *texture)
{
    xgl_shape_work_t work;
    xgl_shape_entry_t *entry;
    entry = XGL_ShapeEntryBegin(texture, -1, &work);
    if (work.entry) {
        work.tree = XGL_ShapeMakeTree(work.texels, work.width, work.height, work.picture);
        XGL_ShapeEntryEnd(&work);
    }
    return entry;
}

/* Add the frames of one sequence of an animation to a list. */
static int XGL_ShapeSequence (texture_t *first, texture_t **list, int count)
{
    texture_t *texture = first;
    int loops;
    for (loops = 0; texture && loops < XGL_SHAPE_FRAMES / 2 && count < XGL_SHAPE_FRAMES; ++loops) {
        list[count++] = texture;
        texture = texture->anim_next;
        if (texture == first) break;
    }
    return count;
}

xgl_shape_tree_t *XGL_TextureShapes (texture_t *texture)
{
    texture_t *frames[XGL_SHAPE_FRAMES];
    xgl_shape_entry_t *entry, *other;
    xgl_shape_tree_t *best;
    int i, count, best_id;
    entry = XGL_ShapeEntry(texture);
    if (!entry) return NULL;
    if (entry->resolved) return entry->wall;
    if (!texture->anim_total) {
        entry->wall = entry->tree;
        entry->resolved = 1;
        return entry->wall;
    }
    /* A wall keeps its mesh while its texture goes through its frames, so
     * every frame, of either sequence, is cut along one division: that of
     * the frame with the most pieces, which shows the texture's shapes at
     * their plainest. A glow that is faint in one frame is still cut out. */
    count = XGL_ShapeSequence(texture, frames, 0);
    if (texture->alternate_anims) count = XGL_ShapeSequence(texture->alternate_anims, frames, count);
    /* All of them first: examining one forgets what was settled before. */
    for (i = 0; i < count; ++i) XGL_ShapeEntry(frames[i]);
    best = NULL; best_id = 0;
    for (i = 0; i < count; ++i) {
        other = XGL_ShapeEntry(frames[i]);
        if (!other || !other->tree) continue;
        if (!best || other->tree->count > best->count ||
            (other->tree->count == best->count && frames[i]->gl_texturenum < best_id)) {
            best = other->tree;
            best_id = frames[i]->gl_texturenum;
        }
    }
    for (i = 0; i < count; ++i) {
        other = XGL_ShapeEntry(frames[i]);
        if (!other) continue;
        /* A frame of another size cannot share it. */
        other->wall = best && (int)frames[i]->width == best->width &&
                      (int)frames[i]->height == best->height ? best : other->tree;
        other->resolved = 1;
    }
    return entry->wall;
}

/* The textures of a map are examined together as it loads: each is put
 * down here first, with every frame of its animation, and then all that
 * have not been examined are, on the main thread and on the worker at once
 * where there is one, each taking the next texture in turn. What comes of
 * it is exactly what examining them one after another gives; a texture put
 * down twice, or known already, costs nothing. */
#define XGL_SHAPE_SCHEDULED 512
static xgl_shape_work_t xgl_shape_scheduled[XGL_SHAPE_SCHEDULED];

void XGL_ShapesSchedule (texture_t *texture, int picture)
{
    texture_t *frames[XGL_SHAPE_FRAMES];
    xgl_shape_work_t *work;
    int i, count;
    if (!texture) return;
    frames[0] = texture; count = 1;
    if (texture->anim_total) {
        count = XGL_ShapeSequence(texture, frames, 0);
        if (texture->alternate_anims) count = XGL_ShapeSequence(texture->alternate_anims, frames, count);
    }
    for (i = 0; i < count; ++i) {
        /* With no room to put more down they are examined when asked for. */
        if (xgl_shape_scheduled_count == XGL_SHAPE_SCHEDULED) return;
        work = &xgl_shape_scheduled[xgl_shape_scheduled_count];
        XGL_ShapeEntryBegin(frames[i], picture != 0, work);
        if (work->entry) ++xgl_shape_scheduled_count;
    }
}

static void XGL_ShapeExamineOne (void *context, int index, int second)
{
    xgl_shape_work_t *work = (xgl_shape_work_t *)context + index;
    work->tree = second ? XGL_ShapeMakeTreeSecond(work->texels, work->width, work->height, work->picture) :
                          XGL_ShapeMakeTree(work->texels, work->width, work->height, work->picture);
}

void XGL_ShapesExamineScheduled (void)
{
    int i;
    XGL_SMPShare(XGL_ShapeExamineOne, xgl_shape_scheduled, xgl_shape_scheduled_count);
    for (i = 0; i < xgl_shape_scheduled_count; ++i) XGL_ShapeEntryEnd(&xgl_shape_scheduled[i]);
    xgl_shape_scheduled_count = 0;
}
#endif /* !XGL_SHAPES_SECOND */

/* Which side of a node's cut a texel lies on. */
static int XGL_ShapeTexelSide (const xgl_shape_node_t *node, int tx, int ty)
{
    return node->a * (tx + .5f) + node->b * (ty + .5f) >= node->d;
}

/* What a texture laid over a division gives each of its nodes: the color
 * its part is drawn in, as the division's own are worked out, and how the
 * color runs across the part. A texel's part is found by going down the
 * cuts. colors, three bytes a node, may be NULL when only the runs are
 * wanted; shades may be NULL likewise. Returns 0 without memory.
 *
 * The run is the slope, in each of red, green and blue, of the plane that
 * lies nearest the part's texels. A piece is drawn in its color at the
 * middle of its texels, and lighter or darker from there as the plane
 * slopes, as far as the part's first and last column and row: the color
 * itself is still that of what mostly fills the part, see
 * XGL_ShapeBodyColor, and not the plane's own level. */
static int XGL_ShapeColorNodes (const xgl_shape_tree_t *tree, const byte *texels,
                                byte *colors, xgl_shape_shade_t *shades)
{
    const xgl_shape_node_t *node;
    const byte *rgb, *row;
    unsigned int (*bins)[256][4], *bin, n;
    double (*moment)[19], *m, *up, x, y, sx, sxx, sxy, syy, sxc, syc, determinant;
    short *parent;
    int width, height, tx, ty, end, limit, column, side, level, index, i, c, count, sum[3], along[3];
    width = tree->width; height = tree->height;
    bins = NULL; moment = NULL;
    parent = (short *)malloc((size_t)tree->count * sizeof(*parent));
    if (colors) bins = (unsigned int (*)[256][4])calloc((size_t)tree->count, sizeof(*bins));
    if (shades) moment = (double (*)[19])calloc((size_t)tree->count, sizeof(*moment));
    if (!parent || (colors && !bins) || (shades && !moment)) {
        free(bins); free(parent); free(moment);
        return 0;
    }
    parent[0] = 0;
    for (i = 0; i < tree->count; ++i) {
        node = &tree->nodes[i];
        if (node->child[0] >= 0) parent[node->child[0]] = parent[node->child[1]] = (short)i;
        if (moment) { moment[i][15] = width; moment[i][17] = height; }
    }
    /* Row by row, in runs: the texels of the row from one cut to the next,
     * which lie in one part that is cut no further. What they come to is
     * added there, and afterwards to every part that part was cut out of. */
    for (ty = 0; ty < height; ++ty) {
        if ((ty & 15) == 15) XGL_AudioUpdate();
        row = texels + (size_t)((ty + tree->origin[1]) % height) * width;
        y = ty + .5;
        for (tx = 0; tx < width; tx = end) {
            end = width;
            for (index = 0; (node = &tree->nodes[index])->child[0] >= 0; index = node->child[side]) {
                side = XGL_ShapeTexelSide(node, tx, ty);
                /* Farther along the row the texels are on this side still,
                 * unless the cut is yet to be crossed. */
                if (node->a == 0 || (node->a > 0) == side) continue;
                /* About where it is crossed, and then exactly: by the
                 * texels either side, as every texel is judged. */
                x = ceil((node->d - node->b * (ty + .5f)) / node->a - .5f);
                limit = x >= end ? end : (x <= tx + 1 ? tx + 1 : (int)x);
                while (limit > tx + 1 && XGL_ShapeTexelSide(node, limit - 1, ty) != side) --limit;
                while (limit < end && XGL_ShapeTexelSide(node, limit, ty) == side) ++limit;
                end = limit;
            }
            column = (tx + tree->origin[0]) % width;
            sum[0] = sum[1] = sum[2] = along[0] = along[1] = along[2] = 0;
            for (i = tx; i < end; ++i) {
                rgb = xgl_palette + 3 * row[column];
                if (++column == width) column = 0;
                if (bins) {
                    level = (rgb[0] * 77 + rgb[1] * 150 + rgb[2] * 29) >> 8;
                    bin = bins[index][level];
                    bin[0] += rgb[0]; bin[1] += rgb[1]; bin[2] += rgb[2]; ++bin[3];
                }
                /* Whole numbers, and small: a row has at most
                 * XGL_SHAPE_SIDE texels. */
                sum[0] += rgb[0]; sum[1] += rgb[1]; sum[2] += rgb[2];
                along[0] += rgb[0] * i; along[1] += rgb[1] * i; along[2] += rgb[2] * i;
            }
            if (!moment) continue;
            /* The sums of 1, x, y, xx, xy and yy over the run, x and y at
             * the middles of the texels, and then of each color and of it
             * times x and times y; and the first and last column and row. */
            count = end - tx;
            sx = count * (tx + end) * .5;
            sxx = ((end - 1) * (double)end * (2 * end - 1) - (tx - 1) * (double)tx * (2 * tx - 1)) / 6 +
                  count * (tx + end - 1) * .5 + count * .25;
            m = moment[index];
            m[0] += count; m[1] += sx; m[2] += y * count;
            m[3] += sxx; m[4] += sx * y; m[5] += y * y * count;
            for (c = 0; c < 3; ++c) {
                m[6 + 3 * c] += sum[c];
                m[7 + 3 * c] += along[c] + .5 * sum[c];
                m[8 + 3 * c] += sum[c] * y;
            }
            if (tx < m[15]) m[15] = tx;
            if (end > m[16]) m[16] = end;
            if (ty < m[17]) m[17] = ty;
            if (ty + 1 > m[18]) m[18] = ty + 1;
        }
    }
    /* A part is cut into parts numbered after it. */
    for (i = tree->count - 1; i > 0; --i) {
        if (bins)
            for (level = 0; level < 256; ++level)
                for (c = 0; c < 4; ++c) bins[parent[i]][level][c] += bins[i][level][c];
        if (!moment) continue;
        m = moment[i]; up = moment[parent[i]];
        for (c = 0; c < 15; ++c) up[c] += m[c];
        if (m[15] < up[15]) up[15] = m[15];
        if (m[16] > up[16]) up[16] = m[16];
        if (m[17] < up[17]) up[17] = m[17];
        if (m[18] > up[18]) up[18] = m[18];
    }
    if (colors) {
        for (i = 0; i < tree->count; ++i) {
            /* A node with no texel of its own is as the part it was cut from. */
            if (i) memcpy(colors + 3 * i, colors + 3 * parent[i], 3);
            else colors[0] = colors[1] = colors[2] = 0;
            n = 0;
            for (level = 0; level < 256; ++level) n += bins[i][level][3];
            XGL_ShapeTrimmedColor(bins[i], n, colors + 3 * i);
        }
    }
    for (i = 0; shades && i < tree->count; ++i) {
        m = moment[i];
        memset(&shades[i], 0, sizeof(shades[i]));
        if (!(m[0] >= XGL_SHAPE_SHADE_LEAST)) continue;
        x = m[1] / m[0]; y = m[2] / m[0];
        shades[i].center[0] = (float)x; shades[i].center[1] = (float)y;
        shades[i].low[0] = (float)m[15]; shades[i].high[0] = (float)m[16];
        shades[i].low[1] = (float)m[17]; shades[i].high[1] = (float)m[18];
        sxx = m[3] - m[1] * x + XGL_SHAPE_SHADE_SPREAD * m[0];
        sxy = m[4] - m[1] * y;
        syy = m[5] - m[2] * y + XGL_SHAPE_SHADE_SPREAD * m[0];
        determinant = sxx * syy - sxy * sxy;
        if (!(determinant > 0)) continue;
        for (c = 0; c < 3; ++c) {
            sxc = m[7 + 3 * c] - m[6 + 3 * c] * x;
            syc = m[8 + 3 * c] - m[6 + 3 * c] * y;
            shades[i].along[c] = (float)((sxc * syy - syc * sxy) / determinant);
            shades[i].down[c] = (float)((syc * sxx - sxc * sxy) / determinant);
        }
    }
    free(bins); free(parent); free(moment);
    return 1;
}

/* A copy of a texture with one texel for every `by` each way: of each
 * block of texels, the one nearest the block's mean color. The copy so has
 * no color the texture has not, and a color that shines in the dark is
 * still that color. NULL without memory. */
static byte *XGL_ShapeReduced (const byte *texels, int width, int height, int by)
{
    const byte *block, *rgb;
    byte *copy, *out;
    int x, y, i, j, c, sum[3], off, part, nearest;
    copy = (byte *)malloc((size_t)(width / by) * (height / by));
    if (!copy) return NULL;
    out = copy;
    for (y = 0; y + by <= height; y += by) {
        if (((y / by) & 15) == 15) XGL_AudioUpdate();
        for (x = 0; x + by <= width; x += by, ++out) {
            block = texels + (size_t)y * width + x;
            sum[0] = sum[1] = sum[2] = 0;
            for (j = 0; j < by; ++j)
                for (i = 0; i < by; ++i) {
                    rgb = xgl_palette + 3 * block[j * width + i];
                    sum[0] += rgb[0]; sum[1] += rgb[1]; sum[2] += rgb[2];
                }
            /* Compared as by * by times the color against the sum: whole
             * numbers, at most 3 * (255 * 64) squared. */
            nearest = -1;
            for (j = 0; j < by; ++j)
                for (i = 0; i < by; ++i) {
                    rgb = xgl_palette + 3 * block[j * width + i];
                    off = 0;
                    for (c = 0; c < 3; ++c) {
                        part = rgb[c] * by * by - sum[c];
                        off += part * part;
                    }
                    if (nearest < 0 || off < nearest) { nearest = off; *out = block[j * width + i]; }
                }
        }
    }
    return copy;
}

/* The whole examination of one texture: its division, where the steps of
 * detail may end among the cuts, and how each part's color runs. Nothing
 * of it is kept anywhere but in what is returned.
 *
 * A texture with a side longer than XGL_SHAPE_SIDE is examined in a smaller
 * copy, see XGL_ShapeReduced, and the division found there is the
 * texture's with every measure in it multiplied up: the copy is the same
 * picture, and a cut that follows an edge in it follows the same edge in
 * the texture to within a texel of the copy. The colors and their runs are
 * then the texture's own, texel for texel. */
XGL_SHAPE_MAKE_TREE (const byte *texels, int width, int height, int picture)
{
    xgl_shape_tree_t *tree;
    xgl_shape_node_t *node;
    byte parted[XGL_SHAPE_PIECES];
    const byte *rgb;
    byte *reduced;
    double sum[3];
    int by, i, mirrored;
    by = XGL_ShapeReduction(width, height);
    if (!by) return NULL;
    tree = (xgl_shape_tree_t *)calloc(1, sizeof(*tree));
    if (!tree) return NULL;
    reduced = NULL;
    if (by > 1) {
        reduced = XGL_ShapeReduced(texels, width, height, by);
        if (!reduced) {
            free(tree);
            return NULL;
        }
    }
    /* Mirrored halves are for pictures: a door, a face, a sign. The eye
     * does not look for them in a wall material, laid side by side. */
    tree->nodes = XGL_ShapeAnalyse(reduced ? reduced : texels, width / by, height / by, picture,
                                   picture && xgl_shape_mirror, tree->origin, &tree->count, &tree->colors,
                                   parted, &mirrored);
    free(reduced);
    if (!tree->nodes) {
        free(tree);
        return NULL;
    }
    tree->width = width; tree->height = height;
    tree->area = XGL_ShapeArea(width, height);
    if (by > 1) {
        /* Places and widths are in texels; a gain is a sum over the texels
         * of a repeat, of which the texture has by * by for each of the
         * copy's. */
        for (i = 0, node = tree->nodes; i < tree->count; ++i, ++node) {
            node->d *= by; node->width *= by;
            node->gain *= by * by;
        }
        tree->origin[0] *= by; tree->origin[1] *= by;
    }
    XGL_ShapeRuns(tree, parted);
    /* How each piece's color runs across it. Without memory for that the
     * pieces are each of one color; and those of a texture examined in a
     * smaller copy are then the copy's, and those of a mirrored division
     * the near half's for both halves. */
    tree->shades = (xgl_shape_shade_t *)malloc((size_t)tree->count * sizeof(*tree->shades));
    if ((by > 1 || mirrored) && XGL_ShapeColorNodes(tree, texels, tree->colors, tree->shades)) {
        /* The whole repeat is its plain mean, as XGL_ShapeAnalyse has it. */
        sum[0] = sum[1] = sum[2] = 0;
        for (i = 0; i < width * height; ++i) {
            rgb = xgl_palette + 3 * texels[i];
            sum[0] += rgb[0]; sum[1] += rgb[1]; sum[2] += rgb[2];
        }
        for (i = 0; i < 3; ++i) tree->colors[i] = (byte)(sum[i] / (width * height) + .5);
        return tree;
    }
    if (tree->shades && !XGL_ShapeColorNodes(tree, texels, NULL, tree->shades)) {
        free(tree->shades);
        tree->shades = NULL;
    }
    return tree;
}

#ifndef XGL_SHAPES_SECOND
/* A texture's record for a division, with the texture's colors over that
 * division worked out if they can be: NULL where the texture does not fit
 * the division. own says whether the division was made from this texture
 * itself, whose colors and runs are then the division's. */
static xgl_shape_entry_t *XGL_ShapeColored (const xgl_shape_tree_t *tree, texture_t *texture, int *own)
{
    xgl_shape_entry_t *entry;
    const byte *texels;
    byte *colors;
    xgl_shape_shade_t *shades;
    unsigned int revision;
    int id, width, height;
    if (!tree || !texture || !xgl_shape_entries) return NULL;
    id = texture->gl_texturenum;
    if (id <= 0 || id > XGL_SHAPE_TEXTURES) return NULL;
    revision = XGL_TextureRevision(id);
    if (!revision) return NULL;
    entry = &xgl_shape_entries[id - 1];
    *own = entry->tree == tree && entry->revision == revision;
    if (*own) return entry;
    if (entry->colors && entry->colors_tree == tree && entry->colors_revision == revision)
        return entry;
    /* Another texture laid over the division. */
    texels = XGL_TextureTexels(id, &width, &height);
    if (!texels || width != tree->width || height != tree->height) return NULL;
    colors = (byte *)malloc((size_t)tree->count * 3);
    shades = (xgl_shape_shade_t *)malloc((size_t)tree->count * sizeof(*shades));
    if (!colors || !XGL_ShapeColorNodes(tree, texels, colors, shades)) {
        free(colors); free(shades);
        return NULL;
    }
    free(entry->colors); free(entry->shades);
    entry->colors = colors;
    entry->shades = shades;
    entry->colors_tree = tree;
    entry->colors_revision = revision;
    return entry;
}

const byte *XGL_ShapeColors (const xgl_shape_tree_t *tree, texture_t *texture)
{
    xgl_shape_entry_t *entry;
    int own;
    entry = XGL_ShapeColored(tree, texture, &own);
    if (!entry) return NULL;
    return own ? tree->colors : entry->colors;
}

const xgl_shape_shade_t *XGL_ShapeShades (const xgl_shape_tree_t *tree, texture_t *texture)
{
    xgl_shape_entry_t *entry;
    int own;
    entry = XGL_ShapeColored(tree, texture, &own);
    if (!entry) return NULL;
    return own ? tree->shades : entry->shades;
}

/* ---- A face cut along a division ----------------------------------------
 * The face's outline, in texture coordinates, is cut by the division's
 * lines into pieces. Along an axis on which a piece has not yet been cut,
 * the piece runs across every repeat of the texture that the face shows,
 * and a cut on that axis is made in all of them at once, with the borders
 * between them. Pieces share corners along their sides: where the corner of
 * one lies part way along the side of another, the other takes it as a
 * corner of its own, so no seam can open between their triangles. */

/* Pieces of a face while it is cut, their corners, and the cuts. */
#define XGL_CUT_ITEMS 1536
#define XGL_CUT_POOL 49152
#define XGL_CUT_LINES 4096
/* Corners that lie along cuts: at most two for each corner of the pieces. */
#define XGL_CUT_ENDS (6 * XGL_SHAPE_TRIANGLES + 64)
/* The corners of the pieces as they are drawn. A piece has at most two more
 * than it has triangles. */
#define XGL_CUT_OUTLINE (3 * XGL_SHAPE_TRIANGLES + XGL_SHAPE_CORNERS)
/* A piece smaller than this many square texels stays with its neighbor. */
#define XGL_CUT_SLIVER 6.0f

typedef struct {
    float s, t;
    /* The cut along which the side from this corner to the next lies; -1
     * for a side on the face's own outline. */
    short line;
} xgl_cut_corner_t;

typedef struct {
    int first, count;
    /* Where its repeat of the texture begins, along each axis that has been
     * cut on; along one that has not, the piece runs across every repeat. */
    float base[2];
    short node;
    byte free_axis[2];
    /* Its outline as it is drawn, once the face is cut: where, how many
     * corners, and whether as a fan from its middle. */
    short outline, corners, center;
} xgl_cut_item_t;

typedef struct {
    float along, s, t;
} xgl_cut_end_t;

static struct {
    const xgl_shape_tree_t *tree;
    xgl_cut_corner_t pool[XGL_CUT_POOL];
    xgl_cut_item_t items[XGL_CUT_ITEMS];
    /* The direction each cut runs in. */
    float line[XGL_CUT_LINES][2];
    /* The corners that lie along each cut, in order along it: those of
     * cut `n` are from line_first[n] up to line_first[n + 1]. */
    xgl_cut_end_t ends[XGL_CUT_ENDS];
    int line_first[XGL_CUT_LINES + 1];
    float outline[XGL_CUT_OUTLINE][2];
    int pool_count, item_count, line_count, outline_count;
    /* The least triangles the pieces so far can come to, and the most
     * this face may have. */
    int least, most;
} xgl_cut;

/* Whether a node's cut is made. A band's two cuts are made together or not
 * at all. */
static int XGL_CutWanted (const xgl_shape_tree_t *tree, const xgl_shape_node_t *node,
                          const xgl_shape_terms_t *terms)
{
    if (node->child[0] < 0 || node->child[1] > terms->most || node->gain < terms->worth) return 0;
    return !(node->flags & XGL_SHAPE_PAIRED) || tree->nodes[node->child[1]].child[1] <= terms->most;
}

/* The node a piece goes on as when a cut it should have would leave a part
 * too narrow to see: the wider part's. */
static int XGL_CutWider (const xgl_shape_node_t *node)
{
    return node->child[(node->flags & XGL_SHAPE_THIN_FAR) ? 0 : 1];
}

int XGL_ShapeCuts (const xgl_shape_tree_t *tree, const xgl_shape_terms_t *terms)
{
    short pending[XGL_SHAPE_PIECES];
    const xgl_shape_node_t *node;
    int depth, cuts, index;
    cuts = depth = 0;
    index = 0;
    for (;;) {
        node = &tree->nodes[index];
        if (XGL_CutWanted(tree, node, terms)) {
            if (node->width < terms->thin) { index = XGL_CutWider(node); continue; }
            ++cuts;
            if (depth < XGL_SHAPE_PIECES) pending[depth++] = node->child[1];
            index = node->child[0];
            continue;
        }
        if (!depth) break;
        index = pending[--depth];
    }
    return cuts;
}

/* A new cut; its number, or -1 when there are too many. */
static int XGL_CutNewLine (float a, float b)
{
    float length = (float)sqrt(a * a + b * b);
    if (xgl_cut.line_count == XGL_CUT_LINES || !(length > 0)) return -1;
    xgl_cut.line[xgl_cut.line_count][0] = -b / length;
    xgl_cut.line[xgl_cut.line_count][1] = a / length;
    return xgl_cut.line_count++;
}

static float XGL_CutArea (int first, int count)
{
    const xgl_cut_corner_t *corner = xgl_cut.pool + first, *next;
    float sum = 0;
    int i;
    for (i = 0; i < count; ++i) {
        next = xgl_cut.pool + first + (i + 1) % count;
        sum += corner[i].s * next->t - next->s * corner[i].t;
    }
    return (float)fabs(sum) * .5f;
}

static void XGL_CutExtent (int first, int count, int axis, float *low, float *high)
{
    const xgl_cut_corner_t *corner = xgl_cut.pool + first;
    float value;
    int i;
    *low = *high = axis ? corner->t : corner->s;
    for (i = 1; i < count; ++i) {
        value = axis ? corner[i].t : corner[i].s;
        if (value < *low) *low = value;
        if (value > *high) *high = value;
    }
}

/* Both parts of a convex polygon either side of a*s + b*t = d, added to the
 * pool: part 0 where it is <= d, part 1 where it is >= d. Their sides along
 * the cut are marked with the cut's number, and both have exactly the same
 * new corners. Returns 0 when there is no room. */
static int XGL_CutSplit (int first, int count, float a, float b, float d, int line,
                         int *part, int *part_count)
{
    static xgl_cut_corner_t far_part[2 * XGL_SHAPE_CORNERS];
    static float distance[XGL_SHAPE_CORNERS];
    byte on[2][2 * XGL_SHAPE_CORNERS];
    const xgl_cut_corner_t *from, *to;
    xgl_cut_corner_t *near_part, corner;
    float da, db, f;
    int i, n[2], start;
    start = xgl_cut.pool_count;
    /* A convex polygon gains at most two corners in all; room for any. */
    if (count > XGL_SHAPE_CORNERS || start + 4 * count > XGL_CUT_POOL) return 0;
    from = xgl_cut.pool + first;
    for (i = 0; i < count; ++i, ++from) distance[i] = a * from->s + b * from->t - d;
    near_part = xgl_cut.pool + start;
    n[0] = n[1] = 0;
    for (i = 0; i < count; ++i) {
        from = xgl_cut.pool + first + i;
        da = distance[i];
        if (da <= 0) { near_part[n[0]] = *from; on[0][n[0]++] = da == 0; }
        if (da >= 0) { far_part[n[1]] = *from; on[1][n[1]++] = da == 0; }
        db = distance[i + 1 < count ? i + 1 : 0];
        if ((da < 0 && db > 0) || (da > 0 && db < 0)) {
            to = xgl_cut.pool + first + (i + 1 < count ? i + 1 : 0);
            f = da / (da - db);
            corner.s = from->s + (to->s - from->s) * f;
            corner.t = from->t + (to->t - from->t) * f;
            /* A cut along an axis lands on it exactly. */
            if (b == 0) corner.s = d / a;
            if (a == 0) corner.t = d / b;
            corner.line = from->line;
            near_part[n[0]] = corner; on[0][n[0]++] = 1;
            far_part[n[1]] = corner; on[1][n[1]++] = 1;
        }
    }
    if (n[0] > XGL_SHAPE_CORNERS || n[1] > XGL_SHAPE_CORNERS) return 0;
    for (i = 0; i < n[0]; ++i)
        if (on[0][i] && on[0][i + 1 < n[0] ? i + 1 : 0]) near_part[i].line = (short)line;
    for (i = 0; i < n[1]; ++i)
        if (on[1][i] && on[1][i + 1 < n[1] ? i + 1 : 0]) far_part[i].line = (short)line;
    memcpy(near_part + n[0], far_part, (size_t)n[1] * sizeof(far_part[0]));
    part[0] = start; part[1] = start + n[0];
    part_count[0] = n[0]; part_count[1] = n[1];
    xgl_cut.pool_count = start + n[0] + n[1];
    return 1;
}

/* Cut a piece at each of a rising list of places across one axis. A part
 * too small to matter stays with its neighbor. The parts replace the piece
 * and follow it in the list; returns how many, or -1 when out of room. */
static int XGL_CutSlice (int index, int axis, const float *places, int count)
{
    xgl_cut_item_t *item = &xgl_cut.items[index], *piece;
    float a = axis ? 0.0f : 1.0f, b = axis ? 1.0f : 0.0f;
    int i, n, line, part[2], part_count[2], first, corners;
    first = item->first; corners = item->count;
    xgl_cut.least -= corners - 2;
    n = 0;
    for (i = 0; i < count; ++i) {
        line = XGL_CutNewLine(a, b);
        if (line < 0 || !XGL_CutSplit(first, corners, a, b, places[i], line, part, part_count)) return -1;
        if (part_count[0] < 3 || XGL_CutArea(part[0], part_count[0]) < XGL_CUT_SLIVER) continue;
        if (part_count[1] < 3 || XGL_CutArea(part[1], part_count[1]) < XGL_CUT_SLIVER) break;
        /* Room for this part and for the last. */
        if (xgl_cut.item_count + 2 > XGL_CUT_ITEMS) return -1;
        if (n) {
            piece = &xgl_cut.items[xgl_cut.item_count++];
            *piece = *item;
        } else piece = item;
        piece->first = part[0]; piece->count = part_count[0];
        xgl_cut.least += part_count[0] - 2;
        ++n;
        first = part[1]; corners = part_count[1];
    }
    if (n) {
        piece = &xgl_cut.items[xgl_cut.item_count++];
        *piece = *item;
    } else piece = item;
    piece->first = first; piece->count = corners;
    xgl_cut.least += corners - 2;
    return n + 1;
}

/* Make a piece's next cut. Along an axis the texture has not yet been cut
 * on, the cut repeats with the texture across the whole piece, and so does
 * the border between repeats; a tilted cut is made in one repeat, so the
 * piece is first cut free of its neighbors. Returns 0 when out of room. */
static int XGL_CutItem (int index)
{
    const xgl_shape_tree_t *tree = xgl_cut.tree;
    xgl_cut_item_t *item = &xgl_cut.items[index], *piece;
    const xgl_shape_node_t *node = &tree->nodes[item->node];
    float places[130], low, high, period, place, middle, d, s, t;
    int axis, bind, count, i, k, n, first, last, line, part[2], part_count[2], added;
    axis = node->flags & XGL_SHAPE_AXIS;
    bind = -1;
    if (axis == 2) {
        if (item->free_axis[0]) bind = 0; else if (item->free_axis[1]) bind = 1;
        if (bind < 0) {
            d = node->d + node->a * item->base[0] + node->b * item->base[1];
            line = XGL_CutNewLine(node->a, node->b);
            if (line < 0 || !XGL_CutSplit(item->first, item->count, node->a, node->b, d, line, part, part_count))
                return 0;
            if (part_count[0] < 3 || part_count[1] < 3 ||
                XGL_CutArea(part[0], part_count[0]) < XGL_CUT_SLIVER ||
                XGL_CutArea(part[1], part_count[1]) < XGL_CUT_SLIVER) {
                /* All but a sliver lies to one side: it goes there whole. */
                s = t = 0;
                for (i = 0; i < item->count; ++i) {
                    s += xgl_cut.pool[item->first + i].s; t += xgl_cut.pool[item->first + i].t;
                }
                item->node = node->child[node->a * s + node->b * t >= d * item->count];
                return 1;
            }
            if (xgl_cut.item_count == XGL_CUT_ITEMS) return 0;
            xgl_cut.least += part_count[0] + part_count[1] - item->count - 2;
            piece = &xgl_cut.items[xgl_cut.item_count++];
            *piece = *item;
            piece->first = part[1]; piece->count = part_count[1]; piece->node = node->child[1];
            item->first = part[0]; item->count = part_count[0]; item->node = node->child[0];
            return 1;
        }
        axis = bind;
    }
    period = (float)(axis ? tree->height : tree->width);
    XGL_CutExtent(item->first, item->count, axis, &low, &high);
    count = 0;
    if (item->free_axis[axis]) {
        first = (int)floor(low / period); last = (int)floor(high / period);
        for (k = first; k <= last && count < 128; ++k) {
            place = k * period;
            if (place > low && place < high) places[count++] = place;
            if (bind >= 0) continue;
            place = k * period + node->d;
            if (place > low && place < high) places[count++] = place;
        }
    } else {
        place = item->base[axis] + node->d;
        if (place > low && place < high) places[count++] = place;
    }
    added = xgl_cut.item_count;
    n = XGL_CutSlice(index, axis, places, count);
    if (n < 0) return 0;
    for (i = 0; i < n; ++i) {
        piece = i ? &xgl_cut.items[added + i - 1] : item;
        XGL_CutExtent(piece->first, piece->count, axis, &low, &high);
        middle = (low + high) * .5f;
        if (piece->free_axis[axis]) {
            piece->base[axis] = (float)floor(middle / period) * period;
            piece->free_axis[axis] = 0;
        }
        if (bind < 0) piece->node = node->child[middle - piece->base[axis] >= node->d];
    }
    return 1;
}

/* Halve the pieces that are too long for the baked light to be carried
 * across between their corners. Returns 0 when out of room. */
static int XGL_CutForLight (float longest)
{
    const xgl_cut_item_t *item;
    float low[2], high[2], middle;
    int i, axis, n;
    for (i = 0; i < xgl_cut.item_count; ++i)
        for (;;) {
            item = &xgl_cut.items[i];
            XGL_CutExtent(item->first, item->count, 0, &low[0], &high[0]);
            XGL_CutExtent(item->first, item->count, 1, &low[1], &high[1]);
            axis = high[0] - low[0] >= high[1] - low[1] ? 0 : 1;
            if (high[axis] - low[axis] <= longest) break;
            middle = (low[axis] + high[axis]) * .5f;
            n = XGL_CutSlice(i, axis, &middle, 1);
            if (n < 0) return 0;
            if (n < 2) break;
        }
    return 1;
}

/* Every corner that lies along a cut, gathered cut by cut and in order
 * along each: the corners a piece on the other side of the cut may have to
 * take. Returns 0 when there are too many. */
static int XGL_CutEnds (void)
{
    static short fill[XGL_CUT_LINES];
    const xgl_cut_item_t *item;
    const xgl_cut_corner_t *corner;
    xgl_cut_end_t *end, moved;
    int i, j, k, pass, total, line[2], first, last;
    memset(fill, 0, (size_t)xgl_cut.line_count * sizeof(fill[0]));
    total = 0;
    /* First how many lie along each cut, then each to its place. */
    for (pass = 0; pass < 2; ++pass) {
        for (i = 0; i < xgl_cut.item_count; ++i) {
            item = &xgl_cut.items[i];
            for (j = 0; j < item->count; ++j) {
                corner = xgl_cut.pool + item->first + j;
                /* It begins the side after it and ends the side before. */
                line[0] = corner->line;
                line[1] = xgl_cut.pool[item->first + (j ? j : item->count) - 1].line;
                for (k = 0; k < 2; ++k) {
                    if (line[k] < 0 || (k && line[1] == line[0])) continue;
                    if (!pass) { ++fill[line[k]]; ++total; continue; }
                    end = &xgl_cut.ends[xgl_cut.line_first[line[k]] + fill[line[k]]++];
                    end->s = corner->s; end->t = corner->t;
                    end->along = corner->s * xgl_cut.line[line[k]][0] + corner->t * xgl_cut.line[line[k]][1];
                }
            }
        }
        if (pass) break;
        if (total > XGL_CUT_ENDS) return 0;
        total = 0;
        for (i = 0; i < xgl_cut.line_count; ++i) {
            xgl_cut.line_first[i] = total;
            total += fill[i];
            fill[i] = 0;
        }
        xgl_cut.line_first[xgl_cut.line_count] = total;
    }
    /* A cut has few corners along it: each is put in order by insertion. */
    for (i = 0; i < xgl_cut.line_count; ++i) {
        first = xgl_cut.line_first[i]; last = xgl_cut.line_first[i + 1];
        for (j = first + 1; j < last; ++j) {
            moved = xgl_cut.ends[j];
            for (k = j; k > first && xgl_cut.ends[k - 1].along > moved.along; --k)
                xgl_cut.ends[k] = xgl_cut.ends[k - 1];
            xgl_cut.ends[k] = moved;
        }
    }
    return 1;
}

static float XGL_CutTriangleArea (float (*corner)[2], int a, int b, int c)
{
    return (float)fabs((corner[b][0] - corner[a][0]) * (corner[c][1] - corner[a][1]) -
                       (corner[c][0] - corner[a][0]) * (corner[b][1] - corner[a][1])) * .5f;
}

/* Work out how a piece is drawn: its outline with the corners of other
 * pieces that lie along its sides added, so that no corner meets the middle
 * of another triangle's edge, and begun at a corner from which a fan of
 * triangles leaves none empty. The other piece's own corner is used: the
 * two then meet exactly. Returns the triangles it comes to, or -1 when
 * there is no room. */
static int XGL_CutOutline (xgl_cut_item_t *item)
{
    static float outline[XGL_SHAPE_CORNERS][2];
    const xgl_cut_corner_t *corner, *next;
    const xgl_cut_end_t *end;
    const float *direction;
    float (*out)[2];
    float from, to, low, high, last;
    int i, n, lower, upper, middle, last_end, k, step, apex, best, empty, fewest;
    n = 0;
    for (i = 0; i < item->count; ++i) {
        corner = xgl_cut.pool + item->first + i;
        next = xgl_cut.pool + item->first + (i + 1) % item->count;
        if (n == XGL_SHAPE_CORNERS) return -1;
        outline[n][0] = corner->s; outline[n][1] = corner->t; ++n;
        if (corner->line < 0) continue;
        direction = xgl_cut.line[corner->line];
        from = corner->s * direction[0] + corner->t * direction[1];
        to = next->s * direction[0] + next->t * direction[1];
        low = (from < to ? from : to) + .001f; high = (from < to ? to : from) - .001f;
        if (!(low < high)) continue;
        /* The corners along this cut that lie between its ends. */
        lower = xgl_cut.line_first[corner->line]; last_end = upper = xgl_cut.line_first[corner->line + 1];
        while (lower < upper) {
            middle = (lower + upper) / 2;
            if (xgl_cut.ends[middle].along <= low) lower = middle + 1;
            else upper = middle;
        }
        for (upper = lower; upper < last_end && xgl_cut.ends[upper].along < high; ++upper) {}
        /* In the order the side runs, each place once. */
        step = from < to ? 1 : -1;
        last = from;
        for (k = step > 0 ? lower : upper - 1; k >= lower && k < upper; k += step) {
            end = &xgl_cut.ends[k];
            if (fabs(end->along - last) < .001f) continue;
            if (n == XGL_SHAPE_CORNERS) return -1;
            outline[n][0] = end->s; outline[n][1] = end->t; ++n;
            last = end->along;
        }
    }
    /* A fan from a corner that leaves no empty triangle; from the middle
     * when every corner would leave one. */
    best = 0; fewest = n;
    for (apex = 0; apex < n && fewest; ++apex) {
        empty = 0;
        for (i = 1; i + 1 < n; ++i)
            if (XGL_CutTriangleArea(outline, apex, (apex + i) % n, (apex + i + 1) % n) < .001f) ++empty;
        if (empty < fewest) { fewest = empty; best = apex; }
    }
    if (xgl_cut.outline_count + n > XGL_CUT_OUTLINE) return -1;
    item->outline = (short)xgl_cut.outline_count;
    item->corners = (short)n;
    item->center = fewest != 0;
    out = xgl_cut.outline + xgl_cut.outline_count;
    for (i = 0; i < n; ++i) {
        k = (best + i) % n;
        out[i][0] = outline[k][0]; out[i][1] = outline[k][1];
    }
    xgl_cut.outline_count += n;
    return item->center ? n : n - 2;
}

int XGL_ShapeCutFace (const xgl_shape_tree_t *tree, const xgl_shape_terms_t *terms,
                      float (*st)[2], int count, float longest, int triangles)
{
    const xgl_shape_node_t *node;
    xgl_cut_item_t *item;
    xgl_cut_corner_t *corner;
    int i, n, total;
    xgl_cut.tree = tree;
    xgl_cut.item_count = xgl_cut.line_count = xgl_cut.outline_count = 0;
    if (count < 3 || count > XGL_SHAPE_CORNERS) return -1;
    xgl_cut.most = triangles < XGL_SHAPE_TRIANGLES ? triangles : XGL_SHAPE_TRIANGLES;
    xgl_cut.pool_count = count;
    corner = xgl_cut.pool;
    for (i = 0; i < count; ++i, ++corner) {
        corner->s = st[i][0] - tree->origin[0]; corner->t = st[i][1] - tree->origin[1];
        corner->line = -1;
    }
    item = &xgl_cut.items[0];
    item->first = 0; item->count = count; item->node = 0;
    item->free_axis[0] = item->free_axis[1] = 1; item->base[0] = item->base[1] = 0;
    xgl_cut.item_count = 1;
    xgl_cut.least = count - 2;
    /* Each piece in turn, and the pieces cut from it after it, as far as
     * the terms go. */
    for (i = 0; i < xgl_cut.item_count; ++i) {
        if ((i & 15) == 15) XGL_AudioUpdate();
        for (;;) {
            item = &xgl_cut.items[i];
            node = &tree->nodes[item->node];
            if (!XGL_CutWanted(tree, node, terms)) break;
            if (node->width < terms->thin) { item->node = (short)XGL_CutWider(node); continue; }
            if (!XGL_CutItem(i) || xgl_cut.least > xgl_cut.most) {
                xgl_cut.item_count = 0;
                return -1;
            }
        }
    }
    if (xgl_cut.item_count < 2) {
        xgl_cut.item_count = 0;
        return 0;
    }
    if (XGL_CutForLight(longest) && xgl_cut.least <= xgl_cut.most && XGL_CutEnds()) {
        /* What they do come to, with the corners they take from each
         * other. Nothing has yet been asked about the light on them. */
        total = 0;
        for (i = 0; i < xgl_cut.item_count && total >= 0; ++i) {
            if ((i & 31) == 31) XGL_AudioUpdate();
            n = XGL_CutOutline(&xgl_cut.items[i]);
            total = n < 0 || total + n > xgl_cut.most ? -1 : total + n;
        }
    } else total = -1;
    if (total < 0) {
        xgl_cut.item_count = 0;
        return -1;
    }
    return xgl_cut.item_count;
}

int XGL_ShapePiece (int index, xgl_shape_piece_t *piece)
{
    const xgl_shape_tree_t *tree = xgl_cut.tree;
    const xgl_cut_item_t *item;
    float (*outline)[2];
    float extent[2][2], longer;
    int i;
    if (index < 0 || index >= xgl_cut.item_count) return 0;
    item = &xgl_cut.items[index];
    outline = xgl_cut.outline + item->outline;
    piece->count = item->corners;
    piece->center = item->center;
    for (i = 0; i < item->corners; ++i) {
        piece->corner[i][0] = outline[i][0] + tree->origin[0];
        piece->corner[i][1] = outline[i][1] + tree->origin[1];
    }
    piece->middle[0] = piece->middle[1] = 0;
    for (i = 0; i < item->count; ++i) {
        piece->middle[0] += xgl_cut.pool[item->first + i].s;
        piece->middle[1] += xgl_cut.pool[item->first + i].t;
    }
    piece->middle[0] = piece->middle[0] / item->count + tree->origin[0];
    piece->middle[1] = piece->middle[1] / item->count + tree->origin[1];
    XGL_CutExtent(item->first, item->count, 0, &extent[0][0], &extent[0][1]);
    XGL_CutExtent(item->first, item->count, 1, &extent[1][0], &extent[1][1]);
    longer = extent[0][1] - extent[0][0] > extent[1][1] - extent[1][0] ?
             extent[0][1] - extent[0][0] : extent[1][1] - extent[1][0];
    piece->width = longer > 0 ? XGL_CutArea(item->first, item->count) / longer : 1;
    if (piece->width < 1) piece->width = 1;
    piece->node = item->node;
    piece->across = 0;
    for (i = 0; i < 2; ++i) {
        piece->begin[i] = (float)tree->origin[i];
        if (item->free_axis[i]) piece->across |= 1 << i;
        else piece->begin[i] += item->base[i];
    }
    return 1;
}
#endif /* !XGL_SHAPES_SECOND */
