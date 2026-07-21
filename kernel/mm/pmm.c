/* ZaroOS - Physical Memory Manager (Bitmap-based) */
#include "types.h"
#include "mm.h"

static pmm_state_t pmm_state;
static u8 pmm_bitmap[PMM_BITMAP_SIZE] __attribute__((aligned(PAGE_SIZE)));

void pmm_init(u64 total_memory, u64 *reserved_regions, u32 region_count) {
    pmm_state.bitmap = pmm_bitmap;
    pmm_state.total_blocks = total_memory / PMM_BLOCK_SIZE;
    pmm_state.total_memory = total_memory;
    spinlock_init(&pmm_state.lock);
    
    /* Mark all blocks as used initially */
    memset(pmm_bitmap, 0xFF, PMM_BITMAP_SIZE);
    
    /* Calculate needed bitmap size */
    u64 bitmap_blocks = (pmm_state.total_blocks + 7) / 8;
    u64 bitmap_bytes = (bitmap_blocks + PAGE_SIZE - 1) / PAGE_SIZE;
    
    /* Mark kernel area (0 - 4MB) as used */
    pmm_mark_used(0, 1024); /* First 4MB for kernel */
    
    /* Mark bitmap as used */
    pmm_mark_used((phys_addr_t)pmm_bitmap, bitmap_bytes);
    
    /* Mark reserved regions */
    for (u32 i = 0; i < region_count; i += 2) {
        if (i + 1 < region_count) {
            phys_addr_t start = reserved_regions[i];
            u64 length = reserved_regions[i + 1] - start;
            u32 blocks = (length + PMM_BLOCK_SIZE - 1) / PMM_BLOCK_SIZE;
            pmm_mark_used(start, blocks);
            kprintf("[PMM] Reserved region: 0x%016llX - 0x%016llX (%d blocks)\n",
                    start, reserved_regions[i + 1], blocks);
        }
    }
    
    /* Mark everything above total memory as used */
    if (pmm_state.total_blocks < PMM_MAX_BLOCKS) {
        for (u64 i = pmm_state.total_blocks; i < PMM_MAX_BLOCKS; i++) {
            u64 byte = i / 8;
            u8  bit  = i % 8;
            pmm_bitmap[byte] |= (1 << bit);
        }
    }
    
    /* Count free blocks from 1MB upward (after kernel) */
    pmm_state.free_blocks = 0;
    u64 start_block = (1 * 1024 * 1024) / PMM_BLOCK_SIZE; /* Start at 1MB */
    for (u64 i = start_block; i < pmm_state.total_blocks; i++) {
        u64 byte = i / 8;
        u8  bit  = i % 8;
        if (!(pmm_bitmap[byte] & (1 << bit))) {
            pmm_state.free_blocks++;
        }
    }
    
    kprintf("[PMM] Physical memory manager initialized:\n");
    kprintf("[PMM]   Total memory: %llu MB\n", total_memory / (1024 * 1024));
    kprintf("[PMM]   Total blocks: %llu\n", pmm_state.total_blocks);
    kprintf("[PMM]   Free blocks:  %llu (%.2f MB)\n",
            pmm_state.free_blocks,
            (f64)pmm_state.free_blocks * PMM_BLOCK_SIZE / (1024 * 1024));
}

phys_addr_t pmm_alloc_block(void) {
    spinlock_acquire(&pmm_state.lock);
    
    for (u64 i = 0; i < pmm_state.total_blocks; i++) {
        u64 byte = i / 8;
        u8  bit  = i % 8;
        
        if (!(pmm_bitmap[byte] & (1 << bit))) {
            pmm_bitmap[byte] |= (1 << bit);
            pmm_state.free_blocks--;
            spinlock_release(&pmm_state.lock);
            return i * PMM_BLOCK_SIZE;
        }
    }
    
    spinlock_release(&pmm_state.lock);
    kprintf("[PMM] ERROR: No free physical blocks!\n");
    return 0;
}

phys_addr_t pmm_alloc_blocks(u32 count) {
    spinlock_acquire(&pmm_state.lock);
    
    /* Find a contiguous run */
    u64 run_start = 0;
    u32 run_len = 0;
    
    for (u64 i = 0; i < pmm_state.total_blocks; i++) {
        u64 byte = i / 8;
        u8  bit  = i % 8;
        
        if (!(pmm_bitmap[byte] & (1 << bit))) {
            if (run_len == 0) run_start = i;
            run_len++;
            
            if (run_len >= count) {
                /* Found contiguous run, mark as used */
                for (u32 j = 0; j < count; j++) {
                    u64 idx = run_start + j;
                    u64 b = idx / 8;
                    u8  bt = idx % 8;
                    pmm_bitmap[b] |= (1 << bt);
                }
                pmm_state.free_blocks -= count;
                spinlock_release(&pmm_state.lock);
                return run_start * PMM_BLOCK_SIZE;
            }
        } else {
            run_start = 0;
            run_len = 0;
        }
    }
    
    spinlock_release(&pmm_state.lock);
    kprintf("[PMM] ERROR: Cannot allocate %d contiguous blocks!\n", count);
    return 0;
}

void pmm_free_block(phys_addr_t addr) {
    u64 block = addr / PMM_BLOCK_SIZE;
    if (block >= pmm_state.total_blocks) return;
    
    spinlock_acquire(&pmm_state.lock);
    u64 byte = block / 8;
    u8  bit  = block % 8;
    pmm_bitmap[byte] &= ~(1 << bit);
    pmm_state.free_blocks++;
    spinlock_release(&pmm_state.lock);
}

void pmm_free_blocks(phys_addr_t addr, u32 count) {
    spinlock_acquire(&pmm_state.lock);
    u64 block = addr / PMM_BLOCK_SIZE;
    
    for (u32 i = 0; i < count; i++) {
        u64 idx = block + i;
        if (idx < pmm_state.total_blocks) {
            u64 byte = idx / 8;
            u8  bit  = idx % 8;
            pmm_bitmap[byte] &= ~(1 << bit);
            pmm_state.free_blocks++;
        }
    }
    spinlock_release(&pmm_state.lock);
}

void pmm_mark_used(phys_addr_t addr, u32 count) {
    spinlock_acquire(&pmm_state.lock);
    u64 block = addr / PMM_BLOCK_SIZE;
    for (u32 i = 0; i < count; i++) {
        u64 idx = block + i;
        if (idx < pmm_state.total_blocks) {
            u64 byte = idx / 8;
            u8  bit  = idx % 8;
            pmm_bitmap[byte] |= (1 << bit);
        }
    }
    spinlock_release(&pmm_state.lock);
}

void pmm_mark_free(phys_addr_t addr, u32 count) {
    spinlock_acquire(&pmm_state.lock);
    u64 block = addr / PMM_BLOCK_SIZE;
    for (u32 i = 0; i < count; i++) {
        u64 idx = block + i;
        if (idx < pmm_state.total_blocks) {
            u64 byte = idx / 8;
            u8  bit  = idx % 8;
            pmm_bitmap[byte] &= ~(1 << bit);
        }
    }
    spinlock_release(&pmm_state.lock);
}

bool pmm_is_used(phys_addr_t addr) {
    u64 block = addr / PMM_BLOCK_SIZE;
    if (block >= pmm_state.total_blocks) return true;
    u64 byte = block / 8;
    u8  bit  = block % 8;
    return (pmm_bitmap[byte] & (1 << bit)) != 0;
}

u64 pmm_get_free_memory(void) {
    return pmm_state.free_blocks * PMM_BLOCK_SIZE;
}
