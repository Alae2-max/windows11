/* ZaroOS - Image Viewer */
#include "types.h"
#include "graphics.h"
#include "drivers.h"
#include "vfs.h"
#include "sched.h"

typedef struct {
    image_t *image;
    f64 zoom;
    u32 offset_x;
    u32 offset_y;
    u32 x, y, width, height;
    char filepath[256];
} image_viewer_t;

static image_viewer_t iv;

static void iv_key_handler(key_event_t *event) {
    if (event->flags != 0) return;
    
    switch (event->scancode) {
    case KEY_UP:
        iv.offset_y = iv.offset_y > 10 ? iv.offset_y - 10 : 0;
        break;
    case KEY_DOWN:
        iv.offset_y += 10;
        break;
    case KEY_LEFT:
        iv.offset_x = iv.offset_x > 10 ? iv.offset_x - 10 : 0;
        break;
    case KEY_RIGHT:
        iv.offset_x += 10;
        break;
    }
    
    if (event->ascii == '+') iv.zoom *= 1.25;
    if (event->ascii == '-') iv.zoom /= 1.25;
    if (event->ascii == '0') { iv.zoom = 1.0; iv.offset_x = 0; iv.offset_y = 0; }
}

void image_viewer_draw(image_viewer_t *iv) {
    gui_theme_t *t = gui_get_theme();
    
    gfx_fill_rect(iv->x, iv->y, iv->width, iv->height, RGB(20, 20, 20));
    
    if (iv->image) {
        u32 draw_w = (u32)(iv->image->width * iv->zoom);
        u32 draw_h = (u32)(iv->image->height * iv->zoom);
        
        u32 cx = iv->x + (iv->width - draw_w) / 2 - iv->offset_x;
        u32 cy = iv->y + (iv->height - draw_h) / 2 - iv->offset_y;
        
        if (iv->zoom == 1.0 && draw_w <= iv->width && draw_h <= iv->height) {
            image_draw(iv->image, cx, cy);
        } else {
            image_draw_scaled(iv->image, cx, cy, draw_w, draw_h);
        }
    } else {
        /* Empty state */
        gfx_set_font_color(RGB(150, 150, 150), RGB(20, 20, 20));
        u32 tx = iv->x + iv->width / 2 - 80;
        u32 ty = iv->y + iv->height / 2 - 8;
        gfx_put_string(tx, ty, "Drop an image here or press Ctrl+O to open");
    }
    
    /* Info bar */
    if (iv->image) {
        char info[128];
        snprintf(info, sizeof(info), " %s | %dx%d | Zoom: %.0f%%",
                 iv->filepath, iv->image->width, iv->image->height, iv->zoom * 100);
        
        gfx_fill_rect(iv->x, iv->y + iv->height - 22, iv->width, 22, t->title_bar);
        gfx_set_font_color(t->title_bar_text, t->title_bar);
        gfx_put_string(iv->x + 4, iv->y + iv->height - 18, info);
    }
}

void image_viewer_main(void) {
    memset(&iv, 0, sizeof(iv));
    iv.zoom = 1.0;
    iv.x = 0;
    iv.y = 0;
    iv.width = 700;
    iv.height = 400;
    
    keyboard_register_callback(iv_key_handler);
    
    while (1) {
        image_viewer_draw(&iv);
        task_sleep(30);
    }
}
