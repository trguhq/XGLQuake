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
stops. 0.1.53 closed two ways for that to happen and the fault was still
seen afterwards. 0.1.64 closes the one found then and adds a log for any
that remains:

- **Every doubtful release is checked.** A repeat arrives as a release
  followed at once by a press, which the game drops as a pair. Any other
  release is believed only if X says the key is up, or if a later press of
  the same key is already waiting (the key was let go and pressed again).
  Before, a release was checked only when nothing at all followed it; one
  followed by a mouse movement or by a report about the keyboard was
  believed. A window manager with a key combination on a modifier and a
  held key (Alt is `+strafe`, and the up arrow `+forward`) takes the press
  of the held key's repeat, and the game was left with the release.
- **The keyboard is the game's while it is played**, as the pointer is, so
  the desktop's key combinations cannot take key presses from it. Both are
  given back in the menu, the console, a pause and when the window loses
  the focus. Combinations such as Alt+Tab therefore do nothing while the
  game is played; press Escape first. `+xgl_keygrab 0` leaves the keyboard
  to the desktop as before. If the game ever hangs while it is played, the
  keyboard stays with it until it is stopped from another terminal or
  machine.
- **Held keys are pressed again when the keyboard comes back** from
  whatever had it. X is asked which keys are down: those let go meanwhile
  are released, and those still held that the game has up are pressed
  again if they are bound to an action that lasts while the key is held
  (`+forward`, `+attack` and the like). This is done only while the game
  is played, not in the menu, the console or a demo.
- A window manager that takes the keyboard for a moment makes X report
  that the window lost the keyboard. That report, and the ones X makes
  when the game itself takes the keyboard or gives it back, are not
  treated as a loss of focus; a real loss still releases every key.

None of this has been run on a Sun yet, and which window manager
combination, if any, caused the fault there is not known. If a held key
still stops, run with the key log on and send the output:

```sh
./xglquake -winsize 640 480 +xgl_keylog 1 +map e1m1 > keys.log 2>&1
```

`xgl_keylog 1` prints a line, with the game's time in seconds, for each
release that was checked (believed or not, and what followed it), each
report of the keyboard going or coming, each key let go or pressed again
when it came back, and each taking and giving back of the keyboard. It
can also be typed at the console during a game. Say roughly how long
into the run each stop happened, so that the lines can be matched to it.
