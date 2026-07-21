/* ZaroOS - Standard C Library (libc) */
#include "../kernel/include/types.h"

/* Memory functions */
void *memset(void *s, int c, size_t n) {
    u8 *p = (u8 *)s;
    while (n--) *p++ = (u8)c;
    return s;
}

void *memcpy(void *dst, const void *src, size_t n) {
    u8 *d = (u8 *)dst;
    const u8 *s = (const u8 *)src;
    while (n--) *d++ = *s++;
    return dst;
}

void *memmove(void *dst, const void *src, size_t n) {
    u8 *d = (u8 *)dst;
    const u8 *s = (const u8 *)src;
    if (d < s) {
        while (n--) *d++ = *s++;
    } else {
        d += n;
        s += n;
        while (n--) *--d = *--s;
    }
    return dst;
}

int memcmp(const void *a, const void *b, size_t n) {
    const u8 *pa = (const u8 *)a;
    const u8 *pb = (const u8 *)b;
    while (n--) {
        if (*pa != *pb) return *pa - *pb;
        pa++; pb++;
    }
    return 0;
}

/* String functions */
size_t strlen(const char *s) {
    size_t len = 0;
    while (*s++) len++;
    return len;
}

int strcmp(const char *a, const char *b) {
    while (*a && *a == *b) { a++; b++; }
    return (unsigned char)*a - (unsigned char)*b;
}

int strncmp(const char *a, const char *b, size_t n) {
    if (n == 0) return 0;
    while (--n && *a && *a == *b) { a++; b++; }
    return (unsigned char)*a - (unsigned char)*b;
}

char *strcpy(char *dst, const char *src) {
    char *d = dst;
    while ((*d++ = *src++));
    return dst;
}

char *strncpy(char *dst, const char *src, size_t n) {
    size_t i;
    for (i = 0; i < n && src[i]; i++) dst[i] = src[i];
    for (; i < n; i++) dst[i] = 0;
    return dst;
}

char *strcat(char *dst, const char *src) {
    strcpy(dst + strlen(dst), src);
    return dst;
}

char *strncat(char *dst, const char *src, size_t n) {
    size_t dst_len = strlen(dst);
    size_t i;
    for (i = 0; i < n && src[i]; i++) dst[dst_len + i] = src[i];
    dst[dst_len + i] = 0;
    return dst;
}

char *strchr(const char *s, int c) {
    while (*s) {
        if (*s == (char)c) return (char *)s;
        s++;
    }
    return (c == 0) ? (char *)s : NULL;
}

char *strrchr(const char *s, int c) {
    const char *last = NULL;
    while (*s) {
        if (*s == (char)c) last = s;
        s++;
    }
    return (c == 0) ? (char *)s : (char *)last;
}

char *strstr(const char *haystack, const char *needle) {
    size_t needle_len = strlen(needle);
    if (needle_len == 0) return (char *)haystack;
    while (*haystack) {
        if (strncmp(haystack, needle, needle_len) == 0) return (char *)haystack;
        haystack++;
    }
    return NULL;
}

/* Printf/Formatting */
static char digits[] = "0123456789abcdef";

static int print_unsigned(char *buf, size_t size, u64 value, int base, bool uppercase) {
    char tmp[64];
    int i = 0;
    
    if (value == 0) tmp[i++] = '0';
    else {
        while (value > 0) {
            int digit = value % base;
            tmp[i++] = uppercase ? "0123456789ABCDEF"[digit] : digits[digit];
            value /= base;
        }
    }
    
    int count = i;
    while (i > 0 && (size_t)(count + (count - i)) < size) {
        *buf++ = tmp[--i];
    }
    *buf = 0;
    return count;
}

static int print_signed(char *buf, size_t size, s64 value) {
    if (value < 0) {
        *buf++ = '-';
        size--;
        return 1 + print_unsigned(buf, size, (u64)(-value), 10, false);
    }
    return print_unsigned(buf, size, (u64)value, 10, false);
}

int vsnprintf(char *buf, size_t size, const char *fmt, __builtin_va_list args) {
    if (size == 0) return 0;
    char *start = buf;
    char *end = buf + size - 1;
    
    while (*fmt && buf < end) {
        if (*fmt != '%') {
            *buf++ = *fmt++;
            continue;
        }
        fmt++;
        
        /* Handle width */
        int width = 0;
        while (*fmt >= '0' && *fmt <= '9') {
            width = width * 10 + (*fmt - '0');
            fmt++;
        }
        
        /* Length modifier */
        bool is_long = false;
        bool is_longlong = false;
        if (*fmt == 'l') { is_long = true; fmt++; }
        if (*fmt == 'l') { is_longlong = true; fmt++; }
        
        char tmp[128];
        int len = 0;
        
        switch (*fmt) {
        case 'd':
        case 'i': {
            s64 val = is_longlong ? __builtin_va_arg(args, s64) :
                      is_long ? __builtin_va_arg(args, s32) :
                      __builtin_va_arg(args, s32);
            len = print_signed(tmp, sizeof(tmp), val);
            break;
        }
        case 'u': {
            u64 val = is_longlong ? __builtin_va_arg(args, u64) :
                      is_long ? __builtin_va_arg(args, u32) :
                      __builtin_va_arg(args, u32);
            len = print_unsigned(tmp, sizeof(tmp), val, 10, false);
            break;
        }
        case 'x': {
            u64 val = is_longlong ? __builtin_va_arg(args, u64) :
                      is_long ? __builtin_va_arg(args, u32) :
                      __builtin_va_arg(args, u32);
            len = print_unsigned(tmp, sizeof(tmp), val, 16, false);
            break;
        }
        case 'X': {
            u64 val = is_longlong ? __builtin_va_arg(args, u64) :
                      is_long ? __builtin_va_arg(args, u32) :
                      __builtin_va_arg(args, u32);
            len = print_unsigned(tmp, sizeof(tmp), val, 16, true);
            break;
        }
        case 'p': {
            u64 val = __builtin_va_arg(args, u64);
            *tmp++ = '0'; *tmp++ = 'x';
            len = 2 + print_unsigned(tmp, sizeof(tmp) - 2, val, 16, false);
            break;
        }
        case 's': {
            const char *str = __builtin_va_arg(args, const char *);
            if (!str) str = "(null)";
            len = strlen(str);
            if (len > (int)sizeof(tmp) - 1) len = sizeof(tmp) - 1;
            memcpy(tmp, str, len);
            tmp[len] = 0;
            break;
        }
        case 'c': {
            char c = (char)__builtin_va_arg(args, int);
            tmp[0] = c;
            tmp[1] = 0;
            len = 1;
            break;
        }
        case '%':
            tmp[0] = '%';
            tmp[1] = 0;
            len = 1;
            break;
        default:
            tmp[0] = *fmt;
            tmp[1] = 0;
            len = 1;
            break;
        }
        
        /* Pad with spaces for width */
        while (len < width && buf < end) {
            *buf++ = ' ';
            width--;
        }
        
        /* Copy result */
        for (int i = 0; i < len && buf < end; i++) {
            *buf++ = tmp[i];
        }
        
        fmt++;
    }
    
    *buf = 0;
    return buf - start;
}

int snprintf(char *buf, size_t size, const char *fmt, ...) {
    __builtin_va_list args;
    __builtin_va_start(args, fmt);
    int ret = vsnprintf(buf, size, fmt, args);
    __builtin_va_end(args);
    return ret;
}

/* abs */
int abs(int n) {
    return n < 0 ? -n : n;
}
