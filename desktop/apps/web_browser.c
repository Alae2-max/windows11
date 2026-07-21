/* ZaroOS - Web Browser */
#include "types.h"
#include "graphics.h"
#include "drivers.h"
#include "net.h"
#include "mm.h"
#include "sched.h"

typedef struct {
    char url[1024];
    char title[256];
    char *html_content;
    u64 html_size;
    u32 scroll_y;
    u32 scroll_x;
    u32 tab_count;
    u32 active_tab;
    struct {
        char url[1024];
        char title[256];
        char *html;
        u64 size;
        u32 scroll_y;
    } tabs[8];
    u32 x, y, width, height;
} web_browser_t;

static web_browser_t browser;

/* Simple HTML parser/renderer */
typedef struct {
    bool tag_opened;
    char tag_name[32];
    char text[4096];
    u32 text_len;
} html_parser_t;

static void html_render_text(const char *text, u32 *x, u32 *y, u32 max_x, u32 max_y,
                              bool bold, color_t color) {
    gfx_set_font_color(color, COLOR_WHITE);
    
    const char *p = text;
    while (*p) {
        if (*x + FONT_WIDTH > max_x || *p == '\n') {
            *x = 0;
            *y += FONT_HEIGHT + 2;
            if (*p == '\n') p++;
        }
        if (*y > max_y) break;
        
        gfx_put_char(*x, *y, *p);
        *x += FONT_WIDTH;
        p++;
    }
}

static void html_render(web_browser_t *browser) {
    if (!browser->html_content) return;
    
    u32 cx = browser->x + 8;
    u32 cy = browser->y + 80 - browser->scroll_y;
    u32 max_x = browser->x + browser->width - 16;
    u32 max_y = browser->y + browser->height - 16;
    
    html_parser_t parser;
    memset(&parser, 0, sizeof(parser));
    
    char *html = browser->html_content;
    color_t current_color = COLOR_BLACK;
    bool bold = false;
    bool in_script = false;
    bool in_style = false;
    
    while (*html) {
        if (*html == '<') {
            /* Flush text buffer */
            if (parser.text_len > 0) {
                parser.text[parser.text_len] = 0;
                html_render_text(parser.text, &cx, &cy, max_x, max_y, bold, current_color);
                parser.text_len = 0;
            }
            
            /* Parse tag */
            html++;
            bool closing = (*html == '/');
            if (closing) html++;
            
            char tag[32];
            u32 ti = 0;
            while (*html && *html != '>' && *html != ' ' && ti < 31) {
                tag[ti++] = *html++;
            }
            tag[ti] = 0;
            
            /* Skip to end of tag */
            while (*html && *html != '>') html++;
            if (*html == '>') html++;
            
            if (strcmp(tag, "br") == 0 || strcmp(tag, "BR") == 0) {
                cx = browser->x + 8;
                cy += FONT_HEIGHT + 2;
            }
            else if (strcmp(tag, "p") == 0 || strcmp(tag, "P") == 0) {
                if (!closing) { cx = browser->x + 8; cy += FONT_HEIGHT + 4; }
            }
            else if (strcmp(tag, "h1") == 0 || strcmp(tag, "H1") == 0) {
                cy += FONT_HEIGHT;
                bold = !closing;
            }
            else if (strcmp(tag, "h2") == 0 || strcmp(tag, "H2") == 0) {
                cy += FONT_HEIGHT - 2;
                bold = !closing;
            }
            else if (strcmp(tag, "b") == 0 || strcmp(tag, "B") == 0 ||
                     strcmp(tag, "strong") == 0 || strcmp(tag, "STRONG") == 0) {
                bold = !closing;
            }
            else if (strcmp(tag, "script") == 0 || strcmp(tag, "SCRIPT") == 0) {
                in_script = !closing;
            }
            else if (strcmp(tag, "style") == 0 || strcmp(tag, "STYLE") == 0) {
                in_style = !closing;
            }
            else if (strcmp(tag, "hr") == 0 || strcmp(tag, "HR") == 0) {
                cx = browser->x + 8;
                cy += 4;
                gfx_fill_rect(browser->x + 8, cy, browser->width - 16, 2, RGB(200, 200, 200));
                cy += 6;
            }
            else if (strcmp(tag, "ul") == 0 || strcmp(tag, "UL") == 0 ||
                     strcmp(tag, "ol") == 0 || strcmp(tag, "OL") == 0) {
                cy += 4;
            }
            else if (strcmp(tag, "li") == 0 || strcmp(tag, "LI") == 0) {
                cx = browser->x + 24;
            }
        }
        else if (!in_script && !in_style && *html != '\r' && *html != '\n') {
            if (parser.text_len < 4095) {
                parser.text[parser.text_len++] = *html;
            }
            html++;
        } else {
            html++;
        }
    }
    
    /* Flush remaining text */
    if (parser.text_len > 0) {
        parser.text[parser.text_len] = 0;
        html_render_text(parser.text, &cx, &cy, max_x, max_y, bold, current_color);
    }
}

/* CSS3 parser (simplified) */
static void css_apply_styles(const char *css) {
    /* Parse CSS rules */
    /* body { color: black; font-size: 14px; } */
    /* In a full implementation, this would build a style tree */
}

/* JavaScript engine stub */
static void js_execute(const char *js) {
    /* In a full implementation, this would have a JS interpreter
       (e.g., Duktape, QuickJS, V8, or SpiderMonkey) */
}

static void browser_navigate(web_browser_t *browser, const char *url) {
    strncpy(browser->url, url, 1023);
    browser->url[1023] = 0;
    
    /* HTTP GET */
    char *response = NULL;
    u64 response_size = 0;
    
    if (http_get(url, &response, &response_size) == 0 && response) {
        /* Parse HTML */
        if (browser->html_content) kfree(browser->html_content);
        
        browser->html_content = kmalloc(response_size + 1);
        memcpy(browser->html_content, response, response_size);
        browser->html_content[response_size] = 0;
        browser->html_size = response_size;
        
        /* Extract title */
        char *title_start = strstr(response, "<title>");
        if (!title_start) title_start = strstr(response, "<TITLE>");
        if (title_start) {
            title_start += 7;
            char *title_end = strstr(title_start, "</title>");
            if (!title_end) title_end = strstr(title_start, "</TITLE>");
            if (title_end) {
                u32 len = title_end - title_start;
                if (len > 255) len = 255;
                memcpy(browser->title, title_start, len);
                browser->title[len] = 0;
            }
        }
        if (!browser->title[0]) {
            strncpy(browser->title, url, 255);
        }
        
        kfree(response);
    } else {
        /* Show error page */
        const char *error = "<html><body><h1>404 Not Found</h1><p>The page could not be loaded.</p></body></html>";
        if (browser->html_content) kfree(browser->html_content);
        browser->html_content = kmalloc(256);
        strncpy(browser->html_content, error, 255);
        browser->html_size = strlen(error);
        strncpy(browser->title, "Error", 255);
    }
    
    browser->scroll_y = 0;
    browser->scroll_x = 0;
}

static void browser_key_handler(key_event_t *event) {
    if (event->flags != 0) return;
    
    /* Ctrl+L: focus URL bar */
    if ((event->modifiers & MOD_LCTRL) && event->scancode == KEY_L) {
        /* Focus URL bar */
        return;
    }
    
    /* Ctrl+T: new tab */
    if ((event->modifiers & MOD_LCTRL) && event->scancode == KEY_T) {
        if (browser.tab_count < 8) {
            browser.tab_count++;
            browser.active_tab = browser.tab_count - 1;
            memset(&browser.tabs[browser.active_tab], 0, sizeof(browser.tabs[0]));
        }
        return;
    }
    
    /* Ctrl+W: close tab */
    if ((event->modifiers & MOD_LCTRL) && event->scancode == KEY_W) {
        if (browser.tab_count > 1) {
            browser.tab_count--;
            if (browser.active_tab >= browser.tab_count) {
                browser.active_tab = browser.tab_count - 1;
            }
        }
        return;
    }
    
    switch (event->scancode) {
    case KEY_UP:
        browser.scroll_y = browser.scroll_y > 30 ? browser.scroll_y - 30 : 0;
        break;
    case KEY_DOWN:
        browser.scroll_y += 30;
        break;
    case KEY_PGUP:
        browser.scroll_y = browser.scroll_y > 300 ? browser.scroll_y - 300 : 0;
        break;
    case KEY_PGDN:
        browser.scroll_y += 300;
        break;
    case KEY_HOME:
        browser.scroll_y = 0;
        break;
    case KEY_F5: {
        /* Refresh */
        char current_url[1024];
        strncpy(current_url, browser.url, 1023);
        browser_navigate(&browser, current_url);
        break;
    }
    }
}

void web_browser_draw(web_browser_t *browser) {
    gui_theme_t *t = gui_get_theme();
    
    gfx_fill_rect(browser->x, browser->y, browser->width, browser->height, COLOR_WHITE);
    
    /* Tab bar */
    u32 tab_y = browser->y;
    for (u32 i = 0; i < browser->tab_count && i < 8; i++) {
        u32 tab_x = browser->x + i * 130;
        color_t tab_bg = (i == browser->active_tab) ? COLOR_WHITE : RGB(220, 220, 225);
        
        gfx_fill_rounded_rect(tab_x + 4, tab_y + 4, 126, 24, 4, tab_bg);
        gfx_set_font_color(t->fg, tab_bg);
        
        char tab_title[20];
        if (i == 0 || browser->tabs[i].title[0] == 0) {
            strncpy(tab_title, "New Tab", 19);
        } else {
            strncpy(tab_title, browser->tabs[i].title, 19);
        }
        tab_title[19] = 0;
        gfx_put_string(tab_x + 12, tab_y + 8, tab_title);
    }
    
    /* Plus button for new tab */
    gfx_fill_rounded_rect(browser->x + browser->tab_count * 130 + 4, tab_y + 4, 28, 24, 4, RGB(200, 200, 205));
    gfx_set_font_color(t->fg, RGB(200, 200, 205));
    gfx_put_string(browser->x + browser->tab_count * 130 + 12, tab_y + 7, "+");
    
    /* URL bar */
    u32 url_y = tab_y + 30;
    gfx_fill_rect(browser->x, url_y, browser->width, 34, RGB(240, 240, 242));
    gfx_draw_rect(browser->x + 4, url_y + 2, browser->width - 60, 28, t->border);
    gfx_fill_rect(browser->x + 5, url_y + 3, browser->width - 62, 26, COLOR_WHITE);
    
    gfx_set_font_color(t->fg, COLOR_WHITE);
    gfx_put_string(browser->x + 12, url_y + 8, browser->url);
    
    /* Navigation buttons */
    gfx_set_font_color(t->fg, RGB(240, 240, 242));
    gfx_put_string(browser->x + browser->width - 48, url_y + 8, "Go");
    gfx_draw_rect(browser->x + browser->width - 54, url_y + 4, 44, 24, t->border);
    
    /* Web content area */
    u32 content_y = url_y + 36;
    u32 content_h = browser->height - 70;
    
    /* Clip area */
    gfx_fill_rect(browser->x, content_y, browser->width, content_h, COLOR_WHITE);
    
    /* Render HTML */
    if (browser->html_content) {
        html_render(browser);
    } else {
        gfx_set_font_color(RGB(150, 150, 150), COLOR_WHITE);
        gfx_printf(browser->x + browser->width/2 - 120, content_y + content_h/2,
                   "Type a URL and press Enter");
    }
    
    /* Status bar */
    gfx_fill_rect(browser->x, browser->y + browser->height - 22, browser->width, 22, RGB(240, 240, 242));
    gfx_set_font_color(RGB(100, 100, 100), RGB(240, 240, 242));
    gfx_put_string(browser->x + 4, browser->y + browser->height - 18, browser->url);
}

void web_browser_main(void) {
    memset(&browser, 0, sizeof(browser));
    browser.tab_count = 1;
    browser.active_tab = 0;
    strncpy(browser.url, "https://zaro.ai", 1023);
    browser.x = 0;
    browser.y = 0;
    browser.width = 800;
    browser.height = 500;
    
    keyboard_register_callback(browser_key_handler);
    
    /* Load home page */
    browser_navigate(&browser, browser.url);
    
    while (1) {
        web_browser_draw(&browser);
        task_sleep(30);
    }
}
