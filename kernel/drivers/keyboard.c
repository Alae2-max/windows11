/* ZaroOS - PS/2 Keyboard Driver */
#include "types.h"
#include "drivers.h"
#include "idt.h"

/* US QWERTY scan code to ASCII lookup (no shift) */
static const char scancode_ascii_lower[] = {
    0,   0,   '1', '2', '3', '4', '5', '6', '7', '8', '9', '0', '-', '=', '\b',
    '\t','q', 'w', 'e', 'r', 't', 'y', 'u', 'i', 'o', 'p', '[', ']', '\n',
    0,   'a', 's', 'd', 'f', 'g', 'h', 'j', 'k', 'l', ';', '\'','`',
    0,   '\\','z', 'x', 'c', 'v', 'b', 'n', 'm', ',', '.', '/', 0,
    '*', 0,   ' ', 0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,
    0,   0,   0,   0,   0,   0,   0,   '7', '8', '9', '-', '4', '5', '6', '+',
    '1', '2', '3', '0', '.', 0,   0,   0,   0,   0,   0,   0,   0,   0
};

/* With shift */
static const char scancode_ascii_upper[] = {
    0,   0,   '!', '@', '#', '$', '%', '^', '&', '*', '(', ')', '_', '+', '\b',
    '\t','Q', 'W', 'E', 'R', 'T', 'Y', 'U', 'I', 'O', 'P', '{', '}', '\n',
    0,   'A', 'S', 'D', 'F', 'G', 'H', 'J', 'K', 'L', ':', '"', '~',
    0,   '|', 'Z', 'X', 'C', 'V', 'B', 'N', 'M', '<', '>', '?', 0,
    '*', 0,   ' ', 0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,
    0,   0,   0,   0,   0,   0,   0,   '7', '8', '9', '-', '4', '5', '6', '+',
    '1', '2', '3', '0', '.', 0,   0,   0,   0,   0,   0,   0,   0,   0
};

/* Number pad with numlock on */
static const char scancode_ascii_numpad[] = {
    0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
    0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
    0,0,0,0,0,0,0,0,0,0,0,0,'7','8','9',0,'4','5','6',0,'1','2','3','0',0
};

static u16 keyboard_modifiers = 0;
static keyboard_callback_t keyboard_cb = NULL;
static u8 key_states[128] = {0};

/* Keyboard IRQ handler */
void keyboard_isr(void) {
    u8 scancode = inb(KEYBOARD_PORT);
    
    /* Handle escape codes */
    static bool esc_released = false;
    static bool esc_extended = false;
    
    if (scancode == 0xE0) {
        esc_extended = true;
        return;
    }
    
    bool released = false;
    
    if (scancode == 0xF0) {
        esc_released = true;
        return;
    }
    
    if (esc_released) {
        released = true;
        esc_released = false;
    }
    
    /* Track modifier states */
    switch (scancode) {
    case KEY_LSHIFT:
        if (released) keyboard_modifiers &= ~MOD_LSHIFT;
        else keyboard_modifiers |= MOD_LSHIFT;
        break;
    case KEY_RSHIFT:
        if (released) keyboard_modifiers &= ~MOD_RSHIFT;
        else keyboard_modifiers |= MOD_RSHIFT;
        break;
    case KEY_LCTRL:
        if (released) keyboard_modifiers &= ~MOD_LCTRL;
        else keyboard_modifiers |= MOD_LCTRL;
        break;
    case KEY_RCTRL:
        if (released) keyboard_modifiers &= ~MOD_RCTRL;
        else keyboard_modifiers |= MOD_RCTRL;
        break;
    case KEY_LALT:
        if (released) keyboard_modifiers &= ~MOD_LALT;
        else keyboard_modifiers |= MOD_LALT;
        break;
    case KEY_RALT:
        if (released) keyboard_modifiers &= ~MOD_RALT;
        else keyboard_modifiers |= MOD_RALT;
        break;
    case KEY_CAPSLOCK:
        if (!released) keyboard_modifiers ^= MOD_CAPSLOCK;
        break;
    case KEY_NUMLOCK:
        if (!released) keyboard_modifiers ^= MOD_NUMLOCK;
        break;
    case KEY_SCROLLLOCK:
        if (!released) keyboard_modifiers ^= MOD_SCROLLLOCK;
        break;
    }
    
    /* Track key states */
    if (released) {
        key_states[scancode] = 0;
    } else {
        key_states[scancode] = 1;
    }
    
    /* Build key event */
    key_event_t event;
    event.scancode = scancode;
    event.flags = released ? 1 : 0;
    event.modifiers = keyboard_modifiers;
    event.ascii = keyboard_scancode_to_ascii(scancode, keyboard_modifiers);
    
    /* Call registered callback */
    if (keyboard_cb && !released && event.ascii != 0) {
        keyboard_cb(&event);
    }
}

char keyboard_scancode_to_ascii(u8 scancode, u16 modifiers) {
    if (scancode >= sizeof(scancode_ascii_lower)) return 0;
    
    bool shift = (modifiers & (MOD_LSHIFT | MOD_RSHIFT)) != 0;
    bool caps = (modifiers & MOD_CAPSLOCK) != 0;
    bool numlock = (modifiers & MOD_NUMLOCK) != 0;
    
    /* Number pad handling */
    if (scancode >= KEY_KP_7 && scancode <= KEY_KP_PERIOD) {
        if (numlock) return scancode_ascii_numpad[scancode];
        return 0;
    }
    
    /* Shift and Caps Lock interaction for letters */
    char lower = scancode_ascii_lower[scancode];
    char upper = scancode_ascii_upper[scancode];
    
    if (lower >= 'a' && lower <= 'z') {
        return (shift ^ caps) ? upper : lower;
    }
    
    return shift ? upper : lower;
}

void keyboard_register_callback(keyboard_callback_t cb) {
    keyboard_cb = cb;
}

u8 keyboard_get_modifiers(void) {
    return keyboard_modifiers;
}

bool keyboard_is_key_pressed(u8 scancode) {
    if (scancode >= 128) return false;
    return key_states[scancode] != 0;
}

void keyboard_init(void) {
    memset(key_states, 0, sizeof(key_states));
    keyboard_modifiers = 0;
    
    kprintf("[KBD] PS/2 keyboard driver initialized\n");
}
