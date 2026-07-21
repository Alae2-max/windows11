/* ZaroOS - Video Player */
#include "types.h"
#include "graphics.h"
#include "drivers.h"
#include "sound.h"
#include "sched.h"

typedef struct {
    image_t *current_frame;
    audio_stream_t *audio;
    bool playing;
    f64 playback_speed;
    u64 duration_ms;
    u64 position_ms;
    u32 x, y, width, height;
} video_player_t;

static video_player_t vp;

static void vp_key_handler(key_event_t *event) {
    if (event->flags != 0) return;
    
    switch (event->ascii) {
    case ' ':
        vp.playing = !vp.playing;
        if (vp.audio) {
            vp.playing ? audio_stream_play(vp.audio) : audio_stream_pause(vp.audio);
        }
        break;
    case 'f':
    case 'F':
        /* Fullscreen toggle */
        break;
    }
    if (event->scancode == KEY_LEFT) {
        vp.position_ms = vp.position_ms > 5000 ? vp.position_ms - 5000 : 0;
    }
    if (event->scancode == KEY_RIGHT) {
        vp.position_ms += 5000;
    }
}

void video_player_draw(video_player_t *vp) {
    gui_theme_t *t = gui_get_theme();
    
    gfx_fill_rect(vp->x, vp->y, vp->width, vp->height, RGB(0, 0, 0));
    
    u32 video_h = vp->height - 40; /* Leave room for controls */
    
    if (vp->current_frame) {
        u32 fw = vp->current_frame->width;
        u32 fh = vp->current_frame->height;
        
        /* Scale to fit */
        f64 scale = MIN((f64)vp->width / fw, (f64)video_h / fh);
        u32 dw = fw * scale;
        u32 dh = fh * scale;
        
        u32 dx = vp->x + (vp->width - dw) / 2;
        u32 dy = vp->y + (video_h - dh) / 2;
        
        image_draw_scaled(vp->current_frame, dx, dy, dw, dh);
    } else {
        /* Video placeholder */
        gfx_fill_rect(vp->x + vp->width/2 - 80, vp->y + video_h/2 - 40, 160, 80, RGB(30, 30, 35));
        gfx_set_font_color(RGB(120, 120, 120), RGB(30, 30, 35));
        gfx_put_string(vp->x + vp->width/2 - 50, vp->y + video_h/2 - 8, "No video loaded");
    }
    
    /* Controls bar */
    u32 ctrl_y = vp->y + video_h;
    gfx_fill_rect(vp->x, ctrl_y, vp->width, 40, t->title_bar);
    
    /* Progress */
    gui_progress_t prog;
    gui_progress_init(&prog, vp->x + 4, ctrl_y + 4, vp->width - 8, 6);
    prog.progress = vp->duration_ms > 0 ? (f64)vp->position_ms / vp->duration_ms : 0;
    gui_progress_draw(&prog);
    
    /* Time display */
    gfx_set_font_color(t->fg, t->title_bar);
    gfx_printf(vp->x + 10, ctrl_y + 16, "%llu:%02llu / %llu:%02llu",
               vp->position_ms / 60000, (vp->position_ms / 1000) % 60,
               vp->duration_ms / 60000, (vp->duration_ms / 1000) % 60);
    
    /* Play/Pause button */
    gfx_set_font_color(COLOR_WHITE, t->title_bar);
    gfx_printf(vp->x + vp->width/2 - 20, ctrl_y + 16, "%s", vp->playing ? "||" : ">");
}

void video_player_main(void) {
    memset(&vp, 0, sizeof(vp));
    vp.playback_speed = 1.0;
    vp.x = 0;
    vp.y = 0;
    vp.width = 640;
    vp.height = 400;
    
    keyboard_register_callback(vp_key_handler);
    
    while (1) {
        video_player_draw(&vp);
        task_sleep(30);
    }
}
