/* ZaroOS - Interrupt Handler (C side) */
#include "types.h"
#include "idt.h"
#include "drivers.h"
#include "sched.h"
#include "sched.h"

/* External IRQ handler declarations */
extern void keyboard_isr(void);
extern void mouse_isr(void);
extern void timer_isr(void);

void irq_handler(int_frame_t *frame) {
    u8 irq = frame->int_no - IRQ_BASE;
    
    /* Send EOI to PIC before handling to allow nesting */
    if (irq >= 8) {
        outb(0xA0, 0x20);
    }
    outb(0x20, 0x20);
    
    switch (irq) {
    case 0:  /* PIT Timer */
        scheduler_tick();
        break;
    case 1:  /* Keyboard */
        keyboard_isr();
        break;
    case 12: /* Mouse */
        mouse_isr();
        break;
    case 14: /* Primary ATA */
    case 15: /* Secondary ATA */
        /* Disk IRQ handled by driver */
        break;
    default:
        break;
    }
    
    /* Check if we need to reschedule */
    task_t *current = task_get_current();
    if (current && current->state == TASK_STATE_READY) {
        /* A higher priority task may be ready */
    }
}
