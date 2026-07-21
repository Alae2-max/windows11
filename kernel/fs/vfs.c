/* ZaroOS - Virtual File System Implementation */
#include "types.h"
#include "vfs.h"
#include "security.h"

static vfs_node_t *vfs_root_node = NULL;
static vfs_mount_t *mount_list = NULL;
static filesystem_t *fs_list = NULL;
static file_desc_t *fd_table[VFS_FD_MAX];
static spinlock_t vfs_lock;
static u64 next_inode = 1;

void vfs_init(void) {
    spinlock_init(&vfs_lock);
    memset(fd_table, 0, sizeof(fd_table));
    
    /* Create root directory node */
    vfs_root_node = kmalloc(sizeof(vfs_node_t));
    memset(vfs_root_node, 0, sizeof(vfs_node_t));
    strncpy(vfs_root_node->name, "/", VFS_MAX_NAME - 1);
    vfs_root_node->type = FT_DIRECTORY;
    vfs_root_node->mode = 0755;
    vfs_root_node->inode = next_inode++;
    vfs_root_node->uid = 0;
    vfs_root_node->gid = 0;
    vfs_root_node->nlinks = 2;
    vfs_root_node->refcount = 1;
    spinlock_init(&vfs_root_node->lock);
    
    /* Create standard directories */
    const char *dirs[] = {"/dev", "/proc", "/sys", "/tmp", "/home", "/bin",
                          "/etc", "/usr", "/var", "/mnt", "/media", "/run"};
    
    for (u32 i = 0; i < ARRAY_SIZE(dirs); i++) {
        vfs_mkdir(dirs[i], 0755);
    }
    
    kprintf("[VFS] Virtual filesystem initialized\n");
}

vfs_node_t *vfs_root(void) {
    return vfs_root_node;
}

/* Normalize a path (remove .., ., double slashes) */
void vfs_normalize_path(char *dst, const char *src) {
    const char *p = src;
    char *q = dst;
    
    /* Ensure path starts with / */
    if (*p != '/') {
        /* Relative path - prepend current directory */
        task_t *current = task_get_current();
        const char *cwd = current ? current->cwd : "/";
        while (*cwd) *q++ = *cwd++;
        if (q[-1] != '/' && *p) *q++ = '/';
    }
    
    while (*p) {
        /* Skip multiple slashes */
        while (*p == '/') p++;
        
        if (*p == '.' && (p[1] == '/' || p[1] == 0)) {
            p += (p[1] == '/') ? 2 : 1;
            continue;
        }
        
        if (*p == '.' && p[1] == '.' && (p[2] == '/' || p[2] == 0)) {
            p += (p[2] == '/') ? 3 : 2;
            /* Go back one directory */
            if (q > dst + 1) {
                q--;
                while (q > dst && q[-1] != '/') q--;
            }
            continue;
        }
        
        *q++ = '/';
        while (*p && *p != '/') {
            *q++ = *p++;
        }
    }
    
    if (q == dst) *q++ = '/';
    *q = 0;
}

char *vfs_basename(const char *path) {
    char *last = strrchr(path, '/');
    return last ? last + 1 : (char *)path;
}

char *vfs_dirname(const char *path) {
    static char dir[VFS_MAX_PATH];
    strncpy(dir, path, VFS_MAX_PATH - 1);
    char *last = strrchr(dir, '/');
    if (last) {
        if (last == dir) {
            dir[1] = 0; /* Root */
        } else {
            *last = 0;
        }
    } else {
        dir[0] = '.';
        dir[1] = 0;
    }
    return dir;
}

/* Iterate through path components */
static vfs_node_t *vfs_walk(vfs_node_t *start, const char *path) {
    if (!start || !path) return NULL;
    
    if (path[0] == '/') {
        start = vfs_root_node;
        path++;
    }
    
    if (path[0] == 0) return start;
    
    vfs_node_t *current = start;
    char token[VFS_MAX_NAME];
    const char *p = path;
    
    while (*p) {
        /* Extract next component */
        u32 i = 0;
        while (*p && *p != '/') {
            if (i < VFS_MAX_NAME - 1) token[i++] = *p;
            p++;
        }
        token[i] = 0;
        
        if (token[0] == 0) break;
        
        /* Look up in current directory */
        vfs_node_t *found = NULL;
        vfs_node_t *child = current->children;
        
        while (child) {
            if (strcmp(child->name, token) == 0) {
                found = child;
                break;
            }
            child = child->next;
        }
        
        /* Try filesystem lookup if not cached */
        if (!found && current->fs && current->fs->lookup) {
            found = current->fs->lookup(current, token);
        }
        
        if (!found) return NULL;
        
        current = found;
        while (*p == '/') p++;
    }
    
    return current;
}

vfs_node_t *vfs_lookup(const char *path) {
    char normalized[VFS_MAX_PATH];
    vfs_normalize_path(normalized, path);
    return vfs_walk(vfs_root_node, normalized);
}

s64 vfs_open(const char *path, u32 flags, mode_t mode) {
    char normalized[VFS_MAX_PATH];
    vfs_normalize_path(normalized, path);
    
    spinlock_acquire(&vfs_lock);
    
    /* Find free file descriptor */
    s64 fd = -1;
    for (u32 i = 0; i < VFS_FD_MAX; i++) {
        if (!fd_table[i]) {
            fd = i;
            break;
        }
    }
    
    if (fd < 0) {
        spinlock_release(&vfs_lock);
        return -1;
    }
    
    /* Look up node */
    vfs_node_t *node = vfs_lookup(normalized);
    
    /* Create if needed */
    if (!node && (flags & O_CREAT)) {
        char *name = vfs_basename(normalized);
        char *dir_path = vfs_dirname(normalized);
        vfs_node_t *parent = vfs_lookup(dir_path);
        
        if (parent && parent->type == FT_DIRECTORY) {
            node = kmalloc(sizeof(vfs_node_t));
            memset(node, 0, sizeof(vfs_node_t));
            strncpy(node->name, name, VFS_MAX_NAME - 1);
            node->type = FT_REGULAR;
            node->mode = mode ? mode : 0644;
            node->inode = next_inode++;
            node->uid = 0;
            node->gid = 0;
            node->refcount = 1;
            node->parent = parent;
            node->nlinks = 1;
            spinlock_init(&node->lock);
            
            /* Add to parent's children */
            node->next = parent->children;
            parent->children = node;
        }
    }
    
    if (!node) {
        spinlock_release(&vfs_lock);
        return -1;
    }
    
    /* Allocate file descriptor */
    file_desc_t *desc = kmalloc(sizeof(file_desc_t));
    if (!desc) {
        spinlock_release(&vfs_lock);
        return -1;
    }
    
    desc->node = node;
    desc->offset = 0;
    desc->flags = flags;
    desc->refcount = 1;
    spinlock_init(&desc->lock);
    
    node->refcount++;
    fd_table[fd] = desc;
    
    spinlock_release(&vfs_lock);
    return fd;
}

s64 vfs_read(s64 fd, void *buf, u64 size) {
    if (fd < 0 || fd >= VFS_FD_MAX || !fd_table[fd]) return -1;
    
    file_desc_t *desc = fd_table[fd];
    vfs_node_t *node = desc->node;
    
    if (!(desc->flags & (O_RDONLY | O_RDWR))) return -1;
    
    spinlock_acquire(&desc->lock);
    
    /* Check permissions */
    task_t *current = task_get_current();
    if (!perm_check_read(current ? current->uid : 0,
                         current ? current->gid : 0,
                         node->mode)) {
        spinlock_release(&desc->lock);
        return -1;
    }
    
    s64 bytes_read = 0;
    
    /* If filesystem has read handler, use it */
    if (node->fs && node->fs->read) {
        bytes_read = node->fs->read(node, buf, desc->offset, size);
    } else if (node->fs_data) {
        /* Read from in-memory file data */
        u64 avail = node->size;
        if (desc->offset < avail) {
            bytes_read = MIN(size, avail - desc->offset);
            memcpy(buf, (u8 *)node->fs_data + desc->offset, bytes_read);
        }
    }
    
    desc->offset += bytes_read;
    node->atime = 0; /* TODO: get timestamp */
    
    spinlock_release(&desc->lock);
    return bytes_read;
}

s64 vfs_write(s64 fd, const void *buf, u64 size) {
    if (fd < 0 || fd >= VFS_FD_MAX || !fd_table[fd]) return -1;
    
    file_desc_t *desc = fd_table[fd];
    vfs_node_t *node = desc->node;
    
    if (!(desc->flags & (O_WRONLY | O_RDWR))) return -1;
    
    spinlock_acquire(&desc->lock);
    
    /* Check permissions */
    task_t *current = task_get_current();
    if (!perm_check_write(current ? current->uid : 0,
                          current ? current->gid : 0,
                          node->mode)) {
        spinlock_release(&desc->lock);
        return -1;
    }
    
    s64 bytes_written = 0;
    
    if (node->fs && node->fs->write) {
        bytes_written = node->fs->write(node, buf, desc->offset, size);
    } else {
        /* Write to in-memory buffer */
        u64 new_size = desc->offset + size;
        
        if (new_size > node->size) {
            void *new_data = kmalloc(new_size);
            if (!new_data) {
                spinlock_release(&desc->lock);
                return -1;
            }
            
            if (node->fs_data) {
                memcpy(new_data, node->fs_data, node->size);
                kfree(node->fs_data);
            }
            node->fs_data = new_data;
            node->size = new_size;
        }
        
        memcpy((u8 *)node->fs_data + desc->offset, buf, size);
        bytes_written = size;
    }
    
    desc->offset += bytes_written;
    node->mtime = 0;
    
    spinlock_release(&desc->lock);
    return bytes_written;
}

s64 vfs_seek(s64 fd, s64 offset, u32 whence) {
    if (fd < 0 || fd >= VFS_FD_MAX || !fd_table[fd]) return -1;
    
    file_desc_t *desc = fd_table[fd];
    
    switch (whence) {
    case SEEK_SET:
        desc->offset = offset;
        break;
    case SEEK_CUR:
        desc->offset += offset;
        break;
    case SEEK_END:
        desc->offset = desc->node->size + offset;
        break;
    default:
        return -1;
    }
    
    return desc->offset;
}

void vfs_close(s64 fd) {
    if (fd < 0 || fd >= VFS_FD_MAX) return;
    
    spinlock_acquire(&vfs_lock);
    
    file_desc_t *desc = fd_table[fd];
    if (!desc) {
        spinlock_release(&vfs_lock);
        return;
    }
    
    fd_table[fd] = NULL;
    
    desc->refcount--;
    if (desc->refcount == 0) {
        vfs_node_t *node = desc->node;
        node->refcount--;
        
        /* If filesystem has close handler */
        if (node->fs && node->fs->close) {
            node->fs->close(node);
        }
        
        /* If refcount reaches 0 and no parent, free */
        if (node->refcount == 0 && !node->parent && node != vfs_root_node) {
            if (node->fs_data) kfree(node->fs_data);
            kfree(node);
        }
        
        kfree(desc);
    }
    
    spinlock_release(&vfs_lock);
}

s64 vfs_readdir(s64 fd, dirent_t *dirent) {
    if (fd < 0 || fd >= VFS_FD_MAX || !fd_table[fd]) return -1;
    
    file_desc_t *desc = fd_table[fd];
    vfs_node_t *node = desc->node;
    
    if (node->type != FT_DIRECTORY) return -1;
    
    spinlock_acquire(&desc->lock);
    
    /* Use filesystem's readdir if available */
    if (node->fs && node->fs->readdir) {
        s64 ret = node->fs->readdir(node, desc->offset, dirent);
        if (ret >= 0) {
            desc->offset++;
        }
        spinlock_release(&desc->lock);
        return ret;
    }
    
    /* Walk through children list */
    vfs_node_t *child = node->children;
    u64 idx = 0;
    
    while (child && idx < desc->offset) {
        child = child->next;
        idx++;
    }
    
    if (!child) {
        spinlock_release(&desc->lock);
        return -1;
    }
    
    dirent->inode = child->inode;
    strncpy(dirent->name, child->name, VFS_MAX_NAME - 1);
    dirent->type = child->type;
    
    desc->offset++;
    
    spinlock_release(&desc->lock);
    return 0;
}

s64 vfs_mkdir(const char *path, mode_t mode) {
    char normalized[VFS_MAX_PATH];
    vfs_normalize_path(normalized, path);
    
    char *name = vfs_basename(normalized);
    char *dir_path = vfs_dirname(normalized);
    
    vfs_node_t *parent = vfs_lookup(dir_path);
    if (!parent || parent->type != FT_DIRECTORY) return -1;
    
    /* Check if already exists */
    vfs_node_t *existing = vfs_lookup(normalized);
    if (existing) return -1;
    
    vfs_node_t *node = kmalloc(sizeof(vfs_node_t));
    memset(node, 0, sizeof(vfs_node_t));
    strncpy(node->name, name, VFS_MAX_NAME - 1);
    node->type = FT_DIRECTORY;
    node->mode = mode ? mode : 0755;
    node->inode = next_inode++;
    node->uid = 0;
    node->gid = 0;
    node->refcount = 1;
    node->parent = parent;
    node->nlinks = 2;
    spinlock_init(&node->lock);
    
    node->next = parent->children;
    parent->children = node;
    
    return 0;
}

s64 vfs_create(const char *path, mode_t mode) {
    return vfs_open(path, O_CREAT | O_RDWR, mode);
}

s64 vfs_unlink(const char *path) {
    char normalized[VFS_MAX_PATH];
    vfs_normalize_path(normalized, path);
    
    vfs_node_t *node = vfs_lookup(normalized);
    if (!node) return -1;
    
    /* Remove from parent's children list */
    if (node->parent) {
        vfs_node_t **prev = &node->parent->children;
        while (*prev && *prev != node) prev = &(*prev)->next;
        if (*prev) *prev = node->next;
    }
    
    node->refcount--;
    if (node->refcount == 0) {
        if (node->fs_data) kfree(node->fs_data);
        kfree(node);
    }
    
    return 0;
}

s64 vfs_stat(const char *path, stat_t *stat) {
    vfs_node_t *node = vfs_lookup(path);
    if (!node) return -1;
    
    stat->size = node->size;
    stat->type = node->type;
    stat->mode = node->mode;
    stat->inode = node->inode;
    stat->uid = node->uid;
    stat->gid = node->gid;
    stat->nlinks = node->nlinks;
    stat->atime = node->atime;
    stat->mtime = node->mtime;
    stat->ctime = node->ctime;
    stat->blksize = PAGE_SIZE;
    stat->blocks = (node->size + PAGE_SIZE - 1) / PAGE_SIZE;
    
    return 0;
}

s64 vfs_truncate(s64 fd, u64 size) {
    if (fd < 0 || fd >= VFS_FD_MAX || !fd_table[fd]) return -1;
    
    file_desc_t *desc = fd_table[fd];
    vfs_node_t *node = desc->node;
    
    if (node->fs && node->fs->truncate) {
        return node->fs->truncate(node, size);
    }
    
    /* Simple in-memory truncate */
    if (size == 0) {
        if (node->fs_data) kfree(node->fs_data);
        node->fs_data = NULL;
        node->size = 0;
    } else if (size < node->size) {
        node->size = size;
    } else {
        void *new_data = kmalloc(size);
        if (!new_data) return -1;
        if (node->fs_data) {
            memcpy(new_data, node->fs_data, node->size);
            kfree(node->fs_data);
        }
        memset((u8 *)new_data + node->size, 0, size - node->size);
        node->fs_data = new_data;
        node->size = size;
    }
    
    return 0;
}

void vfs_register_fs(filesystem_t *fs) {
    if (!fs) return;
    spinlock_acquire(&vfs_lock);
    fs->next = fs_list;
    fs_list = fs;
    spinlock_release(&vfs_lock);
    
    kprintf("[VFS] Registered filesystem: %s\n", fs->name);
}

s64 vfs_mount(const char *path, const char *device, const char *fstype) {
    char normalized[VFS_MAX_PATH];
    vfs_normalize_path(normalized, path);
    
    /* Find filesystem driver */
    filesystem_t *fs = fs_list;
    while (fs) {
        if (strcmp(fs->name, fstype) == 0) break;
        fs = fs->next;
    }
    
    if (!fs) {
        kprintf("[VFS] Unknown filesystem type: %s\n", fstype);
        return -1;
    }
    
    vfs_node_t *mount_point = vfs_lookup(normalized);
    if (!mount_point) return -1;
    
    vfs_mount_t *mount = kmalloc(sizeof(vfs_mount_t));
    memset(mount, 0, sizeof(vfs_mount_t));
    strncpy(mount->path, normalized, VFS_MAX_PATH - 1);
    mount->fs = fs;
    mount->root = mount_point;
    
    mount->next = mount_list;
    mount_list = mount;
    
    kprintf("[VFS] Mounted %s on %s (type: %s)\n", device, path, fstype);
    return 0;
}
