/* ZaroOS - Kernel Types & Common Definitions */
#ifndef ZAROOS_TYPES_H
#define ZAROOS_TYPES_H

#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>

#define NULL ((void *)0)

/* Fixed-width types */
typedef uint8_t  u8;
typedef uint16_t u16;
typedef uint32_t u32;
typedef uint64_t u64;
typedef int8_t   s8;
typedef int16_t  s16;
typedef int32_t  s32;
typedef int64_t  s64;

typedef u64 size_t;
typedef s64 ssize_t;
typedef u64 uintptr_t;
typedef s64 intptr_t;
typedef u64 phys_addr_t;
typedef u64 virt_addr_t;
typedef u32 pid_t;
typedef u32 uid_t;
typedef u32 gid_t;
typedef u64 ino_t;
typedef u64 off_t;

/* Kernel page size */
#define PAGE_SIZE        4096
#define PAGE_SHIFT       12
#define PAGE_MASK        (~(PAGE_SIZE - 1))

/* Kernel space boundaries */
#define KERNEL_BASE      0xFFFFFFFF80000000ULL
#define KERNEL_HEAP_START 0xFFFFF00000000000ULL
#define USER_STACK_TOP   0x00007FFFFFFFFFFFULL
#define USER_STACK_SIZE  (8 * 1024 * 1024)

/* Architecture helpers */
#define ALIGN_UP(x, a)   (((x) + (a) - 1) & ~((a) - 1))
#define ALIGN_DOWN(x, a) ((x) & ~((a) - 1))
#define MIN(a, b)        ((a) < (b) ? (a) : (b))
#define MAX(a, b)        ((a) > (b) ? (a) : (b))
#define ARRAY_SIZE(a)    (sizeof(a) / sizeof((a)[0]))

/* Inline assembly helpers */
static inline void outb(u16 port, u8 value) {
    __asm__ volatile ("outb %0, %1" :: "a"(value), "Nd"(port));
}

static inline u8 inb(u16 port) {
    u8 value;
    __asm__ volatile ("inb %1, %0" : "=a"(value) : "Nd"(port));
    return value;
}

static inline void outw(u16 port, u16 value) {
    __asm__ volatile ("outw %0, %1" :: "a"(value), "Nd"(port));
}

static inline u16 inw(u16 port) {
    u16 value;
    __asm__ volatile ("inw %1, %0" : "=a"(value) : "Nd"(port));
    return value;
}

static inline void outl(u16 port, u32 value) {
    __asm__ volatile ("outl %0, %1" :: "a"(value), "Nd"(port));
}

static inline u32 inl(u16 port) {
    u32 value;
    __asm__ volatile ("inl %1, %0" : "=a"(value) : "Nd"(port));
    return value;
}

static inline void io_wait(void) {
    outb(0x80, 0);
}

static inline void cli(void) { __asm__ volatile ("cli"); }
static inline void sti(void) { __asm__ volatile ("sti"); }
static inline void hlt(void) { __asm__ volatile ("hlt"); }

static inline u64 read_cr0(void) {
    u64 cr0;
    __asm__ volatile ("mov %%cr0, %0" : "=r"(cr0));
    return cr0;
}

static inline u64 read_cr2(void) {
    u64 cr2;
    __asm__ volatile ("mov %%cr2, %0" : "=r"(cr2));
    return cr2;
}

static inline u64 read_cr3(void) {
    u64 cr3;
    __asm__ volatile ("mov %%cr3, %0" : "=r"(cr3));
    return cr3;
}

static inline void write_cr3(u64 value) {
    __asm__ volatile ("mov %0, %%cr3" :: "r"(value));
}

static inline u64 read_msr(u32 msr) {
    u32 low, high;
    __asm__ volatile ("rdmsr" : "=a"(low), "=d"(high) : "c"(msr));
    return ((u64)high << 32) | low;
}

static inline void write_msr(u32 msr, u64 value) {
    u32 low = (u32)value, high = (u32)(value >> 32);
    __asm__ volatile ("wrmsr" :: "a"(low), "d"(high), "c"(msr));
}

/* Memory barriers */
static inline void mb(void) { __asm__ volatile ("mfence" ::: "memory"); }
static inline void rmb(void) { __asm__ volatile ("lfence" ::: "memory"); }
static inline void wmb(void) { __asm__ volatile ("sfence" ::: "memory"); }

/* Spinlock hint */
static inline void cpu_relax(void) { __asm__ volatile ("pause"); }

/* String utilities */
size_t strlen(const char *s);
int strcmp(const char *a, const char *b);
int strncmp(const char *a, const char *b, size_t n);
char *strcpy(char *dst, const char *src);
char *strncpy(char *dst, const char *src, size_t n);
char *strcat(char *dst, const char *src);
void *memset(void *s, int c, size_t n);
void *memcpy(void *dst, const void *src, size_t n);
void *memmove(void *dst, const void *src, size_t n);
int memcmp(const void *a, const void *b, size_t n);
char *strchr(const char *s, int c);
char *strrchr(const char *s, int c);
int snprintf(char *buf, size_t size, const char *fmt, ...);
int vsnprintf(char *buf, size_t size, const char *fmt, __builtin_va_list args);

/* Panic */
void panic(const char *msg) __attribute__((noreturn));

/* Logging */
void kprintf(const char *fmt, ...);
void klog(const char *level, const char *fmt, ...);

/* Spinlock */
typedef struct {
    volatile u32 locked;
} spinlock_t;

static inline void spinlock_init(spinlock_t *lock) {
    lock->locked = 0;
}

static inline void spinlock_acquire(spinlock_t *lock) {
    while (__sync_lock_test_and_set(&lock->locked, 1)) {
        cpu_relax();
    }
    mb();
}

static inline void spinlock_release(spinlock_t *lock) {
    mb();
    __sync_lock_release(&lock->locked);
}

#endif /* ZAROOS_TYPES_H */
