/* ZaroOS - IDT (Interrupt Descriptor Table) */
#ifndef ZAROOS_IDT_H
#define ZAROOS_IDT_H

#include "types.h"

#define IDT_GATE_TASK      0x5
#define IDT_GATE_INT16     0x6
#define IDT_GATE_TRAP16    0x7
#define IDT_GATE_INT       0xE
#define IDT_GATE_TRAP      0xF
#define IDT_FLAG_PRESENT   0x80
#define IDT_FLAG_RING0     (0 << 5)
#define IDT_FLAG_RING1     (1 << 5)
#define IDT_FLAG_RING2     (2 << 5)
#define IDT_FLAG_RING3     (3 << 5)

#define IRQ_BASE 32

/* Interrupt vectors */
#define INT_DIV_BY_ZERO    0
#define INT_DEBUG          1
#define INT_NMI            2
#define INT_BREAKPOINT     3
#define INT_OVERFLOW       4
#define INT_BOUND_RANGE    5
#define INT_INVALID_OPCODE 6
#define INT_DEVICE_NA      7
#define INT_DOUBLE_FAULT   8
#define INT_COPROC_SEG     9
#define INT_INVALID_TSS    10
#define INT_SEG_NP         11
#define INT_STACK_FAULT    12
#define INT_GPF            13
#define INT_PAGE_FAULT     14
#define INT_FPU_ERROR      16
#define INT_ALIGNMENT      17
#define INT_MACHINE_CHECK  18
#define INT_SIMD           19

#define INT_SYSCALL        0x80
#define INT_APIC_TIMER     0x20
#define INT_APIC_SPURIOUS  0xFF

typedef struct __attribute__((packed)) {
    u16 base_low;
    u16 selector;
    u8  ist;
    u8  flags;
    u16 base_mid;
    u32 base_high;
    u32 reserved;
} idt_entry_t;

typedef struct __attribute__((packed)) {
    u16 limit;
    u64 base;
} idt_ptr_t;

/* Interrupt frame pushed by CPU on exception */
typedef struct __attribute__((packed)) {
    u64 r15, r14, r13, r12, r11, r10, r9, r8;
    u64 rbp, rdi, rsi, rdx, rcx, rbx, rax;
    u64 int_no, err_code;
    u64 rip, cs, rflags, rsp, ss;
} int_frame_t;

typedef void (*isr_handler_t)(int_frame_t *frame);

void idt_init(void);
void idt_set_gate(u8 vector, u64 base, u16 selector, u8 flags);
void isr_register_handler(u8 vector, isr_handler_t handler);
void syscall_init(void);

/* PIC handling */
void pic_remap(u8 master_offset, u8 slave_offset);
void pic_mask_all(void);
void pic_set_mask(u8 irq);
void pic_clear_mask(u8 irq);
void pic_send_eoi(u8 irq);

#endif
