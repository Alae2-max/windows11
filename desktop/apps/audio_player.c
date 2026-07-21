/* ZaroOS - Audio Player */
#include "types.h"
#include "graphics.h"
#include "drivers.h"
#include "sound.h"
#include "vfs.h"
#include "sched.h"

typedef struct {
    audio_stream_t *stream;
    bool playing;
    char filepath[256];
    char title[128];
    f64 volume;
    u32 x, y, width, height;
} audio_player_t;

static audio_player_t player;

static void ap_key_handler(key_event_t *event) {
    if (event->flags != 0) return;
    
    switch (event->ascii) {
    case ' ':
        if (player.stream) {
            if (player.playing) {
                audio_stream_pause(player.stream);
            } else {
                audio_stream_play(player.stream);
            }
            player.playing = !player.playing;
        }
        break;
    case 's':
    case 'S':
        if (player.stream) audio_stream_stop(player.stream);
        player.playing = false;
        break;
    }
    if (event->scancode == KEY_LEFT && player.stream) {
        u64 pos = audio_stream_position(player.stream);
        audio_stream_seek(player.stream, pos > 5000 ? pos - 5000 : 0);
    }
    if (event->scancode == KEY_RIGHT && player.stream) {
        u64 pos = audio_stream_position(player.stream);
        audio_stream_seek(player.stream, pos + 5000);
    }
}

void audio_player_draw(audio_player_t *ap) {
    gui_theme_t *t = gui_get_theme();
    
    gfx_fill_rect(ap->x, ap->y, ap->width, ap->height, t->bg);
    
    u32 cx = ap->x + 20;
    u32 cy = ap->y + 20;
    
    /* Album art placeholder */
    gfx_fill_rounded_rect(cx, cy, 160, 160, 8, RGB(40, 40, 50));
    gfx_set_font_color(RGB(100, 100, 100), RGB(40, 40, 50));
    gfx_printf(cx + 40, cy + 70, "Music Note");
    
    /* Track info */
    gfx_set_font_color(t->fg, t->bg);
    if (ap->stream) {
        gfx_printf(cx + 180, cy, "Title: %s", ap->title[0] ? ap->title : ap->filepath);
        gfx_printf(cx + 180, cy + 24, "Format: %d-bit PCM", ap->stream->info.bits_per_sample);
        gfx_printf(cx + 180, cy + 48, "Sample Rate: %d Hz", ap->stream->info.sample_rate);
        gfx_printf(cx + 180, cy + 72, "Channels: %d", ap->stream->info.channels);
        gfx_printf(cx + 180, cy + 96, "Duration: %llu:%02llu",
                   ap->stream->info.duration_ms / 60000,
                   (ap->stream->info.duration_ms / 1000) % 60);
        
        /* Progress bar */
        u64 pos = audio_stream_position(ap->stream);
        f64 progress = ap->stream->info.duration_ms > 0 ?
            (f64)pos / ap->stream->info.duration_ms : 0;
        
        gui_progress_t prog;
        gui_progress_init(&prog, cx + 180, cy + 120, 300, 10);
        prog.progress = progress;
        gui_progress_draw(&prog);
        
        gfx_printf(cx + 180, cy + 138, "%llu:%02llu / %llu:%02llu",
                   pos / 60000, (pos / 1000) % 60,
                   ap->stream->info.duration_ms / 60000,
                   (ap->stream->info.duration_ms / 1000) % 60);
    } else {
        gfx_printf(cx + 180, cy, "No audio file loaded.");
        gfx_printf(cx + 180, cy + 24, "Press Ctrl+O to open a file.");
    }
    
    /* Controls */
    u32 btn_y = ap->y + ap->height - 50;
    
    /* Previous */
    gfx_fill_rounded_rect(cx, btn_y, 40, 30, 4, t->button);
    gfx_set_font_color(t->fg, t->button);
    gfx_put_string(cx + 12, btn_y + 6, "<<");
    
    /* Play/Pause */
    gui_button_t play_btn;
    gui_button_init(&play_btn, cx + 50, btn_y, 50, 30, ap->playing ? "||" : ">");
    gui_button_draw(&play_btn);
    
    /* Stop */
    gui_button_t stop_btn;
    gui_button_init(&stop_btn, cx + 110, btn_y, 50, 30, "[]");
    gui_button_draw(&stop_btn);
    
    /* Next */
    gfx_fill_rounded_rect(cx + 170, btn_y, 40, 30, 4, t->button);
    gfx_set_font_color(t->fg, t->button);
    gfx_put_string(cx + 182, btn_y + 6, ">>");
    
    /* Volume */
    gfx_set_font_color(t->fg, t->bg);
    gfx_printf(cx + 230, btn_y + 8, "Vol: %d%%", (int)(ap->volume * 100));
}

void audio_player_main(void) {
    memset(&player, 0, sizeof(player));
    player.volume = 0.8;
    player.x = 0;
    player.y = 0;
    player.width = 500;
    player.height = 300;
    
    keyboard_register_callback(ap_key_handler);
    
    while (1) {
        audio_player_draw(&player);
        task_sleep(30);
    }
}
