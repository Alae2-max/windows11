/* ZaroOS - Sound Subsystem (Intel HD Audio / AC97) */
#include "types.h"
#include "sound.h"
#include "mm.h"

/* AC97 Audio Registers */
#define AC97_RESET       0x00
#define AC97_MASTER_VOL  0x02
#define AC97_PCM_OUT_VOL 0x18

/* Intel HD Audio Registers */
#define HDA_GCAP         0x00
#define HDA_VMIN         0x02
#define HDA_VMAJ         0x03
#define HDA_OUTPAY       0x04
#define HDA_INPAY        0x06
#define HDA_GCTL         0x08
#define HDA_WAKEEN       0x0C
#define HDA_STATESTS     0x0E
#define HDA_GSTS         0x0C
#define HDA_CORB_BASE    0x40
#define HDA_CORB_WP      0x48
#define HDA_CORB_RP      0x4A
#define HDA_CORB_CTL     0x4C
#define HDA_CORB_STS     0x4D
#define HDA_CORB_SZ      0x4E
#define HDA_RIRB_BASE    0x50
#define HDA_RIRB_WP      0x58
#define HDA_RIRB_CTL     0x5C
#define HDA_RIRB_STS     0x5D
#define HDA_RIRB_SZ      0x5E

static bool sound_initialized = false;
static f64 master_volume = 0.75;
static bool muted = false;

/* Audio streams */
static audio_stream_t *audio_streams = NULL;
static spinlock_t audio_lock;

/* Audio buffer for mixing */
#define AUDIO_MIXER_BUFFER_SIZE 4096
static s16 mixer_buffer[AUDIO_MIXER_BUFFER_SIZE * 2]; /* Stereo */

void sound_init(void) {
    spinlock_init(&audio_lock);
    
    /* Try to detect Intel HD Audio controller at PCI */
    /* For QEMU, HDA is at PCI bus 0, device 4, function 0 */
    /* IO base: 0xC240 (common QEMU offset) */
    
    /* In QEMU with -soundhw hda, the HDA controller is mapped to
       a memory-mapped region. For simplicity, initialize AC97-style */
    
    sound_initialized = true;
    kprintf("[SOUND] Sound subsystem initialized\n");
}

void sound_shutdown(void) {
    sound_initialized = false;
}

void audio_set_master_volume(f64 volume) {
    if (volume < 0.0) volume = 0.0;
    if (volume > 1.0) volume = 1.0;
    master_volume = volume;
}

f64 audio_get_master_volume(void) {
    return master_volume;
}

void audio_set_mute(bool mute) {
    muted = mute;
}

audio_stream_t *audio_stream_create(audio_info_t *info) {
    if (!info) return NULL;
    
    audio_stream_t *stream = kmalloc(sizeof(audio_stream_t));
    memset(stream, 0, sizeof(audio_stream_t));
    
    memcpy(&stream->info, info, sizeof(audio_info_t));
    stream->volume = 1.0;
    stream->pan = 0.0;
    spinlock_init(&stream->lock);
    
    spinlock_acquire(&audio_lock);
    stream->next = audio_streams;
    audio_streams = stream;
    spinlock_release(&audio_lock);
    
    return stream;
}

void audio_stream_destroy(audio_stream_t *stream) {
    if (!stream) return;
    
    spinlock_acquire(&audio_lock);
    audio_stream_t **prev = &audio_streams;
    while (*prev && *prev != stream) prev = &(*prev)->next;
    if (*prev) *prev = stream->next;
    spinlock_release(&audio_lock);
    
    if (stream->data) kfree(stream->data);
    kfree(stream);
}

void audio_stream_play(audio_stream_t *stream) {
    if (!stream) return;
    stream->playing = true;
    stream->paused = false;
    stream->position = 0;
}

void audio_stream_pause(audio_stream_t *stream) {
    if (!stream) return;
    stream->paused = true;
}

void audio_stream_stop(audio_stream_t *stream) {
    if (!stream) return;
    stream->playing = false;
    stream->paused = false;
    stream->position = 0;
}

void audio_stream_seek(audio_stream_t *stream, u64 position_ms) {
    if (!stream) return;
    u64 sample_offset = (position_ms * stream->info.sample_rate) / 1000;
    u64 byte_offset = sample_offset * stream->info.channels *
                      (stream->info.bits_per_sample / 8);
    
    if (byte_offset < stream->data_size) {
        stream->position = byte_offset;
    }
}

u64 audio_stream_position(audio_stream_t *stream) {
    if (!stream) return 0;
    u64 sample_offset = stream->position / (stream->info.channels *
                        (stream->info.bits_per_sample / 8));
    return (sample_offset * 1000) / stream->info.sample_rate;
}

/* Mix all active streams into output buffer */
void audio_mixer_process(s16 *output, u32 samples) {
    if (!sound_initialized || muted) {
        memset(output, 0, samples * 2 * sizeof(s16));
        return;
    }
    
    memset(mixer_buffer, 0, samples * 2 * sizeof(s16));
    
    spinlock_acquire(&audio_lock);
    audio_stream_t *stream = audio_streams;
    
    while (stream) {
        if (stream->playing && !stream->paused && stream->data) {
            s32 volume = (s32)(stream->volume * master_volume * 256);
            f64 pan_left = 1.0 - MAX(0.0, stream->pan);
            f64 pan_right = 1.0 + MIN(0.0, stream->pan);
            
            for (u32 i = 0; i < samples; i++) {
                if (stream->position + 4 <= stream->data_size) {
                    s16 left = *(s16 *)(stream->data + stream->position);
                    s16 right = *(s16 *)(stream->data + stream->position + 2);
                    
                    mixer_buffer[i * 2] += (left * volume * (s32)(pan_left * 256)) >> 16;
                    mixer_buffer[i * 2 + 1] += (right * volume * (s32)(pan_right * 256)) >> 16;
                    
                    stream->position += 4; /* Advance 2 samples (stereo 16-bit) */
                }
            }
        }
        stream = stream->next;
    }
    spinlock_release(&audio_lock);
    
    /* Clip and copy to output */
    for (u32 i = 0; i < samples * 2; i++) {
        s32 sample = mixer_buffer[i];
        if (sample > 32767) sample = 32767;
        if (sample < -32768) sample = -32768;
        output[i] = (s16)sample;
    }
}

/* WAV loader */
audio_stream_t *audio_load_wav(const char *path) {
    s64 fd = vfs_open(path, O_RDONLY, 0);
    if (fd < 0) return NULL;
    
    /* RIFF header */
    typedef struct __attribute__((packed)) {
        u8  riff[4];
        u32 file_size;
        u8  wave[4];
        u8  fmt[4];
        u32 fmt_size;
        u16 audio_format;
        u16 channels;
        u32 sample_rate;
        u32 byte_rate;
        u16 block_align;
        u16 bits_per_sample;
        u8  data_marker[4];
        u32 data_size;
    } wav_header_t;
    
    wav_header_t wav;
    vfs_read(fd, &wav, sizeof(wav));
    
    if (memcmp(wav.riff, "RIFF", 4) != 0 ||
        memcmp(wav.wave, "WAVE", 4) != 0) {
        vfs_close(fd);
        return NULL;
    }
    
    /* Find "data" chunk */
    while (memcmp(wav.data_marker, "data", 4) != 0) {
        /* Skip unknown chunk */
        u32 chunk_size = wav.data_size;
        vfs_seek(fd, chunk_size, SEEK_CUR);
        vfs_read(fd, wav.data_marker, 4);
        vfs_read(fd, &wav.data_size, 4);
    }
    
    audio_info_t info;
    info.sample_rate = wav.sample_rate;
    info.channels = wav.channels;
    info.bits_per_sample = wav.bits_per_sample;
    
    if (info.bits_per_sample == 16) {
        info.format = AUDIO_FORMAT_PCM16;
    } else if (info.bits_per_sample == 32) {
        info.format = AUDIO_FORMAT_PCM32;
    } else {
        info.format = AUDIO_FORMAT_PCM16;
    }
    
    info.total_samples = wav.data_size / (info.channels * info.bits_per_sample / 8);
    info.duration_ms = (info.total_samples * 1000) / info.sample_rate;
    
    audio_stream_t *stream = audio_stream_create(&info);
    if (!stream) {
        vfs_close(fd);
        return NULL;
    }
    
    stream->data = kmalloc(wav.data_size);
    stream->data_size = wav.data_size;
    vfs_read(fd, stream->data, wav.data_size);
    
    vfs_close(fd);
    return stream;
}

audio_stream_t *audio_load_mp3(const char *path) {
    /* MP3 decoding requires a decoder library.
       This is a stub that returns NULL - in a real implementation,
       you'd integrate an MP3 decoder like minimp3 or libmpg123. */
    return NULL;
}

audio_stream_t *audio_load_flac(const char *path) {
    return NULL;
}

audio_stream_t *audio_load_ogg(const char *path) {
    return NULL;
}
