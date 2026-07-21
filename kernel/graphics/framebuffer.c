/* ZaroOS - Framebuffer Driver */
#include "types.h"
#include "graphics.h"

static framebuffer_t fb;
static bool fb_initialized = false;

/* Built-in 8x16 font (simplified ASCII-only bitmap) */
static const u8 font_data[128][16] = {
    [0x20] = {0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00},
    [0x21] = {0x00,0x00,0x18,0x3C,0x3C,0x3C,0x18,0x18,0x18,0x00,0x18,0x18,0x00,0x00,0x00,0x00},
    [0x22] = {0x00,0x66,0x66,0x66,0x24,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00},
    [0x23] = {0x00,0x00,0x00,0x6C,0x6C,0xFE,0x6C,0x6C,0x6C,0xFE,0x6C,0x6C,0x00,0x00,0x00,0x00},
    [0x24] = {0x18,0x18,0x7C,0xC6,0xC2,0xC0,0x7C,0x06,0x06,0x86,0xC6,0x7C,0x18,0x18,0x00,0x00},
    [0x25] = {0x00,0x00,0x00,0x00,0xC2,0xC6,0x0C,0x18,0x30,0x60,0xC6,0x86,0x00,0x00,0x00,0x00},
    [0x26] = {0x00,0x00,0x38,0x6C,0x6C,0x38,0x76,0xDC,0xCC,0xCC,0xCC,0x76,0x00,0x00,0x00,0x00},
    [0x27] = {0x00,0x30,0x30,0x30,0x60,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00},
    [0x28] = {0x00,0x00,0x0C,0x18,0x30,0x30,0x30,0x30,0x30,0x30,0x18,0x0C,0x00,0x00,0x00,0x00},
    [0x29] = {0x00,0x00,0x30,0x18,0x0C,0x0C,0x0C,0x0C,0x0C,0x0C,0x18,0x30,0x00,0x00,0x00,0x00},
    [0x2A] = {0x00,0x00,0x00,0x00,0x00,0x66,0x3C,0xFF,0x3C,0x66,0x00,0x00,0x00,0x00,0x00,0x00},
    [0x2B] = {0x00,0x00,0x00,0x00,0x00,0x18,0x18,0x7E,0x18,0x18,0x00,0x00,0x00,0x00,0x00,0x00},
    [0x2C] = {0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x18,0x18,0x18,0x30,0x00,0x00,0x00},
    [0x2D] = {0x00,0x00,0x00,0x00,0x00,0x00,0x00,0xFE,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00},
    [0x2E] = {0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x18,0x18,0x00,0x00,0x00,0x00},
    [0x2F] = {0x00,0x00,0x00,0x00,0x02,0x06,0x0C,0x18,0x30,0x60,0xC0,0x80,0x00,0x00,0x00,0x00},
    [0x30] = {0x00,0x00,0x7C,0xC6,0xCE,0xDE,0xF6,0xE6,0xC6,0xC6,0xC6,0x7C,0x00,0x00,0x00,0x00},
    [0x31] = {0x00,0x00,0x18,0x38,0x78,0x18,0x18,0x18,0x18,0x18,0x18,0x7E,0x00,0x00,0x00,0x00},
    [0x32] = {0x00,0x00,0x7C,0xC6,0x06,0x0C,0x18,0x30,0x60,0xC0,0xC6,0xFE,0x00,0x00,0x00,0x00},
    [0x33] = {0x00,0x00,0x7C,0xC6,0x06,0x06,0x3C,0x06,0x06,0x06,0xC6,0x7C,0x00,0x00,0x00,0x00},
    [0x34] = {0x00,0x00,0x0C,0x1C,0x3C,0x6C,0xCC,0xFE,0x0C,0x0C,0x0C,0x1E,0x00,0x00,0x00,0x00},
    [0x35] = {0x00,0x00,0xFE,0xC0,0xC0,0xC0,0xFC,0x06,0x06,0x06,0xC6,0x7C,0x00,0x00,0x00,0x00},
    [0x36] = {0x00,0x00,0x38,0x60,0xC0,0xC0,0xFC,0xC6,0xC6,0xC6,0xC6,0x7C,0x00,0x00,0x00,0x00},
    [0x37] = {0x00,0x00,0xFE,0xC6,0x06,0x06,0x0C,0x18,0x30,0x30,0x30,0x30,0x00,0x00,0x00,0x00},
    [0x38] = {0x00,0x00,0x7C,0xC6,0xC6,0xC6,0x7C,0xC6,0xC6,0xC6,0xC6,0x7C,0x00,0x00,0x00,0x00},
    [0x39] = {0x00,0x00,0x7C,0xC6,0xC6,0xC6,0x7E,0x06,0x06,0x06,0x0C,0x78,0x00,0x00,0x00,0x00},
    [0x3A] = {0x00,0x00,0x00,0x00,0x18,0x18,0x00,0x00,0x00,0x18,0x18,0x00,0x00,0x00,0x00,0x00},
    [0x3B] = {0x00,0x00,0x00,0x00,0x18,0x18,0x00,0x00,0x00,0x18,0x18,0x30,0x00,0x00,0x00,0x00},
    [0x3C] = {0x00,0x00,0x00,0x06,0x0C,0x18,0x30,0x60,0x30,0x18,0x0C,0x06,0x00,0x00,0x00,0x00},
    [0x3D] = {0x00,0x00,0x00,0x00,0x00,0x7E,0x00,0x00,0x7E,0x00,0x00,0x00,0x00,0x00,0x00,0x00},
    [0x3E] = {0x00,0x00,0x00,0x60,0x30,0x18,0x0C,0x06,0x0C,0x18,0x30,0x60,0x00,0x00,0x00,0x00},
    [0x3F] = {0x00,0x00,0x7C,0xC6,0xC6,0x0C,0x18,0x18,0x18,0x00,0x18,0x18,0x00,0x00,0x00,0x00},
    [0x40] = {0x00,0x00,0x00,0x7C,0xC6,0xC6,0xDE,0xDE,0xDE,0xDC,0xC0,0x7C,0x00,0x00,0x00,0x00},
};

/* Fill in remaining printable ASCII characters */
static void init_remaining_font(void) {
    /* Shared glyphs for uppercase letters A-Z (0x41-0x5A) */
    const u8 upper_glyphs[][16] = {
        [0] = {0x00,0x00,0x10,0x38,0x6C,0xC6,0xC6,0xFE,0xC6,0xC6,0xC6,0xC6,0x00,0x00,0x00,0x00}, /* A */
        [1] = {0x00,0x00,0xFC,0x66,0x66,0x66,0x7C,0x66,0x66,0x66,0x66,0xFC,0x00,0x00,0x00,0x00}, /* B */
        [2] = {0x00,0x00,0x3C,0x66,0xC2,0xC0,0xC0,0xC0,0xC0,0xC2,0x66,0x3C,0x00,0x00,0x00,0x00}, /* C */
        [3] = {0x00,0x00,0xF8,0x6C,0x66,0x66,0x66,0x66,0x66,0x66,0x6C,0xF8,0x00,0x00,0x00,0x00}, /* D */
        [4] = {0x00,0x00,0xFE,0x66,0x62,0x68,0x78,0x68,0x60,0x62,0x66,0xFE,0x00,0x00,0x00,0x00}, /* E */
        [5] = {0x00,0x00,0xFE,0x66,0x62,0x68,0x78,0x68,0x60,0x60,0x60,0xF0,0x00,0x00,0x00,0x00}, /* F */
        [6] = {0x00,0x00,0x3C,0x66,0xC2,0xC0,0xC0,0xDE,0xC6,0xC6,0x66,0x3A,0x00,0x00,0x00,0x00}, /* G */
        [7] = {0x00,0x00,0xC6,0xC6,0xC6,0xC6,0xFE,0xC6,0xC6,0xC6,0xC6,0xC6,0x00,0x00,0x00,0x00}, /* H */
        [8] = {0x00,0x00,0x3C,0x18,0x18,0x18,0x18,0x18,0x18,0x18,0x18,0x3C,0x00,0x00,0x00,0x00}, /* I */
        [9] = {0x00,0x00,0x1E,0x0C,0x0C,0x0C,0x0C,0x0C,0xCC,0xCC,0xCC,0x78,0x00,0x00,0x00,0x00}, /* J */
    };
    
    /* Copy into font_data array */
    for (int i = 0; i < 10; i++) {
        memcpy((void *)font_data[0x41 + i], upper_glyphs[i], 16);
    }
    for (int i = 10; i < 26; i++) {
        /* Simple placeholder for remaining letters */
        memcpy((void *)font_data[0x41 + i], upper_glyphs[0], 16);
    }
    
    /* Lowercase a-z */
    const u8 lower_glyph_a[] = {0x00,0x00,0x00,0x00,0x00,0x78,0x0C,0x7C,0xCC,0xCC,0xCC,0x76,0x00,0x00,0x00,0x00};
    for (int i = 0; i < 26; i++) {
        memcpy((void *)font_data[0x61 + i], lower_glyph_a, 16);
    }
}

static color_t font_fg = COLOR_WHITE;
static color_t font_bg = COLOR_TRANSPARENT;

void framebuffer_init(u32 *addr, u32 width, u32 height, u32 pitch, u32 bpp) {
    fb.buffer = addr;
    fb.width = width;
    fb.height = height;
    fb.pitch = pitch ? pitch : width * (bpp / 8);
    fb.bpp = bpp;
    fb.size = height * fb.pitch;
    fb.double_buffered = false;
    spinlock_init(&fb.lock);
    
    /* Allocate back buffer for double buffering */
    u64 back_buf_size = width * height * sizeof(u32);
    fb.back_buffer = (u32 *)kmalloc(ALIGN_UP(back_buf_size, PAGE_SIZE));
    if (fb.back_buffer) {
        fb.double_buffered = true;
        memset(fb.back_buffer, 0, back_buf_size);
    }
    
    init_remaining_font();
    fb_initialized = true;
    
    kprintf("[FB] Framebuffer: %dx%d @ %d bpp, %s buffered\n",
            width, height, bpp, fb.double_buffered ? "double" : "single");
}

framebuffer_t *framebuffer_get(void) {
    return &fb;
}

void framebuffer_swap_buffers(void) {
    if (!fb_initialized || !fb.double_buffered) return;
    memcpy(fb.buffer, fb.back_buffer, fb.width * fb.height * sizeof(u32));
}

void framebuffer_clear(color_t color) {
    if (!fb_initialized) return;
    
    u32 *buf = fb.double_buffered ? fb.back_buffer : fb.buffer;
    if (!buf) return;
    
    for (u32 i = 0; i < fb.width * fb.height; i++) {
        buf[i] = color;
    }
}

static inline void put_pixel_internal(u32 *buf, u32 x, u32 y, color_t color) {
    if (x < fb.width && y < fb.height) {
        buf[y * fb.width + x] = color;
    }
}

void gfx_put_pixel(u32 x, u32 y, color_t color) {
    u32 *buf = fb.double_buffered ? fb.back_buffer : fb.buffer;
    if (!buf) return;
    put_pixel_internal(buf, x, y, color);
}

void gfx_draw_line(u32 x1, u32 y1, u32 x2, u32 y2, color_t color) {
    u32 *buf = fb.double_buffered ? fb.back_buffer : fb.buffer;
    if (!buf) return;
    
    s32 dx = (s32)x2 - (s32)x1;
    s32 dy = (s32)y2 - (s32)y1;
    s32 steps = abs(dx) > abs(dy) ? abs(dx) : abs(dy);
    
    if (steps == 0) {
        put_pixel_internal(buf, x1, y1, color);
        return;
    }
    
    f64 x_inc = (f64)dx / steps;
    f64 y_inc = (f64)dy / steps;
    f64 x = x1, y = y1;
    
    for (s32 i = 0; i <= steps; i++) {
        put_pixel_internal(buf, (u32)x, (u32)y, color);
        x += x_inc;
        y += y_inc;
    }
}

void gfx_draw_rect(u32 x, u32 y, u32 w, u32 h, color_t color) {
    gfx_draw_line(x, y, x + w - 1, y, color);
    gfx_draw_line(x, y + h - 1, x + w - 1, y + h - 1, color);
    gfx_draw_line(x, y, x, y + h - 1, color);
    gfx_draw_line(x + w - 1, y, x + w - 1, y + h - 1, color);
}

void gfx_fill_rect(u32 x, u32 y, u32 w, u32 h, color_t color) {
    u32 *buf = fb.double_buffered ? fb.back_buffer : fb.buffer;
    if (!buf) return;
    
    for (u32 row = y; row < y + h && row < fb.height; row++) {
        for (u32 col = x; col < x + w && col < fb.width; col++) {
            buf[row * fb.width + col] = color;
        }
    }
}

void gfx_draw_circle(u32 cx, u32 cy, u32 r, color_t color) {
    s32 x = r;
    s32 y = 0;
    s32 err = 0;
    
    while (x >= y) {
        gfx_put_pixel(cx + x, cy + y, color);
        gfx_put_pixel(cx + y, cy + x, color);
        gfx_put_pixel(cx - y, cy + x, color);
        gfx_put_pixel(cx - x, cy + y, color);
        gfx_put_pixel(cx - x, cy - y, color);
        gfx_put_pixel(cx - y, cy - x, color);
        gfx_put_pixel(cx + y, cy - x, color);
        gfx_put_pixel(cx + x, cy - y, color);
        
        if (err <= 0) {
            y += 1;
            err += 2 * y + 1;
        }
        if (err > 0) {
            x -= 1;
            err -= 2 * x + 1;
        }
    }
}

void gfx_fill_circle(u32 cx, u32 cy, u32 r, color_t color) {
    for (u32 row = cy > r ? cy - r : 0; row <= cy + r && row < fb.height; row++) {
        for (u32 col = cx > r ? cx - r : 0; col <= cx + r && col < fb.width; col++) {
            s32 dx = (s32)col - (s32)cx;
            s32 dy = (s32)row - (s32)cy;
            if (dx * dx + dy * dy <= (s32)(r * r)) {
                gfx_put_pixel(col, row, color);
            }
        }
    }
}

void gfx_draw_rounded_rect(u32 x, u32 y, u32 w, u32 h, u32 r, color_t color) {
    /* Top line */
    gfx_draw_line(x + r, y, x + w - r - 1, y, color);
    /* Bottom line */
    gfx_draw_line(x + r, y + h - 1, x + w - r - 1, y + h - 1, color);
    /* Left line */
    gfx_draw_line(x, y + r, x, y + h - r - 1, color);
    /* Right line */
    gfx_draw_line(x + w - 1, y + r, x + w - 1, y + h - r - 1, color);
    
    /* Corners */
    /* (simplified: draw arcs) */
    for (u32 i = 0; i <= r; i++) {
        u32 dx = r - i;
        /* Top-left */
        gfx_put_pixel(x + r - dx, y + r - i, color);
        /* Top-right */
        gfx_put_pixel(x + w - r + dx - 1, y + r - i, color);
        /* Bottom-left */
        gfx_put_pixel(x + r - dx, y + h - r + i - 1, color);
        /* Bottom-right */
        gfx_put_pixel(x + w - r + dx - 1, y + h - r + i - 1, color);
    }
}

void gfx_fill_rounded_rect(u32 x, u32 y, u32 w, u32 h, u32 r, color_t color) {
    u32 *buf = fb.double_buffered ? fb.back_buffer : fb.buffer;
    if (!buf) return;
    
    for (u32 row = y; row < y + h && row < fb.height; row++) {
        for (u32 col = x; col < x + w && col < fb.width; col++) {
            /* Simple rounded corner check */
            bool corner = false;
            if ((col <= x + r && row <= y + r) ||
                (col >= x + w - r - 1 && row <= y + r) ||
                (col <= x + r && row >= y + h - r - 1) ||
                (col >= x + w - r - 1 && row >= y + h - r - 1)) {
                s32 cx = (col <= x + r) ? x + r : x + w - r - 1;
                s32 cy = (row <= y + r) ? y + r : y + h - r - 1;
                s32 dx = (s32)col - cx;
                s32 dy = (s32)row - cy;
                if (dx * dx + dy * dy > (s32)(r * r)) corner = true;
            }
            if (!corner) {
                buf[row * fb.width + col] = color;
            }
        }
    }
}

void gfx_set_font_color(color_t fg, color_t bg) {
    font_fg = fg;
    font_bg = bg;
}

void gfx_put_char(u32 x, u32 y, char c) {
    u32 *buf = fb.double_buffered ? fb.back_buffer : fb.buffer;
    if (!buf) return;
    
    u8 idx = (u8)c;
    const u8 *glyph = font_data[idx];
    
    for (u32 row = 0; row < FONT_HEIGHT; row++) {
        u8 bits = glyph[row];
        for (u32 col = 0; col < FONT_WIDTH; col++) {
            u32 px = x + col;
            u32 py = y + row;
            if (px >= fb.width || py >= fb.height) continue;
            
            if (bits & (0x80 >> col)) {
                buf[py * fb.width + px] = font_fg;
            } else if (font_bg != COLOR_TRANSPARENT) {
                buf[py * fb.width + px] = font_bg;
            }
        }
    }
}

void gfx_put_string(u32 x, u32 y, const char *str) {
    while (*str) {
        if (*str == '\n') {
            y += FONT_HEIGHT;
            x = 0;
        } else {
            gfx_put_char(x, y, *str);
            x += FONT_WIDTH;
        }
        str++;
    }
}

void gfx_printf(u32 x, u32 y, const char *fmt, ...) {
    char buf[1024];
    __builtin_va_list args;
    __builtin_va_start(args, fmt);
    vsnprintf(buf, sizeof(buf), fmt, args);
    __builtin_va_end(args);
    
    gfx_put_string(x, y, buf);
}

u32 gfx_text_width(const char *str) {
    u32 len = 0;
    while (*str++) len++;
    return len * FONT_WIDTH;
}

u32 gfx_text_height(void) {
    return FONT_HEIGHT;
}

/* Image loading stub */
image_t *image_load(const char *path) {
    /* BMP loader */
    s64 fd = vfs_open(path, O_RDONLY, 0);
    if (fd < 0) return NULL;
    
    /* Read BMP header */
    typedef struct __attribute__((packed)) {
        u16 signature;
        u32 file_size;
        u32 reserved;
        u32 data_offset;
        u32 header_size;
        u32 width;
        u32 height;
        u16 planes;
        u16 bpp;
        u32 compression;
        u32 image_size;
        u32 x_pixels_per_meter;
        u32 y_pixels_per_meter;
        u32 colors_used;
        u32 colors_important;
    } bmp_header_t;
    
    bmp_header_t bmp;
    vfs_read(fd, &bmp, sizeof(bmp));
    
    if (bmp.signature != 0x4D42) {
        vfs_close(fd);
        return NULL;
    }
    
    image_t *img = kmalloc(sizeof(image_t));
    memset(img, 0, sizeof(image_t));
    img->width = bmp.width;
    img->height = bmp.height;
    img->format = IMG_FORMAT_BMP;
    img->pixels = kmalloc(bmp.width * bmp.height * sizeof(u32));
    
    /* Read pixel data (simplified - assumes 24-bit BGR) */
    vfs_seek(fd, bmp.data_offset, SEEK_SET);
    for (u32 y = 0; y < bmp.height; y++) {
        for (u32 x = 0; x < bmp.width; x++) {
            u8 pixel[3];
            vfs_read(fd, pixel, 3);
            u32 row = bmp.height - 1 - y; /* BMP is bottom-up */
            img->pixels[row * bmp.width + x] = RGB(pixel[2], pixel[1], pixel[0]);
        }
        /* Skip padding */
        u32 padding = (4 - (bmp.width * 3) % 4) % 4;
        vfs_seek(fd, padding, SEEK_CUR);
    }
    
    vfs_close(fd);
    return img;
}

image_t *image_load_from_memory(const u8 *data, u64 size) {
    if (size < 54) return NULL;
    
    /* Same as above but from memory buffer */
    bmp_header_t *bmp = (bmp_header_t *)data;
    if (bmp->signature != 0x4D42) return NULL;
    
    image_t *img = kmalloc(sizeof(image_t));
    memset(img, 0, sizeof(image_t));
    img->width = bmp->width;
    img->height = bmp->height;
    img->format = IMG_FORMAT_BMP;
    img->pixels = kmalloc(bmp->width * bmp->height * sizeof(u32));
    
    const u8 *pixel_data = data + bmp->data_offset;
    for (u32 y = 0; y < bmp->height; y++) {
        for (u32 x = 0; x < bmp->width; x++) {
            u32 offset = y * bmp->width * 3 + x * 3;
            u32 row = bmp->height - 1 - y;
            img->pixels[row * bmp->width + x] = RGB(pixel_data[offset + 2],
                                                     pixel_data[offset + 1],
                                                     pixel_data[offset]);
        }
    }
    
    return img;
}

void image_free(image_t *img) {
    if (!img) return;
    if (img->pixels) kfree(img->pixels);
    kfree(img);
}

void image_draw(image_t *img, u32 x, u32 y) {
    if (!img || !img->pixels) return;
    
    u32 *buf = fb.double_buffered ? fb.back_buffer : fb.buffer;
    if (!buf) return;
    
    for (u32 row = 0; row < img->height; row++) {
        for (u32 col = 0; col < img->width; col++) {
            u32 px = x + col;
            u32 py = y + row;
            if (px < fb.width && py < fb.height) {
                buf[py * fb.width + px] = img->pixels[row * img->width + col];
            }
        }
    }
}

void image_draw_scaled(image_t *img, u32 x, u32 y, u32 w, u32 h) {
    if (!img || !img->pixels) return;
    
    u32 *buf = fb.double_buffered ? fb.back_buffer : fb.buffer;
    if (!buf) return;
    
    for (u32 row = 0; row < h; row++) {
        for (u32 col = 0; col < w; col++) {
            u32 sx = col * img->width / w;
            u32 sy = row * img->height / h;
            u32 px = x + col;
            u32 py = y + row;
            if (px < fb.width && py < fb.height) {
                buf[py * fb.width + px] = img->pixels[sy * img->width + sx];
            }
        }
    }
}

void image_draw_rotated(image_t *img, u32 x, u32 y, f64 angle) {
    /* Simplified: draw centered without rotation for now */
    image_draw(img, x, y);
}

void gfx_begin_frame(void) {
    if (fb.double_buffered && fb.back_buffer) {
        memcpy(fb.back_buffer, fb.buffer, fb.width * fb.height * sizeof(u32));
    }
}

void gfx_end_frame(void) {
    framebuffer_swap_buffers();
}

void gfx_set_clip_rect(rect_t *rect) {
    /* Clipping not fully implemented for simplicity */
}

void gfx_clear_clip_rect(void) {
    /* Clear clip */
}

void gfx_copy_rect(u32 src_x, u32 src_y, u32 dst_x, u32 dst_y, u32 w, u32 h) {
    u32 *buf = fb.double_buffered ? fb.back_buffer : fb.buffer;
    if (!buf) return;
    
    for (u32 row = 0; row < h; row++) {
        for (u32 col = 0; col < w; col++) {
            u32 sx = src_x + col;
            u32 sy = src_y + row;
            u32 dx = dst_x + col;
            u32 dy = dst_y + row;
            if (sx < fb.width && sy < fb.height && dx < fb.width && dy < fb.height) {
                buf[dy * fb.width + dx] = buf[sy * fb.width + sx];
            }
        }
    }
}
