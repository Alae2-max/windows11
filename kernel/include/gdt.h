/* ZaroOS - GDT (Global Descriptor Table) */
#ifndef ZAROOS_GDT_H
#define ZAROOS_GDT_H

#include "types.h"

#define GDT_NULL        0
#define GDT_KERNEL_CODE 1
#define GDT_KERNEL_DATA 2
#define GDT_USER_CODE   3
#define GDT_USER_DATA   4
#define GDT_TSS         5

typedef struct __attribute__((packed)) {
    u16 limit_low;
    u16 base_low;
    u8  base_mid;
    u8  access;
    u8  limit_high : 4;
    u8  flags      : 4;
    u8  base_high;
} gdt_entry_t;

typedef struct __attribute__((packed)) {
    u16 limit;
    u64 base;
} gdt_ptr_t;

typedef struct __attribute__((packed)) {
    u32 reserved0;
    u64 rsp[3];
    u64 reserved1;
    u64 ist[7];
    u64 reserved2;
    u16 reserved3;
    u16 iopb_offset;
} tss_t;

void gdt_init(void);
void tss_init(void);
void gdt_set_tss(u64 addr);

#endif
