/* NOT Solaris's <sys/audioio.h>. The few names of audio(7I) that
 * xglbench_sound.c uses, as WinQuake/xgl_snd_sun.c uses them, so that a
 * development host can compile and exercise the Solaris side of the sound.
 * GPL-2.0-or-later; see COPYING. */
#ifndef XB_CONTRACT_AUDIOIO_H
#define XB_CONTRACT_AUDIOIO_H

typedef struct {
    unsigned int sample_rate, channels, precision, encoding, gain, port;
    unsigned int avail_ports, reserved[2], buffer_size, samples, eof;
    unsigned char pause, error, waiting, balance;
    unsigned short minordev;
    unsigned char open, active;
} audio_prinfo_t;
typedef struct {
    audio_prinfo_t play, record;
    unsigned int monitor_gain;
    unsigned char output_muted, reserved[3];
    unsigned int more[3];
} audio_info_t;

#define AUDIO_ENCODING_LINEAR 3
/* Every field to all ones: "leave this as it is". A block, as Sun's is. */
#define AUDIO_INITINFO(i) { \
    unsigned int *xb_word; \
    for (xb_word = (unsigned int *)(i); \
         (char *)xb_word < (char *)(i) + sizeof(audio_info_t); *xb_word++ = ~0u) { } \
}
#define AUDIO_GETINFO 0x4101
#define AUDIO_SETINFO 0x4102

#endif
