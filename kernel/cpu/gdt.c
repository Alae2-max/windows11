/* ZaroOS - GDT Implementation */
#include "types.h"
#include "gdt.h"

static gdt_entry_t gdt_entries[7];
static gdt_ptr_t   gdt_ptr;
static tss_t       kernel_tss __attribute__((aligned(16)));

extern void gdt_flush(u64 gdt_ptr_addr);

void gdt_init(void) {
    /* Null descriptor */
    gdt_entries[0].limit_low  = 0;
    gdt_entries[0].base_low   = 0;
    gdt_entries[0].base_mid   = 0;
    gdt_entries[0].access     = 0;
    gdt_entries[0].limit_high = 0;
    gdt_entries[0].flags      = 0;
    gdt_entries[0].base_high  = 0;
    
    /* Kernel code: ring 0, executable, read-only */
    gdt_entries[1].limit_low  = 0xFFFF;
    gdt_entries[1].base_low   = 0;
    gdt_entries[1].base_mid   = 0;
    gdt_entries[1].access     = 0x9A;  /* Present, ring0, exec/read */
    gdt_entries[1].limit_high = 0xF;
    gdt_entries[1].flags      = 0xA;   /* 64-bit code, 4K granularity */
    gdt_entries[1].base_high  = 0;
    
    /* Kernel data: ring 0, writable */
    gdt_entries[2].limit_low  = 0xFFFF;
    gdt_entries[2].base_low   = 0;
    gdt_entries[2].base_mid   = 0;
    gdt_entries[2].access     = 0x92;  /* Present, ring0, data/write */
    gdt_entries[2].limit_high = 0xF;
    gdt_entries[2].flags      = 0xC;   /* 32-bit data, 4K granularity */
    gdt_entries[2].base_high  = 0;
    
    /* User code: ring 3, executable, read-only */
    gdt_entries[3].limit_low  = 0xFFFF;
    gdt_entries[3].base_low   = 0;
    gdt_entries[3].base_mid   = 0;
    gdt_entries[3].access     = 0xFA;  /* Present, ring3, exec/read */
    gdt_entries[3].limit_high = 0xF;
    gdt_entries[3].flags      = 0xA;   /* 64-bit code, 4K granularity */
    gdt_entries[3].base_high  = 0;
    
    /* User data: ring 3, writable */
    gdt_entries[4].limit_low  = 0xFFFF;
    gdt_entries[4].base_low   = 0;
    gdt_entries[4].base_mid   = 0;
    gdt_entries[4].access     = 0xF2;  /* Present, ring3, data/write */
    gdt_entries[4].limit_high = 0xF;
    gdt_entries[4].flags      = 0xC;   /* 32-bit data, 4K granularity */
    gdt_entries[4].base_high  = 0;
    
    /* TSS descriptor (split into two 8-byte entries) */
    tss_init();
    
    gdt_ptr.limit = sizeof(gdt_entries) - 1;
    gdt_ptr.base  = (u64)&gdt_entries;
    
    __asm__ volatile (
        "lgdt (%0)\n"
        :
        : "r"(&gdt_ptr)
        : "memory"
    );
    
    /* Load TSS */
    __asm__ volatile ("ltr %%ax" :: "a"(GDT_TSS * 8));
}

void tss_init(void) {
    memset(&kernel_tss, 0, sizeof(kernel_tss));
    
    /* Set up TSS for interrupts that switch stacks */
    kernel_tss.rsp[0] = 0x90000;  /* Ring 0 stack */
    kernel_tss.rsp[1] = 0xA0000;  /* Ring 1 stack */
    kernel_tss.rsp[2] = 0xB0000;  /* Ring 2 stack */
    
    /* Set up IST entries for critical interrupts */
    kernel_tss.ist[0] = 0xC0000;  /* IST1 - Double fault */
    kernel_tss.ist[1] = 0xC4000;  /* IST2 - NMI */
    kernel_tss.ist[2] = 0xC8000;  /* IST3 - Machine check */
    
    kernel_tss.iopb_offset = sizeof(tss_t);
    
    u64 tss_base = (u64)&kernel_tss;
    gdt_set_tss(tss_base);
}

void gdt_set_tss(u64 addr) {
    u64 base = addr;
    u64 limit = sizeof(tss_t) - 1;
    
    /* TSS low */
    gdt_entries[5].limit_low  = limit & 0xFFFF;
    gdt_entries[5].base_low   = base & 0xFFFF;
    gdt_entries[5].base_mid   = (base >> 16) & 0xFF;
    gdt_entries[5].access     = 0x89;  /* Present, ring0, available TSS */
    gdt_entries[5].limit_high = (limit >> 16) & 0xF;
    gdt_entries[5].flags      = 0x0;
    gdt_entries[5].base_high  = (base >> 24) & 0xFF;
    
    /* TSS high (64-bit base extension) */
    gdt_entries[6].limit_low  = 0;
    gdt_entries[6].base_low   = 0;
    gdt_entries[6].base_mid   = 0;
    gdt_entries[6].access     = 0;
    gdt_entries[6].limit_high = 0;
    gdt_entries[6].flags      = 0;
    gdt_entries[6].base_high  = 0;
    
    /* Store 64-bit base in the two entries */
    *(u64 *)&gdt_entries[5] |= (base >> 32) << 56;
    *(u64 *)&gdt_entries[6] = (base >> 32) & 0xFFFFFFFF;
}
