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
/* xgl_figures.h -- closed figures in a wall texture: a star, a disc, an
 * arrow. xgl_shapes.c carves them into a texture's division when
 * xgl_shapefigures asks for them. */
#ifndef XGL_FIGURES_H
#define XGL_FIGURES_H

/* Most corners an outline may have, and a hole in it. */
#define XGL_FIGURE_OUTLINE 40
#define XGL_FIGURE_HOLE 8
/* Most holes kept in one figure, and corners in all: its outline's first,
 * then each hole's. */
#define XGL_FIGURE_HOLES 2
#define XGL_FIGURE_CORNERS (XGL_FIGURE_OUTLINE + XGL_FIGURE_HOLES * XGL_FIGURE_HOLE)
/* A figure of n corners with h holes is n + 2h - 2 triangles. */
#define XGL_FIGURE_TRIANGLES (XGL_FIGURE_CORNERS + 2 * XGL_FIGURE_HOLES - 2)
/* Most figures kept for one texture: the largest. */
#define XGL_FIGURES 8

#define XGL_FIGURE_ROUND 1   /* a disc, drawn with 8, 12 or 16 sides */
#define XGL_FIGURE_CONVEX 2  /* nothing cut into it: its hull */
#define XGL_FIGURE_OTHER 3   /* a star, an arrow, a letter */

typedef struct {
    /* Texels, x across and y down from the texture's first texel. A figure
     * that lies across the border between repeats runs past the texture's
     * width or height: the texture repeats, and so does the figure. */
    float corner[XGL_FIGURE_CORNERS][2];
    /* Corners of the outline, then of each hole in turn. */
    int outline, hole[XGL_FIGURE_HOLES], holes;
    /* Corner numbers, three to a triangle; together they cover the figure
     * and leave its holes. */
    unsigned char triangle[XGL_FIGURE_TRIANGLES][3];
    int triangles;
    /* The box about the figure, low and high, x and y; texels. */
    int box[4];
    /* Texels of the figure, and how far its color stands from what lies
     * about it, of 255, in the one of red, green and blue that tells most. */
    int area;
    float step;
    /* How much of the difference between the texture and its ground, in the
     * figure's box, is left when the figure is drawn; 0 all gone, 1 none. */
    float left;
    unsigned char color[3], kind;
    /* Whether its outline is its own mirror image across the middle of its
     * box: 1 left to right, 2 top to bottom, 3 both. */
    unsigned char mirror;
} xgl_figure_t;

/* The figures of a texture of width by height texels, each a number of the
 * palette's 256 colors (three bytes each, red, green, blue): at most `most`
 * of them, largest first. Returns how many. Figures whose sides are all
 * upright or level are left out: straight cuts draw those exactly. */
/* The finder works in static scratch space of its own, so one copy of it
 * examines one texture at a time. Code that needs a copy to itself includes
 * xgl_figures.c with XGL_FIGURES_STATIC defined, as xgl_shapes.c does. */
#ifdef XGL_FIGURES_STATIC
#define XGL_FIGURES_API static
#else
#define XGL_FIGURES_API
#endif
XGL_FIGURES_API int XGL_FiguresFind(const unsigned char *texels, int width, int height,
                                    const unsigned char *palette, xgl_figure_t *figures, int most);

#endif
