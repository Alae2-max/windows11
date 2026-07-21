/* ZaroOS - Calculator Application */
#include "types.h"
#include "graphics.h"
#include "drivers.h"
#include "sched.h"

typedef struct {
    char display[64];
    f64 value;
    f64 operand;
    char operator_char;
    bool has_operand;
    bool just_pressed_op;
    u32 x, y;
} calculator_t;

static calculator_t calc;

static void calc_key_handler(key_event_t *event) {
    if (event->flags != 0) return;
    
    char c = event->ascii;
    u8 sc = event->scancode;
    
    if (c >= '0' && c <= '9') {
        if (calc.just_pressed_op) {
            calc.display[0] = 0;
            calc.just_pressed_op = false;
        }
        u32 len = strlen(calc.display);
        if (len < 30) {
            calc.display[len] = c;
            calc.display[len + 1] = 0;
        }
        calc.value = 0;
        for (u32 i = 0; calc.display[i]; i++) {
            calc.value = calc.value * 10 + (calc.display[i] - '0');
        }
    }
    else if (c == '.') {
        if (!strchr(calc.display, '.') && strlen(calc.display) < 30) {
            strcat(calc.display, ".");
        }
    }
    else if (c == '+' || c == '-' || c == '*' || c == '/') {
        calc.operator_char = c;
        calc.operand = calc.value;
        calc.has_operand = true;
        calc.just_pressed_op = true;
    }
    else if (c == '=' || sc == KEY_ENTER) {
        if (calc.has_operand) {
            f64 result = 0;
            switch (calc.operator_char) {
            case '+': result = calc.operand + calc.value; break;
            case '-': result = calc.operand - calc.value; break;
            case '*': result = calc.operand * calc.value; break;
            case '/': result = calc.operand != 0 ? calc.operand / calc.value : 0; break;
            }
            calc.value = result;
            calc.has_operand = false;
            if (result == (s64)result) {
                snprintf(calc.display, sizeof(calc.display), "%.0f", result);
            } else {
                snprintf(calc.display, sizeof(calc.display), "%.8g", result);
            }
        }
    }
    else if (c == 'c' || c == 'C' || sc == KEY_ESC) {
        memset(calc.display, 0, sizeof(calc.display));
        calc.display[0] = '0';
        calc.value = 0;
        calc.operand = 0;
        calc.has_operand = false;
        calc.operator_char = 0;
        calc.just_pressed_op = false;
    }
    else if (sc == KEY_BACKSPACE) {
        u32 len = strlen(calc.display);
        if (len > 1) {
            calc.display[len - 1] = 0;
        } else {
            calc.display[0] = '0';
            calc.display[1] = 0;
        }
        calc.value = 0;
        for (u32 i = 0; calc.display[i]; i++) {
            if (calc.display[i] == '.') continue;
            calc.value = calc.value * 10 + (calc.display[i] - '0');
        }
    }
}

void calculator_draw(calculator_t *c) {
    gui_theme_t *t = gui_get_theme();
    u32 cx = c->x + 10;
    u32 cy = c->y + 10;
    
    gfx_fill_rect(c->x, c->y, 260, 360, t->bg);
    
    /* Display */
    gfx_fill_rect(cx, cy, 240, 50, t->input_bg);
    gfx_draw_rect(cx, cy, 240, 50, t->border);
    gfx_set_font_color(t->fg, t->input_bg);
    
    /* Right-align display text */
    u32 text_w = gfx_text_width(c->display);
    gfx_put_string(cx + 230 - text_w, cy + 16, c->display);
    
    /* Operator display */
    if (c->has_operand) {
        char op_str[8];
        if (c->operator_char == '*') snprintf(op_str, 8, "x");
        else snprintf(op_str, 8, "%c", c->operator_char);
        gfx_set_font_color(RGB(100, 100, 100), t->input_bg);
        gfx_put_string(cx + 8, cy + 6, op_str);
    }
    
    /* Buttons */
    const char *buttons[] = {
        "C",   "(",  ")",  "/",
        "7",   "8",  "9",  "*",
        "4",   "5",  "6",  "-",
        "1",   "2",  "3",  "+",
        "0",   ".",  "+/-","="
    };
    
    u32 btn_w = 54;
    u32 btn_h = 40;
    u32 start_x = cx;
    u32 start_y = cy + 60;
    
    for (int i = 0; i < 20; i++) {
        u32 bx = start_x + (i % 4) * (btn_w + 4);
        u32 by = start_y + (i / 4) * (btn_h + 4);
        
        gui_button_t btn;
        gui_button_init(&btn, bx, by, btn_w, btn_h, buttons[i]);
        
        /* Color special buttons */
        if (i == 0) { /* C button */
            gfx_fill_rounded_rect(bx, by, btn_w, btn_h, 4, RGB(200, 50, 50));
            gfx_set_font_color(COLOR_WHITE, RGB(200, 50, 50));
        } else if (i == 19) { /* = button */
            gfx_fill_rounded_rect(bx, by, btn_w, btn_h, 4, t->accent);
            gfx_set_font_color(COLOR_WHITE, t->accent);
        } else if (i % 4 == 3) { /* Operator buttons */
            gfx_fill_rounded_rect(bx, by, btn_w, btn_h, 4, RGB(50, 50, 60));
            gfx_set_font_color(t->fg, RGB(50, 50, 60));
        } else {
            gfx_fill_rounded_rect(bx, by, btn_w, btn_h, 4, t->button);
            gfx_set_font_color(t->fg, t->button);
        }
        
        u32 text_w2 = gfx_text_width(buttons[i]);
        gfx_put_string(bx + (btn_w - text_w2) / 2, by + 12, buttons[i]);
    }
}

void calculator_main(void) {
    memset(&calc, 0, sizeof(calc));
    calc.display[0] = '0';
    calc.x = 0;
    calc.y = 0;
    
    keyboard_register_callback(calc_key_handler);
    
    while (1) {
        calculator_draw(&calc);
        task_sleep(30);
    }
}
