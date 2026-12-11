## Build details

The native target requires 32-bit SPARC Solaris. Development and hardware
testing use Solaris 2.6 and Solaris 7 and the [tgcware](https://jupiterrise.com/tgcware/)
GNU utilities. The current target is the single-SM61 SPARCstation 10
described in the [README](../README.md). Since 3 December 2026 the test
machine has a second SM61 fitted, for the two-processor measurements in
[test.md](test.md); the project's envisaged larger system has two SM61
processors and 128 MB RAM.

Run all `Makefile.XGL` and `Makefile.Solaris` commands in this document from
`WinQuake/`.

The optional dispatcher `make -f Makefile.Solaris xglquake` runs the same
build. Existing software, XIL and OpenGL recipes are independent. Relative to
the repository root, XGL objects are kept in `WinQuake/build/xgl` and the
executable is `WinQuake/xglquake`. All engine objects in this target are
compiled with `XGLQUAKE`, never `GLQUAKE`.

Run the same make command after updating sources; no `clean` is needed for
normal source or header changes. GCC writes a `.d` file beside each object
to track the headers that source actually includes. Objects from older
builds without `.d` files rebuild once to establish these dependencies.
Changes to `Makefile.XGL` rebuild the XGL objects, including when upgrading
to the POSIX-threaded build. After overriding compiler options on the
command line, run `make -f Makefile.XGL clean` before rebuilding because the
dependency files only track inputs on disk. `clean` also removes the
generated dependency files.

Two things rebuild every object: a change to `Makefile.XGL`, and a change to
`xgl_local.h`, which every source includes through `quakedef.h`. That header
holds only what the original Quake sources need. The renderer's own
interface is in `xgl_render.h`, which only the `xgl_` sources include, so
renderer work normally rebuilds those alone.

XGL's headers are in `/usr/openwin/include/xgl`, where Solaris 2.6 and 7
install them, and its libraries in `/opt/SUNWits/Graphics-sw/xgl/lib`. The
build finds them through `OPENWINHOME` and `XGLHOME`, which default to
`/usr/openwin` and `/opt/SUNWits/Graphics-sw/xgl` when not set. Either can
be set in the environment or on the command line:

```sh
make -f Makefile.XGL XGLHOME=/path/to/xgl OPENWINHOME=/path/to/openwin
```

### Solaris packages

A fresh Solaris 7 installation needed these packages before XGLQuake would
build and run. The four header packages and `SUNWarc` are needed only to build; the rest
are needed to run, with the XGL package for the board in use.

| Package | Contents |
| --- | --- |
| `SUNWhea` | SunOS header files |
| `SUNWxwinc` | X Window System header files |
| `SUNWlibm` | Math library headers, among them `floatingpoint.h`, which GCC's own `math.h` includes |
| `SUNWarc` | Archive libraries, among them `/usr/ccs/lib/values-Xa.o`, which GCC links into every program |
| `SUNWxglh` | XGL header files (Sun: only needed for writing XGL programs, which building XGLQuake is) |
| `SUNWxglrt` | XGL runtime |
| `SUNWxgldg` | XGL generic loadable libraries |
| `SUNWxglft` | XGL stroke fonts, used for the game's text |
| `SUNWxgler` | XGL English localization |
| `SUNWffbxg` | XGL support for Creator graphics |
| `SUNWafbxg` | XGL support for Elite3D graphics |

`pkginfo` lists those installed, and `pkgadd -d` adds the rest from the
directory of packages on the Solaris disc; the path depends on the disc:

```sh
pkgadd -d /cdrom/cdrom0/s0/Solaris_7/Product SUNWhea SUNWxwinc SUNWlibm SUNWarc
```

### Solaris 7's XGL header

Solaris 7's `xgl.h` stops any program that includes it with an `#error`
saying XGL is obsolete, unless `SUNXGL_WARNING_DISABLE` is defined. One
line of that block also ends in a backslash and a space: Sun's compiler
ignores it, but GCC joins the next line to it and so loses the block's
`#endif`. Defining `SUNXGL_WARNING_DISABLE` alone therefore does not help.
The build stops at its first check when it finds such a header, and the
option below gets past it:

```sh
make -f Makefile.XGL XGL_FIXED_HEADERS=1
```

It copies XGL's headers into `WinQuake/build/xgl/include/xgl`, removing any
backslash followed only by spaces at the end of a line, searches the copy before
`/usr/openwin/include`, and defines `SUNXGL_WARNING_DISABLE`. The system's
headers are not changed, and `clean` removes the copy. `xglbench` takes the
same option: `gmake XGL_FIXED_HEADERS=1` in its directory.

### Target platform
The target uses the native compiler's 32-bit SPARC default. `-msupersparc` is
set and offers some improvement if used with an appropriate CPU. Use a compiler
configured for that ABI; a 64-bit build is not supported by the original
engine or the XGL renderer. The build enables `-ffast-math`, matching the
original Solaris release recipe, and omits `-ansi`. `CC`, `CPPFLAGS`, `CFLAGS`,
`LANGFLAGS`, `WARNFLAGS`, `LDFLAGS` and `XGL_LIBS` can be overridden on the
command line.

When updating from a build without `-ffast-math`, run
`make -f Makefile.XGL clean` once before rebuilding so every object uses the
new flags. Host regression tests also enable `-ffast-math` by default.


### Version

XGLQuake has its own version in `WinQuake/xgl_version.h`, starting at
0.1.0. The console shows it after the WinQuake version, as
`1.09 (XGLQuake 0.1.0)`, and the startup line that reports the window
carries it too. The last part goes up by one before every push to the
repository; after 99 it returns to 0 and the middle part goes up, so 0.1.99
is followed by 0.2.0.

[xglbench](../xglbench/README.md) has a version of its own in
`xglbench/xglbench.h`, printed as the first line of every report, and it
moves by the same rule when xglbench changes: 0.9.9 is followed by 0.9.10,
and 0.9.99 by 0.10.0.
