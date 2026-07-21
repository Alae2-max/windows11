/* ZaroOS - GUI Toolkit & Window Manager Primitives */
#include "types.h"
#include "graphics.h"

/* GUI Theme colors */
typedef struct {
    color_t bg;
    color_t fg;
    color_t accent;
    color_t border;
    color_t button;
    color_t button_hover;
    color_t button_pressed;
    color_t input_bg;
    color_t input_border;
    color_t title_bar;
    color_t title_bar_text;
    color_t menu_bg;
    color_t menu_text;
    color_t scrollbar;
    color_t scrollbar_bg;
    color_t selection;
    color_t shadow;
    color_t tooltip_bg;
    color_t tooltip_fg;
} gui_theme_t;

static gui_theme_t dark_theme = {
    .bg             = RGB(30, 30, 30),
    .fg             = RGB(220, 220, 220),
    .accent         = RGB(0, 120, 215),
    .border         = RGB(60, 60, 60),
    .button         = RGB(50, 50, 50),
    .button_hover   = RGB(70, 70, 70),
    .button_pressed = RGB(90, 90, 90),
    .input_bg       = RGB(40, 40, 40),
    .input_border   = RGB(60, 60, 60),
    .title_bar      = RGB(20, 20, 20),
    .title_bar_text = RGB(200, 200, 200),
    .menu_bg        = RGB(40, 40, 40),
    .menu_text      = RGB(200, 200, 200),
    .scrollbar      = RGB(80, 80, 80),
    .scrollbar_bg   = RGB(40, 40, 40),
    .selection      = RGB(0, 120, 215),
    .shadow         = RGBA(0, 0, 0, 80),
    .tooltip_bg     = RGB(50, 50, 50),
    .tooltip_fg     = RGB(220, 220, 220),
};

static gui_theme_t light_theme = {
    .bg             = RGB(245, 245, 245),
    .fg             = RGB(30, 30, 30),
    .accent         = RGB(0, 120, 215),
    .border         = RGB(200, 200, 200),
    .button         = RGB(225, 225, 225),
    .button_hover   = RGB(210, 210, 210),
    .button_pressed = RGB(190, 190, 190),
    .input_bg       = RGB(255, 255, 255),
    .input_border   = RGB(180, 180, 180),
    .title_bar      = RGB(230, 230, 230),
    .title_bar_text = RGB(30, 30, 30),
    .menu_bg        = RGB(250, 250, 250),
    .menu_text      = RGB(30, 30, 30),
    .scrollbar      = RGB(180, 180, 180),
    .scrollbar_bg   = RGB(240, 240, 240),
    .selection      = RGB(0, 120, 215),
    .shadow         = RGBA(0, 0, 0, 30),
    .tooltip_bg     = RGB(240, 240, 240),
    .tooltip_fg     = RGB(30, 30, 30),
};

static gui_theme_t *current_theme = &dark_theme;

void gui_set_dark_theme(void) { current_theme = &dark_theme; }
void gui_set_light_theme(void) { current_theme = &light_theme; }
gui_theme_t *gui_get_theme(void) { return current_theme; }

/* Button */
typedef struct {
    rect_t rect;
    char text[64];
    bool hovered;
    bool pressed;
    bool enabled;
    void (*on_click)(void *data);
    void *user_data;
} gui_button_t;

void gui_button_init(gui_button_t *btn, u32 x, u32 y, u32 w, u32 h, const char *text) {
    btn->rect.x = x;
    btn->rect.y = y;
    btn->rect.width = w;
    btn->rect.height = h;
    strncpy(btn->text, text, 63);
    btn->text[63] = 0;
    btn->hovered = false;
    btn->pressed = false;
    btn->enabled = true;
    btn->on_click = NULL;
    btn->user_data = NULL;
}

void gui_button_draw(gui_button_t *btn) {
    gui_theme_t *t = current_theme;
    color_t bg = t->button;
    
    if (!btn->enabled) {
        bg = RGB(60, 60, 60);
    } else if (btn->pressed) {
        bg = t->button_pressed;
    } else if (btn->hovered) {
        bg = t->button_hover;
    }
    
    gfx_fill_rounded_rect(btn->rect.x, btn->rect.y, btn->rect.width, btn->rect.height, 4, bg);
    gfx_draw_rounded_rect(btn->rect.x, btn->rect.y, btn->rect.width, btn->rect.height, 4, t->border);
    
    /* Center text */
    u32 text_x = btn->rect.x + (btn->rect.width - gfx_text_width(btn->text)) / 2;
    u32 text_y = btn->rect.y + (btn->rect.height - FONT_HEIGHT) / 2;
    gfx_set_font_color(t->fg, bg);
    gfx_put_string(text_x, text_y, btn->text);
}

bool gui_button_handle_click(gui_button_t *btn, u32 mouse_x, u32 mouse_y) {
    if (!btn->enabled) return false;
    
    if (mouse_x >= btn->rect.x && mouse_x < btn->rect.x + btn->rect.width &&
        mouse_y >= btn->rect.y && mouse_y < btn->rect.y + btn->rect.height) {
        if (btn->on_click) btn->on_click(btn->user_data);
        return true;
    }
    return false;
}

/* Text Input */
typedef struct {
    rect_t rect;
    char text[256];
    u32 cursor;
    u32 text_length;
    bool focused;
    bool password_mode;
} gui_input_t;

void gui_input_init(gui_input_t *input, u32 x, u32 y, u32 w, u32 h) {
    input->rect.x = x;
    input->rect.y = y;
    input->rect.width = w;
    input->rect.height = h;
    memset(input->text, 0, 256);
    input->cursor = 0;
    input->text_length = 0;
    input->focused = false;
    input->password_mode = false;
}

void gui_input_draw(gui_input_t *input) {
    gui_theme_t *t = current_theme;
    
    color_t border = input->focused ? t->accent : t->input_border;
    gfx_fill_rect(input->rect.x, input->rect.y, input->rect.width, input->rect.height, t->input_bg);
    gfx_draw_rect(input->rect.x, input->rect.y, input->rect.width, input->rect.height, border);
    
    char display[256];
    if (input->password_mode && input->text_length > 0) {
        memset(display, '*', input->text_length);
        display[input->text_length] = 0;
    } else {
        strncpy(display, input->text, 255);
    }
    
    gfx_set_font_color(t->fg, t->input_bg);
    gfx_put_string(input->rect.x + 4, input->rect.y + 4, display);
    
    /* Draw cursor */
    if (input->focused) {
        u32 cursor_x = input->rect.x + 4 + input->cursor * FONT_WIDTH;
        gfx_draw_line(cursor_x, input->rect.y + 2,
                      cursor_x, input->rect.y + input->rect.height - 4, t->accent);
    }
}

void gui_input_handle_key(gui_input_t *input, key_event_t *event) {
    if (!input->focused || event->flags != 0) return; /* Ignore key releases */
    
    if (event->scancode == KEY_BACKSPACE) {
        if (input->cursor > 0) {
            memmove(input->text + input->cursor - 1,
                    input->text + input->cursor,
                    input->text_length - input->cursor + 1);
            input->cursor--;
            input->text_length--;
        }
    } else if (event->scancode == KEY_DELETE) {
        if (input->cursor < input->text_length) {
            memmove(input->text + input->cursor,
                    input->text + input->cursor + 1,
                    input->text_length - input->cursor);
            input->text_length--;
        }
    } else if (event->scancode == KEY_LEFT) {
        if (input->cursor > 0) input->cursor--;
    } else if (event->scancode == KEY_RIGHT) {
        if (input->cursor < input->text_length) input->cursor++;
    } else if (event->scancode == KEY_HOME) {
        input->cursor = 0;
    } else if (event->scancode == KEY_END) {
        input->cursor = input->text_length;
    } else if (event->ascii >= 32 && event->ascii < 127) {
        if (input->text_length < 254) {
            memmove(input->text + input->cursor + 1,
                    input->text + input->cursor,
                    input->text_length - input->cursor + 1);
            input->text[input->cursor] = event->ascii;
            input->cursor++;
            input->text_length++;
        }
    }
}

/* Checkbox */
typedef struct {
    rect_t rect;
    bool checked;
    char label[64];
    bool hovered;
    void (*on_toggle)(void *data);
    void *user_data;
} gui_checkbox_t;

void gui_checkbox_init(gui_checkbox_t *cb, u32 x, u32 y, const char *label) {
    cb->rect.x = x;
    cb->rect.y = y;
    cb->rect.width = 16;
    cb->rect.height = 16;
    strncpy(cb->label, label, 63);
    cb->label[63] = 0;
    cb->checked = false;
    cb->hovered = false;
    cb->on_toggle = NULL;
    cb->user_data = NULL;
}

void gui_checkbox_draw(gui_checkbox_t *cb) {
    gui_theme_t *t = current_theme;
    
    gfx_fill_rect(cb->rect.x, cb->rect.y, 16, 16, t->input_bg);
    gfx_draw_rect(cb->rect.x, cb->rect.y, 16, 16, t->input_border);
    
    if (cb->checked) {
        /* Draw checkmark */
        gfx_draw_line(cb->rect.x + 3, cb->rect.y + 8,
                      cb->rect.x + 7, cb->rect.y + 12, t->accent);
        gfx_draw_line(cb->rect.x + 7, cb->rect.y + 12,
                      cb->rect.x + 13, cb->rect.y + 3, t->accent);
    }
    
    gfx_set_font_color(t->fg, t->bg);
    gfx_put_string(cb->rect.x + 22, cb->rect.y + 1, cb->label);
}

/* Scrollbar */
typedef struct {
    rect_t track_rect;
    rect_t thumb_rect;
    u32 content_size;
    u32 viewport_size;
    u32 scroll_pos;
    bool dragging;
    bool vertical;
} gui_scrollbar_t;

void gui_scrollbar_init(gui_scrollbar_t *sb, u32 x, u32 y, u32 length, bool vertical) {
    sb->vertical = vertical;
    sb->scroll_pos = 0;
    sb->content_size = 100;
    sb->viewport_size = 100;
    sb->dragging = false;
    
    if (vertical) {
        sb->track_rect.x = x;
        sb->track_rect.y = y;
        sb->track_rect.width = 12;
        sb->track_rect.height = length;
    } else {
        sb->track_rect.x = x;
        sb->track_rect.y = y;
        sb->track_rect.width = length;
        sb->track_rect.height = 12;
    }
}

void gui_scrollbar_draw(gui_scrollbar_t *sb) {
    gui_theme_t *t = current_theme;
    
    /* Track */
    gfx_fill_rect(sb->track_rect.x, sb->track_rect.y,
                  sb->track_rect.width, sb->track_rect.height, t->scrollbar_bg);
    
    /* Thumb */
    f64 ratio = sb->content_size > 0 ? (f64)sb->viewport_size / sb->content_size : 1.0;
    if (ratio > 1.0) ratio = 1.0;
    
    if (sb->vertical) {
        u32 thumb_h = MAX(20, (u32)(sb->track_rect.height * ratio));
        f64 scroll_ratio = sb->content_size > sb->viewport_size ?
            (f64)sb->scroll_pos / (sb->content_size - sb->viewport_size) : 0;
        u32 thumb_y = sb->track_rect.y + (u32)((sb->track_rect.height - thumb_h) * scroll_ratio);
        
        gfx_fill_rounded_rect(sb->track_rect.x + 1, thumb_y,
                              10, thumb_h, 5, t->scrollbar);
    } else {
        u32 thumb_w = MAX(20, (u32)(sb->track_rect.width * ratio));
        f64 scroll_ratio = sb->content_size > sb->viewport_size ?
            (f64)sb->scroll_pos / (sb->content_size - sb->viewport_size) : 0;
        u32 thumb_x = sb->track_rect.x + (u32)((sb->track_rect.width - thumb_w) * scroll_ratio);
        
        gfx_fill_rounded_rect(thumb_x, sb->track_rect.y + 1,
                              thumb_w, 10, 5, t->scrollbar);
    }
}

/* Progress Bar */
typedef struct {
    rect_t rect;
    f64 progress; /* 0.0 to 1.0 */
    color_t color;
} gui_progress_t;

void gui_progress_init(gui_progress_t *progress, u32 x, u32 y, u32 w, u32 h) {
    progress->rect.x = x;
    progress->rect.y = y;
    progress->rect.width = w;
    progress->rect.height = h;
    progress->progress = 0.0;
    progress->color = current_theme->accent;
}

void gui_progress_draw(gui_progress_t *progress) {
    gui_theme_t *t = current_theme;
    
    gfx_fill_rect(progress->rect.x, progress->rect.y,
                  progress->rect.width, progress->rect.height, t->input_bg);
    gfx_draw_rect(progress->rect.x, progress->rect.y,
                  progress->rect.width, progress->rect.height, t->border);
    
    u32 fill_w = (u32)(progress->rect.width * progress->progress);
    if (fill_w > 0) {
        gfx_fill_rect(progress->rect.x + 2, progress->rect.y + 2,
                      fill_w - 4, progress->rect.height - 4, progress->color);
    }
}

/* Dropdown / Select */
typedef struct {
    rect_t rect;
    char items[32][64];
    u32 item_count;
    u32 selected;
    bool open;
    bool hovered;
} gui_select_t;

void gui_select_init(gui_select_t *sel, u32 x, u32 y, u32 w) {
    sel->rect.x = x;
    sel->rect.y = y;
    sel->rect.width = w;
    sel->rect.height = 24;
    sel->item_count = 0;
    sel->selected = 0;
    sel->open = false;
    sel->hovered = false;
}

void gui_select_draw(gui_select_t *sel) {
    gui_theme_t *t = current_theme;
    
    color_t bg = sel->hovered ? t->button_hover : t->button;
    gfx_fill_rounded_rect(sel->rect.x, sel->rect.y, sel->rect.width, 24, 4, bg);
    gfx_draw_rounded_rect(sel->rect.x, sel->rect.y, sel->rect.width, 24, 4, t->border);
    
    /* Draw selected item text */
    if (sel->item_count > 0 && sel->selected < sel->item_count) {
        gfx_set_font_color(t->fg, bg);
        gfx_put_string(sel->rect.x + 8, sel->rect.y + 4, sel->items[sel->selected]);
    }
    
    /* Draw dropdown arrow */
    gfx_draw_line(sel->rect.x + sel->rect.width - 20, sel->rect.y + 8,
                  sel->rect.x + sel->rect.width - 12, sel->rect.y + 16, t->fg);
    gfx_draw_line(sel->rect.x + sel->rect.width - 12, sel->rect.y + 16,
                  sel->rect.x + sel->rect.width - 4, sel->rect.y + 8, t->fg);
    
    /* Draw dropdown menu if open */
    if (sel->open) {
        for (u32 i = 0; i < sel->item_count; i++) {
            u32 item_y = sel->rect.y + 24 + i * 24;
            if (i == sel->selected) {
                gfx_fill_rect(sel->rect.x, item_y, sel->rect.width, 24, t->selection);
                gfx_set_font_color(COLOR_WHITE, t->selection);
            } else {
                gfx_fill_rect(sel->rect.x, item_y, sel->rect.width, 24, t->menu_bg);
                gfx_set_font_color(t->menu_text, t->menu_bg);
            }
            gfx_put_string(sel->rect.x + 8, item_y + 4, sel->items[i]);
        }
        /* Border around dropdown */
        gfx_draw_rect(sel->rect.x, sel->rect.y + 24,
                      sel->rect.width, sel->item_count * 24, t->border);
    }
}

/* Window frame */
typedef struct {
    rect_t rect;
    char title[128];
    bool visible;
    bool focused;
    bool minimized;
    bool maximized;
    bool dragging;
    u32 drag_offset_x;
    u32 drag_offset_y;
    void (*draw_content)(void *data);
    void *user_data;
} gui_window_t;

void gui_window_init(gui_window_t *win, u32 x, u32 y, u32 w, u32 h, const char *title) {
    win->rect.x = x;
    win->rect.y = y;
    win->rect.width = w;
    win->rect.height = h;
    strncpy(win->title, title, 127);
    win->title[127] = 0;
    win->visible = true;
    win->focused = false;
    win->minimized = false;
    win->maximized = false;
    win->dragging = false;
    win->draw_content = NULL;
    win->user_data = NULL;
}

void gui_window_draw(gui_window_t *win) {
    if (!win->visible || win->minimized) return;
    
    gui_theme_t *t = current_theme;
    
    /* Shadow */
    gfx_fill_rect(win->rect.x + 4, win->rect.y + 4,
                  win->rect.width, win->rect.height, RGBA(0, 0, 0, 80));
    
    /* Window background */
    gfx_fill_rect(win->rect.x, win->rect.y, win->rect.width, win->rect.height, t->bg);
    gfx_draw_rect(win->rect.x, win->rect.y, win->rect.width, win->rect.height, t->border);
    
    /* Title bar */
    color_t title_bg = win->focused ? t->accent : t->title_bar;
    gfx_fill_rect(win->rect.x + 1, win->rect.y + 1, win->rect.width - 2, 28, title_bg);
    
    /* Title text */
    gfx_set_font_color(t->title_bar_text, title_bg);
    u32 text_x = win->rect.x + 8;
    if (gfx_text_width(win->title) > win->rect.width - 110) {
        /* Truncate */
        char trunc[128];
        strncpy(trunc, win->title, 20);
        trunc[20] = 0;
        gfx_put_string(text_x, win->rect.y + 7, trunc);
    } else {
        gfx_put_string(text_x, win->rect.y + 7, win->title);
    }
    
    /* Window buttons */
    u32 btn_x = win->rect.x + win->rect.width - 28;
    
    /* Close button */
    gfx_fill_rect(btn_x, win->rect.y + 4, 20, 20, RGB(200, 50, 50));
    gfx_set_font_color(COLOR_WHITE, RGB(200, 50, 50));
    gfx_put_string(btn_x + 6, win->rect.y + 6, "x");
    
    /* Maximize button */
    btn_x -= 24;
    gfx_fill_rect(btn_x, win->rect.y + 4, 20, 20, RGB(60, 60, 60));
    gfx_set_font_color(COLOR_WHITE, RGB(60, 60, 60));
    gfx_put_string(btn_x + 5, win->rect.y + 6, "[]");
    
    /* Minimize button */
    btn_x -= 24;
    gfx_fill_rect(btn_x, win->rect.y + 4, 20, 20, RGB(60, 60, 60));
    gfx_set_font_color(COLOR_WHITE, RGB(60, 60, 60));
    gfx_put_string(btn_x + 6, win->rect.y + 5, "_");
    
    /* Draw window content */
    if (win->draw_content) {
        win->draw_content(win->user_data);
    }
}

/* Notification popup */
typedef struct {
    char title[64];
    char message[256];
    u64 timestamp;
    u32 duration_ms;
    bool visible;
} notification_t;

void gui_draw_notification(u32 x, u32 y, notification_t *notif) {
    if (!notif->visible) return;
    
    gui_theme_t *t = current_theme;
    
    u32 w = 300;
    u32 h = 80;
    
    /* Background with shadow */
    gfx_fill_rounded_rect(x, y, w, h, 8, RGBA(0, 0, 0, 60));
    gfx_fill_rounded_rect(x, y, w - 4, h - 4, 8, t->menu_bg);
    gfx_draw_rounded_rect(x, y, w - 4, h - 4, 8, t->border);
    
    /* Title */
    gfx_set_font_color(t->accent, t->menu_bg);
    gfx_put_string(x + 10, y + 8, notif->title);
    
    /* Message */
    gfx_set_font_color(t->fg, t->menu_bg);
    gfx_put_string(x + 10, y + 28, notif->message);
}

/* Toast notification */
void gui_toast(const char *title, const char *message) {
    notification_t notif;
    strncpy(notif.title, title, 63);
    strncpy(notif.message, message, 255);
    notif.title[63] = 0;
    notif.message[255] = 0;
    notif.visible = true;
    notif.duration_ms = 3000;
    
    gui_draw_notification(700, 600, &notif);
}
