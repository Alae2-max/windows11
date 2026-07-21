/* ZaroOS - Main Kernel Entry Point */
#include "types.h"
#include "gdt.h"
#include "idt.h"
#include "mm.h"
#include "sched.h"
#include "vfs.h"
#include "net.h"
#include "drivers.h"
#include "graphics.h"
#include "sound.h"
#include "security.h"
#include "ipc.h"

/* Serial port for early logging */
#define COM1_PORT 0x3F8

static bool serial_ready = false;

void serial_init(void) {
    outb(COM1_PORT + 1, 0x00);  /* Disable interrupts */
    outb(COM1_PORT + 3, 0x80);  /* Enable DLAB for baud rate */
    outb(COM1_PORT + 0, 0x03);  /* Baud rate low (38400 / 115200) */
    outb(COM1_PORT + 1, 0x00);  /* Baud rate high */
    outb(COM1_PORT + 3, 0x03);  /* 8 data bits, no parity, 1 stop bit */
    outb(COM1_PORT + 2, 0xC7);  /* Enable FIFO, clear, 14-byte threshold */
    outb(COM1_PORT + 4, 0x0B);  /* IRQs enabled, RTS/DSR set */
    serial_ready = true;
}

static void serial_write(char c) {
    if (!serial_ready) return;
    while ((inb(COM1_PORT + 5) & 0x20) == 0);
    outb(COM1_PORT, c);
}

void kprintf(const char *fmt, ...) {
    char buf[1024];
    __builtin_va_list args;
    __builtin_va_start(args, fmt);
    vsnprintf(buf, sizeof(buf), fmt, args);
    __builtin_va_end(args);
    
    for (char *p = buf; *p; p++) {
        serial_write(*p);
    }
}

void klog(const char *level, const char *fmt, ...) {
    char buf[1024];
    __builtin_va_list args;
    __builtin_va_start(args, fmt);
    vsnprintf(buf, sizeof(buf), fmt, args);
    __builtin_va_end(args);
    
    kprintf("[%s] %s\n", level, buf);
}

void panic(const char *msg) {
    cli();
    kprintf("\n!!! KERNEL PANIC: %s !!!\n", msg);
    
    /* Try to display on screen if framebuffer is up */
    framebuffer_t *fb = framebuffer_get();
    if (fb && fb->buffer) {
        for (u32 i = 0; i < fb->height; i++) {
            u32 row = (i < 50) ? 0xFF0000FF : 0xFF000000;
            for (u32 j = 0; j < fb->width; j++) {
                fb->buffer[i * fb->width + j] = row;
            }
        }
        gfx_set_font_color(COLOR_WHITE, COLOR_BLUE);
        gfx_put_string(10, 10, "KERNEL PANIC");
        gfx_put_string(10, 30, msg);
    }
    
    /* Halt forever */
    for (;;) { hlt(); }
}

/* Multiboot2 memory map parsing */
typedef struct __attribute__((packed)) {
    u64 base_addr;
    u64 length;
    u32 type;
    u32 reserved;
} multiboot_mmap_entry_t;

typedef struct __attribute__((packed)) {
    u32 total_size;
    u32 reserved;
    u8  tags[0];
} multiboot_info_t;

typedef struct __attribute__((packed)) {
    u32 type;
    u32 size;
} mb_tag_t;

typedef struct __attribute__((packed)) {
    u32 type;
    u32 size;
    u32 addr;
    u32 pitch;
    u32 width;
    u32 height;
    u8  bpp;
    u8  fb_type;
    u16 reserved;
} mb_fb_tag_t;

typedef struct __attribute__((packed)) {
    u32 type;
    u32 size;
    u32 entry_size;
    u32 entry_version;
    u8  entries[0];
} mb_mmap_tag_t;

/* Parse multiboot information */
static void parse_multiboot(u64 multiboot_addr) {
    multiboot_info_t *mbi = (multiboot_info_t *)(u64)multiboot_addr;
    
    if (multiboot_addr & 7) {
        kprintf("Warning: Multiboot info not aligned\n");
        return;
    }
    
    u32 total_size = mbi->total_size;
    u8 *tag_ptr = mbi->tags;
    u8 *tag_end = tag_ptr + total_size - 8;
    
    u64 total_memory = 0;
    u64 reserved_regions[64];
    u32 reserved_count = 0;
    
    /* Framebuffer address */
    u32 *fb_addr = NULL;
    u32 fb_width = 1024, fb_height = 768, fb_pitch = 0, fb_bpp = 32;
    
    while (tag_ptr < tag_end) {
        mb_tag_t *tag = (mb_tag_t *)tag_ptr;
        
        if (tag->type == 0) break; /* End tag */
        
        switch (tag->type) {
        case 6: { /* Memory map */
            mb_mmap_tag_t *mmap = (mb_mmap_tag_t *)tag;
            u32 entry_size = mmap->entry_size;
            u32 entry_count = (mmap->size - 16) / entry_size;
            
            for (u32 i = 0; i < entry_count; i++) {
                multiboot_mmap_entry_t *entry = 
                    (multiboot_mmap_entry_t *)(mmap->entries + i * entry_size);
                
                if (entry->type == 1) { /* Available */
                    total_memory += entry->length;
                } else {
                    /* Reserved */
                    if (reserved_count < 64) {
                        reserved_regions[reserved_count] = entry->base_addr;
                        reserved_count++;
                        reserved_regions[reserved_count] = entry->base_addr + entry->length;
                        reserved_count++;
                    }
                }
            }
            break;
        }
        case 8: { /* Framebuffer */
            mb_fb_tag_t *fb = (mb_fb_tag_t *)tag;
            fb_addr = (u32 *)(u64)fb->addr;
            fb_width = fb->width;
            fb_height = fb->height;
            fb_pitch = fb->pitch;
            fb_bpp = fb->bpp;
            
            kprintf("Framebuffer: %dx%d, bpp=%d, addr=%p\n",
                    fb_width, fb_height, fb_bpp, fb_addr);
            break;
        }
        }
        
        /* Next tag */
        tag_ptr += ((tag->size + 7) & ~7);
    }
    
    kprintf("Total memory: %llu MB\n", total_memory / (1024 * 1024));
    
    /* Initialize memory management */
    pmm_init(total_memory, reserved_regions, reserved_count);
    
    /* Initialize framebuffer */
    if (fb_addr) {
        framebuffer_init(fb_addr, fb_width, fb_height, fb_pitch, fb_bpp);
    }
}

/* Kernel main */
void kernel_main(u32 multiboot_magic, u64 multiboot_addr) {
    /* Initialize serial output immediately */
    serial_init();
    
    kprintf("\n");
    kprintf("╔══════════════════════════════════════════╗\n");
    kprintf("║        ZaroOS Kernel Boot Started        ║\n");
    kprintf("╠══════════════════════════════════════════╣\n");
    kprintf("║  Version:  1.0.0                         ║\n");
    kprintf("║  Arch:     x86_64                        ║\n");
    kprintf("║  Build:    %s %s                   ║\n", __DATE__, __TIME__);
    kprintf("╚══════════════════════════════════════════╝\n\n");
    
    /* 1. Parse multiboot info */
    kprintf("[INIT] Parsing multiboot info...\n");
    if (multiboot_magic == 0x36D76289) {
        parse_multiboot(multiboot_addr);
    }
    
    /* 2. Initialize GDT */
    kprintf("[INIT] Setting up GDT...\n");
    gdt_init();
    
    /* 3. Initialize IDT */
    kprintf("[INIT] Setting up IDT...\n");
    idt_init();
    
    /* 4. Initialize syscall interface */
    kprintf("[INIT] Setting up syscalls...\n");
    syscall_init();
    
    /* 5. Initialize virtual memory */
    kprintf("[INIT] Initializing virtual memory...\n");
    vmm_init();
    
    /* 6. Initialize kernel heap */
    kprintf("[INIT] Initializing kernel heap...\n");
    heap_init();
    
    /* 7. Initialize VFS */
    kprintf("[INIT] Initializing virtual file system...\n");
    vfs_init();
    
    /* 8. Initialize drivers */
    kprintf("[INIT] Initializing ATA disk driver...\n");
    ata_init();
    
    kprintf("[INIT] Initializing keyboard driver...\n");
    keyboard_init();
    
    kprintf("[INIT] Initializing mouse driver...\n");
    mouse_init();
    
    kprintf("[INIT] Initializing USB subsystem...\n");
    usb_init();
    
    /* 9. Initialize graphics */
    kprintf("[INIT] Initializing graphics...\n");
    
    /* 10. Initialize sound */
    kprintf("[INIT] Initializing sound subsystem...\n");
    sound_init();
    
    /* 11. Initialize network */
    kprintf("[INIT] Initializing network stack...\n");
    net_init();
    
    kprintf("[INIT] Initializing NIC driver...\n");
    e1000_init();
    
    kprintf("[INIT] Initializing Wi-Fi driver...\n");
    wifi_init();
    
    /* 12. Initialize security */
    kprintf("[INIT] Initializing user management...\n");
    users_init();
    
    kprintf("[INIT] Initializing firewall...\n");
    firewall_init();
    
    kprintf("[INIT] Initializing cryptography...\n");
    crypto_init();
    
    /* 13. Initialize IPC */
    kprintf("[INIT] Initializing IPC...\n");
    /* IPC subsystem auto-initializes */
    
    /* 14. Initialize scheduler */
    kprintf("[INIT] Initializing process scheduler...\n");
    scheduler_init();
    
    /* Display splash on framebuffer */
    framebuffer_t *fb = framebuffer_get();
    if (fb && fb->buffer) {
        framebuffer_clear(COLOR_BLACK);
        
        /* Draw gradient background */
        for (u32 y = 0; y < fb->height; y++) {
            u8 r = (u8)(30 + (y * 40) / fb->height);
            u8 g = (u8)(30 + (y * 60) / fb->height);
            u8 b = (u8)(100 + (y * 80) / fb->height);
            for (u32 x = 0; x < fb->width; x++) {
                fb->buffer[y * fb->width + x] = RGB(r, g, b);
            }
        }
        
        gfx_set_font_color(COLOR_WHITE, COLOR_TRANSPARENT);
        
        u32 cx = fb->width / 2;
        u32 cy = fb->height / 2;
        
        /* ZaroOS logo */
        gfx_draw_rounded_rect(cx - 100, cy - 120, 200, 100, 20, COLOR_WHITE);
        gfx_fill_rounded_rect(cx - 96, cy - 116, 192, 92, 16, RGB(20, 50, 120));
        
        gfx_put_string(cx - 60, cy - 100, "ZaroOS");
        gfx_set_font_color(RGB(180, 180, 180), COLOR_TRANSPARENT);
        gfx_put_string(cx - 50, cy - 70, "v1.0.0");
        
        gfx_set_font_color(COLOR_WHITE, COLOR_TRANSPARENT);
        
        gfx_put_string(cx - 80, cy, "Booting system...");
        
        /* Progress bar */
        gfx_draw_rect(cx - 100, cy + 30, 200, 6, COLOR_WHITE);
        gfx_fill_rect(cx - 99, cy + 31, 198, 4, RGB(40, 120, 200));
        
        /* Show memory info */
        char mem_info[64];
        snprintf(mem_info, sizeof(mem_info), "Memory: %llu MB", 
                 pmm_get_free_memory() / (1024 * 1024));
        gfx_put_string(cx - 50, cy + 60, mem_info);
        
        framebuffer_swap_buffers();
    }
    
    kprintf("[INIT] System initialization complete!\n");
    kprintf("[INIT] Starting scheduler...\n\n");
    
    /* Create init process */
    task_t *init_task = task_create("init", (u64)0x400000, 0);
    if (init_task) {
        kprintf("[INIT] Created init process (PID %d)\n", init_task->id);
    }
    
    /* Create desktop environment */
    task_t *desktop_task = task_create("desktop", (u64)0x500000, 0);
    if (desktop_task) {
        kprintf("[INIT] Created desktop process (PID %d)\n", desktop_task->id);
    }
    
    /* Create login screen */
    task_t *login_task = task_create("login", (u64)0x600000, 0);
    if (login_task) {
        kprintf("[INIT] Created login process (PID %d)\n", login_task->id);
    }
    
    /* Start scheduling */
    sti();
    scheduler_run();
    
    /* Should never reach here */
    panic("Scheduler returned unexpectedly");
}
