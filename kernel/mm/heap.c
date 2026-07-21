/* ZaroOS - Kernel Heap Allocator (dlmalloc-style) */
#include "types.h"
#include "mm.h"

/* Block header for allocated and free blocks */
typedef struct heap_block {
    u64 size;           /* Block size including header (bit 0 = in-use) */
    struct heap_block *prev;  /* Previous free block */
    struct heap_block *next;  /* Next free block */
} heap_block_t;

#define HEAP_BLOCK_SIZE    sizeof(heap_block_t)
#define HEAP_MIN_ALLOC     16
#define HEAP_ALIGNMENT     16

/* Free list bins (power of 2 sizes) */
#define HEAP_BIN_COUNT     32
#define HEAP_MAX_BIN_SIZE  4096

static heap_block_t *free_lists[HEAP_BIN_COUNT];
static u64 heap_start;
static u64 heap_end;
static u64 heap_max;
static spinlock_t heap_lock;
static u64 heap_total;
static u64 heap_used;

static u32 heap_get_bin(u64 size) {
    if (size <= 16) return 0;
    u32 bin = 0;
    while (size > 16 && bin < HEAP_BIN_COUNT - 1) {
        size >>= 1;
        bin++;
    }
    return bin;
}

static void heap_insert_free(heap_block_t *block) {
    u32 bin = heap_get_bin(block->size & ~1ULL);
    block->next = free_lists[bin];
    block->prev = NULL;
    if (free_lists[bin]) {
        free_lists[bin]->prev = block;
    }
    free_lists[bin] = block;
}

static void heap_remove_free(heap_block_t *block) {
    if (block->prev) {
        block->prev->next = block->next;
    } else {
        u32 bin = heap_get_bin(block->size & ~1ULL);
        free_lists[bin] = block->next;
    }
    if (block->next) {
        block->next->prev = block->prev;
    }
}

static heap_block_t *heap_find_free(u64 size) {
    u32 start_bin = heap_get_bin(size);
    
    for (u32 bin = start_bin; bin < HEAP_BIN_COUNT; bin++) {
        heap_block_t *block = free_lists[bin];
        while (block) {
            if ((block->size & ~1ULL) >= size) {
                return block;
            }
            block = block->next;
        }
    }
    return NULL;
}

static heap_block_t *heap_expand(u64 size) {
    u64 pages = (size + PAGE_SIZE - 1) / PAGE_SIZE;
    u64 va = heap_end;
    
    if (va + pages * PAGE_SIZE > heap_max) {
        return NULL;
    }
    
    if (!vmm_alloc_pages(NULL, va, pages, VMM_PRESENT | VMM_WRITABLE)) {
        return NULL;
    }
    
    heap_block_t *block = (heap_block_t *)va;
    block->size = pages * PAGE_SIZE;
    heap_end += pages * PAGE_SIZE;
    heap_total += pages * PAGE_SIZE;
    
    return block;
}

static void heap_split(heap_block_t *block, u64 size) {
    u64 remaining = (block->size & ~1ULL) - size;
    
    if (remaining >= HEAP_BLOCK_SIZE + HEAP_MIN_ALLOC) {
        block->size = size | (block->size & 1);
        
        heap_block_t *new_block = (heap_block_t *)((u8 *)block + size);
        new_block->size = remaining;
        heap_insert_free(new_block);
    }
}

static heap_block_t *heap_coalesce(heap_block_t *block) {
    /* Try to merge with next block */
    heap_block_t *next = (heap_block_t *)((u8 *)block + (block->size & ~1ULL));
    
    if ((u64)next < heap_end && !(next->size & 1)) {
        heap_remove_free(next);
        block->size = (block->size & 1) | ((block->size & ~1ULL) + (next->size & ~1ULL));
    }
    
    /* Try to merge with previous block (not implemented fully) */
    
    return block;
}

void heap_init(void) {
    memset(free_lists, 0, sizeof(free_lists));
    spinlock_init(&heap_lock);
    
    heap_start = KERNEL_HEAP_START;
    heap_end = heap_start;
    heap_max = heap_start + 0x40000000; /* 1GB max */
    heap_total = 0;
    heap_used = 0;
    
    /* Initial expansion */
    heap_block_t *first = heap_expand(0x100000); /* 1MB initial */
    if (first) {
        first->size |= 1; /* Mark as used for header */
        heap_block_t *free_block = (heap_block_t *)((u8 *)first + HEAP_BLOCK_SIZE);
        free_block->size = 0x100000 - HEAP_BLOCK_SIZE;
        heap_insert_free(free_block);
    }
    
    kprintf("[HEAP] Kernel heap initialized at 0x%016llX\n", heap_start);
}

void *kmalloc(size_t size) {
    if (size == 0) return NULL;
    
    /* Align size */
    size = ALIGN_UP(size + HEAP_BLOCK_SIZE, HEAP_ALIGNMENT);
    if (size < HEAP_MIN_ALLOC) size = HEAP_MIN_ALLOC;
    
    spinlock_acquire(&heap_lock);
    
    /* Find free block */
    heap_block_t *block = heap_find_free(size);
    
    if (!block) {
        /* Expand heap */
        u64 expand_size = MAX(size, 0x10000);
        block = heap_expand(expand_size);
        if (!block) {
            spinlock_release(&heap_lock);
            kprintf("[HEAP] Out of memory! Requested: %llu bytes\n", size);
            return NULL;
        }
        block->size = expand_size;
        heap_insert_free(block);
        block = block; /* Block is now the expansion */
    }
    
    /* Remove from free list */
    heap_remove_free(block);
    
    /* Split if needed */
    heap_split(block, size);
    
    /* Mark as used */
    block->size |= 1;
    heap_used += block->size & ~1ULL;
    
    spinlock_release(&heap_lock);
    
    /* Return pointer to data area */
    return (void *)((u8 *)block + HEAP_BLOCK_SIZE);
}

void *kcalloc(size_t nmemb, size_t size) {
    size_t total = nmemb * size;
    void *ptr = kmalloc(total);
    if (ptr) {
        memset(ptr, 0, total);
    }
    return ptr;
}

void *krealloc(void *ptr, size_t new_size) {
    if (!ptr) return kmalloc(new_size);
    if (new_size == 0) { kfree(ptr); return NULL; }
    
    heap_block_t *block = (heap_block_t *)((u8 *)ptr - HEAP_BLOCK_SIZE);
    u64 old_size = (block->size & ~1ULL) - HEAP_BLOCK_SIZE;
    
    if (new_size <= old_size) return ptr;
    
    void *new_ptr = kmalloc(new_size);
    if (new_ptr) {
        memcpy(new_ptr, ptr, old_size);
        kfree(ptr);
    }
    return new_ptr;
}

void kfree(void *ptr) {
    if (!ptr) return;
    
    heap_block_t *block = (heap_block_t *)((u8 *)ptr - HEAP_BLOCK_SIZE);
    
    if (!(block->size & 1)) {
        kprintf("[HEAP] Double free detected at %p!\n", ptr);
        return;
    }
    
    spinlock_acquire(&heap_lock);
    
    /* Mark as free */
    block->size &= ~1ULL;
    heap_used -= block->size;
    
    /* Coalesce with neighbors */
    block = heap_coalesce(block);
    
    /* Insert into free list */
    heap_insert_free(block);
    
    spinlock_release(&heap_lock);
}

void heap_stats(u64 *total, u64 *used, u64 *free) {
    if (total) *total = heap_total;
    if (used)  *used  = heap_used;
    if (free)  *free  = heap_total - heap_used;
}
