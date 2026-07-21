/* ZaroOS - Memory Management */
#ifndef ZAROOS_MM_H
#define ZAROOS_MM_H

#include "types.h"

/* Physical Memory Manager */
#define PMM_BLOCK_SIZE     PAGE_SIZE
#define PMM_MAX_BLOCKS     1048576  /* 4GB of 4K pages */
#define PMM_BITMAP_SIZE    (PMM_MAX_BLOCKS / 8)

typedef struct {
    u8 *bitmap;
    u64 total_blocks;
    u64 free_blocks;
    u64 total_memory;
    spinlock_t lock;
} pmm_state_t;

void pmm_init(u64 total_memory, u64 *reserved_regions, u32 region_count);
phys_addr_t pmm_alloc_block(void);
phys_addr_t pmm_alloc_blocks(u32 count);
void pmm_free_block(phys_addr_t addr);
void pmm_free_blocks(phys_addr_t addr, u32 count);
void pmm_mark_used(phys_addr_t addr, u32 count);
void pmm_mark_free(phys_addr_t addr, u32 count);
bool pmm_is_used(phys_addr_t addr);
u64 pmm_get_free_memory(void);

/* Virtual Memory Manager */
#define VMM_PRESENT      (1ULL << 0)
#define VMM_WRITABLE     (1ULL << 1)
#define VMM_USER         (1ULL << 2)
#define VMM_WRITE_THROUGH (1ULL << 3)
#define VMM_CACHE_DISABLE (1ULL << 4)
#define VMM_ACCESSED     (1ULL << 5)
#define VMM_DIRTY        (1ULL << 6)
#define VMM_HUGE         (1ULL << 7)
#define VMM_GLOBAL       (1ULL << 8)
#define VMM_NX           (1ULL << 63)

typedef u64 page_entry_t;

typedef struct {
    page_entry_t entries[512];
} __attribute__((aligned(PAGE_SIZE))) page_table_t;

typedef page_table_t page_directory_t;
typedef page_table_t page_pdp_t;
typedef page_table_t page_pml4_t;

/* Virtual address decomposition for 4-level paging */
#define PML4_INDEX(va)   (((va) >> 39) & 0x1FF)
#define PDP_INDEX(va)    (((va) >> 30) & 0x1FF)
#define PD_INDEX(va)     (((va) >> 21) & 0x1FF)
#define PT_INDEX(va)     (((va) >> 12) & 0x1FF)

#define VMM_PHYS_ADDR(entry)  ((entry) & 0x000FFFFFFFFFF000ULL)

typedef struct {
    page_pml4_t *pml4;
    phys_addr_t pml4_phys;
    spinlock_t lock;
} vmm_context_t;

void vmm_init(void);
vmm_context_t *vmm_create_context(void);
void vmm_destroy_context(vmm_context_t *ctx);
void vmm_switch_context(vmm_context_t *ctx);
vmm_context_t *vmm_get_current_context(void);

bool vmm_map_page(vmm_context_t *ctx, virt_addr_t va, phys_addr_t pa, u64 flags);
bool vmm_map_pages(vmm_context_t *ctx, virt_addr_t va, phys_addr_t pa, u32 count, u64 flags);
void vmm_unmap_page(vmm_context_t *ctx, virt_addr_t va);
void vmm_unmap_pages(vmm_context_t *ctx, virt_addr_t va, u32 count);
phys_addr_t vmm_virt_to_phys(vmm_context_t *ctx, virt_addr_t va);
bool vmm_alloc_pages(vmm_context_t *ctx, virt_addr_t va, u32 count, u64 flags);
void vmm_free_pages(vmm_context_t *ctx, virt_addr_t va, u32 count);

/* Kernel Heap (kmalloc/kfree) */
void  heap_init(void);
void *kmalloc(size_t size);
void *kcalloc(size_t nmemb, size_t size);
void *krealloc(void *ptr, size_t new_size);
void  kfree(void *ptr);
void  heap_stats(u64 *total, u64 *used, u64 *free);

#endif
