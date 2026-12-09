/* The Solaris side of the demo's sound, against a mock /dev/audio: how the
 * device is opened and set, as XGLQuake does it, and that what it is given
 * is whole, in order and a little ahead of what it has played, whatever it
 * takes at a time. A development host only; NOT a test of Solaris's audio.
 * GPL-2.0-or-later; see COPYING. */
#include "xglbench.h"
#include <assert.h>
#include <errno.h>
#include <fcntl.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/types.h>
#include <sys/ioctl.h>
#include <sys/audioio.h>

#define DEVICE_MOST (4 * XB_SOUND_RATE * 4)
static char device_name[64];
static int device_flags, device_status, device_open, device_closed, device_sets;
static int device_busy, device_mono, device_deaf, device_broken, device_interrupted;
static int device_takes[8], device_take_count, device_take_at;
static audio_info_t device_asked;
static unsigned char device_got[DEVICE_MOST];
static int device_bytes, device_frame;
static double device_began, device_now;

static int mock_open(const char *name, int flags)
{
    device_name[0] = '\0';
    strncat(device_name, name, sizeof(device_name) - 1);
    device_flags = flags;
    if (device_busy) { errno = EBUSY; return -1; }
    device_open = 1; device_closed = 0; device_sets = 0; device_bytes = 0;
    return 7;
}

static int mock_fcntl(int fd, int what, int value)
{
    assert(fd == 7 && what == F_SETFL);
    device_status = value;
    return 0;
}

static int mock_close(int fd)
{
    assert(fd == 7 && device_open);
    device_open = 0; device_closed = 1;
    return 0;
}

static int mock_ioctl(int fd, unsigned long what, audio_info_t *info)
{
    assert(fd == 7 && device_open);
    if (what == AUDIO_SETINFO) {
        ++device_sets;
        device_asked = *info;
        if (device_deaf || (device_mono && info->play.channels != 1)) { errno = EINVAL; return -1; }
        device_frame = (int)info->play.channels * 2;
        return 0;
    }
    assert(what == AUDIO_GETINFO);
    if (device_broken) { errno = EIO; return -1; }
    /* It has played what time allows of what it was given. */
    info->play.samples = (unsigned int)((device_now - device_began) * XB_SOUND_RATE);
    if (info->play.samples > (unsigned int)(device_bytes / device_frame))
        info->play.samples = (unsigned int)(device_bytes / device_frame);
    return 0;
}

static long mock_write(int fd, const void *bytes, size_t count)
{
    int take;
    assert(fd == 7 && device_open && count > 0);
    if (device_interrupted > 0) { --device_interrupted; errno = EINTR; return -1; }
    take = device_take_count ? device_takes[device_take_at++ % device_take_count] : (int)count;
    if (take < 0) { errno = EIO; return -1; }
    if (!take) { errno = EAGAIN; return -1; }
    if ((size_t)take > count) take = (int)count;
    assert(device_bytes + take <= DEVICE_MOST);
    memcpy(device_got + device_bytes, bytes, (size_t)take);
    device_bytes += take;
    return take;
}

#define XB_TEST_AUDIOIO
#define open mock_open
#define fcntl mock_fcntl
#define close mock_close
#define ioctl mock_ioctl
#define write mock_write
#include "../xglbench_sound.c"

/* The logo struck, and a second of pictures, twenty a second. Returns the
 * frames the device was given. */
static int play(void)
{
    int i, ahead;
    device_began = device_now = 50;
    assert(xb_sound_open(512, 512));
    xb_sound_hit(XB_LOGO_SIGN, XB_LOGO_WALL, .05, 0);
    for (i = 0; i <= 20; ++i) {
        device_now = 50 + i / 20.0;
        xb_sound_run(device_now);
        if (!device_open) break;
        /* Never more than half a second ahead, the furthest it goes. */
        ahead = (int)sound_written - (int)((device_now - device_began) * XB_SOUND_RATE);
        assert(ahead <= XB_SOUND_RATE / 2 + SOUND_BLOCK);
    }
    return device_bytes / device_frame;
}

int main(void)
{
    static unsigned char whole[DEVICE_MOST];
    const short *stereo, *mono;
    int frames, some, i, ahead;

    /* Opened as the game opens it: for writing, without waiting for a
     * device another program has; 16-bit linear at 11025 Hz in stereo; and
     * nothing else about the device changed, its loudness least of all. */
    unsetenv("AUDIODEV");
    frames = play();
    assert(!strcmp(device_name, "/dev/audio"));
    assert((device_flags & O_ACCMODE) == O_WRONLY && (device_flags & O_NDELAY));
    assert(device_status == O_NONBLOCK);
    assert(device_sets == 1 && device_asked.play.encoding == AUDIO_ENCODING_LINEAR);
    assert(device_asked.play.sample_rate == XB_SOUND_RATE && device_asked.play.channels == 2);
    assert(device_asked.play.precision == 16);
    assert(device_asked.play.gain == ~0u && device_asked.play.port == ~0u && device_asked.record.sample_rate == ~0u);
    /* A second of sound and what is kept ahead: a twentieth of a second
     * between pictures is twice that and a little, ahead. */
    ahead = frames - XB_SOUND_RATE;
    assert(ahead >= XB_SOUND_RATE / 10 && ahead <= XB_SOUND_RATE / 5);
    assert(device_bytes % 4 == 0);
    memcpy(whole, device_got, (size_t)device_bytes);
    stereo = (const short *)whole;
    for (i = some = 0; i < XB_SOUND_RATE; ++i) some += stereo[2 * i] != 0;
    assert(some > XB_SOUND_RATE / 2);
    xb_sound_close();
    assert(device_closed);
    xb_sound_run(60);                            /* closed: nothing is asked of it */

    /* A device that takes a few bytes at a time, an odd number, or none, or
     * is interrupted, is given the same sound: no frame split or dropped. */
    device_takes[0] = 333; device_takes[1] = 0; device_takes[2] = 1; device_takes[3] = 4096;
    device_takes[4] = 2; device_takes[5] = 0; device_takes[6] = 1023; device_takes[7] = 5;
    device_take_count = 8; device_take_at = 0;
    device_interrupted = 3;
    some = play();
    assert(device_open && some > XB_SOUND_RATE / 3);
    assert(!memcmp(whole, device_got, (size_t)(some < frames ? some : frames) * 4));
    xb_sound_close();
    /* Interrupted without end, it is left for the next picture, not given up. */
    device_take_count = 0;
    device_interrupted = 1000;
    play();
    assert(device_open && device_bytes == 0);
    device_interrupted = 0;
    xb_sound_run(52);
    assert(device_bytes > 0);
    xb_sound_close();

    /* A device with one side is given the two as one. */
    device_mono = 1;
    some = play();
    assert(device_sets == 2 && device_asked.play.channels == 1 && device_frame == 2);
    assert(device_asked.play.precision == 16 && device_asked.play.sample_rate == XB_SOUND_RATE);
    mono = (const short *)device_got;
    for (i = 0; i < (some < frames ? some : frames); ++i)
        assert(mono[i] == (short)((stereo[2 * i] + stereo[2 * i + 1]) / 2));
    assert(some > XB_SOUND_RATE);
    xb_sound_close();
    device_mono = 0;

    /* AUDIODEV names another device, as it does for Solaris's own tools. */
    setenv("AUDIODEV", "/dev/sound/1", 1);
    play();
    assert(!strcmp(device_name, "/dev/sound/1"));
    xb_sound_close();
    unsetenv("AUDIODEV");

    /* No device, a device in use, or one with no 16-bit sound, is no sound
     * and no failure; one that fails later is closed and left alone. */
    device_busy = 1;
    assert(!xb_sound_open(512, 512));
    xb_sound_run(1);
    xb_sound_close();
    device_busy = 0;
    device_deaf = 1;
    assert(!xb_sound_open(512, 512) && device_sets == 2 && device_closed);
    device_deaf = 0;
    device_takes[0] = -1; device_take_count = 1;
    play();
    assert(device_closed && device_bytes == 0);
    xb_sound_run(70);
    device_take_count = 0;
    device_broken = 1;
    play();
    assert(device_closed && device_bytes == 0);
    device_broken = 0;

    printf("native sound contract tests passed\n");
    return 0;
}
