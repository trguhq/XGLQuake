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

Those are flat triangles. Whether strips or triangle lists pay for the
smooth-shaded triangles the renderer draws has not been measured; the
`probe/mesh` cases of [xglbench](../xglbench/README.md#hardware-probes) are
there to find out.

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

## Other Sun graphics hardware

XGLQuake was written and measured on a Sun ZX. It has also run on an SX,
described [above](#sx), and on a Creator3D and an Elite3D, with results in
the [README](../README.md#measure-performance). For the other boards what
follows is from Sun's documentation, not from trial.

Without `+xgl_quality` on the command line, XGLQuake 0.1.43 and later
choose the tier from the `XGL device` name: `Sun:SX` low, `Sun:LEO`
medium, `Sun:FFB` high, `Sun:AFB` ultra, and medium for any other.

| Hardware | `xgl_quality` | Expected |
| --- | --- | --- |
| ZX, TurboZX | `zx`, `medium` | Works: the board the renderer was made on. |
| Creator3D | `creator`, `high` | Works, and has been run at `high`. 24-bit windows with hardware double buffering and Z through XGL. See the note on gamma in [setup](setup.md). |
| Elite3D | `elite`, `ultra` | Works. An Elite3D m6 in a two-processor 450 MHz Ultra 60 under Solaris 7 ran the `demo1` timedemo at `medium` at 59.5 FPS and the `demo3` timedemo at `ultra` at 33.3 FPS with 0.1.32 and 40.6 FPS with 0.1.35, all at 800x600; see [measured performance](../README.md#measured-performance). The `medium` figures seem to be limited by something, perhaps the display's refresh rate. [Translucent water](render.md#translucent-water) (`r_wateralpha 0.4`) works on it with 0.1.41, for 9% of the frame rate of `demo2` at `ultra` at 800x600 and 12% at 1024x768. |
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
