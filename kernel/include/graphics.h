/* ZaroOS - Graphics Subsystem */
#ifndef ZAROOS_GRAPHICS_H
#define ZAROOS_GRAPHICS_H

#include "types.h"

/* Color format: 32-bit ARGB (0xAARRGGBB) */
typedef u32 color_t;

#define COLOR_BLACK        0xFF000000
#define COLOR_WHITE        0xFFFFFFFF
#define COLOR_RED          0xFFFF0000
#define COLOR_GREEN        0xFF00FF00
#define COLOR_BLUE         0xFF0000FF
#define COLOR_YELLOW       0xFFFFFF00
#define COLOR_CYAN         0xFF00FFFF
#define COLOR_MAGENTA      0xFFFF00FF
#define COLOR_GRAY         0xFF808080
#define COLOR_DARK_GRAY    0xFF404040
#define COLOR_LIGHT_GRAY   0xFFC0C0C0
#define COLOR_TRANSPARENT  0x00000000

#define RGB(r, g, b)       (0xFF000000 | ((r) << 16) | ((g) << 8) | (b))
#define RGBA(r, g, b, a)   (((a) << 24) | ((r) << 16) | ((g) << 8) | (b))

/* Framebuffer */
typedef struct {
    u32 *buffer;
    u32  width;
    u32  height;
    u32  pitch;      /* Bytes per scanline */
    u32  bpp;        /* Bits per pixel */
    u32  size;       /* Total buffer size */
    u32  phys_addr;
    
    /* Double buffering */
    u32 *back_buffer;
    bool  double_buffered;
    
    spinlock_t lock;
} framebuffer_t;

void framebuffer_init(u32 *addr, u32 width, u32 height, u32 pitch, u32 bpp);
framebuffer_t *framebuffer_get(void);
void framebuffer_swap_buffers(void);
void framebuffer_clear(color_t color);

/* Primitive drawing */
void gfx_put_pixel(u32 x, u32 y, color_t color);
void gfx_draw_line(u32 x1, u32 y1, u32 x2, u32 y2, color_t color);
void gfx_draw_rect(u32 x, u32 y, u32 w, u32 h, color_t color);
void gfx_fill_rect(u32 x, u32 y, u32 w, u32 h, color_t color);
void gfx_draw_circle(u32 cx, u32 cy, u32 r, color_t color);
void gfx_fill_circle(u32 cx, u32 cy, u32 r, color_t color);
void gfx_draw_rounded_rect(u32 x, u32 y, u32 w, u32 h, u32 r, color_t color);
void gfx_fill_rounded_rect(u32 x, u32 y, u32 w, u32 h, u32 r, color_t color);

/* Font rendering */
#define FONT_WIDTH   8
#define FONT_HEIGHT  16

void gfx_set_font_color(color_t fg, color_t bg);
void gfx_put_char(u32 x, u32 y, char c);
void gfx_put_string(u32 x, u32 y, const char *str);
void gfx_printf(u32 x, u32 y, const char *fmt, ...);
u32  gfx_text_width(const char *str);
u32  gfx_text_height(void);

/* Image loading & rendering */
typedef enum {
    IMG_FORMAT_BMP,
    IMG_FORMAT_PNG,
    IMG_FORMAT_JPEG,
    IMG_FORMAT_GIF,
    IMG_FORMAT_UNKNOWN
} image_format_t;

typedef struct {
    u32 *pixels;
    u32  width;
    u32  height;
    image_format_t format;
    bool has_alpha;
} image_t;

image_t *image_load(const char *path);
image_t *image_load_from_memory(const u8 *data, u64 size);
void image_free(image_t *img);
void image_draw(image_t *img, u32 x, u32 y);
void image_draw_scaled(image_t *img, u32 x, u32 y, u32 w, u32 h);
void image_draw_rotated(image_t *img, u32 x, u32 y, f64 angle);

/* GUI primitives */
typedef struct {
    u32 x, y, width, height;
} rect_t;

void gfx_set_clip_rect(rect_t *rect);
void gfx_clear_clip_rect(void);
void gfx_copy_rect(u32 src_x, u32 src_y, u32 dst_x, u32 dst_y, u32 w, u32 h);

/* Double-buffer */
void gfx_begin_frame(void);
void gfx_end_frame(void);

#endif
