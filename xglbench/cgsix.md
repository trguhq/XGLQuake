# Opening image and cgsixdemo

Part of [xglbench](README.md) is an XGL demo: an animation of the image a
Sun GX (cgsix) board showed at boot. xglbench opens every run with it, and
again at each window size, and times it as a test (`logo/animated`);
`./xglbench -demo`, or the separate program `cgsixdemo` that `gmake demo`
builds, shows it with its sound for as long as you like. It has been run on
a Sun ZX and an Elite3D. `gmake XB_NO_DEMO=1` builds xglbench with none of
it; see [Build on Solaris](README.md#build-on-solaris).

Contents: [Image](#image), [Transparent solids](#transparent-solids),
[Wall shadows](#wall-shadows), [Motion](#motion), [Sound](#sound),
[cgsixdemo](#cgsixdemo), [Options](#options)

## Image

For its first 5 seconds xglbench shows the image a Sun GX (cg6) board was
known by: a room, the Sun logo floating in it and four solids, a cube, a
bowl, a rod and a four-cornered solid, each lit and each a lamp of its own
color. It is a test like the others, and of the kind this program is for:
everything in it is XGL's work.

- The render is lit triangles with a color and a normal at each corner,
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
  Each part also has its own share of the other lights, XGL's diffuse
  coefficient, and its own highlights. The logo is steel: a cool grey
  that takes 70% of the lights, with full-strength highlights at a power
  of 30 in a slightly blue white (XGL's specular color), colored by the
  lamps where it reflects them. Tighter highlights than that fall between
  its corners on its broad faces, where XGL lights it, and it reads as
  black. The solids are glass, with small, sharp highlights at a power of
  70. XGL is set back to full diffuse light and white highlights when the
  image is done.
  Nothing is lit by the processor, and nothing is shaded into the colors:
  the room, the logo and each solid are one color each, which
  `build/test_logo` checks. A side that looks dark is one turned from the
  directional light and far from a lamp.
- XGL's view transform is the perspective, and its model transform puts the
  logo and each solid where it is. A frame in motion costs the processor
  five small matrices and four light positions, and nothing for each point.
- XGL's Z buffer sorts it. There are no shadows: XGL has none to give.
- Every edge of the logo is rounded the same way: front and back, and the
  ends of its legs, in two steps (the leg ends in one at `-detail 1`). XGL
  shades smoothly across the steps.

The window is the test's window, at the test's size. The room takes the
window's shape: in a 640x480 window it is wider than it is high, and the
logo and the solids are the size they are in a square one, with more room
round them. Nothing is stretched.

The render [moves](#motion) for those 5 seconds, without sound, and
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
| `logo/animated` | Every frame drawn in the 5 seconds, one as soon as the last is shown. `total_ms` is from one frame shown to the next, so `done/sec` divided by the triangle count is the frames a second. |
| `logo/still` | With `-noanimate`. The render is drawn twice. The first drawing is XGL's first use of its lights and transforms and is not timed; the second is. The render then stays up for the rest of the 3 seconds. |

`prep_ms` is the motion, `render_ms` the clear and the drawing, and
`swap_ms` the buffer switch. The result is also in the CSV, as a trial row
and a summary row, and in [the summary sheet](README.md#summary-sheet) as `Logo
picture` or `Logo moving`. It is not one of the planned cases and is in none
of their counts. If the window is exposed or covered meanwhile, the render
is reported as not timed. A device whose XGL cannot light shows no image,
says so, and runs its cases as before. The seconds a still image stays up
are not counted as work when the first rest is reckoned.

`-detail` sets how finely the round things are made. The default is 1 on
`Sun:SX`, which draws a triangle in about four times a ZX's time and lights
on the processor, 3 on `Sun:FFB` and `Sun:AFB`, and 2 on a ZX and anything
else. The result's note names the detail and its line the triangle count, so
two boards are compared at the same `-detail`.

## Transparent solids

The four solids are seen through on every device: by default as glass,
twice at 55% opaque (below), and with `-noglass` once at 75%, when a
quarter of the room, the logo and the other solids behind them shows
through. `-notrans` draws them solid, and `-trans` asks for the default by
name. This too is XGL's work:

- The room and the logo are drawn first, solid. The solids follow, the
  furthest from the eye first, with `XGL_TRANSP_BLENDED` and
  `XGL_BLEND_ARBITRARY_BG` at a transparency of 0.25 (0.45 as glass), depth tested and
  written. Which solid is furthest goes by their middles, and where two
  nearly touch that can be wrong for a part of one: with depth written,
  what is behind a solid already drawn is left out there.
- Only a solid's faces toward the eye are drawn (`XGL_CULL_BACK`), so that
  a face is never blended over the one in front of it. XGL tells the two
  apart by the way a triangle's corners go round; every triangle of the
  render goes round the way its normals point. The bowl's dish can still
  be seen through its side, red over red.
- XGL is asked whether the device blends at all. Where it says not, the
  solids are drawn solid, and `-trans` says so once.

The result's note says how opaque they were (`solids 55% opaque, glass`,
or `solids 75% opaque` with `-noglass`), and the ways are different work:
drawn once, half of each solid's triangles are left out and the rest are
blended. Compare two boards with the same `-trans`, `-notrans` and
`-noglass`. It has been seen to draw rightly on a ZX, a Creator3D and an
Elite3D, and is taken to be something every XGL device does. What an SX
does with it has not been seen.

`-glass` shows each solid's far side through its near side, as glass would:
the cube's back edges and the inside of its far faces show through its
front. XGL draws each solid that is seen through twice, both blended and
each time 55% opaque rather than 75%:

- First its faces turned from the eye (`XGL_CULL_FRONT`), lit as seen from
  within: `XGL_3D_CTX_SURF_LIGHTING_NORMAL_FLIP` turns their normals
  toward the eye for lighting, so the solid's own lamp lights the inside
  of its far walls and their corners and edges show.
- Then its near faces over them, as above.

With the two together about a fifth of what is behind a solid shows
through, near the quarter without `-glass`, and a quarter of its far side.
At 75% each time the room would show through only 6% and the far side
19%, and the solids looked fuller rather than clearer.

It is on by default since 0.9.62 (`-noglass` or `-glass 0` turns it off),
and does nothing where the solids are solid. It sends XGL every triangle of
the solids twice, none left out: 2,170, 4,808 and 7,578 a frame at detail
1, 2 and 3 instead of 1,850, 4,072 and 6,258. The result's note says
`solids 55% opaque, glass`, and its triangle count includes the far sides,
so the summary sheet sets the moving image beside the ZX's, which was
drawn without glass, only with `-noglass`.

On a ZX it is estimated, not measured, to add about 15% to the drawing
(10 to 25%): the far faces drawn and lit, the near ones rejected, and
eight more changes of state a frame at about half a millisecond each. An
Elite3D has drawn it with no change in frames a second: its estimated 2 or
3 ms more fit within the wait for the display's refresh.

## Wall shadows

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
  Only switches change while a frame is drawn, never a light's color:
  turning the lamps themselves down and up made the shadows flicker. XGL
  holds ten lights so, of which six are on at once
  as before.
- All of such a square is drawn again, its lit patches too, so that XGL
  lights both sides of a shadow's edge at the same places and the two
  differ only by the lights that are off.
- They are found again for every frame, so they move with what throws
  them.

What it does not do: nothing but the walls is shadowed, so no solid
shades another or the logo; the logo's shadow is of its whole slab, the
slots between its bars not cut out; and a shadow's edge is straight
between the points found round its outline, most plainly a lamp's shadow
of something round at `-detail 1`.

It is more work for both sides. In a 4:3 window it adds about 1,140 lit triangles
a frame at detail 1, 1,880 at detail 2 and 2,820 at detail 3, to the
render's own 1,850, 4,072 and 6,258, in about 22 sets of light switches.
Finding them took about 0.9, 1.4 and 1.8 million instructions a frame on
the host these checks run on, against about 0.02 million for the motion
itself; on a 60 MHz SPARC that is a guess of 30 to 60 milliseconds a
frame, not a measurement. The `done` count of a `logo/*` result is
still the render's own triangles and not the shadows', and the note says
`shadows`: compare two boards with both at `-shadows` or both without.

It is off by default because it is costly. `-demo` at 512x512 gave:

| Machine | Detail | Without `-shadows` | With `-shadows` |
| --- | ---: | ---: | ---: |
| SPARCstation 10, two 60 MHz SM61s, ZX (0.9.51) | 2, 4,072 triangles | 9.3 a second, 88 ms to draw | 4.7 a second, 150 ms to draw |
| Ultra 60, two 450 MHz UltraSPARC-IIs, Elite3D m6 (0.9.56) | 3, 6,258 triangles | 33.1 a second, 15.0 ms to draw | 22.0 a second, 23.1 ms to draw |

Shadows halve the rate on the ZX and cost the Elite3D a third. Both rows
are without glass, which was not yet the default.

## Motion

The motion is controlled by the pseudo-physics simulation's clock, decoupled from the speed at which
images are generated.

- Everything starts where the still image has it. Each solid sets off at a
  slow pace, turning slowly about each axis. In `cgsixdemo` and `-demo` the
  direction and the turning are chosen by chance, and each run starts
  differently. The benchmark's render sets off the same way every run, from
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
  logo as well, and `-flash 0` or `-noflash` turns it off. The render
  drawn straight after the bump has all of the flash, it is a third of
  that 0.06 seconds later and gone within a sixth of a second, so on a
  slow board it is one frame long. A touch too gentle to be heard does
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
  set once before the render, or the solid, is drawn.
- The still image has the four-cornered solid leaning out of the open
  side and into the logo's edge, and the logo's corner in a side wall, as
  the original has them. In motion they are eased apart over the first
  second.

How near two things are is found by Gilbert, Johnson and Keerthi's method
(1988), which asks of each shape only which of its points lies furthest a
given way. It is run for the pairs that are near each other, 30 times a
second or once a frame if that is oftener, and starts from its last
answer. Counted on the development host, a second of motion is about
300,000 instructions, twice what it cost when every solid was a ball; on
the machine itself it is the `prep_ms` of `logo/animated`.

## Sound

What meets in the moving render is heard. The solids are glass, the logo is
metal and the walls are wood, and both things that meet are struck: a solid
on the logo is a clink and a ring together. How loud it is goes by how fast
the two met: twice the speed is twice as loud. A faster meeting is brighter
too, a meeting on the left is heard on the left, and the room answers
with a short echo. `cgsixdemo` and `-demo` have sound unless given
`-nosound`; the benchmark's render has it only with `-sound`.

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
- **Timing.** Sound is made once before and once after each frame, and
  kept ahead of the device by twice the longest recent frame time plus
  30 ms (50 ms at least, half a second at most). A meeting is therefore
  heard about that long after it happens: under a tenth of a second at 30
  frames a second, about a quarter of a second at 8.
- **What it costs.** Counted on a development host, a ringing voice is about
  54 instructions a sample and the echo about 150, at 11025 samples a second:
  0.6 million instructions a second for each voice and 1.6 million for the
  echo. In the demo something is ringing about nine tenths of the time, two
  or three voices at a typical moment, so that is 3 to 4 million a second,
  and nothing in the silences. On a 60 MHz processor this is an estimate of
  5 to 10 percent, which a board that lights on the processor (an SX) gives
  up in frames a second, and a ZX hardly notices. It has not been measured
  on a SPARC; `-nosound` gives it back.

The sound has been heard on real hardware, with the render, and suits it.
Its notes, overtones, ring times, loudness and echo are also measured by the
[portable checks](README.md#portable-checks).

## cgsixdemo

`cgsixdemo` is the animation alone as a program of its own:

```sh
gmake demo
./cgsixdemo
./cgsixdemo -fps
./xglbench -demo -fps
```

`xglbench -demo` is the same thing from the benchmark's executable. Both
show the render in motion until Escape is pressed or the window is closed,
run no case, write no report, and on leaving print how many frames a
second were drawn. The window is 512x512, or the largest square the display
has room for, and can be resized to any shape: the room follows it and the
motion goes on. `-winsize W H` asks for another size to start with.

Their options, and the opening image's, are listed once, under
[Options](#options).

The render and the demo have been run on a Sun ZX and an Elite3D, where
they look and sound as intended. An SX has not been tried. The
[portable checks](README.md#portable-checks) also draw the image with a renderer
that applies XGL's documented lighting equations to exactly what is handed
to XGL.

## Options

These are the options of the opening image and of the demo, which is
`xglbench -demo` and `cgsixdemo`. `-nologo` and `-demo` are xglbench's
alone, and `-fps` and `-autoreset` the demo's alone; the others are for
both. `cgsixdemo` also takes `-winsize W H`, `-display DISPLAY`,
`-allow-fallback` and `-help`, as [xglbench](README.md#run) does, and
[switches](README.md#run) follow the same rule.

| Option | For | Meaning |
| --- | --- | --- |
| `-nologo` | xglbench | No opening image. Otherwise it moves for 5 seconds before the first case, the same way every run, and is timed as `logo/animated`. |
| `-demo` | xglbench | Only the image, in motion, until Escape is pressed or the window is closed: no case is run and no report is written. The same as `cgsixdemo`. The window is 512x512, or the largest square the display has room for, and can be resized to any shape; `-winsize W H` sets the size it starts at. A device that is not hardware-accelerated needs `-allow-fallback`, as it does for the benchmark. |
| `-noanimate` | both | The image is kept still: the opening image for 3 seconds, timed as `logo/still`, and the demo for as long as it runs, silently. `-animate`, the default, undoes it. |
| `-sound`, `-nosound` | both | The moving image's [sound](#sound). Off by default in the opening image, because the processor makes it and the time is then not the render's alone; the result's note says when it was on. On by default in the demo. |
| `-detail N` | both | How finely the image is made: 1 (1,850 triangles), 2 (4,072) or 3 (6,258). The default goes by the XGL device. |
| `-trans`, `-notrans` | both | The four solids [seen through](#transparent-solids), or not. They are seen through by default on every device where XGL blends. |
| `-glass` | both | Each solid that is seen through shows [its far side](#transparent-solids) through its near side, as glass would: XGL draws it twice, each time 55% opaque instead of 75%. On by default; `-noglass` draws each once, 75% opaque. The result's note says `solids 55% opaque, glass`. |
| `-shadows` | both | [Shadows on the walls](#wall-shadows) from all five lights, exact wherever they cross. The processor finds their edges for every frame and XGL lights them, so this is a good deal more work for both: the result's note says `shadows`. Off by default; it halves the rate on a ZX and costs an Elite3D a third. |
| `-flash N`, `-noflash` | both | When a solid flashes for an instant: `0` never, `1` when two solids meet, both of them, `2` when a solid bumps into anything. The default is `1`; `-noflash` is `-flash 0`. |
| `-fps` | demo | Frames a second in the top left corner, in XGL stroke text, renewed twice a second; for a still image, what its one drawing took. The native UI's font and layout are used, so a window under 320x200 shows none. |
| `-autoreset [M]` | demo | If anything takes the Sun logo's place, the logo comes back by itself M minutes later, or 5 if no number is given. Off by default. |
