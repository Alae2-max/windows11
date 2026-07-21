/* ZaroOS - Virtual File System */
#ifndef ZAROOS_VFS_H
#define ZAROOS_VFS_H

#include "types.h"

#define VFS_MAX_PATH      4096
#define VFS_MAX_NAME      256
#define VFS_MAX_MOUNTS    16
#define VFS_FD_MAX        1024

/* File types */
typedef enum {
    FT_UNKNOWN = 0,
    FT_REGULAR,
    FT_DIRECTORY,
    FT_SYMLINK,
    FT_BLOCK_DEV,
    FT_CHAR_DEV,
    FT_PIPE,
    FT_SOCKET
} file_type_t;

/* Open flags */
#define O_RDONLY    0x0001
#define O_WRONLY    0x0002
#define O_RDWR      0x0004
#define O_CREAT     0x0008
#define O_TRUNC     0x0010
#define O_APPEND    0x0020
#define O_NONBLOCK  0x0040
#define O_DIRECTORY 0x0080

/* Seek whence */
#define SEEK_SET    0
#define SEEK_CUR    1
#define SEEK_END    2

/* Permission bits */
#define PERM_READ   0x04
#define PERM_WRITE  0x02
#define PERM_EXEC   0x01
#define PERM_USER_SHIFT 6
#define PERM_GROUP_SHIFT 3

typedef u32 mode_t;

typedef struct {
    u64 size;
    u64 blocks;
    u64 blksize;
    file_type_t type;
    mode_t mode;
    u64 atime, mtime, ctime;
    u32 nlinks;
    uid_t uid;
    gid_t gid;
    u64 inode;
    u64 dev;
} stat_t;

typedef struct dirent {
    u64 inode;
    char name[VFS_MAX_NAME];
    file_type_t type;
} dirent_t;

/* Forward declarations */
struct vfs_node;
struct vfs_mount;
struct filesystem;

typedef s64 (*fs_read_t)(struct vfs_node *node, void *buf, u64 offset, u64 size);
typedef s64 (*fs_write_t)(struct vfs_node *node, const void *buf, u64 offset, u64 size);
typedef s64 (*fs_readdir_t)(struct vfs_node *node, u64 index, dirent_t *dirent);
typedef struct vfs_node *(*fs_lookup_t)(struct vfs_node *node, const char *name);
typedef s64 (*fs_mkdir_t)(struct vfs_node *node, const char *name, mode_t mode);
typedef s64 (*fs_create_t)(struct vfs_node *node, const char *name, mode_t mode);
typedef s64 (*fs_unlink_t)(struct vfs_node *node, const char *name);
typedef s64 (*fs_truncate_t)(struct vfs_node *node, u64 size);
typedef void (*fs_close_t)(struct vfs_node *node);

typedef struct filesystem {
    char name[32];
    fs_read_t    read;
    fs_write_t   write;
    fs_readdir_t readdir;
    fs_lookup_t  lookup;
    fs_mkdir_t   mkdir;
    fs_create_t  create;
    fs_unlink_t  unlink;
    fs_truncate_t truncate;
    fs_close_t   close;
    struct filesystem *next;
} filesystem_t;

typedef struct vfs_node {
    char name[VFS_MAX_NAME];
    file_type_t type;
    mode_t mode;
    u64 size;
    u64 inode;
    uid_t uid;
    gid_t gid;
    u64 atime, mtime, ctime;
    u32 nlinks;
    
    /* Filesystem-specific data */
    void *fs_data;
    filesystem_t *fs;
    
    /* Tree structure */
    struct vfs_node *parent;
    struct vfs_node *children;
    struct vfs_node *next; /* sibling */
    
    u32 refcount;
    spinlock_t lock;
} vfs_node_t;

typedef struct vfs_mount {
    char path[VFS_MAX_PATH];
    vfs_node_t *root;
    filesystem_t *fs;
    void *fs_private;
    struct vfs_mount *next;
} vfs_mount_t;

/* File descriptor */
typedef struct {
    vfs_node_t *node;
    u64 offset;
    u32 flags;
    u32 refcount;
    spinlock_t lock;
} file_desc_t;

/* VFS API */
void vfs_init(void);
vfs_node_t *vfs_root(void);

vfs_node_t *vfs_lookup(const char *path);
vfs_node_t *vfs_resolve(const char *path);
s64 vfs_open(const char *path, u32 flags, mode_t mode);
s64 vfs_read(s64 fd, void *buf, u64 size);
s64 vfs_write(s64 fd, const void *buf, u64 size);
s64 vfs_seek(s64 fd, s64 offset, u32 whence);
void vfs_close(s64 fd);
s64 vfs_readdir(s64 fd, dirent_t *dirent);
s64 vfs_mkdir(const char *path, mode_t mode);
s64 vfs_create(const char *path, mode_t mode);
s64 vfs_unlink(const char *path);
s64 vfs_stat(const char *path, stat_t *stat);
s64 vfs_truncate(s64 fd, u64 size);

/* Mount API */
void vfs_register_fs(filesystem_t *fs);
s64 vfs_mount(const char *path, const char *device, const char *fstype);

/* Path utilities */
void vfs_normalize_path(char *dst, const char *src);
char *vfs_basename(const char *path);
char *vfs_dirname(const char *path);

#endif
