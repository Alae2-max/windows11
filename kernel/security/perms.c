/* ZaroOS - Security: User Management, Permissions, Firewall, Crypto */
#include "types.h"
#include "security.h"
#include "sched.h"
#include "mm.h"

/* ============================================================
 * User Management
 * ============================================================ */
static user_t users[MAX_USERS];
static group_t groups[MAX_GROUPS];
static u32 user_count = 0;
static u32 group_count = 0;
static spinlock_t users_lock;

void users_init(void) {
    spinlock_init(&users_lock);
    memset(users, 0, sizeof(users));
    memset(groups, 0, sizeof(groups));
    
    /* Create root user */
    user_t *root = &users[0];
    strncpy(root->username, "root", MAX_USERNAME - 1);
    root->uid = 0;
    root->gid = 0;
    strncpy(root->home, "/root", 255);
    strncpy(root->shell, "/bin/sh", 255);
    /* Default password hash for "root" (placeholder - SHA-256 of "root") */
    const char *root_hash = "4813494d137e1631bba301d5acab6e7bb7aa74ce1185d456565ef51d737677b2";
    memcpy(root->password_hash, root_hash, 64);
    user_count = 1;
    
    /* Create wheel group */
    group_t *wheel = &groups[0];
    strncpy(wheel->name, "wheel", MAX_GROUPNAME - 1);
    wheel->gid = 0;
    wheel->members[0] = 0; /* root */
    wheel->member_count = 1;
    
    /* Create users group */
    group_t *users_grp = &groups[1];
    strncpy(users_grp->name, "users", MAX_GROUPNAME - 1);
    users_grp->gid = 100;
    group_count = 2;
    
    kprintf("[USERS] User management initialized (%d users)\n", user_count);
}

s32 user_add(const char *username, const char *password) {
    if (!username || !password) return -1;
    if (user_count >= MAX_USERS) return -1;
    
    spinlock_acquire(&users_lock);
    
    /* Check for duplicate */
    for (u32 i = 0; i < user_count; i++) {
        if (strcmp(users[i].username, username) == 0) {
            spinlock_release(&users_lock);
            return -1;
        }
    }
    
    user_t *user = &users[user_count];
    strncpy(user->username, username, MAX_USERNAME - 1);
    user->uid = 1000 + user_count;
    user->gid = 100;
    snprintf(user->home, sizeof(user->home), "/home/%s", username);
    strncpy(user->shell, "/bin/sh", 255);
    
    /* Hash password with SHA-256 */
    u8 hash[32];
    sha256((const u8 *)password, strlen(password), hash);
    
    for (u32 i = 0; i < 32; i++) {
        snprintf(user->password_hash + i * 2, 3, "%02x", hash[i]);
    }
    
    user_count++;
    
    /* Add to users group */
    if (group_count >= 1 && groups[1].member_count < MAX_USERS) {
        groups[1].members[groups[1].member_count++] = user->uid;
    }
    
    /* Create home directory */
    vfs_mkdir(user->home, 0700);
    
    spinlock_release(&users_lock);
    
    kprintf("[USERS] Added user: %s (UID %d)\n", username, user->uid);
    return 0;
}

s32 user_del(const char *username) {
    spinlock_acquire(&users_lock);
    
    for (u32 i = 0; i < user_count; i++) {
        if (strcmp(users[i].username, username) == 0) {
            /* Shift remaining users */
            for (u32 j = i; j < user_count - 1; j++) {
                memcpy(&users[j], &users[j + 1], sizeof(user_t));
            }
            user_count--;
            spinlock_release(&users_lock);
            return 0;
        }
    }
    
    spinlock_release(&users_lock);
    return -1;
}

s32 user_auth(const char *username, const char *password) {
    if (!username || !password) return -1;
    
    u8 hash[32];
    sha256((const u8 *)password, strlen(password), hash);
    
    char hash_str[65];
    for (u32 i = 0; i < 32; i++) {
        snprintf(hash_str + i * 2, 3, "%02x", hash[i]);
    }
    
    spinlock_acquire(&users_lock);
    
    for (u32 i = 0; i < user_count; i++) {
        if (strcmp(users[i].username, username) == 0) {
            if (memcmp(users[i].password_hash, hash_str, 64) == 0) {
                /* Set current task credentials */
                task_t *current = task_get_current();
                if (current) {
                    current->uid = users[i].uid;
                    current->euid = users[i].uid;
                    current->gid = users[i].gid;
                    current->egid = users[i].gid;
                    strncpy(current->cwd, users[i].home, 255);
                }
                spinlock_release(&users_lock);
                return 0;
            }
            break;
        }
    }
    
    spinlock_release(&users_lock);
    return -1;
}

user_t *user_get_by_uid(uid_t uid) {
    for (u32 i = 0; i < user_count; i++) {
        if (users[i].uid == uid) return &users[i];
    }
    return NULL;
}

user_t *user_get_by_name(const char *name) {
    for (u32 i = 0; i < user_count; i++) {
        if (strcmp(users[i].username, name) == 0) return &users[i];
    }
    return NULL;
}

s32 user_set_password(const char *username, const char *new_pass) {
    user_t *user = user_get_by_name(username);
    if (!user) return -1;
    
    u8 hash[32];
    sha256((const u8 *)new_pass, strlen(new_pass), hash);
    for (u32 i = 0; i < 32; i++) {
        snprintf(user->password_hash + i * 2, 3, "%02x", hash[i]);
    }
    
    return 0;
}

void user_list(user_t *buf, u32 *count) {
    *count = user_count;
    for (u32 i = 0; i < user_count; i++) {
        buf[i] = users[i];
    }
}

s32 group_add(const char *name) {
    if (group_count >= MAX_GROUPS) return -1;
    strncpy(groups[group_count].name, name, MAX_GROUPNAME - 1);
    groups[group_count].gid = 1000 + group_count;
    group_count++;
    return 0;
}

s32 group_add_member(const char *group_name, uid_t uid) {
    for (u32 i = 0; i < group_count; i++) {
        if (strcmp(groups[i].name, group_name) == 0) {
            if (groups[i].member_count < MAX_USERS) {
                groups[i].members[groups[i].member_count++] = uid;
                return 0;
            }
        }
    }
    return -1;
}

group_t *group_get_by_gid(gid_t gid) {
    for (u32 i = 0; i < group_count; i++) {
        if (groups[i].gid == gid) return &groups[i];
    }
    return NULL;
}

/* ============================================================
 * Permission Checking
 * ============================================================ */
bool perm_check_read(uid_t uid, gid_t gid, mode_t mode) {
    if (uid == 0) return true; /* root can read anything */
    if (uid == (uid_t)(mode >> PERM_USER_SHIFT) & 0x7) {
        return (mode & (PERM_READ << PERM_USER_SHIFT)) != 0;
    }
    /* Check group permission */
    if (gid == (gid_t)(mode >> PERM_GROUP_SHIFT) & 0x7) {
        return (mode & (PERM_READ << PERM_GROUP_SHIFT)) != 0;
    }
    return (mode & PERM_READ) != 0; /* Other */
}

bool perm_check_write(uid_t uid, gid_t gid, mode_t mode) {
    if (uid == 0) return true;
    if (uid == (uid_t)(mode >> PERM_USER_SHIFT) & 0x7) {
        return (mode & (PERM_WRITE << PERM_USER_SHIFT)) != 0;
    }
    if (gid == (gid_t)(mode >> PERM_GROUP_SHIFT) & 0x7) {
        return (mode & (PERM_WRITE << PERM_GROUP_SHIFT)) != 0;
    }
    return (mode & PERM_WRITE) != 0;
}

bool perm_check_exec(uid_t uid, gid_t gid, mode_t mode) {
    if (uid == 0) return true;
    if (uid == (uid_t)(mode >> PERM_USER_SHIFT) & 0x7) {
        return (mode & (PERM_EXEC << PERM_USER_SHIFT)) != 0;
    }
    return (mode & PERM_EXEC) != 0;
}

bool perm_check(uid_t uid, gid_t gid, mode_t mode, u32 access) {
    return ((access & PERM_READ)  ? perm_check_read(uid, gid, mode) : true) &&
           ((access & PERM_WRITE) ? perm_check_write(uid, gid, mode) : true) &&
           ((access & PERM_EXEC)  ? perm_check_exec(uid, gid, mode) : true);
}

/* ============================================================
 * Firewall
 * ============================================================ */
static fw_rule_t fw_rules[FW_MAX_RULES];
static u32 fw_rule_count = 0;
static spinlock_t fw_lock;

void firewall_init(void) {
    memset(fw_rules, 0, sizeof(fw_rules));
    fw_rule_count = 0;
    spinlock_init(&fw_lock);
    
    /* Default rules */
    fw_rule_t r;
    
    /* Allow loopback */
    memset(&r, 0, sizeof(r));
    r.id = 1;
    r.action = FW_ACTION_ALLOW;
    r.protocol = 0;
    r.src_addr = 0x0100007F; /* 127.0.0.1 */
    r.src_mask = 0xFFFFFFFF;
    r.enabled = 1;
    strncpy(r.description, "Allow loopback", 63);
    firewall_add_rule(&r);
    
    /* Allow established connections */
    memset(&r, 0, sizeof(r));
    r.id = 2;
    r.action = FW_ACTION_ALLOW;
    r.protocol = IPPROTO_TCP;
    r.enabled = 1;
    strncpy(r.description, "Allow established TCP", 63);
    firewall_add_rule(&r);
    
    /* Allow DNS */
    memset(&r, 0, sizeof(r));
    r.id = 3;
    r.action = FW_ACTION_ALLOW;
    r.protocol = IPPROTO_UDP;
    r.dst_port = 53;
    r.enabled = 1;
    strncpy(r.description, "Allow DNS", 63);
    firewall_add_rule(&r);
    
    /* Allow HTTP/HTTPS outbound */
    memset(&r, 0, sizeof(r));
    r.id = 4;
    r.action = FW_ACTION_ALLOW;
    r.protocol = IPPROTO_TCP;
    r.dst_port = 80;
    r.enabled = 1;
    strncpy(r.description, "Allow HTTP", 63);
    firewall_add_rule(&r);
    
    memset(&r, 0, sizeof(r));
    r.id = 5;
    r.action = FW_ACTION_ALLOW;
    r.protocol = IPPROTO_TCP;
    r.dst_port = 443;
    r.enabled = 1;
    strncpy(r.description, "Allow HTTPS", 63);
    firewall_add_rule(&r);
    
    /* Default deny for incoming */
    memset(&r, 0, sizeof(r));
    r.id = 99;
    r.action = FW_ACTION_DENY;
    r.protocol = 0;
    r.enabled = 1;
    strncpy(r.description, "Default deny incoming", 63);
    firewall_add_rule(&r);
    
    kprintf("[FW] Firewall initialized (%d rules)\n", fw_rule_count);
}

s32 firewall_add_rule(fw_rule_t *rule) {
    if (!rule || fw_rule_count >= FW_MAX_RULES) return -1;
    
    spinlock_acquire(&fw_lock);
    memcpy(&fw_rules[fw_rule_count], rule, sizeof(fw_rule_t));
    fw_rule_count++;
    spinlock_release(&fw_lock);
    
    return 0;
}

void firewall_del_rule(u32 id) {
    spinlock_acquire(&fw_lock);
    for (u32 i = 0; i < fw_rule_count; i++) {
        if (fw_rules[i].id == id) {
            memmove(&fw_rules[i], &fw_rules[i + 1],
                    (fw_rule_count - i - 1) * sizeof(fw_rule_t));
            fw_rule_count--;
            break;
        }
    }
    spinlock_release(&fw_lock);
}

void firewall_list_rules(fw_rule_t *rules, u32 *count) {
    *count = fw_rule_count;
    memcpy(rules, fw_rules, fw_rule_count * sizeof(fw_rule_t));
}

bool firewall_check_packet(u32 src_addr, u16 src_port, u32 dst_addr, u16 dst_port, u8 protocol) {
    for (u32 i = 0; i < fw_rule_count; i++) {
        fw_rule_t *r = &fw_rules[i];
        if (!r->enabled) continue;
        
        /* Check protocol */
        if (r->protocol != 0 && r->protocol != protocol) continue;
        
        /* Check source address */
        if (r->src_mask != 0) {
            if ((src_addr & r->src_mask) != (r->src_addr & r->src_mask)) continue;
        }
        
        /* Check destination address */
        if (r->dst_mask != 0) {
            if ((dst_addr & r->dst_mask) != (r->dst_addr & r->dst_mask)) continue;
        }
        
        /* Check ports */
        if (r->src_port != 0 && r->src_port != src_port) continue;
        if (r->dst_port != 0 && r->dst_port != dst_port) continue;
        
        return r->action == FW_ACTION_ALLOW;
    }
    
    return false; /* Default deny */
}
