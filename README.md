# XGLQuake

XGLQuake is a port of WinQuake 1.06 (see original [readme.md](readme.id)) to Sun XGL on Solaris, targeting a SPARCstation
10 with a 60 MHz SM61 processor, 128 MB RAM, and Sun ZX (Leo) graphics (released July 5, 1993).
Because the ZX lacks hardware-accelerated texture mapping, XGLQuake approximates textures
with sampled-color polygons and draws the HUD and menus with native XGL text and geometry.
A similar approach can be seen at [testglobe.dev](https://testglobe.dev/web).

Currently, walls are if possible cut into shapes or areas from their textures, so
the patterns and shapes from the textures (which we can't draw with hardware) are
drawn with triangles (which we can draw with hardware). Smooth shading is used, as
well as increasing the total number of triangles, to enable both mapping the baked
lighting from Quake and dynamic lighting using up to 4 hardware lights. Originally
XGLQuake used an approximation of texture mapping done with
texture-sampled smooth-shaded triangles which yielded acceptable results on its
own but clashed with the cut-shape style so it is disabled by default for walls. It
is still used for models to imitate the appearance of their textures.

The intent here is to provide software demonstrating 3D hardware that has very little
other software available. That it runs in a playable manner would be a bonus. It
does achieve approximately 17 FPS at 640x480 and 22 FPS at 320x240 on a Sun SPARCStation 10
with 60MHz SM61 processor and ZX graphics. For comparison, a Sun Ultra 60 with 2x 450MHz
UltraSPARC II and Elite3D-m6 graphics gets about 120 FPS at 320x240 with `medium` settings
and 40 FPS at 800x600 with `ultra` graphics settings.

## Contents

- [Quick start](#quick-start)
  - [Build](#build)
  - [Game data and launch](#game-data-and-launch)
  - [config.cfg](#configcfg)
  - [Quality](#quality)
  - [Translucent water](#translucent-water)
  - [Common options](#common-options)
  - [Measure performance](#measure-performance)
  - [Measured performance](#measured-performance)
- [Hardware](#hardware)
  - [XGL benchmark](#xgl-benchmark)
  - [Memory limits](#memory-limits)
  - [Solaris audio and hardware interfaces](#solaris-audio-and-hardware-interfaces)
  - [SMP](#smp)
- [More documentation](#more-documentation)

## Quick start

### Build

Tested on Solaris 2.6 and 2.7. Install GNU make (tested on 3.8.2), GCC (tested on 4.3.6, for example from [tgcware](https://jupiterrise.com/tgcware/sunos5.6_sparc/stable/)), the Sun XGL SDK ([packages installed from CD](docs/build.md#solaris-packages) in Solaris 2.6 or 7),
and OpenWindows development files.
From the repository root:

```sh
cd WinQuake
make -f Makefile.XGL
```

Run the same make command after source updates; it rebuilds affected files
using generated `.d` dependencies. See [build details](docs/build.md) for
SDK paths and when a clean build is needed.

Makefile.XGL assumes a SuperSPARC or better processor with `-mcpu=supersparc`.

### Game data and launch

Place the resulting `xglquake` executable in your Quake directory, alongside
`id1/`. Shareware uses `id1/pak0.pak`; registered Quake 1.06 uses `id1/pak0.pak`
and `id1/pak1.pak`. Game data is not included.

Run from that Quake directory:

```sh
./xglquake -winsize 320 240 +map e1m1
```

Official Quake 1.00, 1.01, and 1.06 shareware PAK directories are recognized.
See [game data and display setup](docs/setup.md) for alternate
locations and shareware restrictions.

### config.cfg
If you use the `+` command line options you may find them sticking in unexpected ways
after being saved to `id1/config.cfg` which you may want to remove as it is recreated
by quake.

### Quality

`+xgl_quality` sets the renderer's detail settings together, as one of five
rough tiers. Without it the renderer picks the tier from the graphics board
XGL reports, and says so in one line at startup
(`XGL: quality ultra chosen for Sun:AFB; +xgl_quality overrides`):

`+xgl_quality` on the command line always wins, and a single setting on the
command line (`+xgl_detailtris 4096`, `+r_wateralpha 1`) replaces that one
setting of the tier chosen. See [quality settings](docs/render.md).

```sh
./xglquake -winsize 640 480 +xgl_quality high
```

| Tier | Also called | In short |
| --- | --- | --- |
| `ultralow` | `cg12`, `cg` | The coarsest walls the renderer makes, detail only close by, a twelfth of medium's detail allowance. Originally intended for CG12 but more realistically low settings for SX or GT. CG12 and CG6 would be too slow. |
| `low` | `sx`, `gt` | Coarse walls near the viewer only, original model triangles, a sixth of medium's detail allowance. For a Sun SX or GT, or for the highest frame rate on a ZX. |
| `medium` | `zx` | The settings for a ZX and for any board not in the table above. The intended settings for a Sun ZX and SM61 processor. |
| `high` | `creator` | Finer wall meshes to twice the range, four times the detail allowance, models subdivided twice, 12 MiB of memory for wall meshes instead of 8. For a Creator3D. Water is translucent (`r_wateralpha 0.4`). |
| `ultra` | `elite` | The finest meshes the renderer makes, to four times the range, with ten times the detail allowance, and 16 MiB of memory for wall meshes. For an Elite3D. Water is translucent (`r_wateralpha 0.4`), and a scene can have eight dynamic lights where the other tiers have four (`xgl_maxlights 8`). |


`+xgl_quality sx` is the same as `+xgl_quality low`, and so on.

`high` and `ultra` also turn on [translucent water](#translucent-water)
(`r_wateralpha 0.4`); at the lower tiers water is opaque unless
`+r_wateralpha` asks otherwise.

A tier named after a board is a guess at settings for it, not a statement
that the board works. Which boards are expected to run XGLQuake at all, which
will not, and what each needs is listed under
[other Sun graphics hardware](docs/hardware.md#other-sun-graphics-hardware):
in short the ZX, SX, Creator3D and Elite3D work, and the
CG12 and GT (Graphics Tower) are unknown.

Options take effect in the order given, and the last word wins. A setting
after the tier changes that one setting and keeps the rest of the tier; a
setting before it is replaced by the tier's value:

```sh
./xglquake +xgl_quality high +xgl_detailtris 4096
```

is `high` with a detail allowance of 4096. The same works in the console:
`xgl_quality low`, and `xgl_quality` alone names the tiers.

No tier setting is saved in `config.cfg`: each run takes its tier from the
board or from `+xgl_quality`. A setting to keep from run to run goes on the
command line or in `id1/autoexec.cfg`.

### Translucent water

`r_wateralpha` makes water translucent, so that what is under it shows.
`high` and `ultra` set it to 0.4, whether asked for or chosen for a
Creator3D or an Elite3D; at the lower tiers water is opaque until it is
asked for:

```sh
./xglquake -winsize 640 480 +xgl_quality medium +r_wateralpha 0.4
```

| Value | What it gives |
| --- | --- |
| `1` | Opaque water. The default, and what `ultralow`, `low` and `medium` set. |
| `0.7` | A strong tint: the water still looks like water and what is under it shows faintly. The value id's GLQuake notes give as an example. |
| `0.4` | What is under the water shows clearly. What `high` and `ultra` set, and the value this was tried with, on an Elite3D m6 in an Ultra 60 and on a Creator3D Series 3, where it works. |
| `0.3` | Very faint, "almost like fog" in id's words. |
| `0` | Water is not drawn at all. |

- Like the other tier settings it follows the order of the command line:
  `+xgl_quality ultra +r_wateralpha 1` is `ultra` with opaque water, and
  any `+xgl_quality` after a `+r_wateralpha` replaces it. It can also be
  typed in the console, `r_wateralpha 0.4`. It is not saved in
  `config.cfg`.
- It may only work well on the higher-end boards, which is why only `high`
  and `ultra` have it. The water is blended by the board, and while water is
  in view more of the map is drawn to show what is behind it. On the Elite3D
  m6 at `ultra` it cost 9% of the frame rate of `demo2` at 800x600 and 12%
  at 1024x768
  ([measured](#translucent-water-on-the-ultra-60-timedemo-demo2)), and on a
  Creator3D Series 3 at `high` 11% at 800x600
  ([measured](#high-quality-on-a-creator3d-series-3-800x600)).
  The Creator3D and Elite3D report blending in
  hardware (`transparency=2` in the `XGL device:` line printed at startup),
  and it has been seen working on an Elite3D m6 and a Creator3D Series 3;
  for the ZX and SX the line has not been recorded and it has not been
  tried.
- Slime, lava and teleporters take the same opacity as water.
- Unlike GLQuake it needs neither specially processed maps nor `r_novis 1`.
  Monsters and items under water still do not show from above it.

More under [translucent water](docs/render.md#translucent-water).

### Common options

Most useful first. Everything else is in the
[full settings table](docs/render.md#renderer-settings).

| Command-line option | Purpose |
| --- | --- |
| `-winsize 640 480` | Set the window size. Smaller is faster. |
| `+_snd_mixahead 0.1` | Mix less sound ahead, for less sound delay on a fast machine. The default is 0.3 seconds, which low frame rates need, and the value is saved in `config.cfg`; see [audio](#solaris-audio-and-hardware-interfaces). |
| `+xgl_quality low` | Set all the detail settings together; see [quality](#quality). |
| `+xgl_detailtris 3072` | Set the allowance of detailed wall triangles a frame (3072 is the default). Larger shows more of the textures and costs frame rate. |
| `+xgl_detailcache 16` | Set the memory for wall meshes, in MiB, 8 to 64. The default is 8; `high` sets 12 and `ultra` 16. When it is full, detailed walls not drawn lately are dropped and built again when next seen, so more helps where the detail allowance is large. Given after `+xgl_quality`, it replaces the tier's figure. |
| `+xgl_shapeface 1024` | Set the most triangles one wall face cut along texture shapes may have, 256 to 1024. The default is 256; `high` sets 512 and `ultra` 1024. A face that would need more is cut more coarsely. Given after `+xgl_quality`, it replaces the tier's figure. |
| `+xgl_shapepictures 0` | Judge every wall texture as a wall material. By default a texture that the map shows whole (a door, a sign, a switch, a window) is judged as a picture, and its walls are cut along its shapes whenever that is no worse than a smooth mesh. |
| `+xgl_shapemirror 0` | Divide every wall texture as a whole. By default a picture that is its own mirror image left to right, as a double door is, is divided as two mirrored halves where that fits it about as well, so that both leaves are cut alike. |
| `+xgl_shapefigures 0` | Do not look wall textures over for closed figures (discs, stars, runes, signs) to cut walls along their outlines, nor follow the round corners of pictures such as arched doors. The look is on at `medium` and above, and so by default, and off at `low` and `ultralow`: maps take longer to load with it, by an estimated few seconds for a map of new textures on a SPARCstation 10, not yet timed there. `+xgl_shapefigures 1` turns it on at any tier. Given after `+xgl_quality`, it replaces the tier's setting. |
| `+r_wateralpha 0.4` | Make water translucent; 1 is opaque. `high` and `ultra` set 0.4 and the lower tiers 1; it may only work well on the higher-end boards. Given after `+xgl_quality`, it replaces the tier's value. See [translucent water](#translucent-water). |
| `+xgl_alias_subdivide 0` | Keep the original triangles of models. By default near models are divided once; 2 divides them twice. |
| `+xgl_weapon_subdivide 0` | The same for the weapon in hand, which has its own setting. |
| `+xgl_shapes 0` | Draw every wall as a smooth mesh. By default walls whose textures have clear shapes are cut along them; see [texture shapes](docs/render.md#texture-shapes). |
| `+xgl_flatwall 0` | Sample the texture at each vertex of a wall that is not cut along shapes. By default such a wall is drawn in the one mean color of its texture, still lit across its triangles. |
| `+xgl_smp off` | Do without the helper thread on a machine with two or more processors; see [SMP](#smp). |
| `+xgl_profile 0` | No profiling, for measuring FPS. 1 prints summary timings, 2 detail. |
| `+xgl_keygrab 0` | Leave the keyboard to the desktop while the game is played. By default the game takes it, as it takes the pointer, so that a key combination of the desktop's cannot stop a held key; see [a held key that stops](docs/setup.md#a-held-key-that-stops). From 0.1.64. |
| `+xgl_keylog 1` | Print what is done with each doubtful key release and each report of the keyboard going or coming, for finding out why a held key stopped. From 0.1.64. |
| `-xglnowait` | For timing only: draw each frame straight into the window and make no buffer switch, so that `timedemo` is not held to the display's retrace. The picture flickers. From 0.1.51; on the Ultra 60's Elite3D it lifts `demo3` at `medium` from the display's 66 a second to 128.7 FPS at 320x240. See [timing without the retrace](docs/render.md#timing-without-the-retrace). |

More detail draws more triangles and costs frame rate. The detail allowance
is not a cap on all drawn triangles; see
[world detail](docs/render.md#world-detail) for how triangles are placed.

### Measure performance

Measure FPS without profiling:

```sh
./xglquake -winsize 640 480 +xgl_profile 0 +timedemo demo1 > xglquake-timedemo.txt 2>&1
```

The buffer switch that ends each frame waits for the display's retrace, so
that figure is held to the display's rate and moves in steps. To measure the
drawing alone, as `vid_vsync 0` would elsewhere, add `-xglnowait`: each frame
is drawn in view, flickering, and nothing waits.

```sh
./xglquake -winsize 640 480 -xglnowait +xgl_profile 0 +timedemo demo1 > xglquake-nowait.txt 2>&1
```

Then collect a detailed profile with the same resolution and detail settings:

```sh
./xglquake -winsize 640 480 +xgl_profile 2 +timedemo demo1 > xglquake-profile.txt 2>&1
```

These run at the tier chosen for the board. To compare one board with
another, or with the figures below, name the tier: `+xgl_quality medium`.

Keep the console closed during playback and quit after each timedemo finishes.
See [profiling details](docs/profile.md#profiling-details) for interpreting the
results. According to AI analysis, in the Sun ZX the frame rate moves in
steps of whole retrace periods (12.7, 15.2, 19.1 FPS), so small savings may not
change the result, however this stepped behavior is not observed directly in real results.
`-xglnowait`, above, measures without the buffer switch and so without these steps.

### Measured performance

All figures are `timedemo` results in frames a second (FPS), one run each
unless noted. A single run differs from the next by about 0.5 FPS on the
SPARCstation 10.

#### Medium quality, `timedemo demo1`

Approximate XGLQuake 0.1.8 - 0.1.32 results at medium/normal quality (there was some variance
between testing parameters in these runs so these aren't all analogous results to each other). This may not reflect
current performance on the latest build and is for rough comparison only.

| Machine | CPU | SMP | Graphics | 320x240 | 640x480 | 800x600 | 1024x768 |
| --- | --- | --- | --- | ---: | ---: | ---: | ---: |
| SS20 | 2x 125 MHz hyperSPARC | off | SX | 10.3 | | | |
| SS20 | 2x 125 MHz hyperSPARC | on | SX | 10.6 | | | |
| SS20 | 200 MHz hyperSPARC | off | SX | 12.6 | | | |
| SS10 | 60 MHz SuperSPARC | off | ZX | 22.3 | 15.7 | | |
| SS10 | 2x 60 MHz SuperSPARC | on | ZX | 23.5 | | | |
| SS20 | 200 MHz hyperSPARC | off | ZX | 25.2 | 17.6 | | |
| U1 | 200 MHz UltraSPARC | off | Creator3D | 38 | 29 | | |
| U60 | 2x 450 MHz UltraSPARC-II | auto | Elite3D m6 | 64.8 | 62.1 | 59.5 | |
| U60 | 2x 450 MHz UltraSPARC-II | auto | Elite3D m6, `-xglnowait` | 128.3 | 98.8 | 83.7 | 66.4 |

- The Ultra 60's figures in the row without `-xglnowait` barely change with
  the window's size. The buffer switch waits for the display's retrace,
  which `xglbench` measured on that machine at 66.1 a second, so no frame
  rate on that display can be higher; see
  [Elite3D m6](docs/hardware.md#elite3d-m6).
- The last row is the same machine with `-xglnowait`, which makes no buffer
  switch and so does not wait: the frame rate is then what the drawing
  takes, and falls with the window's size as it should. The picture flickers in
  this mode; see
  [timing without the retrace](docs/render.md#timing-without-the-retrace).
- The two-processor SPARCstation 10 figure is 0.1.29; runs of 0.1.26 to
  0.1.29 gave 23.1 to 24.0. What the second processor does is under
  [SMP](#smp).

#### Ultra quality on the Ultra 60, `timedemo demo3`

About 11,500 triangles a frame are drawn in the first two. Where the time went is in
[Measured on the Ultra 60](docs/test.md#measured-on-the-ultra-60-xglquake-0132-and-0135).
A Creator3D Series 3's figures at `high` are
[below](#high-quality-on-a-creator3d-series-3-800x600); it has not been run at `ultra`.
From 0.1.42 `ultra` also draws [translucent water](#translucent-water),
which the runs up to 0.1.36 did not have.

#### Translucent water on the Ultra 60, `timedemo demo2`

The same machine, `+xgl_quality ultra`, with water translucent
(`r_wateralpha 0.4`, what `ultra` sets from 0.1.42) and opaque
(`+r_wateralpha 1`). One run each, with 0.1.41 or 0.1.42, which draw
alike; whether `+xgl_profile` was on is not recorded.

| Window | Opaque water | Translucent water, 0.4 | Cost |
| --- | ---: | ---: | --- |
| 800x600 | 47.5 FPS, 21.1 ms | 43.4 FPS, 23.0 ms | 4.1 FPS, 9%: 2.0 ms a frame |
| 1024x768 | 40.1 FPS, 24.9 ms | 35.4 FPS, 28.2 ms | 4.7 FPS, 12%: 3.3 ms a frame |

The cost grows with the window, which suggests that most of it is the
blending itself, paid for each pixel of water, and less of it the extra
walls drawn behind the water.

#### High quality on a Creator3D Series 3, 800x600

`+xgl_quality high`, one run each. The machine and the XGLQuake version are
not recorded. `high` left water opaque before 0.1.52, so `demo2` was run
both ways.

| `timedemo` | FPS |
| --- | ---: |
| `demo1` | 24.6 |
| `demo3` | 21.5 |
| `demo2`, opaque water | 24.7 |
| `demo2`, translucent water (`+r_wateralpha 0.4`) | 21.9 |

Translucent water works on this board, for 2.8 FPS, 11%, of `demo2`: 5.2 ms
a frame. From 0.1.52 `high` turns it on by default.

[SMP](#smp) can help with performance and does improve map load time. 

## Hardware

### XGL benchmark

[xglbench](xglbench/README.md) is a standalone XGL benchmark that was used in
the development of XGLQuake to choose its rendering path. It tests basic
graphics-card functionality and performance and generates reports
independently of the game, with a summary that sets a board beside the
Sun ZX. What it measured on the Sun ZX, and how the renderer uses it, is in
[Measured on the Sun ZX](docs/hardware.md).

Part of xglbench is an XGL demo showing an animation of the cgsix (GX) boot
logo: see [cgsix.md](xglbench/cgsix.md).

### Memory limits

Minimum system memory has not been determined.

Measured during a game on the SPARCstation 10 with the ZX (one reading,
3 December 2026): **about 28 MiB in RAM**, and 95 MiB of address space.

The game's own storage is limited to **about 41 MiB**, the sum of the table
below, with up to 8 MiB more for a moment while a map loads. The limit on
world meshes is a setting, `xgl_detailcache`, in MiB from 8 to 64: `high`
sets it to 12 and `ultra` to 16, so those tiers may take 4 and 8 MiB more
than the table says, and `+xgl_detailcache 32` gives 24 MiB more. RAM in use is
less than that until the caches fill, and Quake's heap takes RAM only as it
is used. The address space is larger because it also counts the XGL and X
libraries and whatever the ZX maps into the process; how that 95 MiB divides
has not been examined. The game has not been regularly tested with less than
the current test machine's 512 MB of memory.

| What | At most |
| --- | ---: |
| Quake's own heap, taken whole at startup | 16 MiB |
| World meshes (`xgl_detailcache`: 12 MiB at `high`, 16 MiB at `ultra`) | 8 MiB |
| Texture pixels | 8 MiB |
| Model colors and model meshes, 1 MiB each | 2 MiB |
| Program and fixed work space (estimated from a build on another machine) | about 5 MiB |
| Helper thread on a multiprocessor, with meshes waiting to be taken | about 1 to 2 MiB |
| **Total** | **about 41 MiB** |
| Examining textures for shapes, only while a map loads | up to 8 MiB |

The mesh, texture and model limits fill only as far as a map needs. When the world mesh
limit is reached, detailed meshes not drawn recently are released and faces
fall back to their coarse meshes; when the texture limit is reached, the
textures kept from the map before are released first, and beyond that the
game stops with an error rather than drop textures silently. The smaller
items are listed under
[memory limits in detail](docs/render.md#memory-limits-in-detail).

To see what the running game uses on Solaris, in kilobytes (address space,
then RAM); the reading above was 97756 and 28972:

```sh
/usr/bin/ps -e -o vsz,rss,comm | grep xglquake
```

### Solaris audio and hardware interfaces

Solaris audio uses `/dev/audio`, 11,025 Hz 16-bit stereo, and the original
mono fallback. The XGL-specific `xgl_snd_sun.c` retains those device interfaces
with a larger mixing buffer and corrected nonblocking submission. CD audio
remains the existing null driver. System services and BSD/UDP networking use
the original Solaris source files and libraries.

The original Solaris submission path writes at most 1,024 bytes per update,
only about 23 ms of stereo audio. The XGL path submits all available mixed
sound, retains unwritten data on partial writes/backpressure, and services
the mixer during rendering and cache preparation, at most every 25 ms. Its
default 0.3-second lookahead trades some sound latency for tolerance of long
frames. A single blocking graphics call longer than the queued audio can
still cause a gap; this is not an independent audio thread.

### SMP

A second processor is used by default if one is detected online. This may
be disabled by `+xgl_smp off` and requested by `+xgl_smp on`; `auto` restores
the default. The setting is saved in `config.cfg`. One helper thread is
started, however many processors there are, and it does three things:

- shares the work of loading a map: finding shapes in wall textures and
  fitting model colors to skins;
- prepares models and the weapon in hand (triangle preparation) while the main thread draws the
  world;
- builds the detailed and cut wall meshes, so that walls coming into view
  need not wait for the main thread to get to them.

Measured with XGLQuake 0.1.23 on the SS10 with two 60 MHz SM61s and the ZX,
`demo1` at 320x240: the shared map-loading work took about half as long
(7.6 s to 3.9 s) and the frame rate rose modestly, by about 7% (19.7 to
21.1 FPS). On one processor `on` starts the helper but it builds no wall
meshes, and is not expected to help. Details and method are in
[testing](docs/test.md#measured-with-two-processors-xglquake-0123).

Apart from that helper, and on any number of processors, the buffer switch
that ends each frame is made on a thread of its own since XGLQuake 0.1.26:
the switch waits for the display's next retrace, and the main thread now
starts on the next frame meanwhile. `+xgl_swapthread 0` puts the switch back
on the main thread; the setting is saved in `config.cfg`. Measured with
XGLQuake 0.1.26 on the SS10 with two SM61s and the ZX, `demo1` at 320x240:
20.7 FPS with the switch on the main thread, 23.1 FPS with the thread, about
12% more. See
[testing](docs/test.md#measured-xglquake-0126). With the weapon in hand
prepared by the helper as well (0.1.27), the same run gave 24.0 FPS and,
repeated with the same code, 23.5: single runs differ by about half a frame
a second.

## More documentation

- [Rendering and tuning](docs/render.md): how the renderer works and every setting.
- [Measured on the Sun ZX](docs/hardware.md): device timings behind those choices.
- [Profiling details](docs/profile.md): reading `xgl_profile` reports.
- [Build details](docs/build.md) and [testing](docs/test.md).
- [Game data and display setup](docs/setup.md).
