# xglbench

`xglbench` is a standalone Sun XGL benchmark that was developed for choosing the rendering path
for XGLQuake. It compares CPU-sampled material colors with optional native
XGL texture mapping, using procedural geometry and a generated RGB image.

## Contents

- **Using it:** [Build on Solaris](#build-on-solaris), [Run](#run), [The opening picture and cgsixdemo](#the-opening-picture-and-cgsixdemo), [The summary sheet](#the-summary-sheet), [Reading the report](#reading-the-report)
- **What the cases measure:** [Questions the suite addresses](#questions-the-suite-addresses), [Hardware probes](#hardware-probes), [Lighting and smooth shading](#lighting-and-smooth-shading), [Texture sampling and combined workloads](#texture-sampling-and-combined-workloads), [Native text and geometry UI](#native-text-and-geometry-ui), [Combined clears and transparency](#combined-clears-and-transparency), [Native XGL texture mapping](#native-xgl-texture-mapping), [Calibrated geometry and the whitepaper](#calibrated-geometry-and-the-whitepaper), [Bounded single-thread streaming](#bounded-single-thread-streaming)
- **For developers:** [Portable checks](#portable-checks), [References and license](#references-and-license)

## Build on Solaris

Use GNU make and an ANSI C compiler, with the XGL and OpenWindows development
headers and libraries installed (they are in packages on the Solaris CD or
Software Supplement CD):

```sh
cd xglbench
gmake
```

`gmake demo` builds `cgsixdemo` beside it from the same sources: the
[opening picture](#the-opening-picture-and-cgsixdemo) as a program of its
own. It takes the same `XGLHOME`, `OPENWINHOME` and `XGL_FIXED_HEADERS`
settings as `gmake`. The picture's showing and timing, and all of `-demo`,
are in `demo.c`, which xglbench links and which is `cgsixdemo`'s
whole main program: `cgsixdemo` is linked without the benchmark's driver,
`xglbench.c`, and is about a third less code for it. It takes its own
options and no others.

XGL's headers are taken from `/usr/openwin/include/xgl`, where Solaris 2.6
and 7 install them, and its libraries from
`/opt/SUNWits/Graphics-sw/xgl/lib`, as for the game. `OPENWINHOME` and
`XGLHOME` change those two places:

```sh
gmake XGLHOME=/path/to/xgl OPENWINHOME=/path/to/openwin
```

On Solaris 7, whose `xgl.h` GCC cannot use as it stands, build with the
same option as the game:

```sh
gmake XGL_FIXED_HEADERS=1
```

It copies XGL's headers into `build/include/xgl`, removing any backslash
followed only by spaces at the end of a line, searches the copy first and
defines `SUNXGL_WARNING_DISABLE`; see
[Solaris 7's XGL header](../docs/build.md#solaris-7s-xgl-header). The
system's headers are not changed, and `clean` removes the copy. Without the
option the build stops at its first check when it finds such a header.

`CC`, `CFLAGS`, `CPPFLAGS`, `LANGFLAGS`, `WARNFLAGS`, `LDFLAGS`, `XGL_LIBS`,
and `XGL_RPATH` can be overridden. For example, a compiler that does not
accept GCC's language/warning options can use:

```sh
gmake CC=cc LANGFLAGS= WARNFLAGS= CFLAGS=-O
```

The build follows the native 32-bit SPARC toolchain. It does not request
UltraSPARC instructions, 64-bit code, fast-math, or architecture-specific
assembly. There are no dependencies on engine objects or changes to the
engine makefiles. Runtime library paths are embedded with Solaris `-R`;
the XGL device pipeline must also be installed for the selected framebuffer.
`LANGFLAGS` defaults to empty so the compiler's normal language mode can
expose the installed Solaris/XGL interfaces. `__EXTENSIONS__` remains enabled
for Solaris interfaces such as `gethrtime()`. The source remains compatible
with C90; no strict-language flag is required.

After the first build, `gmake` compiles only what has changed. Each source
file is an object of its own under `build/`: after a `git pull` that changes
one or two files, those are compiled and the program is linked, and
`gmake demo` reuses the same objects. The version is alone in
`version.c`, so a new version compiles those few lines. Every
source includes `xglbench.h`, so a change to it compiles them all.
`gmake clean` is needed only when a setting given to `gmake` changes, such
as `XGL_FIXED_HEADERS`, `XB_FBIO`, `XB_THREADS` or `CFLAGS`: give the same
settings every time.

`gmake sdk-check` checks the configured header locations. Compilation and
linking against the real installed SDK remain the authoritative API check.

Use the XGL installation supplied for the target Solaris system; do not
assume a newer SDK or a particular release from the OS name alone. The
benchmark records the runtime version and device capabilities. The benchmark
retains ANSI C and the native 32-bit build. Native mapping uses the Texture
Map interface introduced in XGL 3.1; XGL 3.0 SDK compatibility is not claimed.
The existing lighting backend also uses 3.1 attributes. Other device pipelines may skip
unsupported or incorrect paths. Actual cross-version compatibility still
requires builds and readback checks against those installed SDKs/runtimes.

## Run

The version is the first line of every report (`xglbench 0.9.52`). Its last
part goes up by one with every change pushed to the repository and runs to
99 before the middle part goes up, as XGLQuake's does (0.1.99, then
0.2.0): 0.9.9 is followed by 0.9.10, and 0.9.99 by 0.10.0. So 0.9.10 is
later than 0.9.9, not earlier.

xglbench defaults to the **quick** profile at **320x240**, with a one-minute
elapsed-time limit:

```sh
./xglbench >zx-results.txt 2>&1
./xglbench -medium -csv zx-medium.csv >zx-medium.txt 2>&1
./xglbench -long -csv zx-long.csv >zx-long.txt 2>&1
./xglbench -extralong -csv zx-full.csv >zx-full.txt 2>&1
```

The profiles prioritize comparisons, use short measurement intervals, and rest
the graphics device after setup and between cases. Quick, medium and long
allow at most one, three and seven minutes including rest, with headroom for
setup and readback validation. Every profile has a finite elapsed-time limit
and a further ten-second grace period for stopping
and cleanup. Extra-long selects every case except native texture mapping,
with a 45-minute limit.

Whatever the profile, a case is abandoned as soon as one of its frames takes
longer than a second, starting with the first image it draws. It is reported
with the measured frame time and counted as a time-limit discard; the run
continues with the next case.

| Profile | Cases per resolution | Resolutions | Seconds/trial | Repeats | Warm-up/case | Minimum rest | Elapsed-time limit |
| --- | --- | --- | --- | --- | --- | --- | --- |
| `-quick` (default) | 16 | 320x240 | 0.2 | 1 | 0.02 s | 1.5 s | 60 s |
| `-medium` | 34 | 320x240 | 0.25 | 2 | 0.03 s | 2.5 s | 180 s |
| `-long` | 34 | 320x240, 640x480 | 0.4 | 2 | 0.05 s | 3.0 s | 420 s |
| `-extralong` | 240 | 320x240, 640x480 | 0.5 | 3 | 0.1 s | 2.0 s | 2700 s (45 min) |

The three short profiles ask what is still open about a graphics
board, in the renderer's own terms. The comparisons that chose the rendering
path (CPU against XGL lighting, baked light, sampled-texture controls, menu
and console text) are settled; they stay in the registry for `-test` and
`-extralong`. The cases run in the order below, which is their priority: a
run that meets its time limit loses the last ones first.

The illuminated cases run on any board whose XGL can light at
all, whether it reports lighting in hardware or in software. A Creator3D
reports software: the board draws and the processor works out the lights,
which is also what happens in the game there. Such a result carries the
note `XGL reports lighting in software`, and the report's heading says the
same. Only a device that reports no lighting is passed over.

**Quick**, 16 cases, a board's key numbers:

| Cases | What they tell |
| --- | --- |
| `probe/mesh/polygons`, `polygons-8`, `strips-8` | What a small smooth triangle costs, what a call costs, and whether strips pay. |
| `probe/lighting/unlit-color-points`, `lit-lights-off-1`, `lit-point-1`, `lit-point-4`, `lit-point-8` | What illumination costs, what each light costs, and whether the board takes more than the four lights the renderer uses. |
| `probe/water/blended-mesh` | What translucent water costs in triangles: compare with `probe/mesh/polygons`. |
| `transparency/opaque/far-to-near`, `transparency/blended-zfreeze/far-to-near` | What blending costs in pixels: four large layers, opaque and blended. |
| `overhead/color-depth-clear`, `overhead/swap` | The clear, and how often the buffers can be switched, which no frame rate can exceed. |
| `frame/cached/depth-1` | One whole frame: clear, 2,048 triangles, native HUD and switch. |
| `fill/small/z-on`, `fill/large/z-on` | Whether triangles or pixels hold the board up. |

**Medium** adds 18:

| Cases | What they tell |
| --- | --- |
| `probe/mesh/strips-32`, `triangle-list`, `triangle-list-8`, `strips-2`, `strips-4` | The rest of the mesh probe, so its findings are complete: lists, and how short a strip still pays. |
| `probe/lighting/unlit-normal-points`, `lit-directional-1`, `lit-point-16` | Normals without illumination, a directional light, and sixteen lights. |
| `probe/state/lit-unlit-grouped`, `-alternating` | What a change between lit and unlit drawing costs. |
| `probe/swap/interval`, `busy-6ms` | The period between buffer switches and where the wait is. |
| `probe/persist/depth-only-clear`, `viewport-clear` | Whether an unchanged status bar may be left in place. |
| `overhead/depth-clear` | A depth clear on its own. |
| `area/16px`, `area/100px`, `area/1024px` | Time against triangle size at a fixed count. |

**Long** runs the same 34 at both resolutions with longer trials, which
shows where pixels begin to matter. An explicit `-winsize` runs any profile
at the size the game is played at instead:

```sh
./xglbench -medium -winsize 800 600 -csv board-800.csv >board-800.txt 2>&1
```

Native texture mapping runs only when named with `-test`: on the Sun ZX it
executes in software, at seconds per frame. `-extralong` runs 240 of the
registry's 262 cases: all but native texture mapping and the threaded
switch probe. The later sections describe all available
families; a short profile need not include every case described there.

Keep both standard output and standard error when collecting a hardware run,
as in the examples above. XGL error details and setup-stage diagnostics are
written to standard error. After rebuilding, first check native text and UI
readback at both standard resolutions and a small complete-frame group
before repeating the full long profile:

```sh
./xglbench -long -test ui/ -csv zx-ui.csv >zx-ui.txt 2>&1
./xglbench -test texture-map/facet-flat/frame/depth-0 -winsize 320 240 >zx-frame.txt 2>&1
```

HUD, menu and console drawing uses XGL stroke text and filled geometry.
There are no UI image uploads, bitmap glyph atlases, raster copies or masks.
The former `hud/opaque-copy` and `hud/masked-copy` cases are removed. Optional
native texture-mapping experiments still use memory rasters as texture data;
their storage and sampled-color checks remain independent of UI rendering.

The elapsed-time limits include opening XGL, setup, validation, measurements
and idle pauses. At the limit, the program stops starting new work and discards
any incomplete current case. During an orderly stop, that case is marked
skipped with failure kind `time-limit`, and the terminal summary reports how
many selected cases were not run. Each unattempted case has a `not-run` CSV
summary row with empty timing fields. Keep the terminal report with the CSV
for device metadata and error details.

A POSIX `SIGALRM` timer runs in the same process, without another application
thread or SMP work. If a blocked draw or cleanup still prevents termination
after the additional ten-second grace period, its signal handler calls
`_exit(124)`. This forced exit bypasses normal XGL cleanup and buffered output
flushing. Completed cases are flushed as they are reported, but the last CSV
record or terminal summary can be incomplete after a forced exit. This timer
depends on OS signal delivery; it cannot recover a kernel/driver hang that
prevents delivery or guarantee that graphics hardware stops immediately.

After setup and between cases, the scheduled idle period is the greater of
the configured minimum pause and **twice the preceding active elapsed time**.
Case activity includes configuration, preview, warm-up and measured trials.
These pauses follow device completion and stay outside all reported rendering
and CPU intervals. Events are still polled during pauses, so Escape or closing
the window can stop the run. `-rest N` sets only the fixed minimum, and N
must be 1 second or more; the two-to-one idle-to-active rule remains in
effect whatever N is. A smaller value is refused with a message that names
`-norest`, so that running a board almost nonstop always passes that
option's warning and question.

Setup, readback validation and minimum work counts vary with the machine, so
profiles may finish early or reach their limits before attempting every
selected case. Extra-long's default workload and rest periods take roughly
37 minutes before setup and validation; its 45-minute limit can leave cases
unattempted on slower systems. These measures reduce continuous benchmark
activity, but do not measure temperature or guarantee protection for aging
graphics hardware.

The Leo paper describes 11 custom ASICs plus memory in a compact two-board
assembly measuring 5.7 x 6.7 x 0.6 inches, fitting a standard 2S SBus slot
(printed pages 101 and 107, section 9). Its documented 1280x1024, 76 Hz video
path continues scanning out during application idle (pages 102, 105 and 107,
section 7). A 320x240 benchmark window changes neither the board's display
mode nor its power state. Pauses stop benchmark commands; two-to-one rest does
not imply two-thirds less power or heat. Airflow around this compact assembly
matters, but the paper supplies no fan layout, required airflow, temperature
thresholds, or temperature-sensor/shutdown guarantees. Cooling decisions need
the actual workstation's service information and condition; this benchmark
cannot infer a safe thermal cutoff.

An explicit `-winsize` runs only that resolution, without changing the profile
timings. Multi-resolution profiles resize the same
window between suites and keep each resolution's results separate. Resize and
warm-up work are outside the measured rendering intervals.

```sh
./xglbench -winsize 800 600
./xglbench -list
./xglbench -extralong -list
./xglbench -test submit/multi_polygon/batch-128 -winsize 320 240
./xglbench -extralong -test pipeline/ -queue 2 -csv pipeline.csv
./xglbench -quick -test lighting/ -seconds .2 -warmup .02 -rest 1 -csv lighting.csv
```

`-test TEXT` selects matching names from the **full 262-case registry**, even
when they are outside the profile's usual subset. The chosen profile still
supplies resolutions, timings, pauses and any elapsed-time limit.
`-list` shows the selected profile or filter without opening XGL. Every name
contains a slash, so `-test / -list` shows the entire registry.

Explicit `-seconds`, `-warmup`, `-repeats` or `-rest` values override that
setting. This is independent of
argument order: `-seconds .2 -quick` and `-quick -seconds .2` have the same
effect. Unspecified settings still come from the selected profile.
Timing overrides retain the selected profile's elapsed-time limit,
ten-second grace period and adaptive idle rule. There is no unlimited mode.
Choose extra-long when a filtered comparison needs more time, up to its
45-minute limit.

Options:

| Option | Meaning |
| --- | --- |
| `-quick`, `-medium`, `-long`, `-extralong` | Choose a profile; quick is the default. |
| `-winsize W H` | Run one requested drawable size; width 128 through 4096, height 64 through 4096. |
| `-seconds N` | Override the minimum measured duration per trial. |
| `-warmup N` | Override unmeasured warm-up duration. |
| `-repeats N` | Override trials per case, range 1 through 31. |
| `-rest N` | Override the minimum rest in seconds, 1 or more; the adaptive two-to-one rest period still applies. A value below 1 is refused: use `-norest`. |
| `-triangles N` | Positive even base triangle count, at most 16384; default 512. Normal transparency cases use a fixed eight triangles; explicit transparency stress cases use this setting. |
| `-queue N` | Maximum outstanding work items in streaming cases, 1 through 8; default 2. Serialized controls use one slot. |
| `-sim-fps N` | Deterministic simulated frame rate for 10 Hz lightstyles, from 1 to 240; default 15. Use 60 for the previous cadence. This does not pace rendering or change the elapsed-time limits. |
| `-test TEXT[,TEXT]` | Select names containing any of the comma-separated texts from the full registry, retaining the profile's other settings. |
| `-csv PATH` | Save machine-readable results as well as the terminal report. |
| `-summary` | Print only the [summary sheet](#the-summary-sheet), with no report and no progress lines. A `-csv` file is still written in full. |
| `-norest` | Do not rest at all after setup or between cases, where the profile rests 1.5 to 3 seconds and at least twice the time the case took. The cases, trials and time limit are the profile's. Warns that the board will draw nonstop and asks `Continue? [y/N]` before anything is drawn. Not with `-rest`. See [the rests](#the-rests-between-cases). |
| `-nologo` | Do not show [the opening picture](#the-opening-picture-and-cgsixdemo), which otherwise moves for 5 seconds before the first case, the same way every run, and is timed as `logo/animated`. |
| `-noanimate` | The opening picture is kept still for 3 seconds instead, and timed as `logo/still`. `-animate`, the default, undoes it: the later of the two given is the one that counts. |
| `-sound` | The moving picture's [sound](#the-sound) too. Off by default, because the processor makes the sound and the time is then not the picture's alone; the result's note says when it was on. |
| `-detail N` | How finely the opening picture is made: 1 (1,850 triangles), 2 (4,072) or 3 (6,258). The default goes by the XGL device. |
| `-trans`, `-notrans` | The opening picture's four solids [seen through](#transparent-solids), 75% opaque, or not. They are seen through by default on every device where XGL blends. The later of the two given is the one that counts. |
| `-flash N`, `-noflash` | When a solid in the opening picture flashes for an instant: `0` never, `1` when two solids meet, both of them, `2` when a solid bumps into anything. The default is `1`. `-noflash` is `-flash 0`. The later one given is the one that counts. |
| `-shadows` | [Shadows on the opening picture's walls](#wall-shadows) from all five lights, exact wherever they cross. The processor finds their edges for every picture and XGL lights them, so this is a good deal more work for both: the result's note says `shadows`. Off by default; on a ZX it halves the rate. |
| `-demo` | Show only the opening picture, in motion, in a resizable 512x512 window, until Escape. No case is run and no report is written. With it `-noanimate` keeps the picture still, `-nosound` keeps it quiet and `-fps` shows pictures a second in XGL stroke text. The same as the `cgsixdemo` program. |
| `-display DISPLAY` | Select an X display. Local DGA is the intended path. |
| `-allow-fallback` | Permit a software/non-DGA configuration for diagnosis. |
| `-no-error-detection` | Leave XGL's own argument checking off for the run; see [XGL error detection](#xgl-error-detection). |
| `-list` | List selected case names without opening a display. |
| `-help` | Print usage without opening a display. |

Options that are switches follow one rule, here and in `cgsixdemo`:

- Alone, a switch is on: `-shadows` is `-shadows on` is `-shadows 1`.
- `off` or `0` after it turns it off: `-shadows off` is `-shadows 0`.
- Every switch has a `-no` form, which is the switch with 0: `-noshadows`,
  `-nologo` for `-logo 0`, `-noanimate`, `-notrans`, `-nosound`,
  `-noflash`, `-nofps`, `-nodemo`, `-nosummary`, `-nolist`,
  `-no-error-detection` and `-no-allow-fallback`.
- `-flash` has three settings, 0, 1 and 2; alone or with `on` it is 1.
- `-norest` is `-rest 0`, and asks its question either way.
- Where one switch is given more than once, the last counts. `-rest` is the
  exception: `-norest` or `-rest 0` together with another `-rest` is
  refused, as it was.

The graphics window shows test geometry; the launching terminal receives the
report. Progress goes to standard error. CSV output is optional and its name
is supplied by the caller. Keep the window fully visible and unobscured, and
avoid moving it during a trial. The window manager is told that
the window has one size, the test's, so that it offers no way to resize it;
only `-demo` and `cgsixdemo` have a window that can be resized. Run on the workstation's local
OpenWindows display rather than through SSH X forwarding. Background work
and window-system activity can materially affect a 60 MHz machine. There is
no randomized test order, so rerun close comparisons and control changes in
background load. The quick profile's single trial is an initial comparison,
not an assessment of run-to-run variation.

A run at two sizes grows the window to 640x480 partway through. If it grows under another window, such as the terminal the run was started
from, xglbench brings it to the front once. If it still is not whole within
5 seconds the run stops with `Resize failed`, and the message says what was
seen: the size the window has, whether it is shown, and whether it is still
partly covered. Leave room for a 640x480 window before a `-long` or
`-extralong` run.

### The rests between cases

After setup and after every case xglbench rests the device: for the
profile's minimum pause or twice the time the case took, whichever is
longer. Most of a run's minutes are these rests. `-norest` leaves them out
altogether and changes nothing else: the same cases, the same trials of the
same length, the same time limit. `-rest N` changes only the minimum and
takes 1 second or more; anything shorter is refused, which
leaves `-norest` and its question as the only way to rest less. `-rest 0`
is `-norest` by another name, question and all.

```sh
./xglbench -medium -norest -summary
```

The rests are there as a courtesy to old hardware, with no measurement of
temperature behind them; the report says which rule was used. With
`-norest` the device works without a break for the whole run: about a
quarter of a minute of drawing for the quick profile and under two minutes
for the long one. A case's timing does not include the rest either way.

Because of that, `-norest` first says so and asks, before it opens XGL or
writes anything:

```text
-norest: the board will draw nonstop for the whole run, about 18 seconds of
drawing besides setup, with none of the rests xglbench takes between cases.
Continue? [y/N]
```

Only an answer that starts with `y` or `Y` runs the benchmark. Anything
else, an empty line included, prints `Not run.` and ends with status 1.
`-list` does not ask.

The question does not get lost when output is redirected:

- It goes to standard error, so `>board.txt` alone leaves it on the screen.
- With `>board.txt 2>&1` it is in the file and is also written straight to
  the terminal, as long as the answer is being typed there.
- The answer is read from standard input. For a run nobody is watching,
  supply it: `echo y | ./xglbench -medium -norest >board.txt 2>&1`.
- With no input to read (`</dev/null`, or a job with no terminal) the
  answer counts as no and the program ends at once; it does not wait.

## The opening picture and cgsixdemo

For its first 5 seconds xglbench shows the picture a Sun GX (cg6) board was
known by: a room, the Sun logo floating in it and four solids, a cube, a
bowl, a rod and a four-cornered solid, each lit and each a lamp of its own
color. It is a test like the others, and of the kind this program is for:
everything in it is XGL's work.

- The picture is lit triangles with a color and a normal at each corner,
  sent by `xgl_multi_simple_polygon` in batches of 256, as the game sends
  its lit geometry.
- XGL lights them at each corner: one ambient light, one directional light
  from over the viewer's right shoulder, and four positional lights with
  attenuation, one in the middle of each solid, with specular highlights.
  The bowl's is a little way behind its dish and not at its middle, which
  the dish passes through: a corner with a light exactly on it has no
  direction to that light, and a Sun ZX at times dropped the middle of
  the dish for it.
  Each part has its own share of the ambient light, XGL's ambient
  coefficient: the solids, which are lamps, take more of it than the dim
  room and the logo, so that what no light reaches is deeper and the
  solids' colors show on the walls.
  Nothing is lit by the processor, and nothing is shaded into the colors:
  the room, the logo and each solid are one color each, which
  `build/test_logo` checks. A side that looks dark is one turned from the
  directional light and far from a lamp.
- XGL's view transform is the perspective, and its model transform puts the
  logo and each solid where it is. A picture in motion costs the processor
  five small matrices and four light positions, and nothing for each point.
- XGL's Z buffer sorts it. There are no shadows: XGL has none to give.
- Every edge of the logo is rounded the same way: front and back, and the
  ends of its legs, in two steps (the leg ends in one at `-detail 1`). XGL
  shades smoothly across the steps.

The window is the test's window, at the test's size. The room takes the
window's shape: in a 640x480 window it is wider than it is high, and the
logo and the solids are the size they are in a square one, with more room
round them. Nothing is stretched.

The picture [moves](#the-motion) for those 5 seconds, without sound, and
every run's 5 seconds are the same: what is in it sets off at speeds and
spins that are written down, not left to chance, so that one run's time can
be set against another's. With `-noanimate` it is still, for 3 seconds.
Either way its drawing is timed, and reported at the head of the first
size's table. A run at two window sizes, such as `-long`, shows
it again when the window has grown: the same 5 seconds from the start of
the motion (or 3 seconds still). Each showing is named on the console as
the cases are (`[320x240] logo/animated`, then `[640x480] logo/animated`)
and reported at the head of that size's table,
in the CSV, in that size's summary sheet and in the comparison of the two
sizes. It is timed as a case is but is not one of the planned cases, so the
counts of cases completed do not include it:

```text
Test                                    total_ms   prep_ms render_ms   swap_ms   done/sec  calls
logo/animated                           ...
```

| Result | What is timed |
|---|---|
| `logo/animated` | Every picture drawn in the 5 seconds, one as soon as the last is shown. `total_ms` is from one picture shown to the next, so `done/sec` divided by the triangle count is the pictures a second. |
| `logo/still` | With `-noanimate`. The picture is drawn twice. The first drawing is XGL's first use of its lights and transforms and is not timed; the second is. The picture then stays up for the rest of the 3 seconds. |

`prep_ms` is the motion, `render_ms` the clear and the drawing, and
`swap_ms` the buffer switch. The result is also in the CSV, as a trial row
and a summary row, and in [the summary sheet](#the-summary-sheet) as `Logo
picture` or `Logo moving`. It is not one of the planned cases and is in none
of their counts. If the window is exposed or covered meanwhile, the picture
is reported as not timed. A device whose XGL cannot light shows no picture,
says so, and runs its cases as before. The seconds a still picture stays up
are not counted as work when the first rest is reckoned.

`-detail` sets how finely the round things are made. The default is 1 on
`Sun:SX`, which draws a triangle in about four times a ZX's time and lights
on the processor, 3 on `Sun:FFB` and `Sun:AFB`, and 2 on a ZX and anything
else. The result's note names the detail and its line the triangle count, so
two boards are compared at the same `-detail`.

### Transparent solids

The four solids are 75% opaque on every device: a quarter of the room, the
logo and the other solids behind them shows through. `-notrans` draws
them solid, and `-trans` asks for the default by name. This too is XGL's
work:

- The room and the logo are drawn first, solid. The solids follow, the
  furthest from the eye first, with `XGL_TRANSP_BLENDED` and
  `XGL_BLEND_ARBITRARY_BG` at a transparency of 0.25, depth tested and
  written. Which solid is furthest goes by their middles, and where two
  nearly touch that can be wrong for a part of one: with depth written,
  what is behind a solid already drawn is left out there.
- Only a solid's faces toward the eye are drawn (`XGL_CULL_BACK`), so that
  a face is never blended over the one in front of it. XGL tells the two
  apart by the way a triangle's corners go round; every triangle of the
  picture goes round the way its normals point. The bowl's dish can still
  be seen through its side, red over red.
- XGL is asked whether the device blends at all. Where it says not, the
  solids are drawn solid, and `-trans` says so once.

The result's note says `solids 75% opaque` when they were, and the two
ways are different work: half of each solid's triangles are left out and
the rest are blended. Compare two boards with both at `-trans` or both at
`-notrans`. It has been seen to draw rightly on a ZX, a Creator3D and an
Elite3D, and is taken to be something every XGL device does. What an SX
does with it has not been seen.

### Wall shadows

`-shadows` has the four solids and the logo throw shadows on the room's
walls, from all five lights: the far light and the lamp inside each solid.
XGL has no shadows of its own, so the processor finds where they fall and
XGL does the rest:

- For each light and each thing in its way, the thing's outline as that
  light sees it is found from the same shape its collisions use and thrown
  on each of the five walls it reaches: at `6 + 4 * detail` points round
  it for the far light, whose shadows are the sharpest, and
  `6 + 2 * detail` for a lamp. A lamp throws no shadow of the solid it is
  inside.
- Each wall is divided into the squares XGL lights it by. A square that
  any shadow touches is cut into patches, each out of exactly the lights
  that do not reach it: every shadow cuts every patch it crosses in two,
  the part in it and the part out of it. So a place two lights' shadows
  cross is out of both, a place all five cross is out of all five, and no
  place is counted twice however many things shade it from one light.
- The patches are gathered by which lights they are out of, as many as 32
  sets, and each set is drawn as triangles of the wall's own color, just
  off the wall, with exactly those lights switched off
  (`XGL_3D_CTX_LIGHT_SWITCHES`). XGL lights them with the lights that are
  left, so a shadow is dark only of its own lights and keeps the others'
  colors. Nothing is painted darker by hand.
- A lamp's shadow takes half of that lamp's light, not all of it: the
  whole solid glows, and a point of light at its middle alone would
  throw a harder shadow than it does. For that each lamp has a second
  XGL light in the same place, half as bright and switched off; a patch
  the lamp does not reach has the lamp switched off and that one switched
  on in its stead. The far light's shadow takes all of the far light.
  Only switches change while a picture is drawn, never a light's color:
  turning the lamps themselves down and up made the shadows flicker. XGL
  holds ten lights so, of which six are on at once
  as before.
- All of such a square is drawn again, its lit patches too, so that XGL
  lights both sides of a shadow's edge at the same places and the two
  differ only by the lights that are off.
- They are found again for every picture, so they move with what throws
  them.

What it does not do: nothing but the walls is shadowed, so no solid
shades another or the logo; the logo's shadow is of its whole slab, the
slots between its bars not cut out; and a shadow's edge is straight
between the points found round its outline, most plainly a lamp's shadow
of something round at `-detail 1`.

It is more work for both sides. In a 4:3 window it adds about 1,140 lit triangles
a picture at detail 1, 1,880 at detail 2 and 2,820 at detail 3, to the
picture's own 1,850, 4,072 and 6,258, in about 22 sets of light switches.
Finding them took about 0.9, 1.4 and 1.8 million instructions a picture on
the host these checks run on, against about 0.02 million for the motion
itself; on a 60 MHz SPARC that is a guess of 30 to 60 milliseconds a
picture, not a measurement. The `done` count of a `logo/*` result is
still the picture's own triangles and not the shadows', and the note says
`shadows`: compare two boards with both at `-shadows` or both without.

It is off by default because it is costly. It has been run on an Elite3D
and on a ZX, where it draws as intended. On the ZX, in a SPARCstation 10
with two 60 MHz SM61s, `-demo` at 512x512 and detail 2 (4,072 lit
triangles, xglbench 0.9.51) gave:

| | Pictures a second | To draw one |
| --- | ---: | ---: |
| Without `-shadows` | 9.3 | 88 ms |
| With `-shadows` | 4.7 | 150 ms |

So shadows halve the rate there. The slowdown on the Elite3D has not been
measured.

### The motion

The motion goes by the clock, not by the pictures: a slow board shows fewer
pictures of the same motion, and as many as XGL can finish.

- Everything starts where the still picture has it. Each solid sets off at a
  slow pace, turning slowly about each axis. In `cgsixdemo` and `-demo` the
  direction and the turning are chosen by chance, and each run starts
  differently. The benchmark's picture sets off the same way every run, from
  the table `logo_set` in `logo.c`, and things meet in its 5
  seconds, so the work of their meeting is in its time.
- Chance is a small generator of the program's own, started from the time of
  day. It asks nothing of the system's library, which differs from one
  Solaris release to another, and it gives the same numbers on a 32-bit and a
  64-bit machine.
- The logo floats free. It is heavy, eight solids' worth, and nothing holds
  it to the way it first lay: it drifts at under half a solid's pace and
  turns over about once a minute, any which way, so its back is seen as
  often as its face.
- Things meet as they are shaped: a cube with round edges, a rod, a
  four-cornered solid, half a ball for the bowl, and for the logo a slab
  with round corners, each turned as it is drawn. A shape and what is drawn
  of it differ by no more than about 3 pixels of a 512-pixel window. The one
  liberty is the bowl, whose hollow is covered flat: what comes at its open
  side stops level with its rim.
- A wall turns a thing back with the speed it met. A corner that strikes
  first sets the thing turning, and its motion is shared between going and
  turning; none is gained or lost.
- A solid that meets the logo goes back nearly as it came, as a small thing
  does from a large one, and the logo is moved and turned a little.
- Two solids part 1.8 times as fast as they met. This is not physics, and is
  the only place speed comes from. Nothing goes or turns more than three
  times as fast as it settles to, and the extra tapers off over a few
  seconds.
- Two solids that bump into each other flash, both of them, very briefly.
  `-flash 2` has a solid flash when it bumps into anything, a wall or the
  logo as well, and `-flash 0` or `-noflash` turns it off. The picture
  drawn straight after the bump has all of the flash, it is a third of
  that 0.06 seconds later and gone within a sixth of a second, so on a
  slow board it is one picture long. A touch too gentle to be heard does
  not flash. The flash is in proportion to how fast the two surfaces met,
  as the sound's loudness is: twice the speed is twice the flash, up to
  2.5 times the usual pace, where both are at their most. At the most its
  lamp is twice as bright and the solid itself takes up to
  0.3 more of the ambient light, the more the harder it was hit. XGL does
  both: the lamp is given a lesser fall-off with distance
  (`XGL_LIGHT_ATTENUATION_1` and `_2`), so no color goes over 1, and the
  solid a greater ambient coefficient. The solid's surface flashes too,
  seen through or not: while it flashes XGL draws it in one color from
  the context, its own gone up to 0.9 of the way to white, in place of
  its corners' colors, and lights that as it lights everything; and a
  solid that is seen through is seen through the less by as much as it
  flashes, fully solid from a little over half the fullest flash. Each is
  set once before the picture, or the solid, is drawn.
- The still picture has the four-cornered solid leaning out of the open
  side and into the logo's edge, and the logo's corner in a side wall, as
  the original has them. In motion they are eased apart over the first
  second.

How near two things are is found by Gilbert, Johnson and Keerthi's method
(1988), which asks of each shape only which of its points lies furthest a
given way. It is run for the pairs that are near each other, 30 times a
second or once a picture if that is oftener, and starts from its last
answer. Counted on the development host, a second of motion is about
300,000 instructions, twice what it cost when every solid was a ball; on
the machine itself it is the `prep_ms` of `logo/animated`.

### The sound

What meets in a moving picture is heard. The solids are glass, the logo is
metal and the walls are wood, and both things that meet are struck: a solid
on the logo is a clink and a ring together. How loud it is goes by how fast
the two met: twice the speed is twice as loud. A faster meeting is brighter
too, a meeting on the left is heard on the left, and the room answers
with a short echo. `cgsixdemo` and `-demo` have sound unless given
`-nosound`; the benchmark's picture has it only with `-sound`.

- **FM synthesis, on the processor.** Each struck thing is one two-operator
  FM voice (Chowning, 1973): a sine wave whose phase is pushed by a second
  one. How far it is pushed is the brightness, and it dies away before the
  note does. Glass has its second wave at 3.25 times the note, which puts
  overtones at 2.25 and 4.25 times it; the four solids are the notes of one
  chord (E5, A5, C#6, E6), the bowl lowest and longest. Metal is Chowning's
  bell ratio, 1 to 1.4, at E4, ringing 2.4 seconds with overtones at no whole
  multiples. Wood is his drum ratio, a knock of a seventh of a second near
  A3, never quite the same note twice. All of it is one table in
  `sound.c`, `sound_patch`, which is the place to change a sound.
- **No multiplying.** GCC's default SPARC code calls a subroutine to
  multiply, so the loops that make samples only add, shift and look up: a
  wave and its loudness are kept as logarithms, in two tables of 512 and 256
  entries, as Yamaha's FM chips kept them. Eight voices at most; a ninth
  takes over the faintest.
- **The echo is the room's.** Four delays that feed themselves, as long as
  sound takes across the room, up it, through it and cornerwise, taking the
  room as 2.8 m across its shorter way; two short ones before them to smear
  a knock. A wider window is a wider room and a longer echo across. It dies
  away in about 0.6 seconds and is skipped whenever nothing is ringing.
- **The device** is Solaris's `/dev/audio`, used as XGLQuake uses it: opened
  without waiting, 16-bit linear at 11025 Hz, stereo or else mono, written
  without blocking. `AUDIODEV` names another device. A device that is busy,
  missing or has no 16-bit sound (the 8 kHz chip of a SPARCstation 1 or 2)
  is one line on standard error and a silent demo. The volume and output
  port are left as they are; `audiocontrol` or `audiotool` sets them.
- **Timing.** Sound is made once before and once after each picture, and
  kept ahead of the device by twice the longest recent picture time plus
  30 ms (50 ms at least, half a second at most). A meeting is therefore
  heard about that long after it happens: under a tenth of a second at 30
  pictures a second, about a quarter of a second at 8.
- **What it costs.** Counted on a development host, a ringing voice is about
  54 instructions a sample and the echo about 150, at 11025 samples a second:
  0.6 million instructions a second for each voice and 1.6 million for the
  echo. In the demo something is ringing about nine tenths of the time, two
  or three voices at a typical moment, so that is 3 to 4 million a second,
  and nothing in the silences. On a 60 MHz processor this is an estimate of
  5 to 10 percent, which a board that lights on the processor (an SX) gives
  up in pictures a second, and a ZX hardly notices. It has not been measured
  on a SPARC; `-nosound` gives it back.

The sound has been heard on real hardware, with the picture, and suits it.
Its notes, overtones, ring times, loudness and echo are also measured by the
[portable checks](#portable-checks).

### cgsixdemo

`cgsixdemo` is the animation alone as a program of its own:

```sh
gmake demo
./cgsixdemo
./cgsixdemo -fps
./xglbench -demo -fps
```

`xglbench -demo` is the same thing from the benchmark's executable. Both
show the picture in motion until Escape is pressed or the window is closed,
run no case, write no report, and on leaving print how many pictures a
second were drawn. The window is 512x512, or the largest square the display
has room for, and can be resized to any shape: the room follows it and the
motion goes on. `-winsize W H` asks for another size to start with.

| Option | Purpose |
|---|---|
| `-noanimate` | A still picture, and so a silent one. |
| `-nosound` | No [sound](#the-sound). |
| `-fps` | Pictures a second in the top left corner, in XGL stroke text, renewed twice a second. For a still picture, what its one drawing took. The native UI's font and layout are used, so a window under 320x200 shows none. |
| `-detail N` | As for xglbench. |
| `-trans`, `-notrans` | As for xglbench: the solids [seen through](#transparent-solids), 75% opaque, or not. |
| `-shadows` | As for xglbench: [shadows on the walls](#wall-shadows) from every light. |
| `-flash N`, `-noflash` | As for xglbench: when a solid flashes, `0` never, `1` when two solids meet (the default), `2` when one bumps into anything. |
| `-winsize W H`, `-display DISPLAY`, `-allow-fallback` | As for xglbench. A device that is not hardware-accelerated needs `-allow-fallback`, as it does for the benchmark. |

The picture and the demo have been run on a Sun ZX and an Elite3D, where
they look and sound as intended. An SX has not been tried. The
[portable checks](#portable-checks) also draw the picture with a renderer
that applies XGL's documented lighting equations to exactly what is handed
to XGL.

## Questions the suite addresses

* **Which primitive submission API is best?** Compare individual polygons,
  batched simple polygons, restart triangle lists, and triangle strips using
  matching positions and facet colors. Batch-size sweeps expose call overhead.
* **Does strip encoding help?** Connected strip workloads are distinct from
  disconnected patch workloads. LeoCommand expands strips into independent
  triangles before LeoFloat processing, so compact input can save bandwidth
  and submission work without implying downstream shared-vertex transform
  reuse. The compared methods still describe matching triangles and colors.
* **Does retaining native arrays help?** A static-mesh case compares XGL's
  retained geometry-data lifetime contract with volatile arrays using the
  same geometry and batch size. It is separate from XGL display-list caches.
* **Is the bottleneck geometry or pixels?** Compare triangle sizes, overlap,
  Z buffering, near-plane clipping, and the two resolutions. Overlap tests
  include both near-first and far-first submission to expose depth rejection
  effects. A fourfold increase in pixel area
  with little elapsed-time change suggests a geometry/CPU limit; it does not
  identify the exact limiting device stage.
* **Does triangle shape matter at a controlled area?** Calibrated cases use
  projected areas of 4, 16, 64, 100, 256, and 1024 square pixels. Equal-area
  100-pixel cases also compare width/height ratios of 1, 16, and 1/16. Leo's
  five horizontally interleaved drawing banks make thin triangles worth
  checking separately from total triangle count.
* **Does posting work without an immediate completion wait help?** Paired
  serialized and streaming cases use the same cached or relit meshes at
  subdivision depths 0, 1, and 2. A bounded queue allows the single CPU thread
  to prepare the next item while previously posted XGL work can execute.
* **How expensive is subdivision?** Depths 0, 1, and 2 produce 1, 4, and 16
  triangles per base triangle. Cached and regenerated geometry are separate
  cases. Subdivision colors come from a procedural material sampled on the
  CPU, not from an XGL texture object.
* **What changes with animation?** Static meshes, changing model transforms,
  and changing facet colors exercise different preparation and submission
  costs.
* **Can XGL calculate lighting more cheaply than the CPU?** Separate CPU and
  XGL lighting paths use the same Lambert model, with directional and moving
  positional lights. A separate Quake-like model preserves a finite light
  radius and surface-distance falloff instead of treating XGL lighting as an
  exact replacement for Quake's world lighting.
* **Does smooth shading help?** CPU-supplied vertex RGB with XGL interpolation
  is distinct from XGL-calculated vertex lighting. Both are compared with
  flat facets. Original lighting cases keep material constant within each
  triangle. Separate vertex-material cases sample the CPU image at each
  corner, so interpolation can approximate texture variation as well.
* **What does baked lighting cost?** Cached procedural lighting samples are
  separate from recombining animated lightstyle layers. This tests the work
  needed to update supplied colors without reconstructing the baked field
  from XGL light sources.
* **How much frame overhead remains?** Separate and combined color/depth
  clears, swaps, and frame workloads separate fixed work from primitive
  throughput. Matched scene-and-swap and full-frame cases isolate a native
  text/geometry HUD; both require working double buffering.
* **Can a practical UI be cheap?** HUD, menu and console fixtures use native
  stroke text with filled panels and indicators, approximating their screen
  layout and information without drawing images.
* **Does native transparency work correctly and cheaply?** Overlapping
  opaque and blended geometry tests submission order and optional depth
  writes, with readback checks before accepting blended timings.
* **Is actual XGL texture mapping usable?** Optional point, bilinear and
  trilinear texture modes use the same CPU-generated image as matched
  flat-facet and smooth-corner controls. Draw-only, complete-frame and
  tilted perspective-motion cases separate mapping cost from presentation.
* **Does hardware backface rejection help?** Paired `cull/*` cases submit
  identical all-front or mixed-winding independent triangles with culling
  off or backface culling on. These measure device rejection, not CPU-side
  visibility or BSP traversal.

The generated scenes deliberately include conditions that are expensive or
unrepresentative of an ordinary frame. A large-overlap test is a stress test,
not an estimate of average Quake overdraw. No test result is a prediction of
whole-engine frame rate.

## Texture sampling and combined workloads

The added cases keep the original measurements available for comparison:

| Cases | What changes |
| --- | --- |
| `texture/{facet-flat,vertex-smooth}/depth-{0,1,2}` | Compare one filtered material color per triangle with independently sampled corner colors, with XGL lighting disabled. |
| `scene/texture/{facet-flat,vertex-smooth}/depth-{0,1}` | Color/Z clear, sampled geometry, swap and completion, without a HUD. Matched HUD-inclusive controls are `texture-map/{facet-flat,vertex-smooth}/frame/depth-{0,1}`. |
| `scene/lighting/{cpu-flat,cpu-smooth}/quake-point-1/depth-1` | Quake-like lighting, color/Z clear, geometry, swap and completion, without a HUD. |
| `frame/lighting/{cpu-flat,cpu-smooth,xgl-flat,xgl-smooth}/point-1/depth-{0,1,2}` | Moving Lambert light, color/Z clear, geometry, native text/geometry HUD, buffer swap and completion. |
| `frame/lighting/{cpu-flat,cpu-smooth}/quake-point-1/depth-{0,1,2}` | The same complete-frame path with CPU baked-plus-dynamic Quake-like lighting. |
| `pipeline/{serialized,streaming}/quake-{cpu-flat,cpu-smooth}/depth-{0,1,2}` | Bounded one-thread CPU/device overlap with actual CPU light evaluation and native color updates; no swaps. |
| `lighting/submit/{polygon,multi_polygon}/{cpu-flat,cpu-smooth,xgl-flat,xgl-smooth}/point-1/depth-1` | Matched lit geometry/materials using individual calls or batches of 128 polygons. |
| `cull/{all-front,mixed}/{off,back}` | Device backface rejection; mixed cases reverse every other independent triangle. |

Smooth variants in these new combined workloads use vertex-sampled material
RGB. Their flat variants use the existing facet samples. Compare matching
CPU/XGL smooth cases or matching serialized/streaming cases to isolate the
compute or scheduling choice. Flat versus smooth also changes sample count,
material interpolation and payload; it is not a pure lighting-offload comparison.

Vertex samples use unwrapped UV coordinates and the same CPU image/filter as
facet samples. RGB materials are cached before timing; dynamic illumination
is always applied to those immutable colors, never to the previous lit result.
Independent corners keep distinct UVs at material boundaries. Sampling/filter
detail is tied to the subdivision level here, not a perspective-aware pixel
footprint. These fixtures measure costs and show approximations; they do not
choose an adaptive LOD policy or eliminate the need to inspect texture seams,
shadow edges and motion on actual Quake geometry.

The culling probe verifies that front and back winding behave as intended
before accepting a case. With mixed winding, backface culling intentionally
changes the visible image. Rates still count **submitted** triangles, including
those rejected; do not interpret the improvement as faster rasterization of
the same number of visible triangles. The all-front pair measures overhead
when there is nothing to reject. CPU culling and strip culling are not tested.

For an initial run on a smaller machine, select one family at a time:

```sh
./xglbench -test texture/ -winsize 320 240 -quick
./xglbench -test frame/lighting/ -winsize 320 240 -triangles 128 -csv frames.csv
./xglbench -test quake-cpu-smooth -winsize 320 240 -queue 1
./xglbench -test quake-cpu-smooth -winsize 320 240 -queue 2
./xglbench -test cull/ -winsize 320 240
```

The queue is immutable application geometry storage awaiting device completion,
not a thread count. Queue one is the serialized reference. No test uses the
second host processor explicitly. Real SDK and on-device readback validation
remain required before treating any timings as hardware evidence.

The `scene/*` cases intentionally omit the HUD. A failed native UI check
still disqualifies its corresponding complete-frame case; it does not
silently remove the HUD from that result. Compare each pair at the same
resolution and detail level. Their timings establish render-path costs,
not whole-game frame rates.

## Native text and geometry UI

`ui/hud`, `ui/menu`, and `ui/console` exercise native stroke text with filled
panels and indicators. Full-frame workloads draw the same HUD after the
scene and before presentation. They approximate the placement and information
needed by Quake's interface, including changing values; they do not load UI
artwork or implement game/menu logic.

The HUD includes changing health, armor and ammunition values, inventory
labels and a geometric crosshair. The menu contains six choices, a moving
selection indicator and a slider. The console contains a title, ten lines
and a prompt. Layout uses a centered logical 320x240 space, scaled to fit
the drawable, with a 56-unit HUD panel. Font fitting starts with a nine-unit
stroke-height request, then uses measured string bounds to fit the available
width and line height. Requested character height is not assumed to equal
the full visible height of the installed font.
Native UI requires at least a 320x200 drawable; smaller explicitly
requested windows skip UI-dependent cases instead of dropping content.

The rendering path uses `xgl_stroke_text` and filled native geometry. The
installed XGL stroke font supplies the letters; the application supplies no
bitmap font, image mask or per-pixel geometry. Text and panels use screen
coordinates with independent UI state. World drawing must finish before the
overlay, and the overlay must finish before the single buffer swap. All
required ordering and completion costs are part of the measurement.

Font setup, cached text metrics and correctness checks occur before timing.
Every required string, including the changing HUD values, must fit after
measurement. Fitting preserves the complete labels and runs before timing;
the selected metrics are cached for rendering. An unfit font still rejects
the case, with the string and measured/available dimensions in the diagnostic.
The ink readback check uses the fitted height, so an invisible small font
cannot pass merely because its measured bounds fit.
Dynamic UI formatting, submission and completion are included in `render_ms`
and `total_ms`;
`prepare_ms` continues to describe scene geometry and lighting preparation.
Font availability and visible output must be validated on the workstation.
The existence of a stroke-text API alone does not establish text acceleration
or performance. A failed UI path remains a failed measurement, while
independent scene-only cases can still run.

Version 0.9 full-frame results are **not the same workload as version 0.8**:
the latter included a 128x64 masked memory-raster copy. Keep the version and
UI method alongside timing comparisons. The old raster-copy cases are no
longer available. Optional `texture-map/*` experiments concern scene
materials and do not provide a UI raster fallback.

For the later XGL game target, the corresponding drawing adapters can retain
existing UI state and input handling while replacing images with text and
geometry: numeric health/armor/ammo, named inventory items, menu labels and
sliders, console/chat, pause/loading messages, and intermission scores.
Quake-specific character codes need explicit glyph/color mappings. Preserve
the original layout bounds and redraw the overlay into each cleared
backbuffer; the existing status-bar dirty-page optimization must not leave
it absent after a buffer clear. This benchmark does not modify engine files.

## Hardware probes

The `probe/` cases answer specific questions about the target device. Most
are in the quick and medium profiles; any can be named with `-test`. Each
prints its finding on the `note:` line; the timed columns keep their usual
meaning.

| Case | Question | How to read it |
| --- | --- | --- |
| `probe/lighting/unlit-color-points` | Baseline: smooth sampled colors, no normals, no illumination. | Reference `render_ms` for the rows below; all draw the same mesh. |
| `probe/lighting/unlit-normal-points` | Does sending normals cost anything when illumination is off? | Compare with the baseline. |
| `probe/lighting/lit-lights-off-1`, `-4` | What does per-vertex illumination cost with only ambient light, and does the number of allocated but switched-off lights matter? | Compare with `unlit-normal-points` and with each other. |
| `probe/lighting/lit-directional-1`, `lit-point-1`, `lit-point-4` | Cost of static directional and positional lights. | Compare with `lit-lights-off-*`. |
| `probe/lighting/lit-point-8`, `lit-point-16` | Does the device take more lights than the four the renderer uses, and at what price? | Compare with `lit-point-4`. A case that fails names what XGL or the readback refused; a step in cost far above the others suggests the device stopped doing the lights itself. Each light is dimmed so that all together give four lights' worth. The readback before timing expects the sum of all the lights, so a device that drops a good part of them fails it; one light in sixteen going missing is within its tolerance. |
| `probe/state/lit-unlit-grouped`, `-alternating` | Price of changing between lit and unlit state within a frame. | Both draw half the batches unlit. The `render_ms` difference divided by the difference in state changes (in the notes) is the cost of one change. |
| `probe/mesh/polygons` | Baseline for the mesh rows below: a mesh of 2,048 small triangles shaded between vertex colors, each triangle on its own, 256 to a call. This is how the renderer submits triangles. | Reference `render_ms`. All eight draw the same triangles with the same colors. |
| `probe/mesh/triangle-list` | Is one `xgl_triangle_list` of independent triangles per 256 quicker than 256 polygons? | Compare with `polygons`. The point data is the same size. |
| `probe/mesh/strips-8`, `strips-32` | Do triangle strips pay? Strips of at most 8 and 32 triangles; a strip of n triangles sends n+2 points instead of 3n. | Compare with `polygons`. The note gives the points and calls per frame. |
| `probe/mesh/polygons-8`, `triangle-list-8` | What does a call cost in itself? The same polygons and the same list, 8 triangles to a call: 256 calls a frame instead of 8, with the same points. | Compare each with its row at 256 to a call. The difference is the price of 248 more calls. |
| `probe/mesh/strips-2`, `strips-4` | How short may a strip be and still pay? Strips of 2 and 4 triangles: 1,024 and 512 calls a frame, and 2 and 1.5 points a triangle. | Compare with `polygons`, and with the longer strips to see what a strip call costs. |
| `probe/water/blended-mesh` | What does translucent water cost? The mesh and calls of `probe/mesh/polygons`, blended at opacity 0.4 with the Z buffer frozen, as the renderer draws water at `r_wateralpha 0.4`. | Compare with `probe/mesh/polygons`. Before timing the mesh is drawn opaque, then blended over black, and read back at the same 48 pixels: each must show 0.4 of its opaque color. A device that ignores the blend fails validation and is not timed; one whose XGL does not report transparency in hardware is reported unsupported unless `-allow-fallback` is given. |
| `probe/persist/depth-only-clear` | Does an undrawn region survive buffer switches when frames clear only Z? | PASS means it did, on both buffers. Timed work is a Z-only clear. |
| `probe/persist/viewport-clear` | Do geometry and a color+Z clear stay inside a reduced DC viewport? | PASS means both did. Timed work is the clear within the 80% viewport; compare with `overhead/color-depth-clear`. A validation failure names the first check that failed. |
| `probe/swap/interval` | How long is a buffer switch, and where is the delay? | The note gives the period between 200 consecutive switches (the retrace period if switches wait for retrace) and the median time in the switch call and in the following completion wait. |
| `probe/swap/busy-6ms` | Can CPU work overlap that delay? | Same, with 6 ms of CPU work between the call and the wait. If the period is unchanged and the call shrinks by about 6 ms, the switch simply waits for the next retrace and the work only used up part of that wait. |
| `probe/swap/thread` | Can a second thread issue the switch while the main thread computes? | Runs only when named, and needs a build with `make XB_THREADS=1` (the default build has no threads and reports this case as unsupported). The main thread clears and waits for completion as the game would, a second thread issues each of 200 switches, and the main thread counts in a loop meanwhile; XGL calls never overlap. The note gives the period, the median time in the switch call and in the following completion wait, and the share of the switch time in which the main thread ran, against its rate when counting alone. The same period as `probe/swap/interval` with a share near 100% means the wait can be overlapped with other work. If a switch does not return within 2 s the program exits at once. |

The lighting and state probes check lit output by readback before changing
state; the ambient-only and illumination-off images themselves are not
separately validated. No refresh rate is assumed. Building with `XB_FBIO=1`
additionally prints the monitor timing reported by the Solaris frame-buffer
driver, if `FBIOMONINFO` is available and `/dev/fb` is the same device:

```sh
make clean
make XB_FBIO=1
```

If that fails to compile in `xgl.c`, rebuild with plain `make`.

The two switch probes clear both buffers first, so the window stays black
instead of flickering between leftover images.

The mesh probes shade strips and triangle lists between vertex colors, which
no other case does. Each first passes the usual single-triangle readback of
a mixture of three corner colors, then draws its mesh once as independent
polygons and once its own way and reads both pictures back at the same 48
pixels. A device that takes the call differently fails validation, naming
the first pixel that differs, and is not timed. Run them on their own: about
four seconds of drawing in all, and about thirty seconds with the usual rests
between cases:

```sh
./xglbench -medium -winsize 320 240 -test probe/mesh -csv zx-mesh.csv >zx-mesh.txt 2>&1
```

After the table, the findings read the mesh rows together:

```text
  Mesh probe, render microseconds a triangle (medians of the trials): polygons ..., strips-32 ....
  A polygon call costs about ... microseconds beyond its triangles (8 against 256 to a call).
  A triangle-list call costs about ... microseconds beyond its triangles (8 against 256 to a call).
  A strip call costs about ... microseconds beyond its triangles (strips of 2 against strips of 4), and about ... among longer strips (8 against 32).
  Strips are quicker than polygons, 256 to a call, from ... triangles to a strip.
  Strips are quicker than a triangle list, 256 to a call, from ... triangles to a strip.
```

The first line is each row's `render_ms` divided by its 2,048 triangles. The
rest take the time of a triangle sent k to a call to be a fixed part plus the
call's own cost shared among the k, so that two rows of one kind give both
parts. A strip call's cost includes the two points it repeats. If the two
figures for a strip call differ much, the short strips are held up by the
calls and the long ones by something else, usually the device.

The last two lines give the shortest strip that is quicker than sending its
triangles the other way, which is what a renderer needs in order to decide
when a run of connected triangles is worth a strip call. Lengths that were
not measured are read between the nearest two that were; a strip of one
triangle is carried down from strips of 2 and 4, and the report says so. Where
the trials of the other way disagree about the length, both answers follow in
brackets. These are fits through the medians of a few short trials: read them
with the `trial-mean range` of each row, and repeat the run before relying on
a difference of one triangle.

The findings also read the lighting and water rows together, with the
buffer switch:

```text
  Lights probe, render microseconds a triangle (medians of the trials): unlit ..., lit with no light on ..., 1 point light ..., 4 point lights ..., 8 point lights ..., 16 point lights ....
  Each further point light adds, in microseconds a triangle: about ... from 1 to 4, about ... from 4 to 8, about ... from 8 to 16.
  Water probe: the same 2048 small triangles take ...x as long blended as opaque
    (... against ... ms; probe/water/blended-mesh against probe/mesh/polygons).
  Four large layers, each over more than half the window, take ...x as long
    blended as opaque (... against ... ms): what blending costs in pixels.
  Buffer switches alone come one every ... ms, ... a second: no frame
    rate on this display can be higher.
```

A light count that did not run is left out and the step is taken across it.
The switch figure is what was measured; no refresh rate is assumed.

### XGL error detection

The game, and this benchmark by default, switch on
`XGL_SYS_ST_ERROR_DETECTION`, which asks XGL to check the arguments of its
calls. XGL leaves it off unless asked. `-no-error-detection` leaves it off
for the run, so that what the checking costs can be seen; the benchmark's
own readback checks stay, and the report's header says which way the run
was made. Run the mesh probe both ways, one after the other:

```sh
./xglbench -medium -repeats 3 -winsize 320 240 -test probe/mesh -csv zx-errors-on.csv >zx-errors-on.txt 2>&1
./xglbench -medium -repeats 3 -winsize 320 240 -test probe/mesh -no-error-detection -csv zx-errors-off.csv >zx-errors-off.txt 2>&1
```

and compare the `render_ms` and the `CPU ... ms/frame` of the same rows. A
difference smaller than a row's `trial-mean range` is not one.

Run the probes with the existing cases they are compared against:

```sh
./xglbench -extralong -winsize 320 240 -test probe/,overhead/,ui/,submit/strip,submit/multi_polygon/batch-128,submit/triangle_list/batch-128,transform/,subdivide/relight -csv zx-probe.csv >zx-probe.txt 2>&1
```

The Sun ZX and Elite3D m6 results of these probes, and what the renderer
does about them, are in [docs/hardware.md](../docs/hardware.md).

## Combined clears and transparency

`overhead/color-depth-clear` times a single combined color/Z clear followed
by completion. Before timing, a readback probe verifies both the background
color reset and removal of an earlier depth value. Separate color-only and
depth-only results remain available, but their durations should not be added
to estimate the combined operation. Ordinary draw and frame totals already
include their reset clear.

`transparency/{opaque,blended-zfreeze,blended-zwrite}/{near-to-far,far-to-near}`
uses matching overlapping geometry: four quads, eight triangles, independent
of `-triangles`. Blended cases use 0.5 opacity,
arbitrary-background blending, and either frozen or writable Z values.
Opacity is reported in the usual sense: one is opaque; XGL's transparency
attribute receives its complement. Depth testing stays enabled in all six
cases. Submission order and depth writes can intentionally change the image.

The blended path must pass readback checks for opacity zero, one-half and
one; rejection behind opaque geometry; depth freeze/write behavior; both
submission orders; and restoration of opaque drawing. The device's coarse
transparency inquiry alone is insufficient. Non-hardware transparency needs
`-allow-fallback` and remains labeled as a diagnostic fallback. These cases
measure constant surface transparency, not per-texel alpha or image masks.

The six `transparency-stress/*` variants retain the large overlap experiment,
using `-triangles` (512 triangles or 256 overlapping quads by default).
They are selected explicitly or through `-extralong`. At large sizes, even
opaque rendering of hundreds of overlapping surfaces can take seconds per
item. That remains useful as a fill/depth stress test, but it crowded later
cases out of the seven-minute long profile. Normal transparency tests now
measure a small layer count, and the long profile spends its remaining
slots on menu and console costs. Its time limit and idle policy are unchanged.
Separate color-only and depth-only clears remain selectable through `-test`.

```sh
./xglbench -test overhead/color-depth-clear -quick
./xglbench -test transparency/ -quick -csv transparency.csv
./xglbench -test transparency-stress/ -long -winsize 640 480 -triangles 128
```

## Native XGL texture mapping

`texture-map/*` adds 35 optional cases. It does not change the original
sampled-color cases or make texture mapping a requirement for their execution.

| Cases | Workload |
| --- | --- |
| `texture-map/{facet-flat,vertex-smooth,point,bilinear,trilinear}/draw/depth-{0,1,2}` | Matching geometry and source image; draw completion without timed presentation. |
| `texture-map/{facet-flat,vertex-smooth,point,bilinear,trilinear}/frame/depth-{0,1,2}` | The same modes with color/Z clear, native text/geometry HUD, swap and completion. |
| `texture-map/{facet-flat,vertex-smooth,point,bilinear,trilinear}/perspective-motion/depth-1` | A rotating, tilted plane whose depth varies within triangles, exercising perspective mapping. |

The `facet-flat` and `vertex-smooth` controls approximate the texture with
cached CPU colors. The three native modes supply explicit unwrapped UVs to
XGL, which samples a 64x64 RGB mipmap through a Texture Map object. The image
is the same procedural brick/checker material used by the CPU sampler. All
five modes omit the older fixtures' synthetic per-patch brightness gain, so
they compare raw material colors with no dynamic or baked lighting. They
use the same geometry, depths, transforms and buffer operations. Their images
are intentionally different approximations, not a claim of identical filtering.

Native mapping replaces final RGB. Point and bilinear modes compare nearest
and bilinear sampling; trilinear filtering also blends adjacent mip levels
during minification. Magnification uses point sampling for point mode and
bilinear sampling for the other two. Coordinates repeat in both directions;
the tests include negative and seam-crossing UVs. Texture creation, upload,
mipmap generation, native array allocation and readback validation occur
before timing. Completed textured drawing, state changes needed during a
frame, and presentation where requested are measured. Texture allocation and
upload performance are not measured by these cases.

**Do not infer texture acceleration from the device name or DGA support.**
The documented device inquiry does not expose a texture-acceleration field.
XGL may use its software path for texture mapping even when other operations
are accelerated. That is an intended comparison and does not require
`-allow-fallback`; the existing requirements for the base display/geometry
path still apply. Results label texture execution `unclassified`. They show
the cost of the installed XGL pipeline, not proof of hardware texturing.

On the Sun ZX with XGL 3.3 these cases run in software: one frame of 512
point-sampled triangles at 320x240 took 1.84 seconds, almost all of it host
CPU time. They are therefore left out of every profile and run only when
named; the slow-frame rule above then abandons each after its first image.
The readback gates accept either row order and either red/blue word layout
for the texture image and report the one in use; the ZX uses the first image
row for v=0 and `0x00BBGGRR` words.

Unsupported mapping, failed texture readback, or a rendering error leaves
the requested case skipped. It never becomes an apparently successful
untextured fallback. Native UI uses its own untextured drawing state;
a failure to reset world texture state can also skip subsequent cases, and
fatal native errors still stop the run. The texture readback gates require
a drawable at least 128x128 pixels; full-frame cases also require the UI's
320x200 minimum. Native texturing is currently
limited to unlit, non-streaming multi-polygon draws and complete frames.
Combining native texturing with baked/dynamic illumination, strip submissions
or retained streaming is a subsequent experiment.

```sh
./xglbench -test texture-map/ -winsize 320 240 -quick
./xglbench -test texture-map/point/ -winsize 320 240 -csv texture-point.csv
./xglbench -test texture-map/trilinear/frame/ -winsize 320 240 -triangles 128
```

Start with a short run on slower hardware, then use longer trials for useful
comparisons. Texture-mapped low-subdivision geometry might outperform a much
denser sampled-color approximation; it might also be substantially slower.
Both outcomes are useful. Compare the visible result and completed frame time
at a suitable detail level instead of ranking by triangle rate alone.

## Calibrated geometry and the whitepaper

The fixed-area cases specify geometric area in screen pixels, before edge
coverage and rasterization rules. Their requested area is held constant at
both window sizes; it does not grow fourfold at 640x480. The report includes
the area range computed from the generated coordinates under the reference
orthographic mapping. This mapping is the one used by calibrated cases, so
their reported area matches the requested area within floating-point
precision. Triangles remain inside the viewport. If a requested shape cannot
fit a forced window size, the case is skipped rather than silently shrinking
the triangles.
The square-aspect cases are named `area/{4,16,64,100,256,1024}px`;
`shape/100px/horizontal-16x1` and `shape/100px/vertical-1x16` compare the
elongated shapes with `area/100px`.
The generator retains the requested triangle count, so controlled overlap
may be needed when the triangles cannot all fit without overlap. The
`area/` and `shape/` triangles use a constant depth and the less-than-or-equal
Z comparison, so later triangles at that depth can pass even where they
overlap. These are geometry/raster stress tests, not a promise of scene-like
spatial coverage.

The original patch scenes retain their normalized dimensions instead. Their
nominal reference area grows approximately fourfold when the window changes
from 320x240 to 640x480. For the default 512-triangle normal-size scene, nominal
triangle areas are about 88, 22, and 5.5 pixels at subdivision depths 0, 1,
and 2 in the smaller window. The larger window gives approximately 351, 88,
and 22 pixels. Native UI cases have their own screen layout and text workload;
they do not inherit the old 128x64 image-copy fixture. Compare resolution
effects within the appropriate workload family.

Michael F. Deering and Scott R. Nelson's *Leo: A System for Cost Effective
3D Shaded Graphics* provides the architectural context:

* Printed pages 103-104 describe DMA from application memory, hardware input
  conversion, and expansion of strip input into isolated triangles before
  distribution to the four LeoFloat processors. A retained-array contract
  or a buffer-post operation does not itself prove that a particular XGL
  driver selected DMA.
* Pages 105-106 describe five horizontally interleaved LeoDraw units, each
  with edge walking and span interpolation. The size and shape tests examine
  behavior related to that organization without claiming to measure an
  individual internal unit.
* Page 107 reports 210,000 isolated 100-pixel triangles per second with
  lighting, Gouraud shading, Z buffering and depth cueing enabled. The paper
  says that workload is VRAM limited and that smaller triangles render
  faster. It also reports a special window/color/Z clear under 200
  microseconds and 24-bit image uploads at 10 million pixels per second.

Those are historical system results under the paper's conditions, not
pass/fail thresholds or expected Quake frame rates. The lighting cases below
do not reproduce the paper's complete measurement setup. In particular, its
reported rate used one directional diffuse light plus ambient light; it does
not establish the cost of several moving positional lights. Subdivision
increases setup and input work while approximately preserving the covered
area; dividing the published triangle rate by a new triangle count is not a
reliable FPS model.
The original flat and smooth lighting experiments keep material sampling on
the CPU. Optional native mapping is isolated in `texture-map/*`; every case
continues to use one application thread.

## Lighting and smooth shading

The original `colors/changing-light`, `subdivide/relight`, `frame/relight`,
and `pipeline/*/relight` cases retain their inexpensive synthetic brightness
ramp. They measure color preparation and submission, without light positions,
normals or distance calculations. The `lighting/` family adds those costs
explicitly rather than changing the meaning of the earlier cases.

Four rendering paths distinguish interpolation from illumination:

| Path | Color calculation | XGL rendering |
| --- | --- | --- |
| `cpu-flat` | CPU evaluates one color per facet. | `XGL_ILLUM_NONE`, one supplied RGB value per facet. |
| `cpu-smooth` | CPU evaluates RGB at each vertex. | `XGL_ILLUM_NONE_INTERP_COLOR` interpolates supplied vertex colors. |
| `xgl-flat` | XGL evaluates lighting once per facet. | `XGL_ILLUM_PER_FACET`, using supplied material colors and facet normals. |
| `xgl-smooth` | XGL evaluates lighting at each vertex. | `XGL_ILLUM_PER_VERTEX` interpolates the resulting colors. |

The family names identify the comparison being run:

| Prefix | Workload |
| --- | --- |
| `lighting/baked/{cpu-flat,cpu-smooth}/cached/depth-{0,1,2}` | Cached procedural baked lighting. |
| `lighting/baked/{cpu-flat,cpu-smooth}/styles-{1,4}/depth-{0,1,2}` | Recombine changing lightstyle samples. |
| `lighting/matched/{path}/directional/depth-{0,1,2}` | Moving directional light with ambient illumination. |
| `lighting/matched/{path}/point-1/depth-{0,1,2}` | One moving positional light with ambient illumination. |
| `lighting/matched/{path}/point-{2,4}/depth-1` | Two or four moving positional lights with ambient illumination. |
| `lighting/static/{path}/directional/depth-1` | Fixed directional light; CPU colors and native light state are prepared before timing. |
| `lighting/area-100/{path}/point-1` | One moving positional light with fixed 100-pixel projected triangle areas at both resolutions. |
| `lighting/quake-like/{cpu-flat,cpu-smooth}/point-{1,2,4}/depth-1` | CPU baked-plus-dynamic lighting with a Quake-like finite-radius falloff. |

`{path}` means each of the four paths above. Braces describe the available
case names; they are not literal `-test` syntax. For example, use
`-test lighting/matched/xgl-smooth/point-1` or `-test lighting/baked/`.
The positional count excludes the ambient contribution. It is a benchmark
sweep, not an asserted XGL hardware limit.

The lighting scene has a shallow curved profile. Flat paths use geometric
facet normals; smooth paths use unit normals from the underlying curved
surface. In the original lighting cases each triangle retains one CPU-sampled
material RGB value, copied to all three corners before lighting. Those smooth
cases interpolate lighting only. The new vertex-material variants described
above also interpolate texture samples. Independent corners preserve material
boundaries. Neither approach restores detail absent from its samples. The projected
triangle areas still describe geometric coverage, not a count of shaded
pixels. Baked shadow edges can also soften when vertex interpolation spans
them; extra geometry is still needed to preserve a sharp boundary.

The matched CPU and XGL cases use ambient plus diffuse Lambert lighting,
with specular reflections disabled. Positional attenuation follows XGL's
`1 / (constant + linear * distance)` model. Directional and positional
workloads are separate, and the positional cases sweep the number of active
lights. Light creation, native allocation and scene construction are outside
timing; animated cases include updates to light state or supplied colors.
XGL's automatic lighting-normal reversal is disabled so that it does not
silently change the normals used by the CPU comparison.

For flat positional lighting, the CPU uses the triangle centroid, while XGL
may evaluate lighting at a device-selected vertex. These cases compare
closely related workloads, not identical sample positions or images. The
directional pairs have no position-dependent light calculation. Smooth
CPU/XGL pairs evaluate the same light model at the same vertex positions.
The window preview shows a representative phase. These throughput cases do
not swap buffers during measurement, so the preview is not a moving-light
animation on the normal double-buffer path. Native readback probes check
interpolation and responses to changed lights outside timing. Perceived
lighting quality still needs an engine experiment, especially for large flat
triangles under moving point lights.

Baked-light cases use procedural sample layers, not BSP data or a Quake map.
The cached variant prepares lit colors before timing. Animated variants
recombine one or four lightstyle layers and retain cached results when the
style coefficients have not changed. Each work item advances simulated time
by `1 / sim_fps` seconds, and the style tick is `floor(sequence * 10 / sim_fps)`.
The default 15 simulated FPS matches the initial engine frame-rate target;
`-sim-fps 60` retains the previous six-items-per-tick cadence. Rendering runs
unpaced and is still measured with the wall clock. The source material colors
remain immutable; repeated updates do not multiply an already illuminated color.
This is an approximation of the work involved in sampling and updating
Quake lighting, not a complete implementation of its surface cache.

Before each animated-style trial, the colors and style cache are reset to
phase zero outside timing. A successful measured trial covers at least four
style ticks and ends at a complete frame/tick cadence boundary: at least six
items at 15 simulated FPS, or 24 at 60 FPS. This is a cadence boundary, not a
complete repetition of every arbitrary lightstyle string. Actual update and
cache counts are reported, since repeated coefficients can avoid recoloring.
On slower hardware, minimum work can extend a trial beyond its requested
minimum duration. If the profile's elapsed-time limit interrupts this work,
the incomplete case is skipped.

Moving lights use a repeating eight-position fixture. Every accepted animated
light trial contains complete cycles, so faster CPU/XGL implementations do not
sample a different distribution of light positions. The fixture controls the
workload; it is not an animation-speed or real-time frame-rate measurement.

The separate Quake-like dynamic-light cases combine baked illumination with
a finite-radius, surface-distance lighting contribution on the CPU. They
are intentionally identified separately from the Lambert comparison:
Quake's world-light falloff does not include the same normal-dot-light
factor or attenuation equation as XGL positional lighting. The synthetic
surface axes, floating-point units and colored light gains are not Quake's
integer lightmap grid or a claim of pixel-identical engine output. Neither these
synthetic scenes nor fixed-function XGL lights reconstruct the visibility
and shadow information stored in an actual Quake lightmap.

There is no claim of a faithful single-pass baked-plus-XGL-dynamic hybrid.
The desired composition is material color multiplied by the sum of baked
and dynamic illumination. Lighting a color that already includes baked
illumination instead modulates that baked result. The documented XGL model
has ambient, diffuse and specular components, with no separate emissive
material term to make this combination automatic. Any future hybrid that
uses extra state changes or passes must include their cost.

Compare CPU/XGL lighting using **completed `total_ms`**, which includes CPU
evaluation, color conversion/upload or native light-state updates, drawing
and completion. Comparing `render_ms` alone would omit the CPU work being
considered for offload. Lighting facets/second also uses `total_ms`. Cached
CPU lighting is a useful control: static lighting need not be recomputed
every frame just because XGL can calculate it. The reported input payload
includes the vertex colors and normals used by each path; smoother or
hardware-lit variants can require more input data.

The original `lighting/*` cases remain serialized, single-threaded tests.
The new `lighting/submit/*` pairs add individual polygons, and `frame/lighting/*`
includes presentation. CPU Quake-like lighting also has bounded streaming
cases; native XGL light-state updates are deliberately excluded from streaming.
Lit or interpolated strips and restart lists remain untested. The
device's reported lighting/shading support is a coarse capability indication,
not proof that every selected light configuration runs entirely in Leo
hardware. Unsupported or incorrect paths remain skipped results, and real
Solaris/ZX measurements are required to establish a useful rendering choice.
Successful cases can also carry a note, printed in the console and saved in
the CSV `reason` field, such as `XGL reports lighting in software` where
the processor and not the board works out the lights. Read that note before
treating a result as an accelerated lighting measurement.

## Bounded single-thread streaming

`pipeline/{serialized,streaming}/{cached,relight}/depth-{0,1,2}` are matched
throughput experiments using batched simple polygons. Each work item clears
color and depth, then draws the mesh. There is no HUD drawing or buffer swap in
these cases, so presentation synchronization does not obscure the comparison.
They are separate from the existing `frame/*` tests, which include both HUD
and presentation.

The `quake-cpu-flat` and `quake-cpu-smooth` pipeline variants use the same
finite-radius light evaluation as the corresponding new frame cases, instead
of the original relight fixture's simple brightness ramp. Each slot owns its
facet or vertex RGB array. Native readback checks include both flat and smooth
queued-color paths, and a pending slot cannot be recolored before completion.

The serialized control completes each item before preparing another. The
streaming version posts each item with `XGL_FLUSH_BUFFERS` and drains after
at most `-queue` items. Both use preallocated native slots and the same
geometry/color workload. Preparation may overlap already posted device work;
all XGL/Xlib calls still occur on the one owner thread. Thread count or SMP
performance is not being tested.

Slot contents and descriptors remain unchanged while XGL can reference them.
A slot becomes reusable only after a successful `XGL_FLUSH_SYNCHRONIZE`
completion drain. Queue storage is distinct from the two framebuffer buffers.
Allocation, validation and warm-up happen before measurement. Trial timing
includes pipeline fill and the final completion drain, and no result is
accepted with unfinished work. An unbounded queue would measure enqueue
capacity rather than completed throughput and is intentionally not used.

The total is elapsed wall time per completed work item, including loop and
event-polling overhead. `prepare_ms`, `enqueue_ms`, and `drain_ms` describe
time spent by the host thread; the pipeline's `render_ms` field is empty.
Enqueue time is not rendering duration, and drain time is the remaining wait
after work that may already have overlapped preparation. Do not add presumed
CPU and GPU stage durations together to reconstruct frame latency. Pipeline
facets/second uses completed-item total time. These no-swap items are not
displayed frames or Quake FPS. A queue of one is a useful control; larger
queues should be interpreted together with their outstanding-work bound,
not as free throughput with no latency tradeoff.

## The summary sheet

Every report ends with a summary sheet for each window size:
what the board does in plain units, beside a Sun ZX taken as 1x (the last
column, `ZX=1x`), in lines that fit an 80-column terminal. `-summary`
prints the sheet and nothing else:

```sh
./xglbench -medium -summary
./xglbench -medium -summary -csv board.csv >board-summary.txt
```

With `-summary` the run is the same and so is the CSV; only the report and
the progress lines are left out. Errors are still shown.

When the report is kept in a file or sent down a pipe, the sheet is written
to the console as well, where the progress lines go (standard error), so
`>board.txt` leaves it on the screen and in the file. With `>board.txt 2>&1`
both go to the file and the sheet is in it once. Piped into `tee`, it shows
twice.

This is the sheet a Creator3D gives, put together from the figures of the
two runs in [hardware](../docs/hardware.md#creator3d):

```
Summary for 320x240 on Sun:FFB (synthetic tests, not Quake FPS)
Sun ZX: in a SPARCstation 10 with two 60 MHz SM61s, measured at 320x240.
ZX=1x: how many times as fast as the ZX this board is; above 1 is faster.
/s: in one second. us: microseconds. Mpixel: a million pixels.
Measure                           This board           Sun ZX             ZX=1x
Small smooth triangles, unlit     566,000/s, 1.77 us   231,000/s, 4.33 us  2.4x
The same in strips of 32          1,470,000/s, 0.68 us 312,000/s, 3.21 us  4.7x
One drawing call                  4.9 us               0.4 us
Illumination, no light on         +1.18 us a triangle  +1.92 us            1.6x
Each point light                  +1.45 us a triangle  +1.85 us            1.3x
Change between lit and unlit      16 us                509 us               32x
Filling, 1,086-pixel triangles    68.5 Mpixel/s        26.4 Mpixel/s       2.6x
Clear, color and depth            0.06 ms              0.51 ms             8.5x
Clear, depth only                 0.06 ms              2.82 ms              47x
Blending, four large layers       1.01x opaque time    1.24x opaque time
Frame: 2,048 triangles and HUD    6.3 ms to draw       13.2 ms to draw     2.1x
Buffer switches (display's rate)  60.1/s, 16.63 ms     66.4/s, 15.06 ms
```

The sheet is laid out for an 80-column terminal: no line is longer than
79 characters. A rate is written `566,000/s` and a cost added to each
triangle `+1.18 us`.

| Row | From the cases | What it says |
| --- | --- | --- |
| Small smooth triangles, unlit | `probe/lighting/unlit-color-points` | Triangles a second and the time of one: 2,048 smooth-shaded triangles of three points each, as the renderer sends walls. |
| The same in strips of 32 (or 8) | `probe/mesh/strips-32`, else `strips-8` | The rate when the triangles share points. |
| One drawing call | `probe/mesh/polygons`, `polygons-8` | What a call costs beyond its triangles. |
| Illumination, no light on | `lit-lights-off-1` less the unlit case | What XGL illumination adds to a triangle before any light is on. |
| Each point light | `lit-point-1` to the most lights run | What each further point light adds to a lit triangle. |
| Change between lit and unlit | `probe/state/lit-unlit-grouped`, `-alternating` | The cost of one change of state. |
| Filling | `fill/large/z-on` | Million pixels a second, from triangles large enough that pixels set the time. |
| Clear, color and depth; depth only | `overhead/color-depth-clear`, `overhead/depth-clear` | The time of one clear. The ZX's depth-only time is worked out for this window from its 27.2 million pixels a second. |
| Blending, four large layers | the two `transparency/*/far-to-near` cases | Blended time over opaque time. |
| Frame | `frame/cached/depth-1` | Drawing time of a whole frame, clear and HUD included, without the buffer switch. |
| Buffer switches | `overhead/swap` | How many a second: the display's rate, which no frame rate can pass. |

A row appears when its cases ran and passed, so the quick profile gives a
shorter sheet than medium: it has no state change, no depth-only clear and
no strips of 32.

The ZX column is the long profile of xglbench 0.9.50 at 320x240 in
December 2026 on a SPARCstation 10 with two 60 MHz SM61s (xglbench draws
from one of them) and a Sun ZX in a 320x240 window, as
[hardware](../docs/hardware.md#the-december-2026-run) records it. They are
measurements of one machine, not specifications, and each is worked out the
way the sheet works out the board's own figure, so that the same run on that
machine gives about 1.0x in every row. That run stopped after 24 of its
cases, so three figures it did not reach or whose trials differed (the
change between lit and unlit, the depth-only clear and the buffer switch
period) are those of the long run of 0.9.48 on the same machine. The last column is the ZX's time over this
board's, so 2.4x is 2.4 times as fast as the ZX and 0.50x half as fast. Read
it row by row: there is no single figure for a board, because a board may be
2 times the ZX at triangles and 30 times at changes of state.

- In a window other than 320x240 the triangles are larger than the ZX's
  were, and the sheet says so. The depth-only clear is set beside what the
  ZX would take for that many pixels.
- A drawing call cost the ZX 0.2, 0.1 and 0.8 us in three runs, which is
  less than the trials differ by; the sheet shows 0.4. A cost under half a microsecond, the ZX's or the
  board's, is shown with nothing in the last column.
- Blending is each board's blended time over its own opaque time, so it too
  has nothing in the last column: compare the two figures as they stand.
- The frame is set beside the ZX's only when it has the ZX's 2,048
  triangles, and the opening picture only when it is the moving one of
  4,072; otherwise the row says "not measured".
- The buffer switch has no figure in the last column: it is the display's
  rate, a setting, not the board's speed.
- These are synthetic tests. They say what a triangle, a light or a pixel
  costs, not what frame rate the game will reach.

## Reading the report

Read the configuration and validation results before comparing rates. Device
name, actual drawable size, color depth, DGA availability, acceleration
reports, and allocated buffers describe the path that was actually opened.
The presence of an XGL function in the SDK does not prove it uses Leo
hardware. Fallback results must not be presented as ZX hardware results.

Rendering timings include waiting for XGL completion at measurement
boundaries. They are elapsed host times, not hardware GPU-counter readings.
CPU preparation, completed rendering, and presentation are reported
separately where the case performs that work. Swap-inclusive time can be
limited by display synchronization; it must not be used alone to rank
primitive throughput.

For the original serialized cases, `total_ms` includes the reset clears
before drawing; ordinary draw-case `render_ms` excludes those clears.
`frame/*` includes clear, draw and native HUD in `render_ms` and swaps in
`present_ms`; `scene/*` has the same timing boundaries with the HUD omitted.
Event polling is outside these elapsed frame totals. Process
CPU time includes the trial's polling and loop overhead.
The terminal's `done/sec` and CSV `completed_facets_sec` consistently divide
submitted facets per item by completed `total_ms`, including preparation and
the reset clear. The older CSV `triangles_per_second` is preserved:
`rate_basis` identifies its denominator as `render_ms` for ordinary cases
or `total_ms` for lighting and pipeline cases. Prefer the completed rate
for comparisons across families. It counts submitted facets, including any
culled or depth-rejected geometry.

Reported `mesh_bytes` counts the portable arrays. `native_current_bytes`
and `native_peak_bytes` separately count application-owned native geometry,
descriptors, and streaming-slot heap payloads. The peak resets immediately
before each case's configuration, with existing live buffers as its baseline;
current storage is sampled before case cleanup. These are case-level values
repeated on trial rows. They exclude XGL objects, raster storage, framebuffer
and driver allocations, allocator metadata, and stack storage, so they are
not process-memory measurements. Do not add independent peaks as if they
were a measured simultaneous peak. Geometry rebuilding also
includes allocation, both the portable independent-triangle and strip
representations, and native-array conversion. This is the preparation cost
of the benchmark harness, not an optimized engine mesh-generation or CPU
projection implementation. It is an intentionally costly alternative to
reusing caches.

Estimated native input bytes count the vertex/facet payload referenced by
drawing calls, including strip-boundary repetition and triangle-list facet
padding where applicable. They are not measured SBus traffic or DMA byte
counts and do not include an unknown driver's internal representation. Use
them to understand why equal triangle counts can have different input costs,
not to calculate actual bus utilization.

CSV contains `trial` records and a `summary` record per successful case.
Skipped cases contain a summary with status `skipped` and the reason; zero
fields on those records are not measurements. The appended `failure_kind`
column distinguishes `api-error`, `validation-failed`, `unsupported`,
`time-limit`, and other `error` outcomes; successful rows use `none`.
During an orderly stop, selected cases not attempted receive summary rows
with status and failure kind `not-run` and empty timing fields. Their count
also appears in the terminal summary. Forced termination after the
ten-second grace period can leave the final output record incomplete.
The `frames_all_trials` field
is the total completed-item count for the case even on individual trial
rows; for pipeline cases those items are not presented frames. The
`timing_mode` field distinguishes the timing contracts.
`sim_fps` records the simulation setting. Lighting and synthetic relighting
rows also report `color_update_items`, `light_update_items`,
`updated_color_light_items`, and `cached_color_light_items`. A work item
counts once in the updated total if either color or light state changes.
`updated_prepare_ms` and `cached_prepare_ms` are conditional mean preparation
times for those two groups, including native conversion/copy costs. Counts
exclude setup and warm-up; trial rows contain that trial's counts, while
summary rows sum the accepted trials and use count-weighted preparation
means. An empty conditional mean means no items were observed in that group.
Unrelated cases leave these fields empty. A logical cache hit does not
assert zero native copies, bus traffic, or device work.

The `retained` flag is one for pipeline cases because timed draws retain
their native slot arrays, including when slot colors change between drains.
`queue_limit`, `max_queued`, and `drain_calls` describe the bounded streaming run.
`max_queued` is the maximum number of items submitted since a successful
drain across all measured trials; it is a software bound, not a measured
hardware queue depth. `drain_calls` is the total number of measured drains
across those trials. Like `frames_all_trials`, both fields repeat the case's
aggregate metadata on individual trial rows.

`material_sample` records `facet`, `vertices`, or native `texels`; `cull` and
`winding` describe the culling fixture. Successful HUD-inclusive and `scene/*`
frame rows also have `frame_budget_ms` (66.667 ms) and `frame_budget_fraction`
(`total_ms` divided by that budget).
Those two fields are empty for skipped and non-frame cases. A fraction below
one only means this synthetic render workload fits the reference budget;
it does not establish 15 FPS in Quake. Portable/mock results have no hardware
performance meaning even when their fractions are small.
`frame_path` distinguishes `native-ui-swap`, `ui-only`, `scene-swap`,
`pipeline-no-swap`, `draw-only`, and `none`. `ui_kind` records `hud`, `menu`,
`console` or `none`; `ui_method` identifies `native-text-geometry` or `none`.
`base_triangles` records the resolved geometry setting, including the fixed
eight-triangle normal transparency workload; non-mesh cases do not use it.
`overlap_layers` records the number of overlapping quads, or zero for other
geometry. Reported triangle and geometry-call counts describe the scene,
not the strokes and panels inside the UI; compare UI costs by elapsed time.
`transparency`, `opacity`, and `blend_zwrite` record
the blend configuration; opacity and blend-write fields are empty for opaque
cases. These labels describe requested work even when a case is skipped.

Native texture cases use `material_sample=texels`. The additional
`texture_mapping`, `texture_filter`, `texture_execution`, `texture_width`
and `texture_height` columns identify the requested native mode and image
size. They describe the requested configuration even for a skipped case;
always check `status` before using its timing fields. A successful mapped row
uses `native-xgl`, its filter name, `unclassified`, and `64,64`. Untextured
rows use `none,off,none` and empty dimensions. Browser/WebGL performance is
not measured by this executable.

The `nominal_area_*` columns report geometric pixel area under the reference
orthographic mapping, before model transforms or clipping. They do not
measure the actual projection in perspective or animated-transform cases.
`input_payload_bytes` reports the estimated native payload per item. Keep
the text report with the CSV to retain device/build metadata and
interpretation.

Lighting rows use `timing_mode=lighting-serialized`. The appended `shading`
field distinguishes `flat` and `smooth`, while `lighting_model` identifies
`none`, `baked`, `lambert` or `quake-like`. `lighting_compute` is `none`,
`cpu` or `xgl`; smooth shading alone does not imply XGL illumination.
`light_count` excludes ambient light, and `light_motion` is one only when
the light changes with the work-item sequence. `style_layers` counts the
source layers: cached baked and Quake-like lighting use one, and animated
baked cases use one or four. `lighting_sample` is `none`, `centroid`,
`vertices` or `device-vertex`, making the positional flat-lighting sample
difference explicit. Compare rows with matching model and sample semantics
before interpreting any timing ratio as an offload benefit.

Repeated trials report a median and range. These describe the repeated-trial
measurements, not a per-frame 95th/99th-percentile latency distribution.
Run longer trials and more repeats when methods are close. Record compiler
options and the workstation configuration alongside reports when comparing
builds or machines.

Readback checks precede timing and can disqualify submission paths that
produce incorrect colors or geometry. A failed or unsupported case should
remain visible as a skipped result rather than becoming a zero-time winner.
These checks are focused regression probes, not a full XGL conformance test.

The report's recommendations are starting points for an engine experiment.
Recheck the winner using representative Quake visibility, animation,
lighting, and HUD workloads. In particular, a fixed subdivision level can
look acceptable on small faces while still losing detail on large walls.
Any renderer triangle budget should reduce refinement rather than discard
visible base geometry.

The application is single-threaded. Two installed processors do not imply
twice the rendering throughput. The benchmark does not make concurrent calls
into XGL or claim to measure a multithreaded renderer.

## Portable checks

On a development host without Solaris/XGL:

```sh
make check
```

It first compiles every source with `sun` and `sparc` defined as 1, as
Solaris compilers define them: a variable or structure member of either name
builds on a development host and fails on the workstation, as 0.9.15 did.

This compiles geometry and lighting-math tests, plus a separate
`build/xglbench-test` executable linked with `tests/test_backend.c`. That
backend is a test double used for argument handling, case scheduling,
resize sequencing, queue ownership,
lighting-state versus color updates, and report/CSV checks. Its deferred-queue
bookkeeping does not emulate a ZX. It identifies its output as
**NO GRAPHICS / NO VALID HARDWARE PERFORMANCE DATA**. Its timing numbers
have no graphics meaning.
It is never linked into the native `xglbench` executable.
Fault injection also checks that a native completion error, exposure, user
interruption, or unexpected resize cannot turn a partial trial into a valid
measurement. An unexpected size change stops the sequence so that subsequent
results cannot be labeled with the old dimensions.

`build/test_logo` checks what the opening picture is made of at each
`-detail` and window shape, and its motion: that each shape reaches as far
every way as what is drawn of it; that the nearest points of two bodies,
found 3,000 times with both any way up, each belong to their body and have
a flat slab between them as thick as the gap; that a wall gives back the
speed it meets, a corner sets a solid turning with no motion lost, the logo
is moved a little and turned by what strikes it off its middle, and only
two solids meeting adds speed; that the same motion is seen at 8 pictures a
second and at 76; and that over ten minutes nothing leaves the room, nothing
is inside anything else, nothing outruns its limit, and the logo is seen
from in front and from behind; and that the benchmark's start is what is
written down, whatever the time of day and however many pictures are drawn.
`tests/test_logo.sh` checks `-nologo`, `-animate`, `-detail`, `-demo`,
`-noanimate` and `-fps`, that two runs of the benchmark move the same way and
two demos do not, the `logo/*` result
in the report, the CSV and the summary sheet, and `build/cgsixdemo-test`,
which is `cgsixdemo` with the test double. The test double draws a picture
only when `XB_TEST_LOGO` is set, so every other test runs as it did before
there was one.

`build/test_sound` checks the synthesizer with no device: that glass is
higher and brighter than metal and metal than wood, how long each rings,
that loudness goes by the speed of the meeting and nothing wraps when everything is struck at once,
left and right, that the echo follows a knock, fades and stops, that its
lengths follow the window's shape, and that the same meetings always make
the same samples. `build/test_logo` checks what the motion reports as having
met. `tests/test_logo.sh` checks `-sound` and `-nosound` through
`XB_TEST_SOUND`, which on a host that is not Solaris names a file to be
given what a device would be. None of this can say what it sounds like.

The same script checks `-trans` and `-notrans`, and the defaults that go by
the device's name, for which `XB_TEST_DEVICE` gives the test double another
name. `build/test_logo` checks that every triangle goes round the way its
normals point, and `build/test_native_logo` that mock XGL is asked to draw
the solid parts first, then the solids furthest first, blended 75% opaque,
back faces left out, and is left as it was found.

For `-shadows`, `build/test_logo` checks that there are none unless they
are asked for, that every patch lies just off a wall, inside the room, in
the wall's color and facing as the wall does, that the patches of a wall
square cover it exactly once, that every light a patch is said to be out
of has something on the line between them, that some patches are out of
three lights or more, that a shadow is behind what throws it, that a lamp
throws none of its own solid, and that where two lights' shadows cross
the wall is out of both and of nothing else. `build/test_native_logo`
checks that mock XGL is asked to draw each set straight after the room
with exactly its own lights off, and every light on again after.
`tests/test_logo.sh` checks the option, the note and the demo's closing
line.

A separate `build/xglbench-profile-test` uses a simulated clock to check all
profile selections, mandatory idle scheduling, fixed limits despite option
overrides, and rejection of interrupted results without waiting through full
runs. The same clock is charged pretended costs for a point and a call, so
that what the findings make of the mesh probes can be checked against known
answers. Watchdog tests exercise real alarm delivery, the ten-second grace timer,
and forced process exit even when standard error is a full, unread pipe.

On a modern development host, `make syntax-check` checks C syntax and selected
API usage against the hand-written declarations in `tests/api_contract/`,
the Solaris side of the sound included (`sys/audioio.h` there holds the few
names of audio(7I) it uses). `build/test_native_sound`, part of
`make native-contract-check`, runs that side against a mock `/dev/audio`:
how the device is opened and set, the fall back to mono, and that a device
taking an odd few bytes at a time, or none, or interrupted, is still given
whole frames in order and kept the right time ahead.
Those declarations are documentation-derived test scaffolding, **not the Sun
SDK**. This check cannot validate binary ABI compatibility, the arguments
passed through XGL's variadic attribute interfaces, native behavior, or
performance. It is optional and separate from `make check`.

`make native-contract-check` runs focused host tests of the native backend
using mock XGL functions. It checks optional texture-memory-raster setup,
partial-object cleanup, validated raster properties, preservation of native
errors, native heap counters, and geometry/stream-slot cleanup. Native UI
tests cover text/geometry submission, context and buffer ordering, and
rejection of setup or rendering failures, without allowing UI raster copies.
A scalar
color/depth model also injects clear, blending, depth and readback faults to
verify that the new correctness gates reject them and restore drawing state.
`build/test_native_logo` checks what the opening picture asks of XGL: every
triangle once and in order, lit state and a view in place before the first,
six lights of the right kinds and colors, a lamp inside each solid and
moved with it, and nothing set again that has not changed.
A model device that keeps the triangles it is given checks that the mesh
probes submit the strips, lists and calls they report, and that one which draws a
strip as separate triangles, a list as a strip, without interpolation, or
not at all is rejected.
This separate target uses GNU-compatible
section garbage collection to link only the tested backend functions; it
does not require or emulate the XGL runtime and is not a Solaris build target.

Passing portable checks does not validate compilation against the proprietary
XGL headers, correct native rendering, or ZX performance. Those require the
Solaris build and native run. `make clean` removes only this folder's generated
binaries, `xglbench` and `cgsixdemo`, and `build/` directory.

## References and license

The native implementation uses the supplied XGL Reference Manual and XGL
Programmer's Guide, notably facet colors/illumination, multi-simple polygons,
triangle lists/strips, stroke text, device inquiry, synchronization, and
window buffering. See source comments for API-specific details. The OpenGL
1.1 specification is conceptual background, not a dependency or a Leo
performance specification. The calibrated and streaming tests are informed
by the supplied *Leo: A System for Cost Effective 3D Shaded Graphics*
architectural whitepaper, especially printed pages 103-107.
The illumination modes and positional-light attenuation are described in
the Reference Manual, printed pages 101-103 and 312, and the Programmer's
Guide, pages 398-403. The Quake-like comparison follows the surface-distance
approach in `WinQuake/gl_rsurf.c`; it does not link engine code or load assets.

The benchmark source is GPL-2.0-or-later. `COPYING` is duplicated from the
repository's `gnu.txt`. All benchmark files and generated build artifacts
reside in `xglbench/`.
