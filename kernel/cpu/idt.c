/* ZaroOS - IDT & Interrupt Handling */
#include "types.h"
#include "idt.h"

/* IDT entries (256 interrupts) */
static idt_entry_t idt_entries[256];
static idt_ptr_t   idt_ptr;

/* ISR handler table */
static isr_handler_t isr_handlers[256];

/* Exception names for debugging */
static const char *exception_names[] = {
    "Division by Zero",
    "Debug",
    "Non-maskable Interrupt",
    "Breakpoint",
    "Overflow",
    "Bound Range Exceeded",
    "Invalid Opcode",
    "Device Not Available",
    "Double Fault",
    "Coprocessor Segment Overrun",
    "Invalid TSS",
    "Segment Not Present",
    "Stack-Segment Fault",
    "General Protection Fault",
    "Page Fault",
    "Reserved",
    "x87 Floating-Point Exception",
    "Alignment Check",
    "Machine Check",
    "SIMD Floating-Point Exception",
    "Virtualization Exception",
    "Control Protection Exception",
    "Reserved", "Reserved", "Reserved", "Reserved", "Reserved", "Reserved",
    "Hypervisor Injection Exception",
    "VMM Communication Exception",
    "Security Exception",
    "Reserved"
};

/* Assembly ISR stubs */
extern void isr_stub_0(void);
extern void isr_stub_1(void);
extern void isr_stub_2(void);
extern void isr_stub_3(void);
extern void isr_stub_4(void);
extern void isr_stub_5(void);
extern void isr_stub_6(void);
extern void isr_stub_7(void);
extern void isr_stub_8(void);
extern void isr_stub_9(void);
extern void isr_stub_10(void);
extern void isr_stub_11(void);
extern void isr_stub_12(void);
extern void isr_stub_13(void);
extern void isr_stub_14(void);
extern void isr_stub_15(void);
extern void isr_stub_16(void);
extern void isr_stub_17(void);
extern void isr_stub_18(void);
extern void isr_stub_19(void);
extern void isr_stub_20(void);
extern void isr_stub_21(void);
extern void isr_stub_22(void);
extern void isr_stub_23(void);
extern void isr_stub_24(void);
extern void isr_stub_25(void);
extern void isr_stub_26(void);
extern void isr_stub_27(void);
extern void isr_stub_28(void);
extern void isr_stub_29(void);
extern void isr_stub_30(void);
extern void isr_stub_31(void);

/* IRQ stubs */
extern void irq_stub_0(void);
extern void irq_stub_1(void);
extern void irq_stub_2(void);
extern void irq_stub_3(void);
extern void irq_stub_4(void);
extern void irq_stub_5(void);
extern void irq_stub_6(void);
extern void irq_stub_7(void);
extern void irq_stub_8(void);
extern void irq_stub_9(void);
extern void irq_stub_10(void);
extern void irq_stub_11(void);
extern void irq_stub_12(void);
extern void irq_stub_13(void);
extern void irq_stub_14(void);
extern void irq_stub_15(void);

/* Syscall stubs */
extern void syscall_stub(void);

/* Array of ISR stubs */
static void *isr_stubs[] = {
    isr_stub_0,  isr_stub_1,  isr_stub_2,  isr_stub_3,
    isr_stub_4,  isr_stub_5,  isr_stub_6,  isr_stub_7,
    isr_stub_8,  isr_stub_9,  isr_stub_10, isr_stub_11,
    isr_stub_12, isr_stub_13, isr_stub_14, isr_stub_15,
    isr_stub_16, isr_stub_17, isr_stub_18, isr_stub_19,
    isr_stub_20, isr_stub_21, isr_stub_22, isr_stub_23,
    isr_stub_24, isr_stub_25, isr_stub_26, isr_stub_27,
    isr_stub_28, isr_stub_29, isr_stub_30, isr_stub_31,
};

static void *irq_stubs[] = {
    irq_stub_0,  irq_stub_1,  irq_stub_2,  irq_stub_3,
    irq_stub_4,  irq_stub_5,  irq_stub_6,  irq_stub_7,
    irq_stub_8,  irq_stub_9,  irq_stub_10, irq_stub_11,
    irq_stub_12, irq_stub_13, irq_stub_14, irq_stub_15,
};

void idt_set_gate(u8 vector, u64 base, u16 selector, u8 flags) {
    idt_entries[vector].base_low  = base & 0xFFFF;
    idt_entries[vector].base_mid  = (base >> 16) & 0xFFFF;
    idt_entries[vector].base_high = (base >> 32) & 0xFFFFFFFF;
    idt_entries[vector].selector  = selector;
    idt_entries[vector].ist       = 0;
    idt_entries[vector].flags     = flags | IDT_FLAG_PRESENT;
    idt_entries[vector].reserved  = 0;
}

/* PIC (8259A) remapping */
void pic_remap(u8 master_offset, u8 slave_offset) {
    u8 m1 = inb(0x21);
    u8 s1 = inb(0xA1);
    
    /* ICW1: Start initialization */
    outb(0x20, 0x11);
    io_wait();
    outb(0xA0, 0x11);
    io_wait();
    
    /* ICW2: Set vector offsets */
    outb(0x21, master_offset);
    io_wait();
    outb(0xA1, slave_offset);
    io_wait();
    
    /* ICW3: Cascade wiring */
    outb(0x21, 0x04);  /* Master has slave on IRQ2 */
    io_wait();
    outb(0xA1, 0x02);  /* Slave ID */
    io_wait();
    
    /* ICW4: x86 mode */
    outb(0x21, 0x01);
    io_wait();
    outb(0xA1, 0x01);
    io_wait();
    
    /* Restore masks */
    outb(0x21, m1);
    outb(0xA1, s1);
}

void pic_mask_all(void) {
    outb(0x21, 0xFF);
    outb(0xA1, 0xFF);
}

void pic_set_mask(u8 irq) {
    u16 port;
    u8 value;
    
    if (irq < 8) {
        port = 0x21;
    } else {
        port = 0xA1;
        irq -= 8;
    }
    value = inb(port) | (1 << irq);
    outb(port, value);
}

void pic_clear_mask(u8 irq) {
    u16 port;
    u8 value;
    
    if (irq < 8) {
        port = 0x21;
    } else {
        port = 0xA1;
        irq -= 8;
    }
    value = inb(port) & ~(1 << irq);
    outb(port, value);
}

void pic_send_eoi(u8 irq) {
    if (irq >= 8) {
        outb(0xA0, 0x20);
    }
    outb(0x20, 0x20);
}

/* Generic exception handler */
static void exception_handler(int_frame_t *frame) {
    if (frame->int_no < 32) {
        kprintf("\n!!! EXCEPTION: %s (vector %d) !!!\n",
                exception_names[frame->int_no], frame->int_no);
        
        if (frame->int_no == INT_PAGE_FAULT) {
            u64 cr2;
            __asm__ volatile ("mov %%cr2, %0" : "=r"(cr2));
            u64 error = frame->err_code;
            kprintf("  Page fault at virtual address: 0x%016llX\n", cr2);
            kprintf("  Error code: 0x%04llX (%s%s%s%s)\n", error,
                    (error & 0x1) ? "protection violation" : "non-present page",
                    (error & 0x2) ? ", write" : ", read",
                    (error & 0x4) ? ", user-mode" : ", kernel-mode",
                    (error & 0x8) ? ", reserved bit set" : "");
        }
        
        kprintf("  RIP: 0x%016llX  CS: 0x%04llX  RFLAGS: 0x%016llX\n",
                frame->rip, frame->cs, frame->rflags);
        kprintf("  RSP: 0x%016llX  SS: 0x%04llX\n",
                frame->rsp, frame->ss);
        kprintf("  RAX: 0x%016llX  RBX: 0x%016llX  RCX: 0x%016llX  RDX: 0x%016llX\n",
                frame->rax, frame->rbx, frame->rcx, frame->rdx);
        kprintf("  RSI: 0x%016llX  RDI: 0x%016llX  RBP: 0x%016llX\n",
                frame->rsi, frame->rdi, frame->rbp);
        kprintf("  R8:  0x%016llX  R9:  0x%016llX  R10: 0x%016llX  R11: 0x%016llX\n",
                frame->r8, frame->r9, frame->r10, frame->r11);
        kprintf("  R12: 0x%016llX  R13: 0x%016llX  R14: 0x%016llX  R15: 0x%016llX\n\n",
                frame->r12, frame->r13, frame->r14, frame->r15);
        
        /* If the exception happened in user space, kill the process */
        if (frame->cs == 0x1B) { /* User code segment */
            task_t *current = task_get_current();
            if (current) {
                kprintf("  Terminating process: %s (PID %d)\n", current->name, current->id);
                task_exit(-1);
            }
        } else {
            /* Kernel exception: panic */
            panic(exception_names[frame->int_no]);
        }
    }
    
    /* Call registered handler if any */
    if (isr_handlers[frame->int_no]) {
        isr_handlers[frame->int_no](frame);
    }
}

/* Main interrupt handler called from assembly stubs */
void isr_handler(int_frame_t *frame) {
    exception_handler(frame);
}

void isr_register_handler(u8 vector, isr_handler_t handler) {
    isr_handlers[vector] = handler;
}

void idt_init(void) {
    kprintf("[IDT] Setting up 256 interrupt gates...\n");
    
    /* Set up exception handlers (0-31) */
    for (u8 i = 0; i < 32; i++) {
        idt_set_gate(i, (u64)isr_stubs[i], 0x08, IDT_GATE_TRAP | IDT_FLAG_RING0);
    }
    
    /* Set up IRQ handlers (32-47) */
    pic_remap(IRQ_BASE, IRQ_BASE + 8);
    
    for (u8 i = 0; i < 16; i++) {
        idt_set_gate(IRQ_BASE + i, (u64)irq_stubs[i], 0x08, IDT_GATE_INT | IDT_FLAG_RING0);
    }
    
    /* Set up system call gate (0x80) */
    idt_set_gate(INT_SYSCALL, (u64)syscall_stub, 0x08, IDT_GATE_TRAP | IDT_FLAG_RING3);
    
    /* Load IDT */
    idt_ptr.limit = sizeof(idt_entries) - 1;
    idt_ptr.base  = (u64)&idt_entries;
    
    __asm__ volatile ("lidt (%0)" :: "r"(&idt_ptr) : "memory");
    
    /* Enable specific IRQs */
    pic_clear_mask(0);  /* Timer */
    pic_clear_mask(1);  /* Keyboard */
    pic_clear_mask(2);  /* Cascade */
    pic_clear_mask(12); /* Mouse */
    pic_clear_mask(14); /* Primary ATA */
    pic_clear_mask(15); /* Secondary ATA */
    
    kprintf("[IDT] Interrupt system ready\n");
}
