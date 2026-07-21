/* ZaroOS - Virtual Memory Manager (4-level x86_64 paging) */
#include "types.h"
#include "mm.h"
#include "sched.h"

static vmm_context_t kernel_context;
static vmm_context_t *current_context;

/* Allocate a new page table */
static page_table_t *vmm_alloc_table(void) {
    phys_addr_t phys = pmm_alloc_block();
    if (!phys) {
        kprintf("[VMM] Failed to allocate page table!\n");
        return NULL;
    }
    
    page_table_t *table = (page_table_t *)(phys + KERNEL_BASE);
    memset(table, 0, PAGE_SIZE);
    return table;
}

/* Get the physical address of a page table entry (or allocate it) */
static page_table_t *vmm_get_or_create_table(page_table_t *parent, u64 index, bool allocate) {
    if (!(parent->entries[index] & VMM_PRESENT)) {
        if (!allocate) return NULL;
        
        page_table_t *new_table = vmm_alloc_table();
        if (!new_table) return NULL;
        
        parent->entries[index] = ((u64)(u64)new_table - KERNEL_BASE) |
                                  VMM_PRESENT | VMM_WRITABLE | VMM_USER;
    }
    
    phys_addr_t phys = VMM_PHYS_ADDR(parent->entries[index]);
    return (page_table_t *)(phys + KERNEL_BASE);
}

void vmm_init(void) {
    kprintf("[VMM] Initializing virtual memory manager...\n");
    
    /* Create kernel page tables */
    kernel_context.pml4 = vmm_alloc_table();
    kernel_context.pml4_phys = (phys_addr_t)kernel_context.pml4 - KERNEL_BASE;
    spinlock_init(&kernel_context.lock);
    
    /* Identity-map first 2MB for early kernel */
    page_pdp_t *pdp = vmm_get_or_create_table(
        (page_table_t *)kernel_context.pml4, 0, true);
    page_directory_t *pd = vmm_get_or_create_table(pdp, 0, true);
    
    /* Map first 2MB as 2MB huge pages */
    pd->entries[0] = 0x0 | VMM_PRESENT | VMM_WRITABLE | VMM_HUGE;
    
    /* Map kernel at higher half (0xFFFFFFFF80000000) */
    u64 pml4_idx = PML4_INDEX(KERNEL_BASE);
    page_pdp_t *k_pdp = vmm_get_or_create_table(
        (page_table_t *)kernel_context.pml4, pml4_idx, true);
    
    /* Map kernel to use the same physical pages as lower half */
    u64 pdp_idx = PDP_INDEX(KERNEL_BASE);
    page_directory_t *k_pd = vmm_get_or_create_table(k_pdp, pdp_idx, true);
    k_pd->entries[0] = 0x0 | VMM_PRESENT | VMM_WRITABLE | VMM_HUGE;
    
    /* Map framebuffer area */
    for (u64 i = 0; i < 64; i++) {
        u64 va = 0xFFFFF40000000000ULL + i * 0x200000;
        phys_addr_t pa = 0xFD000000 + i * 0x200000;
        
        pml4_idx = PML4_INDEX(va);
        page_pdp_t *fb_pdp = vmm_get_or_create_table(
            (page_table_t *)kernel_context.pml4, pml4_idx, true);
        
        pdp_idx = PDP_INDEX(va);
        page_directory_t *fb_pd = vmm_get_or_create_table(fb_pdp, pdp_idx, true);
        
        u64 pd_idx = PD_INDEX(va);
        fb_pd->entries[pd_idx] = pa | VMM_PRESENT | VMM_WRITABLE | VMM_HUGE;
    }
    
    /* Map kernel heap area */
    for (u64 va = KERNEL_HEAP_START; va < KERNEL_HEAP_START + 0x100000000ULL;
         va += 0x200000) {
        phys_addr_t pa = pmm_alloc_block();
        if (!pa) break;
        
        u64 pml4_i = PML4_INDEX(va);
        page_pdp_t *hp_pdp = vmm_get_or_create_table(
            (page_table_t *)kernel_context.pml4, pml4_i, true);
        
        u64 pdp_i = PDP_INDEX(va);
        page_directory_t *hp_pd = vmm_get_or_create_table(hp_pdp, pdp_i, true);
        
        u64 pd_i = PD_INDEX(va);
        hp_pd->entries[pd_i] = pa | VMM_PRESENT | VMM_WRITABLE | VMM_HUGE;
    }
    
    /* Switch to kernel page tables */
    vmm_switch_context(&kernel_context);
    current_context = &kernel_context;
    
    kprintf("[VMM] Virtual memory initialized, switching to higher half\n");
}

vmm_context_t *vmm_create_context(void) {
    vmm_context_t *ctx = kmalloc(sizeof(vmm_context_t));
    if (!ctx) return NULL;
    
    ctx->pml4 = vmm_alloc_table();
    if (!ctx->pml4) {
        kfree(ctx);
        return NULL;
    }
    
    ctx->pml4_phys = (phys_addr_t)ctx->pml4 - KERNEL_BASE;
    spinlock_init(&ctx->lock);
    
    /* Copy kernel space entries from kernel context */
    page_pml4_t *kernel_pml4 = kernel_context.pml4;
    for (u64 i = PML4_INDEX(KERNEL_BASE); i < 512; i++) {
        if (kernel_pml4->entries[i] & VMM_PRESENT) {
            ctx->pml4->entries[i] = kernel_pml4->entries[i];
        }
    }
    
    return ctx;
}

void vmm_destroy_context(vmm_context_t *ctx) {
    if (!ctx || ctx == &kernel_context) return;
    
    /* Free user page tables */
    for (u64 pml4_idx = 0; pml4_idx < PML4_INDEX(KERNEL_BASE); pml4_idx++) {
        if (ctx->pml4->entries[pml4_idx] & VMM_PRESENT) {
            phys_addr_t pdp_phys = VMM_PHYS_ADDR(ctx->pml4->entries[pml4_idx]);
            page_pdp_t *pdp = (page_pdp_t *)(pdp_phys + KERNEL_BASE);
            
            for (u64 pdp_idx = 0; pdp_idx < 512; pdp_idx++) {
                if (pdp->entries[pdp_idx] & VMM_PRESENT) {
                    phys_addr_t pd_phys = VMM_PHYS_ADDR(pdp->entries[pdp_idx]);
                    page_directory_t *pd = (page_directory_t *)(pd_phys + KERNEL_BASE);
                    
                    for (u64 pd_idx = 0; pd_idx < 512; pd_idx++) {
                        if (pd->entries[pd_idx] & VMM_PRESENT) {
                            if (!(pd->entries[pd_idx] & VMM_HUGE)) {
                                phys_addr_t pt_phys = VMM_PHYS_ADDR(pd->entries[pd_idx]);
                                page_table_t *pt = (page_table_t *)(pt_phys + KERNEL_BASE);
                                
                                for (u64 pt_idx = 0; pt_idx < 512; pt_idx++) {
                                    if (pt->entries[pt_idx] & VMM_PRESENT) {
                                        phys_addr_t page_phys = VMM_PHYS_ADDR(pt->entries[pt_idx]);
                                        pmm_free_block(page_phys);
                                    }
                                }
                                pmm_free_block(pt_phys);
                            } else {
                                phys_addr_t huge_phys = VMM_PHYS_ADDR(pd->entries[pd_idx]);
                                pmm_free_block(huge_phys);
                            }
                        }
                    }
                    pmm_free_block(pd_phys);
                }
            }
            pmm_free_block(pdp_phys);
        }
    }
    
    pmm_free_block(ctx->pml4_phys);
    kfree(ctx);
}

void vmm_switch_context(vmm_context_t *ctx) {
    if (ctx && ctx->pml4_phys) {
        write_cr3(ctx->pml4_phys);
        current_context = ctx;
    }
}

vmm_context_t *vmm_get_current_context(void) {
    return current_context;
}

bool vmm_map_page(vmm_context_t *ctx, virt_addr_t va, phys_addr_t pa, u64 flags) {
    if (!ctx) ctx = current_context;
    if (!ctx) return false;
    
    spinlock_acquire(&ctx->lock);
    
    page_pdp_t *pdp = vmm_get_or_create_table(
        (page_table_t *)ctx->pml4, PML4_INDEX(va), true);
    if (!pdp) { spinlock_release(&ctx->lock); return false; }
    
    page_directory_t *pd = vmm_get_or_create_table(pdp, PDP_INDEX(va), true);
    if (!pd) { spinlock_release(&ctx->lock); return false; }
    
    page_table_t *pt = vmm_get_or_create_table(pd, PD_INDEX(va), true);
    if (!pt) { spinlock_release(&ctx->lock); return false; }
    
    pt->entries[PT_INDEX(va)] = (pa & PAGE_MASK) | (flags & 0xFFF) | VMM_PRESENT;
    
    /* Invalidate TLB for this address */
    __asm__ volatile ("invlpg (%0)" :: "r"(va) : "memory");
    
    spinlock_release(&ctx->lock);
    return true;
}

bool vmm_map_pages(vmm_context_t *ctx, virt_addr_t va, phys_addr_t pa, u32 count, u64 flags) {
    for (u32 i = 0; i < count; i++) {
        if (!vmm_map_page(ctx, va + i * PAGE_SIZE, pa + i * PAGE_SIZE, flags)) {
            return false;
        }
    }
    return true;
}

void vmm_unmap_page(vmm_context_t *ctx, virt_addr_t va) {
    if (!ctx) ctx = current_context;
    if (!ctx) return;
    
    spinlock_acquire(&ctx->lock);
    
    page_pdp_t *pdp = vmm_get_or_create_table(
        (page_table_t *)ctx->pml4, PML4_INDEX(va), false);
    if (!pdp) { spinlock_release(&ctx->lock); return; }
    
    page_directory_t *pd = vmm_get_or_create_table(pdp, PDP_INDEX(va), false);
    if (!pd) { spinlock_release(&ctx->lock); return; }
    
    if (pd->entries[PD_INDEX(va)] & VMM_HUGE) {
        pd->entries[PD_INDEX(va)] = 0;
    } else {
        page_table_t *pt = vmm_get_or_create_table(pd, PD_INDEX(va), false);
        if (pt) {
            pt->entries[PT_INDEX(va)] = 0;
        }
    }
    
    __asm__ volatile ("invlpg (%0)" :: "r"(va) : "memory");
    spinlock_release(&ctx->lock);
}

void vmm_unmap_pages(vmm_context_t *ctx, virt_addr_t va, u32 count) {
    for (u32 i = 0; i < count; i++) {
        vmm_unmap_page(ctx, va + i * PAGE_SIZE);
    }
}

phys_addr_t vmm_virt_to_phys(vmm_context_t *ctx, virt_addr_t va) {
    if (!ctx) ctx = current_context;
    if (!ctx) return 0;
    
    spinlock_acquire(&ctx->lock);
    
    page_pdp_t *pdp = vmm_get_or_create_table(
        (page_table_t *)ctx->pml4, PML4_INDEX(va), false);
    if (!pdp) { spinlock_release(&ctx->lock); return 0; }
    
    page_directory_t *pd = vmm_get_or_create_table(pdp, PDP_INDEX(va), false);
    if (!pd) { spinlock_release(&ctx->lock); return 0; }
    
    phys_addr_t phys;
    if (pd->entries[PD_INDEX(va)] & VMM_HUGE) {
        phys = VMM_PHYS_ADDR(pd->entries[PD_INDEX(va)]);
        phys += va & 0x1FFFFF; /* Offset within 2MB page */
    } else {
        page_table_t *pt = vmm_get_or_create_table(pd, PD_INDEX(va), false);
        if (!pt) { spinlock_release(&ctx->lock); return 0; }
        
        if (!(pt->entries[PT_INDEX(va)] & VMM_PRESENT)) {
            spinlock_release(&ctx->lock);
            return 0;
        }
        phys = VMM_PHYS_ADDR(pt->entries[PT_INDEX(va)]);
        phys += va & 0xFFF;
    }
    
    spinlock_release(&ctx->lock);
    return phys;
}

bool vmm_alloc_pages(vmm_context_t *ctx, virt_addr_t va, u32 count, u64 flags) {
    for (u32 i = 0; i < count; i++) {
        phys_addr_t pa = pmm_alloc_block();
        if (!pa) return false;
        
        if (!vmm_map_page(ctx, va + i * PAGE_SIZE, pa, flags)) {
            pmm_free_block(pa);
            return false;
        }
    }
    return true;
}

void vmm_free_pages(vmm_context_t *ctx, virt_addr_t va, u32 count) {
    for (u32 i = 0; i < count; i++) {
        virt_addr_t addr = va + i * PAGE_SIZE;
        phys_addr_t pa = vmm_virt_to_phys(ctx, addr);
        vmm_unmap_page(ctx, addr);
        if (pa) {
            pmm_free_block(pa);
        }
    }
}
