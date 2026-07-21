/* ZaroOS - Desktop Environment & Login Screen */
#include "types.h"
#include "graphics.h"
#include "drivers.h"
#include "security.h"
#include "sched.h"

static gui_input_t username_input;
static gui_input_t password_input;
static gui_button_t login_button;
static bool login_active = true;
static u32 login_state = 0; /* 0=username, 1=password, 2=authenticating */
static char login_username[64] = {0};
static char login_password[128] = {0};

/* Login screen key handler */
static void login_keyboard_handler(key_event_t *event) {
    if (!login_active) return;
    
    if (login_state == 0) {
        gui_input_handle_key(&username_input, event);
        if (event->scancode == KEY_ENTER && username_input.text_length > 0) {
            strncpy(login_username, username_input.text, 63);
            login_state = 1;
            password_input.focused = true;
            username_input.focused = false;
        }
    } else if (login_state == 1) {
        gui_input_handle_key(&password_input, event);
        if (event->scancode == KEY_ENTER && password_input.text_length > 0) {
            strncpy(login_password, password_input.text, 127);
            login_state = 2;
        }
    }
}

void login_screen_draw(void) {
    u32 cx = 1024 / 2;
    u32 cy = 768 / 2;
    
    /* Background */
    for (u32 y = 0; y < 768; y++) {
        u8 r = (u8)(20 + (y * 40) / 768);
        u8 g = (u8)(30 + (y * 50) / 768);
        u8 b = (u8)(60 + (y * 80) / 768);
        for (u32 x = 0; x < 1024; x++) {
            gfx_put_pixel(x, y, RGB(r, g, b));
        }
    }
    
    /* Login card */
    u32 card_x = cx - 180;
    u32 card_y = cy - 160;
    
    gfx_fill_rounded_rect(card_x, card_y, 360, 360, 12, RGBA(0, 0, 0, 180));
    gfx_draw_rounded_rect(card_x, card_y, 360, 360, 12, RGBA(255, 255, 255, 80));
    
    /* ZaroOS logo */
    gfx_set_font_color(COLOR_WHITE, COLOR_TRANSPARENT);
    gfx_printf(card_x + 100, card_y + 30, "ZaroOS");
    
    gfx_set_font_color(RGB(180, 180, 180), COLOR_TRANSPARENT);
    gfx_printf(card_x + 118, card_y + 52, "Welcome");
    
    /* Username field */
    gfx_set_font_color(RGB(200, 200, 200), COLOR_TRANSPARENT);
    gfx_printf(card_x + 30, card_y + 90, "Username:");
    
    username_input.rect.x = card_x + 30;
    username_input.rect.y = card_y + 110;
    username_input.rect.width = 300;
    username_input.rect.height = 30;
    username_input.focused = (login_state == 0);
    gui_input_draw(&username_input);
    
    /* Password field */
    gfx_printf(card_x + 30, card_y + 160, "Password:");
    
    password_input.rect.x = card_x + 30;
    password_input.rect.y = card_y + 180;
    password_input.rect.width = 300;
    password_input.rect.height = 30;
    password_input.password_mode = true;
    password_input.focused = (login_state == 1);
    gui_input_draw(&password_input);
    
    /* Login button */
    gui_button_t login_btn;
    gui_button_init(&login_btn, card_x + 80, card_y + 240, 200, 36, "Sign In");
    gui_button_draw(&login_btn);
    
    /* Status */
    if (login_state == 2) {
        gfx_set_font_color(RGB(100, 255, 100), COLOR_TRANSPARENT);
        gfx_printf(card_x + 80, card_y + 290, "Authenticating...");
    }
    
    /* Version info */
    gfx_set_font_color(RGB(100, 100, 100), COLOR_TRANSPARENT);
    gfx_printf(card_x + 110, card_y + 320, "ZaroOS v1.0");
}

void desktop_env_main(void) {
    /* Initialize login inputs */
    gui_input_init(&username_input, 0, 0, 300, 30);
    gui_input_init(&password_input, 0, 0, 300, 30);
    
    keyboard_register_callback(login_keyboard_handler);
    
    kprintf("[DESKTOP] Desktop environment started\n");
    
    /* Login loop */
    while (login_active) {
        gfx_begin_frame();
        login_screen_draw();
        gfx_end_frame();
        
        if (login_state == 2) {
            /* Attempt login */
            if (user_auth(login_username, login_password) == 0) {
                login_active = false;
                kprintf("[LOGIN] User '%s' authenticated\n", login_username);
            } else {
                login_state = 0;
                memset(username_input.text, 0, 256);
                memset(password_input.text, 0, 256);
                username_input.text_length = 0;
                password_input.text_length = 0;
            }
        }
        
        task_sleep(30);
    }
    
    /* Start window manager */
    window_manager_main();
}
