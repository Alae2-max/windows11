/* ZaroOS - PDF Reader */
#include "types.h"
#include "graphics.h"
#include "vfs.h"
#include "sched.h"

typedef struct {
    u8 *data;
    u64 data_size;
    u32 current_page;
    u32 total_pages;
    f64 zoom;
    u32 scroll_y;
    u32 x, y, width, height;
    char filepath[256];
} pdf_reader_t;

static pdf_reader_t pdf_reader;

/* Simple PDF text extraction (extracts text between BT/ET markers) */
static void pdf_extract_text(pdf_reader_t *pr, char *text, u32 max_len) {
    /* Search for text objects in PDF stream */
    /* This is a simplified extractor - a real PDF reader needs full parsing */
    
    u8 *data = pr->data;
    u64 size = pr->data_size;
    
    u32 text_len = 0;
    bool in_text = false;
    
    for (u64 i = 0; i < size - 4 && text_len < max_len - 1; i++) {
        if (memcmp(data + i, "BT", 2) == 0) {
            in_text = true;
            i += 1;
            continue;
        }
        if (memcmp(data + i, "ET", 2) == 0) {
            in_text = false;
            continue;
        }
        
        if (in_text && data[i] == '(') {
            i++;
            while (i < size && data[i] != ')' && text_len < max_len - 1) {
                if (data[i] == '\\') i++; /* Skip escape */
                text[text_len++] = data[i++];
            }
            text[text_len++] = '\n';
        }
    }
    text[text_len] = 0;
}

/* Count pages (approximate by /Page objects) */
static u32 pdf_count_pages(pdf_reader_t *pr) {
    u32 count = 0;
    u8 *data = pr->data;
    u64 size = pr->data_size;
    
    for (u64 i = 0; i < size - 14; i++) {
        if (memcmp(data + i, "/Type /Page", 11) == 0 ||
            memcmp(data + i, "/Type/Page", 10) == 0) {
            count++;
        }
    }
    
    return count > 0 ? count : 1;
}

static void pr_key_handler(key_event_t *event) {
    if (event->flags != 0) return;
    
    switch (event->scancode) {
    case KEY_UP:
        pdf_reader.scroll_y = pdf_reader.scroll_y > 20 ? pdf_reader.scroll_y - 20 : 0;
        break;
    case KEY_DOWN:
        pdf_reader.scroll_y += 20;
        break;
    case KEY_PGUP:
        if (pdf_reader.current_page > 0) pdf_reader.current_page--;
        pdf_reader.scroll_y = 0;
        break;
    case KEY_PGDN:
        if (pdf_reader.current_page + 1 < pdf_reader.total_pages) pdf_reader.current_page++;
        pdf_reader.scroll_y = 0;
        break;
    case KEY_HOME:
        pdf_reader.current_page = 0;
        pdf_reader.scroll_y = 0;
        break;
    case KEY_END:
        pdf_reader.current_page = pdf_reader.total_pages - 1;
        pdf_reader.scroll_y = 0;
        break;
    }
    
    if (event->ascii == '+') pdf_reader.zoom *= 1.25;
    if (event->ascii == '-') pdf_reader.zoom /= 1.25;
}

void pdf_reader_draw(pdf_reader_t *pr) {
    gui_theme_t *t = gui_get_theme();
    
    gfx_fill_rect(pr->x, pr->y, pr->width, pr->height, RGB(240, 240, 240));
    
    if (pr->data) {
        /* Draw page area */
        u32 page_w = (u32)(500 * pr->zoom);
        u32 page_h = (u32)(680 * pr->zoom);
        u32 page_x = pr->x + (pr->width - page_w) / 2;
        u32 page_y = pr->y + 10 - pr->scroll_y;
        
        /* Page shadow */
        gfx_fill_rect(page_x + 4, page_y + 4, page_w, page_h, RGBA(0, 0, 0, 40));
        
        /* Page background */
        gfx_fill_rect(page_x, page_y, page_w, page_h, COLOR_WHITE);
        gfx_draw_rect(page_x, page_y, page_w, page_h, RGB(200, 200, 200));
        
        /* Extract and draw text */
        char text[65536];
        pdf_extract_text(pr, text, sizeof(text));
        
        gfx_set_font_color(COLOR_BLACK, COLOR_WHITE);
        
        u32 tx = page_x + 16;
        u32 ty = page_y + 16;
        u32 line_h = FONT_HEIGHT + 2;
        
        /* Simple word-wrapping */
        char *line = text;
        while (*line && ty < page_y + page_h - line_h) {
            char line_buf[128];
            u32 li = 0;
            
            while (*line && *line != '\n' && li < 127) {
                line_buf[li++] = *line++;
            }
            line_buf[li] = 0;
            if (*line == '\n') line++;
            
            gfx_put_string(tx, ty, line_buf);
            ty += line_h;
        }
    } else {
        gfx_set_font_color(RGB(100, 100, 100), RGB(240, 240, 240));
        gfx_printf(pr->x + pr->width/2 - 100, pr->y + pr->height/2,
                   "Press Ctrl+O to open a PDF file");
    }
    
    /* Toolbar */
    gfx_fill_rect(pr->x, pr->y + pr->height - 28, pr->width, 28, t->title_bar);
    gfx_set_font_color(t->title_bar_text, t->title_bar);
    
    char toolbar[128];
    snprintf(toolbar, sizeof(toolbar), " Page %d/%d  |  Zoom: %.0f%%  |  %s",
             pr->current_page + 1, pr->total_pages, pr->zoom * 100,
             pr->filepath[0] ? pr->filepath : "No file");
    gfx_put_string(pr->x + 8, pr->y + pr->height - 22, toolbar);
}

void pdf_reader_main(void) {
    memset(&pdf_reader, 0, sizeof(pdf_reader));
    pdf_reader.zoom = 1.0;
    pdf_reader.total_pages = 1;
    pdf_reader.x = 0;
    pdf_reader.y = 0;
    pdf_reader.width = 700;
    pdf_reader.height = 450;
    
    keyboard_register_callback(pr_key_handler);
    
    while (1) {
        pdf_reader_draw(&pdf_reader);
        task_sleep(30);
    }
}
