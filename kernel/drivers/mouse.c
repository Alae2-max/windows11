/* ZaroOS - PS/2 Mouse Driver */
#include "types.h"
#include "drivers.h"

static s32 mouse_x = 512;        /* Default center */
static s32 mouse_y = 384;
static u8  mouse_buttons = 0;
static s32 mouse_scroll = 0;
static mouse_callback_t mouse_cb = NULL;

static u8 mouse_cycle = 0;
static s8 mouse_byte[4];
static bool mouse_packet_complete = false;

void mouse_isr(void) {
    u8 status = inb(0x64);
    
    if (!(status & 0x20)) return; /* No data from mouse */
    if (!(status & 0x01)) return; /* No data available */
    
    u8 data = inb(0x60);
    
    switch (mouse_cycle) {
    case 0:
        mouse_byte[0] = data;
        /* Must have bit 3 set (always 1) */
        if (!(data & 0x08)) return;
        mouse_cycle++;
        break;
    case 1:
        mouse_byte[1] = data;
        mouse_cycle++;
        break;
    case 2:
        mouse_byte[2] = data;
        
        /* Build mouse event */
        mouse_event_t event;
        event.buttons = mouse_byte[0] & 0x07;
        event.dx = mouse_byte[1];
        event.dy = -mouse_byte[2]; /* Flip Y */
        
        /* Sign extend */
        if (mouse_byte[0] & 0x10) event.dx |= 0xFFFFFF00;
        if (mouse_byte[0] & 0x20) event.dy |= 0xFFFFFF00;
        
        event.scroll = 0;
        
        mouse_x += event.dx;
        mouse_y += event.dy;
        
        /* Clamp to screen */
        if (mouse_x < 0) mouse_x = 0;
        if (mouse_x > 1023) mouse_x = 1023;
        if (mouse_y < 0) mouse_y = 0;
        if (mouse_y > 767) mouse_y = 767;
        
        mouse_buttons = event.buttons;
        event.x = mouse_x;
        event.y = mouse_y;
        
        if (mouse_cb) {
            mouse_cb(&event);
        }
        
        mouse_cycle = 0;
        break;
    }
}

void mouse_register_callback(mouse_callback_t cb) {
    mouse_cb = cb;
}

void mouse_get_position(s32 *x, s32 *y) {
    if (x) *x = mouse_x;
    if (y) *y = mouse_y;
}

u8 mouse_get_buttons(void) {
    return mouse_buttons;
}

static void mouse_wait(u8 type) {
    u32 timeout = 100000;
    if (type == 0) {
        /* Wait for data */
        while (timeout--) {
            if (inb(0x64) & 1) return;
        }
    } else {
        /* Wait for signal */
        while (timeout--) {
            if (!(inb(0x64) & 2)) return;
        }
    }
}

static void mouse_write(u8 value) {
    mouse_wait(1);
    outb(0x64, 0xD4);     /* Tell controller we're sending to mouse */
    mouse_wait(1);
    outb(0x60, value);    /* Send value */
}

static u8 mouse_read(void) {
    mouse_wait(0);
    return inb(0x60);
}

void mouse_init(void) {
    /* Enable auxiliary mouse device */
    mouse_wait(1);
    outb(0x64, 0xA8);
    
    /* Get compaq status */
    mouse_wait(1);
    outb(0x64, 0x20);
    mouse_wait(0);
    u8 status = inb(0x60) | 2;
    
    /* Set compaq status */
    mouse_wait(1);
    outb(0x64, 0x60);
    mouse_wait(1);
    outb(0x60, status);
    
    /* Set defaults */
    mouse_write(0xF6);
    mouse_read(); /* ACK */
    
    /* Enable data reporting */
    mouse_write(0xF4);
    mouse_read(); /* ACK */
    
    /* Enable IRQ12 */
    pic_clear_mask(12);
    
    kprintf("[MOUSE] PS/2 mouse driver initialized\n");
}
