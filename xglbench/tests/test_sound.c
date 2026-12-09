/* The demo's sound, without a device: what is struck sounds, as what it is
 * made of, and dies away; the room answers and falls silent; nothing clips.
 * It cannot say what any of it sounds like to an ear.
 * GPL-2.0-or-later; see COPYING. */
#include "../xglbench_sound.c"
#include <assert.h>

#define SECOND XB_SOUND_RATE
static short heard[6 * SECOND * 2];

static void quiet(int width, int height)
{
    unsetenv("XB_TEST_SOUND");
    assert(!xb_sound_open(width, height));   /* this host has no device */
}

static long loudest(const short *s, int from, int to)
{
    long most = 0;
    int i;
    for (i = 2 * from; i < 2 * to; ++i) if (labs((long)s[i]) > most) most = labs((long)s[i]);
    return most;
}

/* One thing struck alone, in the middle: the frames it is heard for, and how
 * often its wave crosses nothing in its first tenth of a second. */
static int struck(int what, int *crossings, long *peak, unsigned int *note)
{
    int i, last;
    quiet(512, 512);
    sound_strike(what, 1, 0);
    *note = sound_voices[0].carrier_step;
    xb_sound_mix(heard, 6 * SECOND);
    *peak = loudest(heard, 0, 6 * SECOND);
    assert(*peak > 2000 && *peak < 20000);
    for (i = 1, *crossings = 0; i < SECOND / 10; ++i)
        if ((heard[2 * i] < 0) != (heard[2 * i - 2] < 0)) ++*crossings;
    for (i = last = 0; i < 6 * SECOND; ++i)
        if (labs((long)heard[2 * i]) * 30 > *peak) last = i;
    /* All of it is over, and the room emptied, well inside six seconds. */
    assert(loudest(heard, 5 * SECOND, 6 * SECOND) == 0);
    for (i = 0; i < SOUND_VOICES; ++i) assert(!sound_voices[i].live);
    return last;
}

int main(void)
{
    static short again[2 * SECOND * 2];
    int i, j, lasts[6], crossings[6], live, cross[4], lengths[4];
    long peak, soft, hard, left, right, first;
    unsigned int notes[6];
    char name[64];
    FILE *file;

    /* Before anything is struck there is silence. */
    quiet(512, 512);
    xb_sound_mix(heard, SECOND);
    assert(loudest(heard, 0, SECOND) == 0);
    assert(sound_power[0] == 32767 && sound_power[255] > 16384 && sound_power[255] < 16500);
    assert(sound_sine[255] < 2 && sound_sine[256] < 2 && sound_sine[0] > 8 * SOUND_OCTAVE);
    for (i = 1; i < 256; ++i) assert(sound_sine[i] <= sound_sine[i - 1] && sound_sine[511 - i] == sound_sine[i]);

    /* Glass is higher and brighter than metal, and metal than wood; metal
     * rings longest and wood is a knock; the bowl outlasts the other glass. */
    for (i = 0; i < 6; ++i) lasts[i] = struck(i, &crossings[i], &peak, &notes[i]);
    for (i = 0; i < 4; ++i) assert(crossings[i] > 2 * crossings[XB_LOGO_SIGN] && notes[i] > notes[XB_LOGO_SIGN]);
    assert(crossings[XB_LOGO_SIGN] > 2 * crossings[XB_LOGO_WALL]);
    for (i = 0; i < 4; ++i) assert(lasts[i] < lasts[XB_LOGO_SIGN] && lasts[i] > lasts[XB_LOGO_WALL] * 5 / 4);
    assert(lasts[1] > lasts[0] && lasts[1] > lasts[2] && lasts[1] > lasts[3]);
    assert(lasts[XB_LOGO_WALL] < SECOND / 3 && lasts[XB_LOGO_SIGN] > SECOND * 9 / 10);
    /* No two of the glass things are one note: none within a tone of another. */
    for (i = 0; i < 4; ++i)
        for (j = 0; j < i; ++j)
            assert(notes[i] > notes[j] + notes[j] / 9 || notes[j] > notes[i] + notes[i] / 9);

    /* Two things that meet are both heard, faster is louder, a touch is not
     * heard at all, and the same meeting is not heard twice. */
    quiet(512, 512);
    xb_sound_hit(0, XB_LOGO_SIGN, .10, 0);
    for (i = live = 0; i < SOUND_VOICES; ++i) live += sound_voices[i].live;
    assert(live == 2);
    xb_sound_hit(0, XB_LOGO_SIGN, .10, 0);
    for (i = live = 0; i < SOUND_VOICES; ++i) live += sound_voices[i].live;
    assert(live == 2);
    xb_sound_mix(heard, SECOND / 4);
    soft = loudest(heard, 0, SECOND / 4);
    xb_sound_hit(0, XB_LOGO_SIGN, .10, 0);      /* a quarter of a second on, it is another */
    for (i = live = 0; i < SOUND_VOICES; ++i) live += sound_voices[i].live;
    assert(live == 4);
    quiet(512, 512);
    xb_sound_hit(0, XB_LOGO_SIGN, .25, 0);
    xb_sound_mix(heard, SECOND / 4);
    hard = loudest(heard, 0, SECOND / 4);
    assert(hard > soft * 2 && hard < soft * 3 && hard < 32767);
    /* How loud goes by how fast they met: twice as fast is about twice as
     * loud, and half as fast about half. */
    quiet(512, 512);
    xb_sound_hit(0, XB_LOGO_SIGN, .20, 0);
    xb_sound_mix(heard, SECOND / 4);
    hard = loudest(heard, 0, SECOND / 4);
    assert(hard * 10 > soft * 17 && hard * 10 < soft * 23);
    quiet(512, 512);
    xb_sound_hit(0, XB_LOGO_SIGN, .05, 0);
    xb_sound_mix(heard, SECOND / 4);
    hard = loudest(heard, 0, SECOND / 4);
    assert(hard * 23 > soft * 10 && hard * 17 < soft * 10);
    quiet(512, 512);
    xb_sound_hit(1, 2, .01, 0);
    xb_sound_hit(1, 2, 0, 0);
    xb_sound_hit(7, 2, .1, 0);
    xb_sound_hit(1, -1, .1, 0);
    for (i = 0; i < SOUND_VOICES; ++i) assert(!sound_voices[i].live);

    /* Everything at once, as hard as can be: more than there are voices for.
     * The newest are heard, and what is too loud is held, not wrapped. */
    quiet(512, 512);
    for (i = 0; i < 4; ++i) {
        xb_sound_hit(i, XB_LOGO_SIGN, 9, 0);
        xb_sound_hit(i, XB_LOGO_WALL, 9, 0);
        xb_sound_hit(i, (i + 1) & 3, 9, 0);
    }
    for (i = live = 0; i < SOUND_VOICES; ++i) live += sound_voices[i].live;
    assert(live == SOUND_VOICES);
    xb_sound_mix(heard, SECOND);
    for (i = 0, j = 0; i < 2 * SECOND; ++i) {
        assert(heard[i] >= -32767);
        j += heard[i] == 32767 || heard[i] == -32767;
    }
    assert(j > 0 && j < SECOND / 4);             /* held at the loudest, and not for long */

    /* From the left it is heard on the left; from the middle, on both. */
    quiet(512, 512);
    xb_sound_hit(1, XB_LOGO_WALL, .10, -1);
    xb_sound_mix(heard, SECOND / 50);
    for (i = 0, left = right = 0; i < SECOND / 50; ++i) { left += labs((long)heard[2 * i]); right += labs((long)heard[2 * i + 1]); }
    assert(left > 8 * right && right > 0);
    quiet(512, 512);
    xb_sound_hit(1, XB_LOGO_WALL, .10, 0);
    xb_sound_mix(heard, SECOND / 50);
    for (i = 0, left = right = 0; i < SECOND / 50; ++i) { left += labs((long)heard[2 * i]); right += labs((long)heard[2 * i + 1]); }
    assert(left < right * 5 / 4 && right < left * 5 / 4);

    /* The room answers a knock after the knock is over, more faintly, for
     * about as long as a small bare room does, and then not at all. */
    quiet(512, 512);
    sound_strike(XB_LOGO_WALL, 1, 0);
    xb_sound_mix(heard, 2 * SECOND);
    for (i = 0; i < SOUND_VOICES; ++i) assert(!sound_voices[i].live);
    first = loudest(heard, 0, SECOND / 10);
    assert(loudest(heard, SECOND * 3 / 10, SECOND * 4 / 10) > 8);
    assert(loudest(heard, SECOND * 3 / 10, SECOND * 4 / 10) < first / 8);
    assert(loudest(heard, SECOND * 6 / 10, SECOND * 7 / 10) < first / 300);
    assert(loudest(heard, SECOND, 2 * SECOND) == 0);
    /* Its two sides are not one sound. */
    for (i = SECOND / 5, j = 0; i < SECOND / 2; ++i) j += heard[2 * i] != heard[2 * i + 1];
    assert(j > SECOND / 5);

    /* The echo is the room's: its four ways round are four lengths, a wider
     * window is a longer way across and a taller one a longer way up, and
     * none is longer than there is room to keep. */
    xb_sound_room(512, 512);
    memcpy(cross, sound_echo_long, sizeof(cross));
    for (i = 0; i < 4; ++i) {
        assert(cross[i] > 100 && cross[i] < SOUND_ECHO && (cross[i] & 1));
        for (j = 0; j < i; ++j) assert(abs(cross[i] - cross[j]) > 10);
        assert(sound_echo_keep[i][0] >= 1 && sound_echo_keep[i][1] >= sound_echo_keep[i][0]);
    }
    xb_sound_room(640, 480);
    memcpy(lengths, sound_echo_long, sizeof(lengths));
    assert(lengths[0] > cross[0] * 5 / 4 && lengths[1] == cross[1] && lengths[2] == cross[2] && lengths[3] > cross[3]);
    xb_sound_room(480, 640);
    assert(sound_echo_long[0] == cross[0] && sound_echo_long[1] > cross[1] * 5 / 4);
    xb_sound_room(4096, 64);
    for (i = 0; i < 4; ++i) assert(sound_echo_long[i] < SOUND_ECHO);
    xb_sound_room(0, 0);                         /* no room is no change */
    for (i = 0; i < 4; ++i) assert(sound_echo_long[i] < SOUND_ECHO && sound_echo_long[i] > 100);

    /* The same meetings are the same sound, however it is asked for. */
    for (j = 0; j < 2; ++j) {
        quiet(640, 480);
        xb_sound_hit(2, XB_LOGO_WALL, .12, .4);
        xb_sound_mix(j ? again : heard, SECOND / 3);
        xb_sound_hit(3, XB_LOGO_SIGN, .2, -.3);
        if (j) for (i = SECOND / 3; i < 2 * SECOND; i += 97) xb_sound_mix(again + 2 * i, i + 97 > 2 * SECOND ? 2 * SECOND - i : 97);
        else xb_sound_mix(heard + 2 * (SECOND / 3), 2 * SECOND - SECOND / 3);
    }
    assert(!memcmp(heard, again, sizeof(again)));

    /* With somewhere to play it, the sound is kept a little ahead of what
     * has been played: here a file stands for the device, and takes at the
     * rate a device plays. Thirty pictures a second for two seconds. */
    sprintf(name, "build/test_sound_%ld.raw", (long)getpid());
    setenv("XB_TEST_SOUND", name, 1);
    assert(xb_sound_open(512, 512));
    xb_sound_hit(0, 1, .15, 0);
    for (i = 0; i <= 60; ++i) xb_sound_run(100 + i / 30.0);
    xb_sound_close();
    xb_sound_run(200);                           /* closed: nothing */
    file = fopen(name, "rb");
    assert(file);
    live = (int)fread(heard, 1, sizeof(heard), file);
    fclose(file);
    remove(name);
    assert(live % 4 == 0);
    live /= 4;
    assert(live >= 2 * SECOND + SECOND / 20 && live <= 2 * SECOND + SECOND / 5);
    assert(loudest(heard, 0, SECOND / 10) > 2000);
    unsetenv("XB_TEST_SOUND");

    printf("xglbench sound tests passed\n");
    return 0;
}
