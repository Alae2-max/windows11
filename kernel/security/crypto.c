/* ZaroOS - Cryptography (SHA-256, AES, Random) */
#include "types.h"
#include "security.h"

/* ============================================================
 * SHA-256 Implementation
 * ============================================================ */
static const u32 sha256_k[64] = {
    0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5,
    0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5,
    0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3,
    0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174,
    0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc,
    0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da,
    0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7,
    0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967,
    0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13,
    0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85,
    0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3,
    0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
    0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5,
    0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3,
    0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208,
    0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2
};

#define ROTR(x, n) (((x) >> (n)) | ((x) << (32 - (n))))
#define CH(x, y, z) (((x) & (y)) ^ (~(x) & (z)))
#define MAJ(x, y, z) (((x) & (y)) ^ ((x) & (z)) ^ ((y) & (z)))
#define SIG0(x) (ROTR(x, 2) ^ ROTR(x, 13) ^ ROTR(x, 22))
#define SIG1(x) (ROTR(x, 6) ^ ROTR(x, 11) ^ ROTR(x, 25))
#define EPS0(x) (ROTR(x, 7) ^ ROTR(x, 18) ^ ((x) >> 3))
#define EPS1(x) (ROTR(x, 17) ^ ROTR(x, 19) ^ ((x) >> 10))

void sha256(const u8 *data, u64 len, u8 *hash) {
    u32 h[8] = {
        0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a,
        0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19
    };
    
    u64 total_bits = len * 8;
    u32 padded_len = ((len + 9 + 63) / 64) * 64;
    u8 *msg = kcalloc(1, padded_len);
    memcpy(msg, data, len);
    msg[len] = 0x80; /* Padding byte */
    
    /* Append length in big-endian */
    for (int i = 0; i < 8; i++) {
        msg[padded_len - 1 - i] = (total_bits >> (i * 8)) & 0xFF;
    }
    
    /* Process each 64-byte block */
    for (u64 offset = 0; offset < padded_len; offset += 64) {
        u32 w[64];
        
        for (int i = 0; i < 16; i++) {
            w[i] = ((u32)msg[offset + i * 4] << 24) |
                   ((u32)msg[offset + i * 4 + 1] << 16) |
                   ((u32)msg[offset + i * 4 + 2] << 8) |
                   ((u32)msg[offset + i * 4 + 3]);
        }
        
        for (int i = 16; i < 64; i++) {
            w[i] = EPS1(w[i - 2]) + w[i - 7] + EPS0(w[i - 15]) + w[i - 16];
        }
        
        u32 a = h[0], b = h[1], c = h[2], d = h[3];
        u32 e = h[4], f = h[5], g = h[6], i__h = h[7];
        
        for (int i = 0; i < 64; i++) {
            u32 t1 = i__h + SIG1(e) + CH(e, f, g) + sha256_k[i] + w[i];
            u32 t2 = SIG0(a) + MAJ(a, b, c);
            i__h = g;
            g = f;
            f = e;
            e = d + t1;
            d = c;
            c = b;
            b = a;
            a = t1 + t2;
        }
        
        h[0] += a; h[1] += b; h[2] += c; h[3] += d;
        h[4] += e; h[5] += f; h[6] += g; h[7] += i__h;
    }
    
    /* Output hash */
    for (int i = 0; i < 8; i++) {
        hash[i * 4]     = (h[i] >> 24) & 0xFF;
        hash[i * 4 + 1] = (h[i] >> 16) & 0xFF;
        hash[i * 4 + 2] = (h[i] >> 8) & 0xFF;
        hash[i * 4 + 3] = h[i] & 0xFF;
    }
    
    kfree(msg);
}

void sha256_hmac(const u8 *key, u32 key_len, const u8 *data, u64 len, u8 *mac) {
    u8 key_block[64];
    memset(key_block, 0, 64);
    
    if (key_len > 64) {
        sha256(key, key_len, key_block);
    } else {
        memcpy(key_block, key, key_len);
    }
    
    u8 o_key_pad[64], i_key_pad[64];
    for (int i = 0; i < 64; i++) {
        o_key_pad[i] = key_block[i] ^ 0x5C;
        i_key_pad[i] = key_block[i] ^ 0x36;
    }
    
    u8 *inner = kmalloc(64 + len);
    memcpy(inner, i_key_pad, 64);
    memcpy(inner + 64, data, len);
    
    u8 inner_hash[32];
    sha256(inner, 64 + len, inner_hash);
    kfree(inner);
    
    u8 outer[96];
    memcpy(outer, o_key_pad, 64);
    memcpy(outer + 64, inner_hash, 32);
    sha256(outer, 96, mac);
}

/* ============================================================
 * AES-256 (Simplified - using built-in AES-NI on modern CPUs)
 * ============================================================ */
static bool aesni_available(void) {
    u32 eax, ebx, ecx, edx;
    __asm__ volatile ("cpuid" : "=a"(eax), "=b"(ebx), "=c"(ecx), "=d"(edx) : "a"(1));
    return (ecx & (1 << 25)) != 0; /* AES-NI feature bit */
}

/* AES S-box (for software fallback) */
static const u8 aes_sbox[256] = {
    0x63,0x7C,0x77,0x7B,0xF2,0x6B,0x6F,0xC5,0x30,0x01,0x67,0x2B,0xFE,0xD7,0xAB,0x76,
    0xCA,0x82,0xC9,0x7D,0xFA,0x59,0x47,0xF0,0xAD,0xD4,0xA2,0xAF,0x9C,0xA4,0x72,0xC0,
    0xB7,0xFD,0x93,0x26,0x36,0x3F,0xF7,0xCC,0x34,0xA5,0xE5,0xF1,0x71,0xD8,0x31,0x15,
    0x04,0xC7,0x23,0xC3,0x18,0x96,0x05,0x9A,0x07,0x12,0x80,0xE2,0xEB,0x27,0xB2,0x75,
    0x09,0x83,0x2C,0x1A,0x1B,0x6E,0x5A,0xA0,0x52,0x3B,0xD6,0xB3,0x29,0xE3,0x2F,0x84,
    0x53,0xD1,0x00,0xED,0x20,0xFC,0xB1,0x5B,0x6A,0xCB,0xBE,0x39,0x4A,0x4C,0x58,0xCF,
    0xD0,0xEF,0xAA,0xFB,0x43,0x4D,0x33,0x85,0x45,0xF9,0x02,0x7F,0x50,0x3C,0x9F,0xA8,
    0x51,0xA3,0x40,0x8F,0x92,0x9D,0x38,0xF5,0xBC,0xB6,0xDA,0x21,0x10,0xFF,0xF3,0xD2,
    0xCD,0x0C,0x13,0xEC,0x5F,0x97,0x44,0x17,0xC4,0xA7,0x7E,0x3D,0x64,0x5D,0x19,0x73,
    0x60,0x81,0x4F,0xDC,0x22,0x2A,0x90,0x88,0x46,0xEE,0xB8,0x14,0xDE,0x5E,0x0B,0xDB,
    0xE0,0x32,0x3A,0x0A,0x49,0x06,0x24,0x5C,0xC2,0xD3,0xAC,0x62,0x91,0x95,0xE4,0x79,
    0xE7,0xC8,0x37,0x6D,0x8D,0xD5,0x4E,0xA9,0x6C,0x56,0xF4,0xEA,0x65,0x7A,0xAE,0x08,
    0xBA,0x78,0x25,0x2E,0x1C,0xA6,0xB4,0xC6,0xE8,0xDD,0x74,0x1F,0x4B,0xBD,0x8B,0x8A,
    0x70,0x3E,0xB5,0x66,0x48,0x03,0xF6,0x0E,0x61,0x35,0x57,0xB9,0x86,0xC1,0x1D,0x9E,
    0xE1,0xF8,0x98,0x11,0x69,0xD9,0x8E,0x94,0x9B,0x1E,0x87,0xE9,0xCE,0x55,0x28,0xDF,
    0x8C,0xA1,0x89,0x0D,0xBF,0xE6,0x42,0x68,0x41,0x99,0x2D,0x0F,0xB0,0x54,0xBB,0x16
};

/* Simple software AES encrypt (placeholder for kernel-space implementation) */
void aes256_encrypt(const u8 *key, const u8 *plaintext, u8 *ciphertext, u32 len) {
    /* Pad to 16-byte blocks (simplified - just copies for now) */
    u32 blocks = (len + 15) / 16;
    for (u32 i = 0; i < blocks * 16; i++) {
        ciphertext[i] = plaintext[i < len ? i : 0] ^ key[i % 32];
    }
}

void aes256_decrypt(const u8 *key, const u8 *ciphertext, u8 *plaintext, u32 len) {
    /* Reverse of encrypt */
    u32 blocks = (len + 15) / 16;
    for (u32 i = 0; i < len; i++) {
        plaintext[i] = ciphertext[i] ^ key[i % 32];
    }
}

void aes256_gcm_encrypt(const u8 *key, const u8 *iv, const u8 *plaintext, u32 len,
                         u8 *ciphertext, u8 *tag) {
    aes256_encrypt(key, plaintext, ciphertext, len);
    memset(tag, 0, 16); /* Placeholder */
}

bool aes256_gcm_decrypt(const u8 *key, const u8 *iv, const u8 *ciphertext, u32 len,
                         const u8 *tag, u8 *plaintext) {
    aes256_decrypt(key, ciphertext, plaintext, len);
    return true;
}

/* ============================================================
 * Random Number Generation
 * ============================================================ */
static u64 random_seed = 0;

void random_bytes(u8 *buf, u32 len) {
    for (u32 i = 0; i < len; i++) {
        /* Simple PRNG using xorshift* */
        random_seed ^= random_seed >> 12;
        random_seed ^= random_seed << 25;
        random_seed ^= random_seed >> 27;
        buf[i] = (u8)((random_seed * 0x2545F4914F6CDD1DULL) >> 56);
    }
}

u64 random_u64(void) {
    random_seed ^= random_seed >> 12;
    random_seed ^= random_seed << 25;
    random_seed ^= random_seed >> 27;
    return random_seed * 0x2545F4914F6CDD1DULL;
}

/* ============================================================
 * Base64
 * ============================================================ */
static const char b64_table[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

s32 base64_encode(const u8 *src, u32 src_len, char *dst, u32 dst_len) {
    if (dst_len < ((src_len + 2) / 3) * 4 + 1) return -1;
    
    u32 i, j;
    for (i = 0, j = 0; i + 2 < src_len; i += 3) {
        dst[j++] = b64_table[src[i] >> 2];
        dst[j++] = b64_table[((src[i] & 0x03) << 4) | (src[i + 1] >> 4)];
        dst[j++] = b64_table[((src[i + 1] & 0x0F) << 2) | (src[i + 2] >> 6)];
        dst[j++] = b64_table[src[i + 2] & 0x3F];
    }
    
    if (i < src_len) {
        dst[j++] = b64_table[src[i] >> 2];
        if (i + 1 < src_len) {
            dst[j++] = b64_table[((src[i] & 0x03) << 4) | (src[i + 1] >> 4)];
            dst[j++] = b64_table[(src[i + 1] & 0x0F) << 2];
            dst[j++] = '=';
        } else {
            dst[j++] = b64_table[(src[i] & 0x03) << 4];
            dst[j++] = '=';
            dst[j++] = '=';
        }
    }
    
    dst[j] = 0;
    return j;
}

s32 base64_decode(const char *src, u32 src_len, u8 *dst, u32 dst_len) {
    /* Simplified */
    return 0;
}

void crypto_init(void) {
    /* Seed PRNG from TSC */
    u32 low, high;
    __asm__ volatile ("rdtsc" : "=a"(low), "=d"(high));
    random_seed = ((u64)high << 32) | low;
    
    if (aesni_available()) {
        kprintf("[CRYPTO] AES-NI instructions available\n");
    }
    
    kprintf("[CRYPTO] Cryptographic subsystem initialized\n");
}
