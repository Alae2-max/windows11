/* ZaroOS - Security & Permissions */
#ifndef ZAROOS_SECURITY_H
#define ZAROOS_SECURITY_H

#include "types.h"

/* ============================================================
 * User Management
 * ============================================================ */
#define MAX_USERS       64
#define MAX_USERNAME    32
#define MAX_PASSWORD    128
#define MAX_GROUPS      32
#define MAX_GROUPNAME   32

typedef struct {
    char username[MAX_USERNAME];
    char password_hash[64];  /* SHA-256 hash */
    uid_t uid;
    gid_t gid;
    char home[256];
    char shell[256];
    u32 flags;
} user_t;

typedef struct {
    char name[MAX_GROUPNAME];
    gid_t gid;
    u32 members[MAX_USERS];
    u32 member_count;
} group_t;

void users_init(void);
s32 user_add(const char *username, const char *password);
s32 user_del(const char *username);
s32 user_auth(const char *username, const char *password);
user_t *user_get_by_uid(uid_t uid);
user_t *user_get_by_name(const char *name);
s32 user_set_password(const char *username, const char *new_pass);
void user_list(user_t *users, u32 *count);

s32 group_add(const char *name);
s32 group_del(const char *name);
s32 group_add_member(const char *group, uid_t uid);
group_t *group_get_by_gid(gid_t gid);

/* ============================================================
 * Permission Checking
 * ============================================================ */
#define PERM_READ    4
#define PERM_WRITE   2
#define PERM_EXEC    1

bool perm_check_read(uid_t uid, gid_t gid, mode_t mode);
bool perm_check_write(uid_t uid, gid_t gid, mode_t mode);
bool perm_check_exec(uid_t uid, gid_t gid, mode_t mode);
bool perm_check(uid_t uid, gid_t gid, mode_t mode, u32 access);

/* ============================================================
 * Firewall
 * ============================================================ */
#define FW_MAX_RULES     256
#define FW_ACTION_ALLOW  0
#define FW_ACTION_DENY   1
#define FW_ACTION_LOG    2

typedef struct {
    u32 id;
    u32 action;       /* ALLOW or DENY */
    u32 protocol;     /* TCP, UDP, ICMP, or 0 for any */
    u32 src_addr;
    u32 src_mask;
    u16 src_port;
    u32 dst_addr;
    u32 dst_mask;
    u16 dst_port;
    u8  enabled;
    char description[64];
} fw_rule_t;

void firewall_init(void);
s32  firewall_add_rule(fw_rule_t *rule);
void firewall_del_rule(u32 id);
void firewall_list_rules(fw_rule_t *rules, u32 *count);
bool firewall_check_packet(u32 src_addr, u16 src_port, u32 dst_addr, u16 dst_port, u8 protocol);

/* ============================================================
 * Encryption (AES-256-GCM, RSA)
 * ============================================================ */
#define AES_BLOCK_SIZE  16
#define AES_KEY_256     32
#define RSA_KEY_SIZE    2048

void crypto_init(void);

/* AES-256 */
void aes256_encrypt(const u8 *key, const u8 *plaintext, u8 *ciphertext, u32 len);
void aes256_decrypt(const u8 *key, const u8 *ciphertext, u8 *plaintext, u32 len);
void aes256_gcm_encrypt(const u8 *key, const u8 *iv, const u8 *plaintext, u32 len,
                         u8 *ciphertext, u8 *tag);
bool aes256_gcm_decrypt(const u8 *key, const u8 *iv, const u8 *ciphertext, u32 len,
                         const u8 *tag, u8 *plaintext);

/* SHA-256 */
void sha256(const u8 *data, u64 len, u8 *hash);
void sha256_hmac(const u8 *key, u32 key_len, const u8 *data, u64 len, u8 *mac);

/* Random number generation */
void random_bytes(u8 *buf, u32 len);
u64  random_u64(void);

/* Base64 */
s32  base64_encode(const u8 *src, u32 src_len, char *dst, u32 dst_len);
s32  base64_decode(const char *src, u32 src_len, u8 *dst, u32 dst_len);

/* TLS/SSL support */
typedef struct tls_context tls_context_t;
tls_context_t *tls_client_new(void);
void tls_free(tls_context_t *ctx);
s32  tls_connect(tls_context_t *ctx, const char *hostname, u16 port);
s32  tls_send(tls_context_t *ctx, const void *data, u64 len);
s32  tls_recv(tls_context_t *ctx, void *buf, u64 len);
void tls_close(tls_context_t *ctx);

#endif
