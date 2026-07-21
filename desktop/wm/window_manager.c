/* ZaroOS - Desktop Window Manager */
#include "types.h"
#include "graphics.h"
#include "drivers.h"

/* Window management structures */
#define MAX_WINDOWS 64
#define WINDOW_BORDER 4
#define TITLE_BAR_HEIGHT 28

typedef enum {
    WIN_TYPE_NORMAL,
    WIN_TYPE_DIALOG,
    WIN_TYPE_POPUP,
    WIN_TYPE_DESKTOP
} window_type_t;

typedef struct {
    u32 id;
    rect_t rect;
    rect_t client_rect;
    char title[128];
    window_type_t type;
    bool visible;
    bool focused;
    bool minimized;
    bool maximized;
    bool dragging;
    bool resizing;
    u32 drag_offset_x;
    u32 drag_offset_y;
    color_t bg_color;
    void (*paint)(void *data);
    void (*on_close)(void *data);
    void (*on_key)(void *data, key_event_t *event);
    void (*on_click)(void *data, u32 x, u32 y);
    void *user_data;
} window_t;

static window_t *windows[MAX_WINDOWS];
static u32 window_count = 0;
static window_t *focused_window = NULL;
static window_t *desktop = NULL;

/* Mouse state */
static s32 mouse_x = 400, mouse_y = 300;
static bool mouse_left = false, mouse_right = false, mouse_middle = false;
static bool mouse_left_prev = false;

/* Keyboard callback data */
static key_event_t last_key_event;

/* Taskbar */
#define TASKBAR_HEIGHT 32
#define TASKBAR_Y (768 - TASKBAR_HEIGHT)

/* Menu bar */
#define MENU_BAR_HEIGHT 24

/* System tray area */
#define SYSTRAY_WIDTH 200

/* Clock */
static u64 wm_ticks = 0;

/* Color scheme */
static color_t desktop_bg = RGB(40, 80, 120);
static color_t taskbar_bg = RGB(20, 20, 25);
static color_t window_bg = RGB(35, 35, 35);
static color_t title_active = RGB(0, 100, 200);
static color_t title_inactive = RGB(50, 50, 55);

/* Keyboard callback */
static void wm_keyboard_handler(key_event_t *event) {
    memcpy(&last_key_event, event, sizeof(key_event_t));
    
    /* Global hotkeys */
    if (event->flags == 0) { /* Key press */
        /* Alt+Tab - switch window */
        if ((event->modifiers & MOD_LALT) && event->scancode == KEY_TAB) {
            /* Cycle through windows */
            for (u32 i = 0; i < window_count; i++) {
                if (windows[i] == focused_window && i + 1 < window_count) {
                    focused_window = windows[i + 1];
                    break;
                }
            }
        }
        
        /* Alt+F4 - close window */
        if ((event->modifiers & MOD_LALT) && event->scancode == KEY_F4 && focused_window) {
            if (focused_window->on_close) {
                focused_window->on_close(focused_window->user_data);
            }
        }
    }
    
    /* Forward to focused window */
    if (focused_window && focused_window->on_key) {
        focused_window->on_key(focused_window->user_data, event);
    }
}

/* Mouse callback */
static void wm_mouse_handler(mouse_event_t *event) {
    mouse_x = event->x;
    mouse_y = event->y;
    mouse_left_prev = mouse_left;
    mouse_left = (event->buttons & 1) != 0;
    mouse_right = (event->buttons & 2) != 0;
    mouse_middle = (event->buttons & 4) != 0;
}

/* Window management functions */
window_t *wm_create_window(u32 x, u32 y, u32 w, u32 h, const char *title) {
    if (window_count >= MAX_WINDOWS) return NULL;
    
    window_t *win = kmalloc(sizeof(window_t));
    memset(win, 0, sizeof(window_t));
    
    win->id = window_count + 1;
    win->rect.x = x;
    win->rect.y = y;
    win->rect.width = w;
    win->rect.height = h;
    win->client_rect.x = x + WINDOW_BORDER;
    win->client_rect.y = y + TITLE_BAR_HEIGHT;
    win->client_rect.width = w - WINDOW_BORDER * 2;
    win->client_rect.height = h - TITLE_BAR_HEIGHT - WINDOW_BORDER;
    strncpy(win->title, title, 127);
    win->title[127] = 0;
    win->type = WIN_TYPE_NORMAL;
    win->visible = true;
    win->focused = true;
    win->bg_color = window_bg;
    
    windows[window_count++] = win;
    focused_window = win;
    
    return win;
}

void wm_destroy_window(window_t *win) {
    if (!win) return;
    
    /* Remove from window list */
    for (u32 i = 0; i < window_count; i++) {
        if (windows[i] == win) {
            memmove(&windows[i], &windows[i + 1],
                    (window_count - i - 1) * sizeof(window_t *));
            window_count--;
            break;
        }
    }
    
    if (focused_window == win) {
        focused_window = window_count > 0 ? windows[window_count - 1] : NULL;
    }
    
    kfree(win);
}

/* Hit test for window borders */
static bool is_title_bar(window_t *win, u32 x, u32 y) {
    return y >= win->rect.y && y < win->rect.y + TITLE_BAR_HEIGHT &&
           x >= win->rect.x && x < win->rect.x + win->rect.width - 80;
}

static bool is_close_button(window_t *win, u32 x, u32 y) {
    u32 btn_x = win->rect.x + win->rect.width - 28;
    u32 btn_y = win->rect.y + 4;
    return x >= btn_x && x < btn_x + 20 && y >= btn_y && y < btn_y + 20;
}

static bool is_min_button(window_t *win, u32 x, u32 y) {
    u32 btn_x = win->rect.x + win->rect.width - 76;
    u32 btn_y = win->rect.y + 4;
    return x >= btn_x && x < btn_x + 20 && y >= btn_y && y < btn_y + 20;
}

static bool is_max_button(window_t *win, u32 x, u32 y) {
    u32 btn_x = win->rect.x + win->rect.width - 52;
    u32 btn_y = win->rect.y + 4;
    return x >= btn_x && x < btn_x + 20 && y >= btn_y && y < btn_y + 20;
}

static bool is_resize_corner(window_t *win, u32 x, u32 y) {
    u32 margin = 8;
    u32 rx = win->rect.x + win->rect.width;
    u32 ry = win->rect.y + win->rect.height;
    return x >= rx - margin && x <= rx && y >= ry - margin && y <= ry;
}

/* Draw window */
void wm_draw_window(window_t *win) {
    if (!win || !win->visible || win->minimized) return;
    
    rect_t *r = &win->rect;
    
    /* Drop shadow */
    gfx_fill_rect(r->x + 3, r->y + 3, r->width, r->height, RGBA(0, 0, 0, 100));
    
    /* Window background */
    gfx_fill_rect(r->x, r->y, r->width, r->height, win->bg_color);
    gfx_draw_rect(r->x, r->y, r->width, r->height, RGBA(100, 100, 100, 255));
    
    /* Title bar */
    color_t title_bg = win->focused ? title_active : title_inactive;
    gfx_fill_rect(r->x + 1, r->y + 1, r->width - 2, TITLE_BAR_HEIGHT, title_bg);
    
    /* Title text */
    gfx_set_font_color(COLOR_WHITE, title_bg);
    gfx_put_string(r->x + 8, r->y + 7, win->title);
    
    /* Close button */
    gfx_fill_rounded_rect(r->x + r->width - 28, r->y + 4, 20, 20, 4, RGB(220, 60, 60));
    gfx_set_font_color(COLOR_WHITE, RGB(220, 60, 60));
    gfx_put_string(r->x + r->width - 22, r->y + 6, "x");
    
    /* Maximize button */
    gfx_fill_rounded_rect(r->x + r->width - 52, r->y + 4, 20, 20, 4, RGB(60, 60, 60));
    gfx_set_font_color(COLOR_WHITE, RGB(60, 60, 60));
    gfx_put_string(r->x + r->width - 48, r->y + 6, "+");
    
    /* Minimize button */
    gfx_fill_rounded_rect(r->x + r->width - 76, r->y + 4, 20, 20, 4, RGB(60, 60, 60));
    gfx_set_font_color(COLOR_WHITE, RGB(60, 60, 60));
    gfx_put_string(r->x + r->width - 71, r->y + 4, "_");
    
    /* Resize handle */
    gfx_fill_rect(r->x + r->width - 12, r->y + r->height - 12, 12, 12, RGBA(80, 80, 80, 255));
    
    /* Client area */
    if (win->paint) {
        win->paint(win->user_data);
    }
}

/* Draw taskbar */
void wm_draw_taskbar(void) {
    /* Taskbar background */
    gfx_fill_rect(0, TASKBAR_Y, 1024, TASKBAR_HEIGHT, taskbar_bg);
    gfx_draw_line(0, TASKBAR_Y, 1024, TASKBAR_Y, RGBA(60, 60, 60, 255));
    
    /* Start menu button */
    gfx_fill_rounded_rect(4, TASKBAR_Y + 4, 40, 24, 4, title_active);
    gfx_set_font_color(COLOR_WHITE, title_active);
    gfx_put_string(10, TASKBAR_Y + 8, "Z");
    
    /* Window buttons */
    u32 btn_x = 52;
    for (u32 i = 0; i < window_count; i++) {
        window_t *win = windows[i];
        if (win->minimized || !win->visible) continue;
        
        u32 w = MIN(gfx_text_width(win->title) + 16, 180);
        color_t bg = win->focused ? title_active : RGB(50, 50, 55);
        gfx_fill_rounded_rect(btn_x, TASKBAR_Y + 4, w, 24, 4, bg);
        
        char task_text[32];
        strncpy(task_text, win->title, 20);
        task_text[20] = 0;
        gfx_set_font_color(COLOR_WHITE, bg);
        gfx_put_string(btn_x + 8, TASKBAR_Y + 8, task_text);
        
        btn_x += w + 4;
        if (btn_x > 824) break;
    }
    
    /* System tray */
    gfx_set_font_color(RGB(200, 200, 200), taskbar_bg);
    
    /* Clock */
    char time_str[16];
    snprintf(time_str, sizeof(time_str), "%02d:%02d",
             (wm_ticks / 3600) % 24, (wm_ticks / 60) % 60);
    gfx_put_string(950, TASKBAR_Y + 8, time_str);
}

/* Draw desktop icons */
void wm_draw_desktop(void) {
    /* Desktop background gradient */
    for (u32 y = 0; y < TASKBAR_Y; y++) {
        u8 r = (u8)(40 + (y * 20) / TASKBAR_Y);
        u8 g = (u8)(80 + (y * 20) / TASKBAR_Y);
        u8 b = (u8)(120 + (y * 30) / TASKBAR_Y);
        for (u32 x = 0; x < 1024; x++) {
            gfx_put_pixel(x, y, RGB(r, g, b));
        }
    }
    
    /* Desktop icons */
    gfx_set_font_color(COLOR_WHITE, COLOR_TRANSPARENT);
    
    /* Computer icon */
    gfx_fill_rect(40, 40, 48, 36, RGB(200, 200, 200));
    gfx_fill_rect(54, 34, 20, 8, RGB(200, 200, 200));
    gfx_put_string(35, 82, "Computer");
    
    /* Documents icon */
    gfx_fill_rect(140, 44, 40, 32, RGB(255, 200, 100));
    gfx_put_string(132, 82, "Documents");
    
    /* Terminal icon */
    gfx_fill_rect(230, 44, 40, 32, RGB(30, 30, 30));
    gfx_fill_rect(238, 48, 24, 24, RGB(0, 0, 0));
    gfx_put_string(230, 82, "Terminal");
    
    /* Browser icon */
    gfx_fill_circle(270, 60, 18, RGB(0, 120, 215));
    gfx_put_string(258, 82, "Browser");
    
    /* Settings icon */
    gfx_draw_circle(370, 60, 16, RGB(180, 180, 180));
    gfx_fill_circle(370, 60, 6, RGB(180, 180, 180));
    gfx_put_string(358, 82, "Settings");
}

/* Main compositor render */
void wm_render(void) {
    gfx_begin_frame();
    
    /* Draw desktop */
    wm_draw_desktop();
    
    /* Draw windows from bottom to top */
    for (u32 i = 0; i < window_count; i++) {
        wm_draw_window(windows[i]);
    }
    
    /* Draw taskbar on top */
    wm_draw_taskbar();
    
    /* Draw mouse cursor */
    gfx_fill_rect(mouse_x, mouse_y, 1, 16, COLOR_WHITE);
    gfx_fill_rect(mouse_x + 1, mouse_y + 1, 12, 1, COLOR_WHITE);
    gfx_draw_rect(mouse_x + 2, mouse_y + 2, 9, 9, COLOR_BLACK);
    
    gfx_end_frame();
}

/* Handle mouse click */
void wm_handle_click(u32 x, u32 y) {
    /* Check windows from top to bottom */
    for (s32 i = (s32)window_count - 1; i >= 0; i--) {
        window_t *win = windows[i];
        if (!win->visible || win->minimized) continue;
        
        if (x >= win->rect.x && x < win->rect.x + win->rect.width &&
            y >= win->rect.y && y < win->rect.y + win->rect.height) {
            
            /* Focus window */
            focused_window = win;
            win->focused = true;
            
            /* Check title bar buttons */
            if (is_close_button(win, x, y)) {
                if (win->on_close) win->on_close(win->user_data);
                return;
            }
            if (is_min_button(win, x, y)) {
                win->minimized = true;
                return;
            }
            if (is_max_button(win, x, y)) {
                win->maximized = !win->maximized;
                return;
            }
            
            /* Title bar drag */
            if (is_title_bar(win, x, y)) {
                win->dragging = true;
                win->drag_offset_x = x - win->rect.x;
                win->drag_offset_y = y - win->rect.y;
                return;
            }
            
            /* Resize corner */
            if (is_resize_corner(win, x, y)) {
                win->resizing = true;
                return;
            }
            
            /* Forward click to window */
            if (win->on_click) {
                u32 cx = x - win->client_rect.x;
                u32 cy = y - win->client_rect.y;
                win->on_click(win->user_data, cx, cy);
            }
            return;
        }
    }
    
    /* Click on taskbar */
    if (y >= TASKBAR_Y && y < TASKBAR_Y + TASKBAR_HEIGHT) {
        /* Start menu */
        if (x >= 4 && x < 44) {
            /* Show start menu */
            gfx_fill_rounded_rect(8, TASKBAR_Y - 200, 200, 196, 8, RGB(40, 40, 45));
            gfx_draw_rounded_rect(8, TASKBAR_Y - 200, 200, 196, 8, RGB(80, 80, 80));
            
            const char *menu_items[] = {
                "  Terminal", "  File Manager", "  Browser",
                "  Calculator", "  Text Editor", "  Image Viewer",
                "  Settings", "  System Monitor", "  About ZaroOS"
            };
            gfx_set_font_color(RGB(220, 220, 220), COLOR_TRANSPARENT);
            for (int i = 0; i < 9; i++) {
                gfx_put_string(16, TASKBAR_Y - 188 + i * 20, menu_items[i]);
            }
        }
    }
}

/* Mouse move handler for dragging */
void wm_handle_mouse_move(u32 x, u32 y) {
    for (u32 i = 0; i < window_count; i++) {
        window_t *win = windows[i];
        
        if (win->dragging) {
            win->rect.x = x - win->drag_offset_x;
            win->rect.y = y - win->drag_offset_y;
            win->client_rect.x = win->rect.x + WINDOW_BORDER;
            win->client_rect.y = win->rect.y + TITLE_BAR_HEIGHT;
            return;
        }
        
        if (win->resizing) {
            s32 new_w = (s32)x - (s32)win->rect.x;
            s32 new_h = (s32)y - (s32)win->rect.y;
            if (new_w > 200) win->rect.width = new_w;
            if (new_h > 100) win->rect.height = new_h;
            win->client_rect.width = win->rect.width - WINDOW_BORDER * 2;
            win->client_rect.height = win->rect.height - TITLE_BAR_HEIGHT - WINDOW_BORDER;
            return;
        }
    }
}

/* Mouse button release */
void wm_handle_mouse_up(void) {
    for (u32 i = 0; i < window_count; i++) {
        windows[i]->dragging = false;
        windows[i]->resizing = false;
    }
}

/* Window manager main loop */
void window_manager_main(void) {
    /* Register input callbacks */
    keyboard_register_callback(wm_keyboard_handler);
    mouse_register_callback(wm_mouse_handler);
    
    kprintf("[WM] Window manager started\n");
    
    /* Create desktop and initial windows */
    
    /* Main loop */
    for (;;) {
        wm_render();
        
        /* Handle mouse events */
        if (mouse_left && !mouse_left_prev) {
            wm_handle_click(mouse_x, mouse_y);
        }
        if (mouse_left) {
            wm_handle_mouse_move(mouse_x, mouse_y);
        }
        if (!mouse_left && mouse_left_prev) {
            wm_handle_mouse_up();
        }
        
        wm_ticks++;
        
        /* 60 FPS target */
        task_sleep(16);
    }
}
