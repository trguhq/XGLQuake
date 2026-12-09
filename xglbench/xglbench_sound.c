/* What the opening picture sounds like in motion: cgsixdemo's sound.
 * GPL-2.0-or-later; see COPYING.
 *
 * Two things that meet in the picture are both struck, and each rings as
 * what it is made of: the solids are glass, the logo is metal and the walls
 * are wood. A struck thing is one FM voice: a sine wave, the carrier, whose
 * phase is pushed back and forth by a second sine wave, the modulator
 * (Chowning, 1973). How far it is pushed is how bright the sound is, and it
 * falls away faster than the sound does, as the clatter of a knock dies
 * before its ring. The room then answers with its own echo.
 *
 * The processor this is for runs at 40 or 60 MHz, the picture wants all of
 * it, and its compiler may call a subroutine for every multiplication. So
 * the loops below do not multiply or divide. A sine wave is kept as how many
 * 256ths of a halving it is below full, loudness is counted the same way, and
 * so making a wave quieter is an addition; one table turns the sum back
 * into a sample. A sound that dies away evenly is then one more addition
 * for each sample. This is how Yamaha's FM chips did it. The echo's losses
 * are shifts.
 *
 * The sound goes to Solaris's /dev/audio as XGLQuake's does: 16-bit linear
 * at 11025 Hz, stereo or else mono, written without waiting.
 */
#include "xglbench.h"
#include <errno.h>
#include <fcntl.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#if defined(__sun) || defined(XB_TEST_AUDIOIO)
#include <sys/types.h>
#include <sys/ioctl.h>
#include <sys/audioio.h>
#endif

#define SOUND_PI 3.14159265358979323846
#define SOUND_VOICES 8
#define SOUND_BLOCK 256                  /* frames worked out at once */
#define SOUND_OCTAVE 256                 /* loudness: 256ths of a halving */
#define SOUND_SILENT (11 * SOUND_OCTAVE) /* a voice this far down is over */
#define SOUND_FADE (9.966 * SOUND_OCTAVE) /* 60 dB, a sound's dying away */
#define SOUND_DEEP 25.13                 /* radians a full modulator pushes */
#define SOUND_ECHO 1024                  /* the longest echo, in frames */
/* The room is 2 across its shorter way and 2 deep. Taken as 2.8 m, sound
 * goes from a wall to the one it faces and back in this many frames for
 * each 1 of the room; and its echo dies away in this many seconds. */
#define SOUND_REACH (2 * 1.4 / 343 * XB_SOUND_RATE)
#define SOUND_RING .6

typedef struct {
    unsigned int carrier, carrier_step, modulator, modulator_step;   /* 2^32 is one turn */
    unsigned int fade, fade_step;    /* how far below full, in 65536ths of a 256th */
    unsigned int dull, dull_step;    /* the same for the modulator */
    int left, right;                 /* how far below that on each side */
    int live, last;                  /* sounding, and for how many frames more */
} sound_voice;

/* What each thing sounds like struck: its note in Hz; the modulator's as so
 * many times that; how far the carrier is pushed, in radians, by an ordinary
 * knock, and the seconds that takes to die away; the seconds the note takes
 * to; and how many halvings below full it starts.
 *
 * Glass: the modulator at 3.25 gives partials at 2.25 and 4.25 times the
 * note, which is near enough where a wine glass has them. A knock is bright
 * with them and they die away a little before the note does, which is left
 * clear. The four notes are of one chord, so that any two agree. Metal: 1
 * to 1.4 is the bell of Chowning's paper, partials at no whole multiples,
 * and it keeps them while it rings. Wood: his drum, 80 to 55, all knock and
 * little note. */
static const float sound_patch[6][6] = {
    { 880.0f, 3.25f,  3.0f,  .55f,  .70f, 2.0f},    /* the cube */
    { 659.3f, 3.25f,  3.0f, 1.10f, 1.50f, 2.0f},    /* the bowl rings longest */
    {1108.7f, 3.25f,  2.4f,  .75f, 1.00f, 2.2f},    /* the rod */
    {1318.5f, 3.25f,  2.0f,  .40f,  .55f, 2.3f},    /* the four-cornered solid */
    { 329.6f, 1.40f,  4.0f, 1.80f, 2.40f, 2.3f},    /* the logo */
    { 220.0f, .6875f, 6.0f,  .04f,  .14f, 1.9f}     /* a wall */
};

static unsigned short sound_sine[512];   /* half a wave: how far below full */
static unsigned short sound_power[256];  /* a sample that far below 32767 */
static int sound_ready;
static sound_voice sound_voices[SOUND_VOICES];
static unsigned int sound_clock;         /* frames worked out so far */
static unsigned int sound_met[6][6], sound_chance = 1;
/* The echo: four delays that feed themselves, each a way round the room,
 * and before them two short ones that smear a knock into a rustle. */
static int sound_echo[4][SOUND_ECHO], sound_echo_long[4], sound_echo_at[4];
static int sound_echo_dull[4], sound_echo_keep[4][2];
static int sound_smear[2][64], sound_smear_at[2], sound_tail;
static const int sound_smear_long[2] = {61, 23};

/* A sample `a` below full. a is never less than nothing, and never as much
 * as 32 halvings: a wave's least, a voice's last, a block's dying away and
 * the far side's share come to under 31. */
#define SOUND_SAMPLE(a) (sound_power[(a) & 255] >> ((a) >> 8))

static void sound_tables(void)
{
    int i;
    if (sound_ready) return;
    for (i = 0; i < 512; ++i)
        sound_sine[i] = (unsigned short)(-log(sin((i + .5) * SOUND_PI / 512)) / log(2.0) *
                                         SOUND_OCTAVE + .5);
    for (i = 0; i < 256; ++i)
        sound_power[i] = (unsigned short)(32767 * pow(2.0, -i / 256.0) + .5);
    sound_ready = 1;
}

/* One voice for `frames`, added to both sides. Nothing here multiplies. */
static void sound_ring(sound_voice *v, int *left, int *right, int frames)
{
    unsigned int carrier = v->carrier, modulator = v->modulator;
    unsigned int fade = v->fade, dull = v->dull;
    const unsigned int carrier_step = v->carrier_step, modulator_step = v->modulator_step;
    const unsigned int fade_step = v->fade_step, dull_step = v->dull_step;
    const int on_left = v->left, on_right = v->right;
    int i, turn, a, push, on_one, on_other;
    if (frames > v->last) frames = v->last;
    for (i = 0; i < frames; ++i) {
        /* The modulator: ten bits of its turn, the top one its sign. */
        modulator += modulator_step;
        turn = (int)(modulator >> 22);
        a = sound_sine[turn & 511] + (int)(dull >> 16);
        push = SOUND_SAMPLE(a) >> 3;
        if (turn & 512) push = -push;
        /* The carrier, pushed by it: 1024 is a whole turn. */
        carrier += carrier_step;
        turn = (int)(carrier >> 22) + push;
        a = sound_sine[turn & 511] + (int)(fade >> 16);
        on_one = SOUND_SAMPLE(a + on_left);
        on_other = SOUND_SAMPLE(a + on_right);
        if (turn & 512) { on_one = -on_one; on_other = -on_other; }
        left[i] += on_one;
        right[i] += on_other;
        fade += fade_step;
        if (dull < (unsigned int)SOUND_SILENT << 16) dull += dull_step;
    }
    v->carrier = carrier; v->modulator = modulator;
    v->fade = fade; v->dull = dull;
    v->last -= frames;
    if (v->last <= 0) v->live = 0;
}

/* The room's answer, added to both sides. A delay gives back what it was
 * given one way round the room ago, duller and fainter, which a shift each
 * does; two of the four are heard on each side. Each delay is gone through
 * for the whole block in a loop of its own, which keeps all a loop needs
 * where the processor has it to hand. */
static void sound_echoes(int *left, int *right, int frames)
{
    static int in[SOUND_BLOCK];
    int *line, *wet;
    int i, j, x, was, at, length, dull, first, second;
    for (i = 0; i < frames; ++i) in[i] = (left[i] + right[i]) >> 2;
    for (j = 0; j < 2; ++j) {
        line = sound_smear[j]; at = sound_smear_at[j]; length = sound_smear_long[j];
        for (i = 0; i < frames; ++i) {
            was = line[at];
            x = in[i] + (was >> 1);
            line[at] = x;
            in[i] = was - (x >> 1);
            if (++at == length) at = 0;
        }
        sound_smear_at[j] = at;
    }
    for (j = 0; j < 4; ++j) {
        line = sound_echo[j]; at = sound_echo_at[j]; length = sound_echo_long[j];
        dull = sound_echo_dull[j];
        first = sound_echo_keep[j][0]; second = sound_echo_keep[j][1];
        wet = j & 1 ? right : left;
        for (i = 0; i < frames; ++i) {
            was = line[at];
            dull += (was - dull) >> 1;
            line[at] = in[i] + dull - (dull >> first) - (dull >> second);
            if (++at == length) at = 0;
            wet[i] += was >> 1;
        }
        sound_echo_at[j] = at; sound_echo_dull[j] = dull;
    }
}

void xb_sound_room(int width, int height)
{
    double way[4], keep, fit, best;
    int i, first, second;
    if (width < 1 || height < 1) return;
    /* Across, up and down, front to back, and cornerwise: the same room
     * each time would be one echo, so no two ways are quite as its walls
     * measure. A wider window is a wider room and a longer echo across. */
    way[0] = width > height ? 2.0 * width / height : 2;
    way[1] = (height > width ? 2.0 * height / width : 2) * .84;
    way[2] = 2 * 1.21;
    way[3] = sqrt(way[0] * way[0] + way[1] * way[1] / (.84 * .84));
    for (i = 0; i < 4; ++i) {
        sound_echo_long[i] = (int)(way[i] * SOUND_REACH) | 1;
        if (sound_echo_long[i] > SOUND_ECHO - 1) sound_echo_long[i] = SOUND_ECHO - 1;
        /* What is kept each time round, so that the echo is gone in
         * SOUND_RING seconds, as near as 1 less two shifts comes to it. */
        keep = pow(10.0, -3.0 * sound_echo_long[i] / (XB_SOUND_RATE * SOUND_RING));
        best = 2;
        for (first = 1; first < 9; ++first)
            for (second = first; second < 16; ++second) {
                fit = fabs(1 - pow(.5, first) - pow(.5, second) - keep);
                if (fit < best) {
                    best = fit;
                    sound_echo_keep[i][0] = first; sound_echo_keep[i][1] = second;
                }
            }
    }
    memset(sound_echo, 0, sizeof(sound_echo));
    memset(sound_smear, 0, sizeof(sound_smear));
    memset(sound_echo_at, 0, sizeof(sound_echo_at));
    memset(sound_echo_dull, 0, sizeof(sound_echo_dull));
    memset(sound_smear_at, 0, sizeof(sound_smear_at));
    sound_tail = 0;
}

void xb_sound_mix(short *out, int frames)
{
    static int left[SOUND_BLOCK], right[SOUND_BLOCK];
    int i, count, live;
    sound_tables();
    while (frames > 0) {
        count = frames < SOUND_BLOCK ? frames : SOUND_BLOCK;
        live = 0;
        for (i = 0; i < SOUND_VOICES; ++i) live |= sound_voices[i].live;
        if (!live && sound_tail <= 0) {
            /* Most of the time nothing is ringing, and silence is cheap. */
            memset(out, 0, (size_t)count * 2 * sizeof(*out));
        } else {
            memset(left, 0, (size_t)count * sizeof(*left));
            memset(right, 0, (size_t)count * sizeof(*right));
            for (i = 0; i < SOUND_VOICES; ++i)
                if (sound_voices[i].live) sound_ring(&sound_voices[i], left, right, count);
            /* The room goes on answering for a while after the last note,
             * and is then emptied, so that nothing is left in it to answer
             * the next one. */
            if (live) sound_tail = (int)(XB_SOUND_RATE * SOUND_RING);
            sound_echoes(left, right, count);
            sound_tail -= count;
            if (sound_tail <= 0) {
                memset(sound_echo, 0, sizeof(sound_echo));
                memset(sound_smear, 0, sizeof(sound_smear));
                memset(sound_echo_dull, 0, sizeof(sound_echo_dull));
            }
            for (i = 0; i < count; ++i) {
                out[2 * i] = (short)(left[i] > 32767 ? 32767 : left[i] < -32767 ? -32767 : left[i]);
                out[2 * i + 1] = (short)(right[i] > 32767 ? 32767 : right[i] < -32767 ? -32767 : right[i]);
            }
        }
        sound_clock += (unsigned int)count;
        out += 2 * count;
        frames -= count;
    }
}

/* Strike one thing: `hard` is 1 for an ordinary knock. */
static void sound_strike(int what, double hard, double side)
{
    const float *patch = sound_patch[what];
    sound_voice *v, *quiet;
    double note, level, deep, angle;
    int i;
    /* A voice that is free, or the one that has died away furthest. */
    quiet = &sound_voices[0];
    for (i = 0; i < SOUND_VOICES; ++i) {
        v = &sound_voices[i];
        if (!v->live) { quiet = v; break; }
        if (v->fade > quiet->fade) quiet = v;
    }
    v = quiet;
    note = patch[0];
    if (what == XB_LOGO_WALL) {
        /* No two places on a wall sound quite alike. */
        sound_chance = sound_chance * 1103515245u + 12345u;
        note *= .92 + ((sound_chance >> 16) & 255) / 1600.0;
    }
    if (hard > 2.5) hard = 2.5;
    /* How loud a knock is goes by how fast the two met: twice the speed is
     * twice as loud, and half is half. The hardest is as loud as it ever
     * was. A harder knock is a brighter one too. */
    level = (patch[5] + .4 - log(hard) / log(2.0)) * SOUND_OCTAVE;
    if (level < 0) level = 0;
    deep = patch[2] * sqrt(hard);
    if (deep > SOUND_DEEP) deep = SOUND_DEEP;
    v->carrier = v->modulator = 0;
    v->carrier_step = (unsigned int)(note / XB_SOUND_RATE * 4294967296.0);
    v->modulator_step = (unsigned int)(note * patch[1] / XB_SOUND_RATE * 4294967296.0);
    v->fade = (unsigned int)level << 16;
    v->fade_step = (unsigned int)(SOUND_FADE * 65536 / (patch[4] * XB_SOUND_RATE));
    v->last = (int)((SOUND_SILENT * 65536.0 - v->fade) / v->fade_step) + 1;
    v->dull = (unsigned int)(log(SOUND_DEEP / deep) / log(2.0) * SOUND_OCTAVE) << 16;
    v->dull_step = (unsigned int)(SOUND_FADE * 65536 / (patch[3] * XB_SOUND_RATE));
    /* From side to side at the same loudness: half of it each in the middle. */
    if (side < -1) side = -1;
    if (side > 1) side = 1;
    angle = (side + 1) * SOUND_PI / 4;
    v->left = (int)(-log(cos(angle) + .002) / log(2.0) * SOUND_OCTAVE);
    v->right = (int)(-log(sin(angle) + .002) / log(2.0) * SOUND_OCTAVE);
    v->live = 1;
}

void xb_sound_hit(int a, int b, double speed, double side)
{
    double hard;
    if (a < 0 || a > XB_LOGO_WALL || b < 0 || b > XB_LOGO_WALL || !(speed > 0)) return;
    sound_tables();
    /* The same two meeting again within a sixteenth of a second is the same
     * meeting; and a touch is too soft to hear. An ordinary knock is a solid
     * at its slow pace. The logo is heavy: it knocks harder than it moves. */
    if (sound_met[a][b] && sound_clock - sound_met[a][b] < XB_SOUND_RATE / 16) return;
    hard = speed / .10;
    if (a == XB_LOGO_SIGN && b == XB_LOGO_WALL) hard *= 3;
    if (hard < .2) return;
    sound_met[a][b] = sound_clock ? sound_clock : 1;
    sound_strike(a, hard, side);
    sound_strike(b, hard, side);
}

/* ---- the device ---------------------------------------------------------- */

static int sound_fd = -1, sound_channels;
static unsigned int sound_written;       /* frames handed over, or waiting to be */
static unsigned char sound_waiting[SOUND_BLOCK * 2 * sizeof(short)];
static int sound_waiting_at, sound_waiting_left;
static double sound_opened, sound_last, sound_slow;

static void sound_stop(const char *doing)
{
    if (doing) fprintf(stderr, "Sound stopped: %s: %s\n", doing, strerror(errno));
    if (sound_fd >= 0) close(sound_fd);
    sound_fd = -1;
}

#if defined(__sun) || defined(XB_TEST_AUDIOIO)
/* As XGLQuake opens it: without waiting for a device another program has,
 * 16-bit linear at 11025 Hz, in stereo or, where the device has one side,
 * mono. AUDIODEV names another device, as it does for Solaris's own tools. */
static int sound_device(void)
{
    audio_info_t info;
    const char *name;
    name = getenv("AUDIODEV");
    if (!name || !*name) name = "/dev/audio";
    sound_fd = open(name, O_WRONLY | O_NDELAY);
    if (sound_fd < 0) {
        fprintf(stderr, "No sound: %s: %s\n", name, strerror(errno));
        return 0;
    }
    if (fcntl(sound_fd, F_SETFL, O_NONBLOCK) < 0) { sound_stop("nonblocking setup"); return 0; }
    for (sound_channels = 2; sound_channels; --sound_channels) {
        AUDIO_INITINFO(&info);
        info.play.encoding = AUDIO_ENCODING_LINEAR;
        info.play.sample_rate = XB_SOUND_RATE;
        info.play.channels = (unsigned int)sound_channels;
        info.play.precision = 16;
        if (ioctl(sound_fd, AUDIO_SETINFO, &info) >= 0) return 1;
    }
    sound_stop("16-bit linear sound at 11025 Hz");
    return 0;
}

/* Frames the device has played, by its own count. */
static unsigned int sound_played(double now)
{
    audio_info_t info;
    (void)now;
    if (ioctl(sound_fd, AUDIO_GETINFO, &info) < 0) { sound_stop("AUDIO_GETINFO"); return 0; }
    return (unsigned int)info.play.samples;
}
#else
/* A development host has no /dev/audio and makes no sound. Its tests name a
 * file in XB_TEST_SOUND and get there what a device would have been sent,
 * taken at the rate a device plays. */
static int sound_device(void)
{
    const char *name;
    name = getenv("XB_TEST_SOUND");
    if (!name || !*name) return 0;
    sound_fd = open(name, O_WRONLY | O_CREAT | O_TRUNC, 0666);
    sound_channels = 2;
    return sound_fd >= 0;
}

static unsigned int sound_played(double now)
{
    return now > sound_opened ? (unsigned int)((now - sound_opened) * XB_SOUND_RATE) : 0;
}
#endif

int xb_sound_open(int width, int height)
{
    sound_tables();
    memset(sound_voices, 0, sizeof(sound_voices));
    memset(sound_met, 0, sizeof(sound_met));
    sound_chance = 1;
    xb_sound_room(width, height);
    sound_written = 0;
    sound_waiting_at = sound_waiting_left = 0;
    sound_slow = 0;
    sound_opened = sound_last = -1;
    return sound_device();
}

void xb_sound_close(void)
{
    sound_stop(NULL);
}

void xb_sound_run(double now)
{
    short block[SOUND_BLOCK * 2];
    unsigned int played;
    int ahead, queued, frames, wrote, tries, i;
    if (sound_fd < 0) return;
    if (sound_opened < 0) sound_opened = now;
    /* The device is kept far enough ahead to last until the next call: twice
     * the longest wait there has lately been between two. A slow picture is
     * heard late; a fast one nearly at once. */
    if (sound_last >= 0 && now - sound_last > sound_slow) sound_slow = now - sound_last;
    else sound_slow *= .98;
    sound_last = now;
    ahead = (int)((2 * sound_slow + .03) * XB_SOUND_RATE);
    if (ahead < XB_SOUND_RATE / 20) ahead = XB_SOUND_RATE / 20;
    if (ahead > XB_SOUND_RATE / 2) ahead = XB_SOUND_RATE / 2;
    played = sound_played(now);
    if (sound_fd < 0) return;
    for (tries = 0;;) {
        /* What the device would not take last time goes first, from the
         * byte it stopped at: a frame is never split or lost. */
        while (sound_waiting_left) {
            wrote = (int)write(sound_fd, sound_waiting + sound_waiting_at, (size_t)sound_waiting_left);
            if (wrote < 0 && errno == EINTR && ++tries < 8) continue;
            if (wrote < 0 && errno != EAGAIN && errno != EWOULDBLOCK && errno != EINTR) sound_stop("write");
            if (wrote <= 0) return;
            sound_waiting_at += wrote;
            sound_waiting_left -= wrote;
        }
        /* A device that ran dry has played all it was given. */
        queued = (int)(sound_written - played);
        if (queued < 0) queued = 0;
        if (queued >= ahead) return;
        frames = ahead - queued < SOUND_BLOCK ? ahead - queued : SOUND_BLOCK;
        xb_sound_mix(block, frames);
        if (sound_channels == 1)
            for (i = 0; i < frames; ++i) block[i] = (short)((block[2 * i] + block[2 * i + 1]) / 2);
        sound_waiting_at = 0;
        sound_waiting_left = frames * sound_channels * (int)sizeof(short);
        memcpy(sound_waiting, block, (size_t)sound_waiting_left);
        sound_written += (unsigned int)frames;
    }
}
