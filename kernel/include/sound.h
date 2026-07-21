/* ZaroOS - Sound Subsystem */
#ifndef ZAROOS_SOUND_H
#define ZAROOS_SOUND_H

#include "types.h"

/* Audio formats */
#define AUDIO_FORMAT_PCM16   1
#define AUDIO_FORMAT_PCM24   2
#define AUDIO_FORMAT_PCM32   3
#define AUDIO_FORMAT_FLOAT32 4
#define AUDIO_FORMAT_MP3     5
#define AUDIO_FORMAT_AAC     6
#define AUDIO_FORMAT_FLAC    7
#define AUDIO_FORMAT_OGG     8
#define AUDIO_FORMAT_WAV     9

#define AUDIO_MAX_CHANNELS   8
#define AUDIO_DEFAULT_RATE   44100
#define AUDIO_BUFFER_SIZE    32768

typedef struct {
    u32 sample_rate;
    u32 channels;
    u32 format;
    u32 bits_per_sample;
    u64 duration_ms;
    u64 total_samples;
} audio_info_t;

typedef struct {
    audio_info_t info;
    u8  *data;
    u64  data_size;
    u64  position;
    bool playing;
    bool paused;
    bool loop;
    f64  volume;     /* 0.0 to 1.0 */
    f64  pan;        /* -1.0 (left) to 1.0 (right) */
    spinlock_t lock;
} audio_stream_t;

void sound_init(void);
void sound_shutdown(void);

/* Audio device */
void audio_set_master_volume(f64 volume);
f64  audio_get_master_volume(void);
void audio_set_mute(bool mute);

/* Stream management */
audio_stream_t *audio_stream_create(audio_info_t *info);
void audio_stream_destroy(audio_stream_t *stream);
void audio_stream_play(audio_stream_t *stream);
void audio_stream_pause(audio_stream_t *stream);
void audio_stream_stop(audio_stream_t *stream);
void audio_stream_seek(audio_stream_t *stream, u64 position_ms);
u64  audio_stream_position(audio_stream_t *stream);

/* Codec loading */
audio_stream_t *audio_load_wav(const char *path);
audio_stream_t *audio_load_mp3(const char *path);
audio_stream_t *audio_load_flac(const char *path);
audio_stream_t *audio_load_ogg(const char *path);

/* Mixer */
void audio_mixer_process(s16 *output, u32 samples);

#endif
