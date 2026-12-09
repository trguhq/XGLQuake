# Game data and display setup

For basic launch commands, see [game data and launch](../README.md#game-data-and-launch).

Run game commands from the directory containing `id1/`. The shareware
episode is the initial compatibility baseline. PAK recognition identifies
known file directories; it does not establish complete hardware validation
of every version.

Official Quake 1.00, 1.01 and 1.06 shareware PAK directories are recognized.
For a data directory elsewhere, use `-basedir /path/to/quake`, where that
directory contains `id1/pak0.pak`. Do not use `-game id1` or `-path` to select
the standard shareware data: the engine treats those options as modified
game paths. Startup reports the file count and directory CRC of each PAK
to help identify incompatible, repacked or extra files. Recognition of these
older official PAK versions is specific to the XGL target; registration and
modified-game checks remain enabled.

Use a local display with the Sun ZX's 24-bit TrueColor visual and DGA access.
The renderer requires hardware RGB, Z buffering, shading and two buffers.
Where a board has more than one 24-bit TrueColor visual, as the Creator3D
and Elite3D have, the one the hardware does not gamma-correct is chosen:
Quake applies its own gamma, and in a corrected ("linear") visual the
picture would be corrected twice and look washed out. Solaris is asked
which is which; startup names the visual chosen, and `-visualid` overrides
it. Startup also prints the gamma each such visual reports: a corrected
visual is taken to report 1 and an uncorrected one about 2.2, and if a
board turns out to report the other way round the picture will look washed
out and `-visualid` with the other visual puts it right. On a board with one
such visual, such as the ZX, nothing changes. A Creator3D Series 3
reported 2.22 for its non-linear visuals and 1.00 for its linear ones, as
assumed.
`-display`, `-visualid`, `-width`, `-height`, `-winsize` and `-nomouse` select
the display/window/input settings. The video menu offers window sizes.
Original Quake console, save/load, demo, mouse sensitivity and key bindings
remain in the shared engine. The software-only `lcd_x` interlaced framebuffer
mode is not applied to XGL rendering.

## Other Sun graphics hardware

Which Sun boards run XGLQuake or are expected to, how it ran on an SX, and
the `-xglanydevice` option for a device with less than those have are in
[other Sun graphics hardware](hardware.md#other-sun-graphics-hardware).

## Troubleshooting

If a native XGL call fails, capture both output streams:

```sh
./xglquake -winsize 320 240 +map e1m1 > xglquake.log 2>&1
```

The diagnostic includes the rendering stage, XGL object and operands, error
type/category, and the source line where the error was checked. Some Solaris
installations return an empty error ID and only `Error number` as the message;
the remaining fields are retained to help identify the failing attribute.
Startup console drawing begins before sound initialization, so a graphics
failure at that point does not imply an audio failure.

### A held key that stops

X repeats only the key pressed last. A key held down while another is
pressed sends nothing more, so if the game is ever told wrongly that it was
let go, it stays so until it is pressed again: holding forward, the player
stops. Two things could tell the game that, and from 0.1.53 neither does:

- A window manager that takes the keyboard for a moment, for a key
  combination of its own, makes X report that the window lost the keyboard,
  and the game then released every key. That report is now ignored; a real
  loss of focus still releases everything. When the keyboard comes back,
  the keys that were let go meanwhile are released, by asking X which are
  down.
- A repeat arrives as a release followed at once by a press, which the game
  drops as a pair. Where the release has arrived and the press has not, the
  game now asks X whether the key is down before believing the release.

Which of the two was seen on the Sun is not known, and the change has not
been run there yet. If a held key still stops, note whether the pointer had
left the window and which other keys were down.
