/* ZaroOS - Settings Application */
#include "types.h"
#include "graphics.h"
#include "drivers.h"
#include "security.h"
#include "sched.h"

typedef enum {
    SETTINGS_PAGE_GENERAL,
    SETTINGS_PAGE_DISPLAY,
    SETTINGS_PAGE_SOUND,
    SETTINGS_PAGE_NETWORK,
    SETTINGS_PAGE_ACCOUNTS,
    SETTINGS_PAGE_UPDATES,
    SETTINGS_PAGE_ABOUT
} settings_page_t;

typedef struct {
    settings_page_t page;
    u32 x, y, width, height;
    
    /* Settings state */
    bool dark_theme;
    u32 display_brightness;
    f64 audio_volume;
    char wifi_ssid[33];
    
    /* UI elements */
    gui_select_t theme_select;
    gui_input_t ssid_input;
    gui_button_t apply_btn;
    gui_progress_t volume_slider;
} settings_t;

static settings_t settings;

static void settings_key_handler(key_event_t *event) {
    if (event->flags != 0) return;
    
    if (event->scancode == KEY_LEFT && settings.page > 0) {
        settings.page--;
    }
    if (event->scancode == KEY_RIGHT && settings.page < SETTINGS_PAGE_ABOUT) {
        settings.page++;
    }
}

void settings_draw(settings_t *s) {
    gui_theme_t *t = gui_get_theme();
    
    gfx_fill_rect(s->x, s->y, s->width, s->height, t->bg);
    
    /* Sidebar */
    gfx_fill_rect(s->x, s->y, 180, s->height, RGB(30, 30, 35));
    gfx_draw_line(s->x + 179, s->y, s->x + 179, s->y + s->height, t->border);
    
    const char *pages[] = {"General", "Display", "Sound", "Network",
                           "Accounts", "Updates", "About"};
    
    for (int i = 0; i < 7; i++) {
        u32 item_y = s->y + 50 + i * 36;
        if ((int)s->page == i) {
            gfx_fill_rect(s->x + 4, item_y, 172, 30, t->selection);
            gfx_set_font_color(COLOR_WHITE, t->selection);
        } else {
            gfx_set_font_color(t->fg, RGB(30, 30, 35));
        }
        gfx_put_string(s->x + 16, item_y + 7, pages[i]);
    }
    
    /* Content area */
    u32 cx = s->x + 200;
    u32 cy = s->y + 30;
    
    gfx_set_font_color(t->fg, t->bg);
    
    switch (s->page) {
    case SETTINGS_PAGE_GENERAL:
        gfx_printf(cx, cy, "Theme:");
        settings.theme_select.rect.x = cx + 100;
        settings.theme_select.rect.y = cy;
        settings.theme_select.rect.width = 140;
        gui_select_draw(&settings.theme_select);
        
        gfx_printf(cx, cy + 50, "Language:  English (US)");
        gfx_printf(cx, cy + 80, "Timezone:  Africa/Casablanca");
        gfx_printf(cx, cy + 110, "Keyboard:  US QWERTY");
        break;
        
    case SETTINGS_PAGE_DISPLAY:
        gfx_printf(cx, cy, "Resolution:  1024 x 768");
        gfx_printf(cx, cy + 30, "Color Depth:  32-bit");
        gfx_printf(cx, cy + 60, "Refresh Rate: 60 Hz");
        gfx_printf(cx, cy + 90, "Brightness:");
        break;
        
    case SETTINGS_PAGE_SOUND:
        gfx_printf(cx, cy, "Master Volume:");
        settings.volume_slider.rect.x = cx + 160;
        settings.volume_slider.rect.y = cy + 4;
        settings.volume_slider.rect.width = 200;
        settings.volume_slider.rect.height = 12;
        settings.volume_slider.progress = s->audio_volume;
        gui_progress_draw(&settings.volume_slider);
        
        gfx_printf(cx + 370, cy, "%.0f%%", s->audio_volume * 100);
        
        gfx_printf(cx, cy + 40, "Speakers:  Intel HDA Audio");
        gfx_printf(cx, cy + 70, "Output:  Stereo, 44100 Hz");
        break;
        
    case SETTINGS_PAGE_NETWORK:
        gfx_printf(cx, cy, "Wi-Fi Network:");
        settings.ssid_input.rect.x = cx + 160;
        settings.ssid_input.rect.y = cy;
        settings.ssid_input.rect.width = 200;
        settings.ssid_input.rect.height = 24;
        gui_input_draw(&settings.ssid_input);
        
        gfx_printf(cx, cy + 40, "Ethernet:  Connected (10.0.2.15)");
        gfx_printf(cx, cy + 70, "DNS:  8.8.8.8");
        gfx_printf(cx, cy + 100, "MAC: 52:54:00:12:34:56");
        break;
        
    case SETTINGS_PAGE_ACCOUNTS:
        gfx_printf(cx, cy, "Current User: root");
        gfx_printf(cx, cy + 30, "User ID: 0");
        gfx_printf(cx, cy + 60, "Home: /root");
        gfx_printf(cx, cy + 90, "Shell: /bin/sh");
        break;
        
    case SETTINGS_PAGE_UPDATES:
        gfx_printf(cx, cy, "System: ZaroOS 1.0.0");
        gfx_printf(cx, cy + 30, "Status: Up to date");
        gfx_printf(cx, cy + 60, "Last check: Never");
        
        gui_button_t check_btn;
        gui_button_init(&check_btn, cx, cy + 100, 160, 30, "Check for Updates");
        gui_button_draw(&check_btn);
        break;
        
    case SETTINGS_PAGE_ABOUT:
        gfx_set_font_color(t->accent, t->bg);
        gfx_printf(cx, cy, "ZaroOS");
        gfx_set_font_color(t->fg, t->bg);
        gfx_printf(cx, cy + 30, "Version 1.0.0");
        gfx_printf(cx, cy + 55, "Built: %s %s", __DATE__, __TIME__);
        gfx_printf(cx, cy + 80, "Architecture: x86_64");
        gfx_printf(cx, cy + 105, "Kernel: zaroos 1.0.0");
        gfx_printf(cx, cy + 130, "Desktop: Zaro Desktop Environment");
        gfx_printf(cx, cy + 160, "(c) 2026 ZaroOS Project");
        break;
    }
}

void settings_main(void) {
    memset(&settings, 0, sizeof(settings));
    settings.page = SETTINGS_PAGE_GENERAL;
    settings.x = 0;
    settings.y = 0;
    settings.width = 700;
    settings.height = 400;
    settings.dark_theme = true;
    settings.audio_volume = 0.75;
    
    gui_select_init(&settings.theme_select, 0, 0, 140);
    strncpy(settings.theme_select.items[0], "Dark", 63);
    strncpy(settings.theme_select.items[1], "Light", 63);
    strncpy(settings.theme_select.items[2], "System", 63);
    settings.theme_select.item_count = 3;
    settings.theme_select.selected = 0;
    
    gui_input_init(&settings.ssid_input, 0, 0, 200, 24);
    strncpy(settings.ssid_input.text, "", 255);
    
    gui_progress_init(&settings.volume_slider, 0, 0, 200, 12);
    
    keyboard_register_callback(settings_key_handler);
    
    while (1) {
        settings_draw(&settings);
        task_sleep(30);
    }
}
