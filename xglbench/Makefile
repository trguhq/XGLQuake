# Standalone XGL benchmark; GNU make, as used by WinQuake/Makefile.Solaris.
# No engine objects or game assets are required.

CC = gcc
CFLAGS ?= -O2
CPPFLAGS ?=
LANGFLAGS ?=
WARNFLAGS ?= -Wall -W -Wstrict-prototypes
LDFLAGS ?=

XGLHOME ?= /opt/SUNWits/Graphics-sw/xgl
OPENWINHOME ?= /usr/openwin
API_CPPFLAGS = -D__EXTENSIONS__
# Optional: XB_FBIO=1 also asks the Solaris frame-buffer driver for monitor
# timing (FBIOMONINFO). Omit it if <sys/fbio.h> does not compile.
ifdef XB_FBIO
API_CPPFLAGS += -DXB_FBIO
endif
# Optional: XB_THREADS=1 links the thread libraries so that probe/swap/thread
# can issue a buffer switch from a second thread. The default build has no
# threads. Run "make clean" when changing this setting.
ifdef XB_THREADS
API_CPPFLAGS += -DXB_THREADS -D_REENTRANT
THREAD_LIBS = -lpthread -lthread
endif
# Optional: XB_NO_DEMO=1 builds xglbench without its opening image and
# without -demo: logo.c and sound.c are left out, and the picture's options
# with them (-nologo is still taken). cgsixdemo is the picture, so it cannot
# be built so. The objects are compiled again when this setting changes.
XB_NO_DEMO ?=
ifeq ($(XB_NO_DEMO),1)
API_CPPFLAGS += -DXB_NO_DEMO
PICTURE_OBJS =
else
PICTURE_OBJS = build/logo.o build/sound.o
endif
# XGL's headers are in $(OPENWINHOME)/include/xgl, where Solaris 2.6 and 7
# install them, and its libraries in $(XGLHOME)/lib, as for the game.
# Solaris 7's xgl.h stops with an #error unless SUNXGL_WARNING_DISABLE is
# defined, and a line of that block ends in a backslash and a space, which GCC,
# unlike Sun's compiler, joins to the next line, losing the block's #endif.
# XGL_FIXED_HEADERS=1 copies XGL's headers into $(FIXED_INCLUDE) with such
# backslashes removed, searches the copy first and defines
# SUNXGL_WARNING_DISABLE, as WinQuake/Makefile.XGL does. Off by default; the
# system's headers are not changed.
XGL_FIXED_HEADERS ?=
FIXED_INCLUDE = build/include
XGL_FIXED_CPPFLAGS = $(if $(filter 1,$(XGL_FIXED_HEADERS)),-DSUNXGL_WARNING_DISABLE -I$(FIXED_INCLUDE))
XGL_CPPFLAGS = $(XGL_FIXED_CPPFLAGS) -I$(OPENWINHOME)/include
XGL_LDFLAGS = -L$(XGLHOME)/lib -L$(OPENWINHOME)/lib
XGL_LIBS ?= -lxgl -lX11 -lXext -ldga -ldl -lm

ifeq ($(shell uname -s),SunOS)
XGL_RPATH ?= -R$(XGLHOME)/lib:$(OPENWINHOME)/lib
else
XGL_RPATH ?=
endif

# Each source is compiled to an object of its own, and only when it or
# xglbench.h has changed: after a change to one file, "make" compiles that
# file and links. The version is in version.c for the same reason.
# "make clean" is needed only when a setting given to make is changed
# (XGL_FIXED_HEADERS, XB_FBIO, XB_THREADS, CFLAGS and the like), but not
# for XB_NO_DEMO, which build/no-demo remembers.
COMMON = xglbench.c demo.c scene.c lighting.c timer.c watchdog.c \
         logo.c sound.c version.c
NATIVE_OBJS = build/xglbench.o build/demo.o build/scene.o \
              build/lighting.o build/timer.o build/watchdog.o \
              $(PICTURE_OBJS) build/version.o build/xgl.o

.PHONY: all native demo sdk-check check solaris-names-check syntax-check native-contract-check clean FORCE
all: native
native: sdk-check
	$(MAKE) xglbench
# cgsixdemo is xglbench's opening image alone, in motion: what "xglbench
# -demo" shows, as a program of its own.
demo: sdk-check
	$(MAKE) cgsixdemo

sdk-check:
	@test -f "$(OPENWINHOME)/include/xgl/xgl.h" || { \
	    echo "Missing XGL header $(OPENWINHOME)/include/xgl/xgl.h; set OPENWINHOME to the OpenWindows installation." >&2; \
	    echo "Use 'make check' for portable tests." >&2; \
	    exit 1; }
	@if test "$(XGL_FIXED_HEADERS)" != 1 && \
	    grep SUNXGL_WARNING_DISABLE "$(OPENWINHOME)/include/xgl/xgl.h" >/dev/null 2>&1; then \
	    echo "This xgl.h needs XGL_FIXED_HEADERS=1 to build with GCC; see README.md." >&2; exit 1; fi
	@test -f "$(OPENWINHOME)/include/X11/Xlib.h" || { \
	    echo "X11 header missing: $(OPENWINHOME)/include/X11/Xlib.h" >&2; \
	    echo "Set OPENWINHOME to the OpenWindows development installation." >&2; \
	    exit 1; }

ifeq ($(XGL_FIXED_HEADERS),1)
$(FIXED_INCLUDE)/xgl/xgl.h: $(OPENWINHOME)/include/xgl/xgl.h Makefile
	@mkdir -p $(FIXED_INCLUDE)/xgl
	cd $(OPENWINHOME)/include/xgl && for f in *.h; do \
	    sed 's/\\[ ][ ]*$$//' "$$f" > "$(abspath $(FIXED_INCLUDE))/xgl/$$f" || exit 1; done

$(NATIVE_OBJS): | $(FIXED_INCLUDE)/xgl/xgl.h
endif

# build/no-demo holds the XB_NO_DEMO the objects were compiled with, and is
# written only when it changes, which compiles them again.
build/no-demo: FORCE
	@mkdir -p build
	@echo "$(XB_NO_DEMO)" | cmp -s - $@ || echo "$(XB_NO_DEMO)" > $@
$(NATIVE_OBJS) build/cgsixdemo.o: build/no-demo

build/%.o: %.c xglbench.h
	@mkdir -p build
	$(CC) $(CPPFLAGS) $(API_CPPFLAGS) $(XGL_CPPFLAGS) $(CFLAGS) $(LANGFLAGS) $(WARNFLAGS) -c $< -o $@

xglbench: $(NATIVE_OBJS)
	$(CC) $(LDFLAGS) $(XGL_LDFLAGS) $(XGL_RPATH) -o $@ $(NATIVE_OBJS) $(XGL_LIBS) $(THREAD_LIBS)

# demo.c is the opening image and -demo; with XB_DEMO it has a
# main of its own, and cgsixdemo is linked without the benchmark's driver,
# xglbench.c, which is about a third of xglbench's code.
DEMO_OBJS = $(filter-out build/xglbench.o build/demo.o,$(NATIVE_OBJS))
build/cgsixdemo.o: demo.c xglbench.h
	@mkdir -p build
	$(CC) $(CPPFLAGS) $(API_CPPFLAGS) -DXB_DEMO $(CFLAGS) $(LANGFLAGS) $(WARNFLAGS) -c demo.c -o $@

cgsixdemo: build/cgsixdemo.o $(DEMO_OBJS)
	$(CC) $(LDFLAGS) $(XGL_LDFLAGS) $(XGL_RPATH) -o $@ build/cgsixdemo.o \
	    $(DEMO_OBJS) $(XGL_LIBS) $(THREAD_LIBS)

# The test includes the picture's source, to set how its motion starts.
build/test_logo: tests/test_logo.c logo.c xglbench.h
	@mkdir -p build
	$(CC) $(CPPFLAGS) $(API_CPPFLAGS) -I. $(CFLAGS) $(LANGFLAGS) $(WARNFLAGS) \
	    -o $@ tests/test_logo.c -lm

# As test_logo: the sound's source is included, to strike one thing alone.
build/test_sound: tests/test_sound.c sound.c xglbench.h
	@mkdir -p build
	$(CC) $(CPPFLAGS) $(API_CPPFLAGS) -D_DEFAULT_SOURCE -I. $(CFLAGS) $(LANGFLAGS) $(WARNFLAGS) \
	    -o $@ tests/test_sound.c -lm

build/test_scene: tests/test_scene.c scene.c xglbench.h
	@mkdir -p build
	$(CC) $(CPPFLAGS) $(API_CPPFLAGS) -I. $(CFLAGS) $(LANGFLAGS) $(WARNFLAGS) \
	    -o $@ tests/test_scene.c scene.c -lm

build/test_timer: tests/test_timer.c timer.c xglbench.h
	@mkdir -p build
	$(CC) $(CPPFLAGS) $(API_CPPFLAGS) -I. $(CFLAGS) $(LANGFLAGS) $(WARNFLAGS) \
	    -o $@ tests/test_timer.c timer.c -lm

build/test_lighting: tests/test_lighting.c lighting.c scene.c xglbench.h
	@mkdir -p build
	$(CC) $(CPPFLAGS) $(API_CPPFLAGS) -I. $(CFLAGS) $(LANGFLAGS) $(WARNFLAGS) \
	    -o $@ tests/test_lighting.c lighting.c scene.c -lm

build/test_watchdog: tests/test_watchdog.c watchdog.c xglbench.h
	@mkdir -p build
	$(CC) $(CPPFLAGS) $(API_CPPFLAGS) -I. $(CFLAGS) $(LANGFLAGS) $(WARNFLAGS) \
	    -o $@ tests/test_watchdog.c watchdog.c

# This executable tests scheduling and reports, not graphics performance.
build/xglbench-test: $(COMMON) tests/test_backend.c xglbench.h
	@mkdir -p build
	$(CC) $(CPPFLAGS) $(API_CPPFLAGS) -I. $(CFLAGS) $(LANGFLAGS) $(WARNFLAGS) \
	    -o $@ $(COMMON) tests/test_backend.c -lm

# A simulated clock exercises minute-scale profiles without long test waits.
build/xglbench-profile-test: $(COMMON) tests/test_backend.c tests/test_profile_clock.c xglbench.h
	@mkdir -p build
	$(CC) $(CPPFLAGS) $(API_CPPFLAGS) -DXB_PROFILE_TEST_CLOCK -I. $(CFLAGS) $(LANGFLAGS) $(WARNFLAGS) \
	    -o $@ $(filter-out timer.c,$(COMMON)) tests/test_backend.c tests/test_profile_clock.c -lm

# xglbench built as XB_NO_DEMO=1 builds it, with the test double and the
# simulated clock.
build/xglbench-nodemo-test: $(COMMON) tests/test_backend.c tests/test_profile_clock.c xglbench.h
	@mkdir -p build
	$(CC) $(CPPFLAGS) $(API_CPPFLAGS) -DXB_NO_DEMO -DXB_PROFILE_TEST_CLOCK -I. $(CFLAGS) $(LANGFLAGS) $(WARNFLAGS) \
	    -o $@ $(filter-out timer.c logo.c sound.c,$(COMMON)) tests/test_backend.c tests/test_profile_clock.c -lm

# cgsixdemo with the test double and the simulated clock.
build/cgsixdemo-test: $(COMMON) tests/test_backend.c tests/test_profile_clock.c xglbench.h
	@mkdir -p build
	$(CC) $(CPPFLAGS) $(API_CPPFLAGS) -DXB_DEMO -DXB_PROFILE_TEST_CLOCK -I. $(CFLAGS) $(LANGFLAGS) $(WARNFLAGS) \
	    -o $@ $(filter-out xglbench.c timer.c,$(COMMON)) tests/test_backend.c tests/test_profile_clock.c -lm

# Solaris compilers define sun and sparc as 1 before the first line, so a
# variable or a member of either name compiles on a development host and
# fails there. Compile every source once with both defined.
solaris-names-check:
	$(CC) $(CPPFLAGS) $(API_CPPFLAGS) -Dsun=1 -Dsparc=1 -I. -fsyntax-only $(COMMON) tests/test_backend.c
	$(CC) $(CPPFLAGS) $(API_CPPFLAGS) -Dsun=1 -Dsparc=1 -DXB_DEMO -I. -fsyntax-only demo.c
	$(CC) $(CPPFLAGS) $(API_CPPFLAGS) -Dsun=1 -Dsparc=1 -Itests/api_contract -I. -fsyntax-only xgl.c
	$(CC) $(CPPFLAGS) $(API_CPPFLAGS) -Dsun=1 -Dsparc=1 -DXB_NO_DEMO -I. -fsyntax-only xglbench.c demo.c

check: solaris-names-check \
       build/test_scene build/test_timer build/test_lighting build/test_watchdog build/test_logo \
       build/test_sound build/xglbench-test build/xglbench-profile-test build/cgsixdemo-test \
       build/xglbench-nodemo-test
	./build/test_scene
	./build/test_timer
	./build/test_lighting
	./build/test_watchdog
	./build/test_logo
	./build/test_sound
	sh tests/test_cli.sh ./build/xglbench-test
	sh tests/test_profiles.sh ./build/xglbench-profile-test
	sh tests/test_logo.sh ./build/xglbench-profile-test ./build/cgsixdemo-test
	sh tests/test_nodemo.sh ./build/xglbench-nodemo-test

# Modern development host only. The contract headers are NOT the Sun SDK.
syntax-check:
	$(CC) $(CPPFLAGS) $(API_CPPFLAGS) $(LANGFLAGS) -pedantic -Wall -W -Werror \
	    -Itests/api_contract -I. -fsyntax-only xgl.c
	$(CC) $(CPPFLAGS) $(API_CPPFLAGS) -DXB_THREADS -D_REENTRANT $(LANGFLAGS) -pedantic -Wall -W -Werror \
	    -Itests/api_contract -I. -fsyntax-only xgl.c
	$(CC) $(CPPFLAGS) $(API_CPPFLAGS) -DXB_TEST_AUDIOIO $(LANGFLAGS) -pedantic -Wall -W -Werror \
	    -Itests/api_contract -I. -fsyntax-only sound.c
	$(CC) $(CPPFLAGS) $(API_CPPFLAGS) -DXB_NO_DEMO $(LANGFLAGS) -pedantic -Wall -W -Werror \
	    -Itests/api_contract -I. -fsyntax-only xgl.c

# Modern host with a GNU-compatible linker only; links mock XGL functions.
# Keep this separate from portable checks and the native Solaris build.
build/test_native_%: tests/test_native_%.c xgl.c xglbench.h \
                     $(wildcard tests/api_contract/X11/*.h) tests/api_contract/xgl/xgl.h
	@mkdir -p build
	$(CC) $(CPPFLAGS) $(API_CPPFLAGS) -Itests/api_contract -I. \
	    $(CFLAGS) $(LANGFLAGS) $(WARNFLAGS) -ffunction-sections -fdata-sections \
	    $(LDFLAGS) -o $@ $< -Wl,--gc-sections -lm

# The threaded switch probe, run against mock XGL calls with host threads.
build/test_native_thread: tests/test_native_thread.c xgl.c xglbench.h \
                          $(wildcard tests/api_contract/X11/*.h) tests/api_contract/xgl/xgl.h
	@mkdir -p build
	$(CC) $(CPPFLAGS) $(API_CPPFLAGS) -DXB_THREADS -D_REENTRANT -Itests/api_contract -I. \
	    $(CFLAGS) $(LANGFLAGS) $(WARNFLAGS) -ffunction-sections -fdata-sections \
	    $(LDFLAGS) -o $@ $< -Wl,--gc-sections -lm -lpthread

build/test_native_logo: logo.c
# The Solaris side of the sound, against a mock /dev/audio.
build/test_native_sound: sound.c tests/api_contract/sys/audioio.h

native-contract-check: build/test_native_raster build/test_native_render build/test_native_ui build/test_native_mesh \
                       build/test_native_window build/test_native_thread build/test_native_logo \
                       build/test_native_sound build/test_native_edges
	./build/test_native_raster
	./build/test_native_render
	./build/test_native_ui
	./build/test_native_mesh
	./build/test_native_edges
	./build/test_native_window
	./build/test_native_thread
	./build/test_native_logo
	./build/test_native_sound

clean:
	rm -rf build xglbench cgsixdemo
