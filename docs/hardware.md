# Hardware specifics

## Board data

What XGL reported on each board XGLQuake has run on, from the startup
lines that begin `XGL device:` and `XGL: 24-bit TrueColor visual`. In the
device line, 2 means hardware (startup requires it for RGB, Z and shading)
and 1 presumably software. A dash is a value not yet recorded.

| Board | Machine | Solaris, XGL | XGL device | RGB, Z, shading, lighting, transparency | 24-bit TrueColor visuals (gamma) |
| --- | --- | --- | --- | --- | --- |
| ZX | SPARCstation 10, 60 MHz SM61 | 2.6, 3.3 | `Sun:LEO` | 2, 2, 2, –, – | one |
| SX | SPARCstation 20, two 125 MHz HyperSPARC | – | `Sun:SX` | 2, 2, 2, –, – | – |
| Creator3D | Ultra 1, 200 MHz UltraSPARC | – | – | – | – |
| Creator3D Series 3 | – | – | `Sun:FFB` | 2, 2, 2, 1, 2 | `0x28`, `0x29`: 2.22; `0x2c`, `0x2d`: 1.00; `0x28` used |
| Elite3D m6 | Ultra 60, two 450 MHz UltraSPARC-II | 7, – | `Sun:AFB` | 2, 2, 2, 2, 2 | `0x28`, `0x29`: 2.22; `0x2c`, `0x2d`: 1.00; `0x28` used |

## Relative performance

For reference, analysis of published numbers gave the following approximate relative performance for Sun 3D hardware,
with a ZX being `1.0`. GS/CG12, GX/GXPlus/TurboGX/CG6, and TurboGXPlus all under 0.1x the performance of the ZX.

| Device | Rating |
| --- | --- |
| SX | 0.33 |
| GT | 0.35 |
| ZX | 1.0 |
| TurboZX | 1.8 |
| Creator3D | 3.0 |
| Creator 3D Series 2/3 | 4.0 |
| E&S Freedom 3300 | 4.5 |
| Elite3D m3 | 5.5 |
| Elite3D m6 | 10.0 |

## Automatic settings

| XGL device | Board | Tier |
| --- | --- | --- |
| `Sun:SX` | SX | `low` |
| `Sun:LEO` | ZX | `medium` |
| `Sun:FFB` | Creator3D | `high` |
| `Sun:AFB` | Elite3D | `ultra` |
| anything else | | `medium` |

## Sun ZX

These figures come from [xglbench](../xglbench/README.md) runs in November
2026 on the project's test machine as it then was: a SPARCstation 10 with one 60 MHz SM61
(a second was added on 3 December 2026, after these runs),
Solaris 2.6, XGL 3.3 and a Sun ZX (reported by XGL as `Sun:LEO`), in a 320x240
window unless stated. They are measurements of that one machine, not
specifications. The renderer's design follows from them, as noted under each.

### The buffer switch waits for retrace

A buffer switch does not return until the next vertical retrace. The interval
between consecutive switches, with nothing drawn, was 13.12 ms (median of
200; the refresh rate is measured this way, never assumed). Work done before
the switch only uses up part of that wait; nothing can overlap the rest.

A frame therefore lasts a whole number of retrace periods, and the frame rate
moves in steps:

| Periods per frame | Frame time | Frame rate |
| ---: | ---: | ---: |
| 4 | 52.5 ms | 19.1 FPS |
| 5 | 65.6 ms | 15.2 FPS |
| 6 | 78.7 ms | 12.7 FPS |
| 7 | 91.8 ms | 10.9 FPS |

A saving that does not carry a frame across one of these boundaries changes
its profile but not its duration. An average such as a timedemo result mixes
frames of different lengths.

`-xglnowait`, from XGLQuake 0.1.51, times a demo with no buffer switch and so
without this wait; the picture flickers. It has not been run on the ZX. See
[timing without the retrace](render.md#timing-without-the-retrace).

### The buffer switch from a second thread

Measured on 3 December 2026 with xglbench 0.9.6 (`probe/swap`, built with
`XB_THREADS=1`, XGLQuake 0.1.25) on the SPARCstation 10 with two 60 MHz SM61s,
320x240, 200 switches each:

| | Switch by the main thread | Switch by a second thread |
| --- | ---: | ---: |
| Period, median | 13.12 ms | 13.11 ms |
| Period, least to most | 2.21 to 23.98 ms | 12.27 to 13.84 ms |
| Time in the switch call, median | 12.76 ms | 11.85 ms |
| Completion wait after it, median | 0.35 ms | 0.50 ms |
| Main thread's share of its processor meanwhile | none | 99% (least 97%) |

- The switch works from a second thread, with no XGL error, and still waits
  for one retrace. In the threaded case the main thread cleared the buffer
  and waited for completion between switches, as the game does; no XGL call
  overlapped another.
- The main thread computed throughout the wait. This is what
  `xgl_swapthread` uses (XGLQuake 0.1.26 and later).
- The switch sleeps: the process used about 0.6 to 1.3 ms of processor time
  per 13 ms switch in the timed part of each case, where a switch that spun
  would use 13 ms. One processor should therefore gain the same, but the
  share above was measured with two; with one it has not been measured.
- Not shown: hours of running, and X calls beside the switch. The game
  makes none while the switch thread is busy.

### Triangles: illumination and lights

2,048 smooth-shaded triangles of about 22 pixels each, complete draw:

| Submission | Time | Per triangle |
| --- | ---: | ---: |
| Unlit, color-only points | 8.69 ms | 4.2 µs |
| Unlit, points that also carry normals | 9.64 ms | 4.7 µs |
| Illuminated, ambient light only | 13.3–13.6 ms | 6.6 µs |
| Illuminated, one directional light | 12.6 ms | 6.2 µs |
| Illuminated, one point light | 15.7 ms | 7.7 µs |
| Illuminated, four point lights | 27.0 ms | 13.2 µs |

Illumination costs about 40% more than unlit submission even when no light
can change the result, and each point light adds about 1.8 µs to every lit
triangle. The number of lights merely allocated and switched off does not
matter. The renderer therefore illuminates only the walls and brush entities
a dynamic light reaches, enables only the lights that reach something, and
shades models on the CPU. Unlit geometry is submitted as color-only points;
only the walls a light reaches carry normals.

At this size the device is limited by triangle count, not pixels: the same
triangles at 640x480, four times the area, take the same time. Triangles of
87 pixels take about 2.6 times as long at 640x480.

### State changes

Changing between illuminated and unlit drawing (three attribute calls, as the
renderer issues them) costs about 0.54 ms per change. The renderer orders each
frame by native state for this reason; see
[rendering](render.md#frame-order).

Replacing the model transform costs about 0.5 ms per change, so the CPU keeps
transforming entity vertices and the transform is left alone.

### Clears

| Clear | 320x240 |
| --- | ---: |
| Color and depth together | 0.42 ms |
| Depth only, or color only | 2.8 ms |
| Color and depth within a viewport of 80% of the window | 2.3 ms |

The combined full-window clear is a fast path that costs the same at 640x480.
The others fill at about 27 million pixels per second and so grow with the
window. The view weapon therefore no longer gets a depth clear of its own.

The fast path is the ZX's fast-clear planes, which mark a whole
double-buffered window's image and depth cleared at once. Sun's white paper
gives them to three windows at most, so a game sharing the screen with
other double-buffered programs might be left without one; that has not been
seen.

A region that is neither cleared nor redrawn keeps its contents on both
buffers across buffer switches, and geometry and a clear both stay inside a
device viewport set shorter than the window. The renderer uses this to
[leave an unchanged status bar in place](render.md#status-bar) in small
windows, where the slower clear costs about 2 ms and drawing the bar cost
several times that. The probe checked the middle of the view and of the
band, not the row where they meet; the renderer's use of it has not yet been
run on the device.

### Submission calls

| 512 flat triangles | Time |
| --- | ---: |
| `xgl_multi_simple_polygon`, 128 per call | 3.10 ms |
| `xgl_triangle_list`, 128 per call | 2.80 ms |
| `xgl_triangle_strip`, two triangles per strip | 4.20 ms |
| `xgl_polygon`, one per call | 19.8 ms |

Each call costs about 33 µs on top of its triangles, so batching matters far
more than the choice of batched primitive.

Those are flat triangles, and the 33 µs is what a call of `xgl_polygon`
for each triangle costs. For the smooth-shaded triangles the renderer
draws, [the December 2026 run](#the-december-2026-run) measured strips,
triangle lists and batched polygon calls.

### The December 2026 run

Three further runs were made in December 2026 with the second SM61 fitted
(xglbench draws from one processor) and the display at 66.4 switches a
second: the medium profile of xglbench 0.9.42, the long profile of 0.9.48,
which also ran at 640x480, and the long profile of 0.9.50. Every case passed
its picture checks in the first two. The third stopped after 24 of its 34
cases at 320x240, when the window came to be covered by another; the cases
before that passed. Its figures are the "Sun ZX" column of xglbench's
[summary sheet](../xglbench/README.md#the-summary-sheet), and the table
below gives them; the rows marked 0.9.48 are cases it did not reach, or
whose trials differed in it.

| 320x240 | December 2026 | November 2026 |
| --- | ---: | ---: |
| Buffer switch period (0.9.48) | 15.06 ms, 66.4 a second | 13.12 ms, 76.2 a second |
| Unlit smooth triangle, three points | 4.33 µs | 4.2 µs |
| The same in strips of 8 or of 32 | 3.18 to 3.21 µs | not measured |
| The same in strips of 2 | 5.8 µs | not measured |
| The same as a triangle list | 4.2 to 5.1 µs | not measured |
| Illumination with no light on, added | 1.92 µs; 1.77 in the medium run | 2.3 µs |
| Each point light, added | 1.85 µs, up to sixteen | 1.8 µs, up to four |
| Change between lit and unlit (0.9.48) | 0.51 ms | 0.54 ms |
| Filling, triangles of 1,086 pixels | 26.4 million pixels a second | not measured |
| Clear, color and depth | 0.51 ms, the same at 640x480 | 0.42 ms |
| Clear, depth only (0.9.48) | 2.82 ms; 10.7 ms at 640x480 | 2.8 ms |
| Clear within 80% of the window (0.9.48) | 2.33 ms; 8.55 ms at 640x480 | 2.3 ms |
| Four large blended layers | 1.24 times the opaque time | not measured |
| 2,048 small blended triangles | 0.97 times the opaque time | not measured |
| Frame of 2,048 triangles and HUD, drawing | 13.2 ms; 15.6 ms at 640x480 | not measured |
| Opening image in motion, 4,072 lit triangles | 92.9 ms, 10.8 a second | not measured |

What it adds to the November runs:

- **Strips pay for smooth triangles.** From three triangles a strip they
  take 3.2 µs a triangle against 4.45 as polygons, 28% less, and a longer
  strip gains nothing more. Strips of two are slower than polygons. This
  answers the question left open under
  [Submission calls](#submission-calls).
- **A batched call costs next to nothing.** 256 `xgl_multi_simple_polygon`
  calls of 8 triangles took 0.04 ms longer than 8 calls of 256, about
  0.2 µs a call and less than the trials differ by (0.1 and 0.8 µs in the
  two long runs). The 33 µs above is the
  cost of sending each triangle with its own `xgl_polygon` call.
- **Pixels: 26.4 million a second**, the same rate as the slow clears.
  Triangles of 16 pixels take 6.1 µs each (512 at a time), of 100 pixels
  7.3 µs and of 1,024 pixels 39 µs.
- **Blending costs pixels only.** Small blended triangles take no longer
  than opaque ones; four layers that each cover more than half the window
  take 24% longer.
- **The combined clear is steady at 0.51 ms** in the long run, at both
  window sizes. The medium run's two trials gave 0.66 and 2.50 ms; that
  was not seen again.
- **At 640x480 strips lose their lead.** The triangles there are 121
  pixels and pixels set the time: strips take 5.37 µs a triangle against
  5.66 as polygons. Filling runs at 28.5 million pixels a second.
- **The third run's buffer switches were not steady:** its two trials gave
  15.05 and 20.33 ms, so its summary's 56.5 a second is not the display's
  rate.
- **Some cases were not steady in the long run of 0.9.48:** illumination with no
  light on and the four blended layers at 320x240, and polygon calls of 8
  triangles at 640x480, whose two trials gave 11.6 and 83.5 ms. The
  summary's "one drawing call" at 640x480 in that run (142.6 µs) comes
  from the last and should not be relied on.

### Native stroke text

Text costs about 23 µs per glyph and about 0.2 ms per call. A status bar of
four lines took 3.2 ms and a twelve-line console 8.0 ms, each including one
polygon call for its rectangles and one completion wait. The renderer keeps
the number of text calls down: one per run of characters, spaces included,
and one per status-bar number. It also queues text so that a status bar's
rectangles go out in one polygon call, and draws the bar only when it has
changed where the window is small enough.

### Native texture mapping

XGL's texture mapping runs in software on this device: one frame of 512
point-sampled triangles took 1.84 seconds. The renderer does not use it.

## SX

XGLQuake 0.1.13 has run on an SX in a machine with two 125 MHz HyperSPARC
processors, at 320x240, with no special options. XGL reports the device as
`Sun:SX` with RGB color, the Z-buffer and shading all in hardware, and
gives the window two buffers, so startup accepts it without
`-xglanydevice`. The status bar is kept from frame to frame as on the ZX:
the shortened clear works there too.

Playing the three demos in a loop at the default settings, which are the
ZX's (`medium`), with `xgl_profile 2`, over 960 frames:

| Per frame | SX, two 125 MHz HyperSPARC | ZX, one 60 MHz SM61 |
| --- | ---: | ---: |
| Frames a second | about 11 | 21.9 |
| Graphics time | 91.4 ms | 43.4 ms |
| of it inside XGL drawing calls | 68.0 ms | |
| World | 36.7 ms | 13.3 ms |
| Entities | 20.8 ms | 10.6 ms |
| Triangles | 2,106 | 1,868 |
| Buffer switch | 3.3 ms | 7.6 ms |
| Choosing and building meshes | 2.6 ms | |

The ZX column is the `demo1` timedemo of an earlier version, so the two are
to be compared loosely; the SX run was ordinary playback, not a timedemo.

- The board is what limits it, not the processors: three quarters of a
  frame is spent inside XGL's drawing calls, and under 3 ms choosing and
  building meshes.
- A triangle costs about 20 microseconds more, where the ZX takes 4.5. Sun's
  own benchmark has the SX at about a quarter of the ZX's shaded triangles
  (30,500 a second against 125,000), and this agrees.
- About 27 ms of a frame does not depend on the number of triangles. That
  may be the cost of each call: a frame has some 57 triangle strips of nine
  triangles on average. It has not been looked into; `xglbench` on the SX,
  or a run with `xgl_alias_strips 0`, would tell.

The `sx` tier draws well under half the triangles and has not been timed
there yet:

```sh
./xglquake -winsize 320 240 +xgl_quality sx +xgl_profile 2 +timedemo demo1 > xglquake-sx.txt 2>&1
```

What Sun's documentation says of the board:

- It draws pixels and leaves transforms and lighting to the processor,
  which is how the renderer works anyway, and the calls its XGL driver is
  tuned for are the ones used here: three-sided polygons, and opaque 24-bit
  triangle strips with a less-than-or-equal depth test.
- Its Z-buffer and the back buffer of a 24-bit window are kept in main
  memory, 4 bytes a pixel each, and faster if memory is reserved for them:
  8 MB for both, set in the system configuration and taken at boot. Sun's
  "Platform Notes: SPARCstation 10SX and SPARCstation 20 System
  Configuration Guide" has the procedure. Whether the machine above had
  memory reserved is not known.
- With 4 MB of video memory the larger resolutions (1280x1024 and up) have
  8 bits a pixel only, and so no 24-bit visual to run in.

## Elite3D m6

These figures come from one [xglbench](../xglbench/README.md) 0.9.8 run of
8 December 2026 on an Ultra 60 with two 450 MHz UltraSPARC-II, Solaris 7
and an Elite3D m6 (reported by XGL as `Sun:AFB`), in a 1024x768 window: the
`-medium` profile, 34 cases of two trials each, all completed and every
check of the picture passed. They are measurements of that one machine, not
specifications. The subsections are those of the [ZX](#sun-zx) above, but
the window is not: the same cases draw triangles of ten times the area
here, so triangle times are not to be set beside the ZX's directly.

```sh
./xglbench -medium -winsize 1024 768 -csv elite-1024.csv >elite-1024.txt 2>&1
```

Times are drawing times without the clear, which adds 0.12 ms. Where two
trials differed both are given. The program has one thread, and its
processor was busy for the whole of every draw; whether it was computing or
waiting for the board these figures do not say.

### The buffer switch waits for retrace

As on the ZX, a buffer switch does not return until the next vertical
retrace. The interval between consecutive switches, with nothing drawn, was
15.12 ms (median of 200, least 5.64, most 24.59): 66.1 switches a second on
this display as it was set, measured and not assumed. That agrees with the
video mode the board was set to, 1152x900 at 66 Hz. With 6 ms of
computing before each switch the interval stayed 15.12 ms and the switch
call took 9.12 ms, so work done before the switch only uses up part of the
wait.

| Periods per frame | Frame time | Frame rate |
| ---: | ---: | ---: |
| 1 | 15.1 ms | 66.1 FPS |
| 2 | 30.2 ms | 33.1 FPS |
| 3 | 45.4 ms | 22.0 FPS |
| 4 | 60.5 ms | 16.5 FPS |

No frame rate on this display can be above 66.1 FPS. That is what holds
this machine's `medium` timedemo figures so close together whatever the
window's size (64.8, 62.1 and 59.5 FPS at 320x240, 640x480 and 800x600; see
[measured performance](../README.md#measured-performance)): an average just
under 66 is what most frames of one period and a few of two give.

With `-xglnowait`, which makes no buffer switch, the same machine passed
that rate: `timedemo demo3` at `medium` gave 128.7 FPS at 320x240 and 69.0
at 1024x768. See
[timing without the retrace](render.md#timing-without-the-retrace).

The switch sleeps: the process used under 0.6 ms of processor time for each
15.1 ms switch. The switch from a second thread (`probe/swap/thread`) has
not been run on this board.

### Triangles: illumination and lights

2,048 smooth-shaded triangles of 224 pixels each:

| Submission | Time | Per triangle |
| --- | ---: | ---: |
| Unlit, color-only points | 1.65–1.74 ms | 0.81–0.85 µs |
| Unlit, points that also carry normals | 1.65–1.66 ms | 0.81 µs |
| Illuminated, ambient light only | 1.65 ms | 0.81 µs |
| Illuminated, one directional light | 1.66 ms | 0.81 µs |
| Illuminated, one point light | 2.55 ms | 1.24 µs |
| Illuminated, four point lights | 5.24 ms | 2.56 µs |
| Illuminated, eight point lights | 8.84 ms | 4.32 µs |
| Illuminated, sixteen point lights | 16.02 ms | 7.82 µs |

- Illumination costs nothing by itself here, with ambient light only or
  with one directional light. On the ZX it adds 40%.
- Each point light adds 0.44 µs to every lit triangle, 0.90 ms for the
  2,048, the same for the sixteenth as for the first. The ZX's figure is
  1.8 µs.
- The board takes sixteen point lights at once. The pictures with eight and
  with sixteen passed their check, which a board using only half of the
  lights would fail, and the time grew by the same amount for each. The
  renderer's limit of four was its own, not the board's: from 0.1.45
  `ultra` has eight (`xgl_maxlights`), not yet timed in the game.
- One point light still adds half again to the unlit time, and four make it
  three times as long. Illuminating only the walls a light reaches, with
  only the lights that reach something, pays here as on the ZX.

At this size the unlit rows are set by the pixels, not by the number of
triangles; see [triangle size](#triangle-size-and-filling). A smooth-shaded
triangle of 22 pixels, the size in the ZX's table, has not been timed on
this board.

### State changes

Changing between illuminated and unlit drawing (three attribute calls, as
the renderer issues them) costs about 5 µs per change: 16 changes in a
frame took 0.08 ms longer than 2, which is less than the 0.1 ms by which
two trials of one case differed. The ZX's figure is 0.54 ms. Ordering the
frame by native state, which the renderer does for the ZX, gains nothing
that can be measured here.

Replacing the model transform was not timed.

### Clears

| Clear | 1024x768 |
| --- | ---: |
| Color and depth together | 0.12 ms |
| Depth only | 0.12 ms |
| Color and depth within a viewport of 80% of the window | 0.11 ms |

All three are fast here, where the ZX has a fast path for the first alone.
A color-only clear was not timed.

A region that is neither cleared nor redrawn kept its contents on both
buffers over four buffer switches, through a depth-only clear and a repaint
of the view, and geometry and a clear both stayed inside a device viewport
set shorter than the window. With the shortened clear costing nothing extra,
`xgl_keepbar` -1 [leaves an unchanged status bar in place](render.md#status-bar)
in a window of any size on this board. As on the ZX, the probe checked the
middle of the view and of the band, not the row where they meet.

### Submission calls

2,048 smooth-shaded triangles of 310 pixels each, in a connected mesh:

| Submission | Calls | Time |
| --- | ---: | ---: |
| `xgl_multi_simple_polygon`, 256 per call | 8 | 2.36–2.47 ms |
| `xgl_multi_simple_polygon`, 8 per call | 256 | 2.36–2.46 ms |
| `xgl_triangle_list`, 256 per call | 8 | 2.36–2.46 ms |
| `xgl_triangle_list`, 8 per call | 256 | 2.36 ms |
| `xgl_triangle_strip`, 2 triangles per strip | 1,024 | 2.36 ms |
| `xgl_triangle_strip`, 4 per strip | 512 | 2.36 ms |
| `xgl_triangle_strip`, 8 per strip | 256 | 2.36 ms |
| `xgl_triangle_strip`, 32 per strip | 64 | 2.36–2.46 ms |

Every form took 2.36 ms; the longer times are the first trial of four of
them. At this size the board is filling pixels for those 2.36 ms whatever
it is sent, so the comparison does not tell the forms apart. It shows only
that 1,024 calls fit in the time 8 take, which puts a call under about 2 µs
where the ZX's costs 33. Whether strips pay on this board needs the same
run in the default 320x240 window, where these triangles are 30 pixels.

### Triangle size and filling

512 flat triangles in four calls, with the depth test on:

| Triangle | Time | Each | Pixels a second |
| --- | ---: | ---: | ---: |
| 16 pixels | 0.33–0.35 ms | 0.64 µs | |
| 78 pixels | 0.33–0.35 ms | 0.64 µs | |
| 100 pixels | 0.33 ms | 0.64 µs | |
| 1,024 pixels | 3.25–3.39 ms | 6.5 µs | 160 million |
| 11,172 pixels | 30.7–31.3 ms | 61 µs | 185 million |

Up to 100 pixels the size does not matter: a flat triangle costs 0.64 µs,
about 1.5 million a second. Beyond that the pixels set the time. The rate
of filling differed from case to case: 160 to 185 million pixels a second
for the large flat triangles above, which lie over one another; 225 million
for four large layers of two triangles each; 270 to 280 million for the
smooth-shaded triangles of 224 and 310 pixels in the tables above.

A 1024x768 window is 786,000 pixels, so by these rates covering the picture
once takes 3 to 5 ms of the 15.1 ms between retraces.

### Translucency

XGL reports blending in hardware on this board, and the picture was
checked: each pixel of a mesh blended at opacity 0.4 over black was that
share of the opaque one.

| | Opaque | Blended, depth not written |
| --- | ---: | ---: |
| 2,048 smooth-shaded triangles of 310 pixels | 2.36–2.47 ms | 2.36 ms |
| Four large layers, 8 triangles of 230,000 pixels | 8.14–8.21 ms | 8.14–8.42 ms |

Blending costs nothing that can be measured by itself. What
[translucent water](render.md#translucent-water) costs in the game, 9 to
12% of the frame rate of `demo2` on this machine, is therefore the further
drawing behind the water and not the blending.

### Native stroke text

Not timed by itself. A frame of 2,048 flat triangles with a status bar of
stroke text and rectangles drew in 3.3 ms, clear included, and then waited
11.8 ms for the retrace: one period, 66 frames a second. The text passed
its check of the picture, in the font `Roman_M`.

### Native texture mapping

Not run: xglbench runs it only when named, and the renderer does not use
it.

### Pixels on the edges of a view

Measured on 13 December 2026 with xglbench 0.9.80 (`probe/edges`) in a
640x480 window. The renderer puts the edges of its 3D view exactly on the
centers of the view's outermost pixels. On this board a pixel exactly on
such an edge is drawn by some triangles and not by others, so the line
comes out partly drawn and changes as the picture moves. That was the
noise in the first row of the window and in the last row above the status
bar.

Pixels drawn on each outermost line of the view, of how many:

| Arrangement | Top row | Bottom row | Left column | Right column |
| --- | ---: | ---: | ---: | ---: |
| xglbench's mapping, whole window | 76/640 | 515/640 | 0/480 | 475/480 |
| The renderer's mapping, view above a status bar | 76/640 | 515/640 | 0/384 | 380/384 |
| The same, clip box half a pixel larger | 89/640 | 639/640 | 0/384 | 381/384 |
| DC viewport half a pixel larger than the view | 76/640 | 639/640 | 0/384 | 380/384 |
| 2D rectangle 0,0..640,480 | 639/640 | 0/640 | 479/480 | 0/480 |
| 2D rectangle moved half a pixel up and left | 0/640 | 0/640 | 0/480 | 0/480 |

- The lines next to these were whole in every 3D case, and the clear
  reached every pixel: the clear has no part in it.
- A clip edge half a pixel under the last row gives that row whole, with
  nothing in the row beneath. The one pixel missing is in the left column.
- The window's own first row and left column are not drawn by 3D
  triangles whatever the clip box: the first row by chance, the left column
  never.
- The larger DC viewport drew the row under the view as well (639 of 640),
  so it is no use.
- 2D rectangles do the reverse of triangles: they never draw the window's
  last row and right column. One moved to start at -0.5 drew nothing at
  all.

On this board the renderer therefore puts the view's upper and lower clip
edges half a pixel lower ([display mapping](render.md#display-mapping)).
The last row above the status bar is whole; the window's first row is left
to the frame clear, a steady line instead of noise. Not changed: the left
and right columns, a view that reaches the window's last row, and the last
row and right column of the status bar. The fix has not yet been seen on
the board. The ZX and the Creator3D have not run this probe.

## Creator3D

These figures come from one [xglbench](../xglbench/README.md) 0.9.8 run,
received on 9 December 2026, on a Creator3D (reported by XGL as `Sun:FFB`)
under XGL 3.3: the `-long` profile, 34 cases of two trials each in a
320x240 window and again in a 640x480 one, 293 seconds in all. The log
does not name the machine, its processor or the board's series, so they are
not given here. They are measurements of that one machine, not
specifications. The subsections are those of the [ZX](#sun-zx) above.

```sh
./xglbench -long -csv ffb-long.csv >ffb-long.txt 2>&1
```

At each size 25 cases completed, and every check of the picture passed. The
other nine, every case that needs illumination, were not run: XGL reports
lighting in software on this board, and xglbench 0.9.8 timed illumination
only where XGL reported it in hardware. 0.9.9 runs them, and a second run
with it (the same XGL device, visual and XGL build in its log), 11 cases
in a 320x240 window, all completed and checked, gave the figures for
lights and for state changes below:

```sh
./xglbench -medium -test probe/lighting/,probe/state/ -csv ffb-light.csv >ffb-light.txt 2>&1
```

Times are drawing times without the clear, which adds 0.06 ms at 320x240
and 0.12 ms at 640x480. The two trials of a case agreed within 3%. The
program has one thread, and its processor was busy for the whole of every
draw.

### The buffer switch waits for retrace

As on the ZX and the Elite3D, a buffer switch does not return until the
next vertical retrace. The interval between consecutive switches, with
nothing drawn, was 16.66 ms (median of 200; least 2.83 and most 30.51 in
the first window, 16.64 to 16.68 in the second), and 16.63 ms on average:
60 switches a second on this display as it was set, measured and not
assumed. The video mode is not in the log. With 6 ms of computing before
each switch the interval stayed 16.66 ms and the switch call took 10.65 ms,
so work done before the switch only uses up part of the wait.

| Periods per frame | Frame time | Frame rate |
| ---: | ---: | ---: |
| 1 | 16.7 ms | 60.0 FPS |
| 2 | 33.3 ms | 30.0 FPS |
| 3 | 50.0 ms | 20.0 FPS |
| 4 | 66.6 ms | 15.0 FPS |

No frame rate on this display can be above 60 FPS, and each frame runs at
one of these rates; a `timedemo` figure is an average over frames of
different lengths and falls between them. `-xglnowait`, which makes no
buffer switch, times a demo without this; see
[timing without the retrace](render.md#timing-without-the-retrace). It has
not been run on this board.

The switch sleeps: the process used no measurable processor time during
the switches. The switch from a second thread (`probe/swap/thread`) has not
been run on this board.

### Triangles: illumination and lights

2,048 smooth-shaded triangles of 22 pixels each, in 16 calls at 320x240:

| Submission | Time | Per triangle |
| --- | ---: | ---: |
| Unlit, color-only points | 3.62–3.67 ms | 1.8 µs |
| Unlit, points that also carry normals | 3.73 ms | 1.8 µs |
| Illuminated, ambient light only | 5.73–6.05 ms | 2.8–3.0 µs |
| Illuminated, one directional light | 6.72 ms | 3.3 µs |
| Illuminated, one point light | 8.97 ms | 4.4 µs |
| Illuminated, four point lights | 17.9 ms | 8.7 µs |
| Illuminated, eight point lights | 29.7 ms | 14.5 µs |
| Illuminated, sixteen point lights | 53.4 ms | 26.1 µs |

- XGL reports lighting in software here: the board draws, and the
  processor works out each light. Every illuminated case passed its check
  of the picture.
- An unlit triangle sent as three points costs 1.8 µs, where the ZX takes
  4.2. At 640x480, with four times the pixels (87 each), the unlit case
  took the same 3.64 ms, so at these sizes it is the points sent that set
  the time, not the pixels. Normals on unlit points cost 3%.
- Illumination by itself, with ambient light only, adds 1.0 to 1.2 µs to a
  triangle: 60% or more over unlit. The ZX adds 40%, the Elite3D nothing.
- Each point light adds 1.45 µs to every lit triangle, 3.0 ms for the
  2,048, the same for the sixteenth as for the first. The ZX's figure is
  1.8 µs and the Elite3D m6's 0.44. Against this board's quick unlit
  triangle that is a great deal: one point light makes a triangle two and a
  half times as dear, four make it five times.
- Sixteen point lights are taken at once: the pictures with eight and with
  sixteen passed, and the time grew by the same amount for each.
- XGLQuake uses XGL's lights on this board as on every other. It prints
  what XGL reports of lighting at startup and does not act on it: the walls
  a dynamic light reaches are illuminated by XGL point lights, four at
  `high`, whichever does the work. In play on a Creator3D that has been
  fast enough, and the `high` figures in the
  [README](../README.md#high-quality-on-a-creator3d-series-3-800x600)
  include it. Illuminating only the walls a light reaches, with only the
  lights that reach something, pays here more than anywhere.

### State changes

Changing between illuminated and unlit drawing (three attribute calls, as
the renderer issues them) costs about 16 µs per change: 16 changes in a
frame took 0.22 ms longer than 2. The ZX's figure is 0.54 ms and the
Elite3D m6's about 5 µs. Ordering the frame by native state, which the
renderer does for the ZX, gains next to nothing here.

Replacing the model transform was not timed.

### Clears

| Clear | 320x240 | 640x480 |
| --- | ---: | ---: |
| Color and depth together | 0.06 ms | 0.12 ms |
| Depth only | 0.06 ms | 0.12 ms |
| Color and depth within a viewport of 80% of the window | 0.06 ms | 0.10 ms |

All three are fast here, as on the Elite3D, where the ZX has a fast path
for the first alone. Four times the window takes twice the time. A
color-only clear was not timed.

A region that is neither cleared nor redrawn kept its contents on both
buffers over four buffer switches, through a depth-only clear and a repaint
of the view, and geometry and a clear both stayed inside a device viewport
set shorter than the window. With the shortened clear costing nothing
extra, `xgl_keepbar` -1
[leaves an unchanged status bar in place](render.md#status-bar) in a window
of any size on this board, which until this run was done on the Elite3D's
evidence alone. As on the ZX, the probe checked the middle of the view and
of the band, not the row where they meet.

### Submission calls

2,048 smooth-shaded triangles in a connected mesh, of 30 pixels each at
320x240 and 121 at 640x480:

| Submission | Calls | 320x240 | 640x480 |
| --- | ---: | ---: | ---: |
| `xgl_multi_simple_polygon`, 256 per call | 8 | 3.59 ms | 3.70 ms |
| `xgl_multi_simple_polygon`, 8 per call | 256 | 4.81 ms | 4.88 ms |
| `xgl_triangle_list`, 256 per call | 8 | 47.4 ms | 47.5 ms |
| `xgl_triangle_list`, 8 per call | 256 | 52.9 ms | 52.5 ms |
| `xgl_triangle_strip`, 2 triangles per strip | 1,024 | 5.20 ms | 5.13 ms |
| `xgl_triangle_strip`, 4 per strip | 512 | 3.07 ms | 3.73 ms |
| `xgl_triangle_strip`, 8 per strip | 256 | 2.02 ms | 3.63 ms |
| `xgl_triangle_strip`, 32 per strip | 64 | 1.39 ms | 3.55 ms |

- `xgl_triangle_list` is thirteen times slower than the same triangles as
  polygons: 23 µs a triangle against 1.75. XGL evidently does not hand that
  call to the board here. The renderer does not use it: walls and sprites
  go out with `xgl_multi_simple_polygon` and models as strips.
- A call costs 3 to 5 µs on top of its triangles (4.9 for a polygon call,
  3.3 to 4.1 for a strip). Measured the same way, a polygon call on the ZX
  costs too little to tell (see
  [the December 2026 run](#the-december-2026-run)); the ZX's 33 µs is what
  one `xgl_polygon` call for each triangle costs, which is another thing.
- What costs is the points. Three points a triangle as polygons take
  1.75 µs; a strip of 32, with little more than one point a triangle, takes
  0.68 µs, 2.6 times as fast. Strips beat polygons from four triangles a
  strip. The renderer's models are strips already; its walls are polygons
  of three points.
- That is at 30 pixels. At 121 pixels every form but the triangle list and
  the shortest strips took 3.6 to 3.7 ms, which is the time the board needs
  to fill those pixels (see [below](#triangle-size-and-filling-1)): the
  filling and the sending overlap, and the longer of the two sets the time.

### Triangle size and filling

512 flat triangles in four calls, with the depth test on:

| Triangle | Time | Each | Pixels a second |
| --- | ---: | ---: | ---: |
| 7.5 pixels | 0.87 ms | 1.7 µs | |
| 16 pixels | 0.85 ms | 1.7 µs | |
| 30 pixels | 0.84 ms | 1.6 µs | |
| 100 pixels | 0.89–0.91 ms | 1.8 µs | |
| 1,024 pixels | 7.68–7.70 ms | 15 µs | 68 million |
| 1,086 pixels | 8.11 ms | 16 µs | 69 million |
| 4,358 pixels | 31.8 ms | 62 µs | 70 million |

Up to 100 pixels the size does not matter: a flat triangle costs 1.7 µs,
about 600,000 a second. Beyond that the pixels set the time, at 68 to 70
million a second. The rate was the same whatever was drawn: flat triangles
lying over one another, four large layers of two triangles each (70 and 68
million), smooth-shaded triangles of 121 pixels (70 million), opaque or
blended. The Elite3D m6 filled 160 to 280 million a second.

A 640x480 window is 307,000 pixels and an 800x600 one 480,000, so by this
rate covering the picture once takes 4.4 ms or 7 ms of the 16.7 ms between
retraces, and each further layer as much again. On this board the window's
size and how many times each pixel is drawn over count for more than they
do on the Elite3D.

### Translucency

XGL reports blending in hardware on this board, and the picture was
checked: each pixel of a mesh blended at opacity 0.4 over black was that
share of the opaque one.

| | Opaque | Blended, depth not written |
| --- | ---: | ---: |
| 2,048 smooth-shaded triangles of 30 pixels | 3.59 ms | 3.60 ms |
| 2,048 smooth-shaded triangles of 121 pixels | 3.70 ms | 3.75 ms |
| Four large layers, 8 triangles of 22,300 pixels | 2.55 ms | 2.57 ms |
| Four large layers, 8 triangles of 89,600 pixels | 10.49 ms | 10.49 ms |

Blending costs nothing that can be measured by itself. What
[translucent water](render.md#translucent-water) cost in the game on a
Creator3D Series 3, 11% of the frame rate of `demo2` at `high` at 800x600,
is therefore the further drawing behind the water and not the blending, if
that board is like this one.

### Native stroke text

Not timed by itself. A frame of 2,048 flat triangles with a status bar of
stroke text and rectangles drew in 6.3 ms at 320x240 and 7.0 ms at 640x480,
clear included, and then waited about 10 ms for the retrace: one period, 60
frames a second. The text passed its check of the picture, in the font
`Roman_M`.

### Native texture mapping

Not run: xglbench runs it only when named, and the renderer does not use
it.

## Other Sun graphics hardware

XGLQuake was written and measured on a Sun ZX. It has also run on an SX,
described [above](#sx), and on a Creator3D and an Elite3D, with results in
the [README](../README.md#measure-performance); the Elite3D m6 and a
Creator3D have been measured with xglbench too, above
([Elite3D m6](#elite3d-m6), [Creator3D](#creator3d)). For the other boards
what follows is from Sun's documentation, not from trial.

Without `+xgl_quality` on the command line, XGLQuake 0.1.43 and later
choose the tier from the `XGL device` name: `Sun:SX` low, `Sun:LEO`
medium, `Sun:FFB` high, `Sun:AFB` ultra, and medium for any other.

What a board costs for the things the renderer does is measured by
[xglbench](../xglbench/README.md#run), whose short profiles from 0.9.7 put
the questions still open for each board: what a triangle and a call cost,
what each light costs and whether more than four are taken, what
translucent water costs, and how often the buffers can be switched. One
minute for the key numbers, or three for all of them, from `xglbench`:

```sh
./xglbench -csv board-quick.csv >board-quick.txt 2>&1
./xglbench -medium -csv board-medium.csv >board-medium.txt 2>&1
```

From 0.9.11 each report ends with a
[summary sheet](../xglbench/README.md#the-summary-sheet) that sets the
board beside the ZX row by row (triangles a second, pixels a second, what a
call, a light and a clear cost); `-summary` prints that sheet alone, and
`-norest` leaves out the rests between cases, after asking you to confirm:

```sh
./xglbench -medium -norest -summary
```

Add `-winsize 800 600` to measure at the size the game is played at. The
Elite3D m6's answers are [above](#elite3d-m6), from a 1024x768 run, and a
Creator3D's [above](#creator3d), at 320x240 and 640x480, with its lights,
which XGL works out in software on that board, from a run of 0.9.9. The ZX and the SX have not been run with 0.9.7 or later, so what more
than four lights cost on them is still open, and what translucent water
costs. A Creator3D Series 3 has drawn translucent water in the game, for
11% of the frame rate of `demo2` at `high` at 800x600.

| Hardware | `xgl_quality` | Expected |
| --- | --- | --- |
| ZX, TurboZX | `zx`, `medium` | Works: the board the renderer was made on. |
| Creator3D | `creator`, `high` | Works, and has been run at `high`. 24-bit windows with hardware double buffering and Z through XGL. See the note on gamma in [setup](setup.md). A Creator3D Series 3 ran the `demo1` and `demo3` timedemos at `high` at 24.6 and 21.5 FPS at 800x600; see [measured performance](../README.md#high-quality-on-a-creator3d-series-3-800x600). It draws [translucent water](render.md#translucent-water) (`r_wateralpha 0.4`), for 11% of the frame rate of `demo2` at `high` at 800x600 (24.7 to 21.9 FPS), and `high` turns it on from 0.1.52. What a Creator3D takes for a triangle, a call, a clear and a pixel, and its 60 buffer switches a second, are under [Creator3D](#creator3d). |
| Elite3D | `elite`, `ultra` | Works. An Elite3D m6 in a two-processor 450 MHz Ultra 60 under Solaris 7 ran the `demo1` timedemo at `medium` at 59.5 FPS and the `demo3` timedemo at `ultra` at 33.3 FPS with 0.1.32 and 40.6 FPS with 0.1.35, all at 800x600; see [measured performance](../README.md#measured-performance). The `medium` figures are held by the buffer switch, which waits for retrace and came 66.1 times a second on this display; see [Elite3D m6](#elite3d-m6). `-xglnowait` times a demo without that wait; see [timing without the retrace](render.md#timing-without-the-retrace). [Translucent water](render.md#translucent-water) (`r_wateralpha 0.4`) works on it with 0.1.41, for 9% of the frame rate of `demo2` at `ultra` at 800x600 and 12% at 1024x768. |
| Creator (not 3D) | none | Will not work: no double buffering or Z for 24-bit windows. |
| SX (SPARCstation 10SX, 20) | `sx`, `low` | Works as it is, at about a quarter of the ZX's speed for each triangle; see [SX](#sx). |
| GT (Graphics Tower) | `gt`, `low` | Unknown: Sun's Solaris 2.6 frame buffer handbook does not list it. If XGL supports it, about the SX's speed. |
| GS (CG12), GX (CG6), TurboGX, S24, PGX | none | Not believed to be possible due to lacking 24-bit Z-buffered 3D. |

Startup refuses a device unless XGL reports direct access, RGB color, a
Z-buffer and shading all in hardware, and two window buffers. The ZX, the
SX, the Creator3D and the Elite3D are known to work. `-xglanydevice` goes on with less, as long as
XGL can do each of these at all; the status bar is then redrawn every
frame, and with a single buffer frames are drawn in view and flicker.

For reference, analysis of published numbers gave the following approximate relative performance for Sun 3D hardware,
with a ZX being `1.0`. Prior hardware such as CG12, CG6, etc. ranked below `0.10`.

| Device | Rating |
| --- | --- |
| SX | 0.33 |
| GT | 0.35 |
| ZX | 1.0 |
| TurboZX | 1.8 |
| Creator3D | 3.0 |
| Creator3D Series 2/3 | 4.0 |
| E&S Freedom 3300 | 4.5 |
| Elite3D m3 | 5.5 |
| Elite3D m6 | 10.0 |

## Overlay planes

From Sun's documentation, not from trial. XGLQuake draws only in its 24-bit
TrueColor window, which always lies under any overlay, and uses no overlay
itself.

- **ZX.** Eight overlay planes form a separate 8-bit indexed frame buffer
  above the 24-bit image planes; the desktop and every 8-bit window live
  there. Each overlay pixel is solid or transparent, and drawing in the
  overlay "does not alter the image buffer contents" (*SPARCstation 10ZX and
  SPARCstation ZX Graphics Technology White Paper*, 1993).
- **Creator3D.** The overlay shares one 8-bit channel with the window IDs:
  each pixel holds either an overlay color or the ID of the window shown
  beneath, so a 24-bit window overwrites any overlay above it. The overlay
  has 256 less `maxwids` colors, 224 by default, and Series 1 and 2 have one
  color table for it and the 8-bit windows (*Solaris Handbook for SMCC Frame
  Buffers*, 1997).
- **Creator3D Series 3.** `ffbconfig -extovl enable` moves the window IDs to
  planes of their own and makes the overlay a full 256-color layer that, as
  on the ZX, neither disturbs the windows beneath nor is disturbed by them.
  Sun lists Solaris 2.6 HW 3/98 as the board's minimum; the Creator patch
  for 2.6 is 105360 and the XGL 3.3 patch 106395.
- **SX.** The 1997 handbook lists an 8-bit overlay visual of at most 230
  colors; the 1998 platform notes list none. The SX's one hardware context
  is switched each time the X server and XGL take turns drawing, and images
  are slow in 32-bit mode: x11perf's 500x500 PutImage runs 5.0 times a second
  there against 88.6 in 8-bit mode (*SPARCstation 10SX System Performance*,
  1993).

### A status bar in the overlay

Not tried. On the ZX the status bar could be an 8-bit overlay window over
the bottom of the game window, showing Quake's own pictures through a
colormap of its palette. It would be drawn once when it changes rather than
once for each buffer, and the game window could take the fast
[whole-window clear](#clears) every frame, saving the shortened clear in
small windows and the bar's redraw in large ones; see
[status bar](render.md#status-bar). Sun's 1993 x11perf figures for the ZX,
at a pixel depth not stated, put images at about 6.4 million pixels a
second, 2.4 ms for a 320x48 bar, and text at about 12 µs a character
against XGL's 23.

Not known: whether XGL draws in an overlay window at speed, and whether a
window over the bar costs the fast clear. The game makes no X call while
the switch thread is busy, and an upload would be no exception. The
Creator3D (shared channel, 224 colors) and the SX (context switches, slow
images) promise less.
