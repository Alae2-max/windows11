/* ZaroOS - EXT4 Filesystem Driver */
#include "types.h"
#include "vfs.h"
#include "drivers.h"

/* EXT4 Superblock */
typedef struct __attribute__((packed)) {
    u32 inodes_count;
    u32 blocks_count;
    u32 reserved_blocks_count;
    u32 free_blocks_count;
    u32 free_inodes_count;
    u32 first_data_block;
    u32 log_block_size;
    u32 log_cluster_size;
    u32 blocks_per_group;
    u32 clusters_per_group;
    u32 inodes_per_group;
    u32 mtime;
    u32 wtime;
    u16 mnt_count;
    u16 max_mnt_count;
    u16 magic;
    u16 state;
    u16 errors;
    u16 minor_rev_level;
    u32 lastcheck;
    u32 checkinterval;
    u32 creator_os;
    u32 rev_level;
    u16 def_resuid;
    u16 def_resgid;
    
    /* EXT4-specific fields */
    u32 first_ino;
    u16 inode_size;
    u16 block_group_nr;
    u32 feature_compat;
    u32 feature_incompat;
    u32 feature_ro_compat;
    u8  uuid[16];
    u8  volume_name[16];
    u8  last_mounted[64];
    u32 algorithm_usage_bitmap;
    u8  prealloc_blocks;
    u8  prealloc_dir_blocks;
    u16 reserved_gdt_blocks;
    u8  journal_uuid[16];
    u32 journal_inum;
    u32 journal_dev;
    u32 last_orphan;
    u32 hash_seed[4];
    u8  def_hash_version;
    u8  jnl_backup_type;
    u16 group_desc_size;
} ext4_superblock_t;

/* EXT4 Group Descriptor */
typedef struct __attribute__((packed)) {
    u32 block_bitmap;
    u32 inode_bitmap;
    u32 inode_table;
    u16 free_blocks_count;
    u16 free_inodes_count;
    u16 used_dirs_count;
    u16 flags;
    u32 exclude_bitmap;
    u16 block_bitmap_csum;
    u16 inode_bitmap_csum;
    u16 itable_unused;
    u16 checksum;
    
    /* 64-bit support */
    u32 block_bitmap_hi;
    u32 inode_bitmap_hi;
    u32 inode_table_hi;
    u16 free_blocks_hi;
    u16 free_inodes_hi;
    u16 used_dirs_hi;
    u16 itable_unused_hi;
    u32 reserved;
} ext4_group_desc_t;

/* EXT4 Inode */
typedef struct __attribute__((packed)) {
    u16 mode;
    u16 uid;
    u32 size_lo;
    u32 atime;
    u32 ctime;
    u32 mtime;
    u32 dtime;
    u16 gid;
    u16 links_count;
    u32 blocks_lo;
    u32 flags;
    u32 osd1;
    u32 block[15];
    u32 generation;
    u32 file_acl_lo;
    u32 size_hi;
    u32 obso_faddr;
    u8  osd2[12];
    u16 extra_isize;
    u16 checksum_hi;
    u32 ctime_extra;
    u32 mtime_extra;
    u32 atime_extra;
    u32 crtime;
    u32 crtime_extra;
    u32 version_hi;
    u32 projid;
} ext4_inode_t;

/* EXT4 Directory Entry */
typedef struct __attribute__((packed)) {
    u32 inode;
    u16 rec_len;
    u8  name_len;
    u8  file_type;
    char name[0];
} ext4_dir_entry_t;

typedef struct {
    ata_device_t *device;
    ext4_superblock_t sb;
    u32 block_size;
    u32 inode_size;
    u32 blocks_per_group;
    u32 inodes_per_group;
    u32 num_groups;
    u32 group_desc_table_block;
    ext4_group_desc_t *group_desc;
    spinlock_t lock;
} ext4_fs_t;

static ext4_fs_t *ext4_mount_data = NULL;

#define EXT4_SUPERBLOCK_OFFSET 1024
#define EXT4_MAGIC 0xEF53

static void ext4_read_block(ext4_fs_t *fs, u32 block, u8 *buf) {
    u32 sectors_per_block = fs->block_size / 512;
    u64 lba = (u64)block * sectors_per_block;
    ata_read(fs->device, lba, buf, sectors_per_block);
}

static void ext4_write_block(ext4_fs_t *fs, u32 block, const u8 *buf) {
    u32 sectors_per_block = fs->block_size / 512;
    u64 lba = (u64)block * sectors_per_block;
    ata_write(fs->device, lba, buf, sectors_per_block);
}

static void ext4_read_inode(ext4_fs_t *fs, u32 inode_num, ext4_inode_t *inode) {
    u32 group = (inode_num - 1) / fs->inodes_per_group;
    u32 index = (inode_num - 1) % fs->inodes_per_group;
    
    ext4_group_desc_t *gd = &fs->group_desc[group];
    u32 inode_table = gd->inode_table | ((u64)gd->inode_table_hi << 32);
    
    u32 inode_block = inode_table + (index * fs->inode_size) / fs->block_size;
    u32 inode_offset = (index * fs->inode_size) % fs->block_size;
    
    u8 *block_buf = kmalloc(fs->block_size);
    ext4_read_block(fs, inode_block, block_buf);
    memcpy(inode, block_buf + inode_offset, sizeof(ext4_inode_t));
    kfree(block_buf);
}

static u32 ext4_get_inode_block(ext4_fs_t *fs, ext4_inode_t *inode, u32 offset) {
    u32 block_idx = offset / fs->block_size;
    u32 block_size_shift = 0;
    u32 temp = fs->block_size;
    while (temp > 1) { temp >>= 1; block_size_shift++; }
    
    /* Direct blocks */
    if (block_idx < 12) {
        u32 block = inode->block[block_idx];
        return block;
    }
    block_idx -= 12;
    
    /* Indirect */
    u32 ptrs_per_block = fs->block_size / 4;
    
    if (block_idx < ptrs_per_block) {
        u8 *indir_buf = kmalloc(fs->block_size);
        ext4_read_block(fs, inode->block[12], indir_buf);
        u32 block = ((u32 *)indir_buf)[block_idx];
        kfree(indir_buf);
        return block;
    }
    block_idx -= ptrs_per_block;
    
    /* Double indirect */
    if (block_idx < ptrs_per_block * ptrs_per_block) {
        u32 indir1 = block_idx / ptrs_per_block;
        u32 indir2 = block_idx % ptrs_per_block;
        
        u8 *indir_buf = kmalloc(fs->block_size);
        ext4_read_block(fs, inode->block[13], indir_buf);
        u32 dindir_block = ((u32 *)indir_buf)[indir1];
        ext4_read_block(fs, dindir_block, indir_buf);
        u32 block = ((u32 *)indir_buf)[indir2];
        kfree(indir_buf);
        return block;
    }
    
    return 0;
}

/* EXT4 filesystem operations */
static s64 ext4_read(vfs_node_t *node, void *buf, u64 offset, u64 size) {
    ext4_fs_t *fs = ext4_mount_data;
    if (!fs) return -1;
    
    spinlock_acquire(&fs->lock);
    
    ext4_inode_t inode;
    ext4_read_inode(fs, node->inode, &inode);
    
    u64 bytes_read = 0;
    u8 *block_buf = kmalloc(fs->block_size);
    
    while (bytes_read < size && offset + bytes_read < ((u64)inode.size_lo | ((u64)inode.size_hi << 32))) {
        u32 block = ext4_get_inode_block(fs, &inode, offset + bytes_read);
        if (!block) break;
        
        ext4_read_block(fs, block, block_buf);
        
        u32 block_offset = (offset + bytes_read) % fs->block_size;
        u64 to_copy = fs->block_size - block_offset;
        if (to_copy > size - bytes_read) to_copy = size - bytes_read;
        
        memcpy((u8 *)buf + bytes_read, block_buf + block_offset, to_copy);
        bytes_read += to_copy;
    }
    
    kfree(block_buf);
    spinlock_release(&fs->lock);
    return bytes_read;
}

static s64 ext4_readdir(vfs_node_t *node, u64 index, dirent_t *dirent) {
    ext4_fs_t *fs = ext4_mount_data;
    if (!fs) return -1;
    
    ext4_inode_t inode;
    ext4_read_inode(fs, node->inode, &inode);
    
    u8 *block_buf = kmalloc(fs->block_size);
    u64 total_idx = 0;
    u64 offset = 0;
    u64 file_size = (u64)inode.size_lo | ((u64)inode.size_hi << 32);
    
    while (offset < file_size) {
        u32 block = ext4_get_inode_block(fs, &inode, offset);
        if (!block) break;
        
        ext4_read_block(fs, block, block_buf);
        
        u64 block_offset = 0;
        while (block_offset < fs->block_size) {
            ext4_dir_entry_t *entry = (ext4_dir_entry_t *)(block_buf + block_offset);
            
            if (entry->inode == 0) {
                block_offset += entry->rec_len;
                continue;
            }
            
            if (total_idx == index) {
                dirent->inode = entry->inode;
                memcpy(dirent->name, entry->name, entry->name_len);
                dirent->name[entry->name_len] = 0;
                dirent->type = entry->file_type == 2 ? FT_DIRECTORY : FT_REGULAR;
                
                kfree(block_buf);
                return 0;
            }
            
            total_idx++;
            block_offset += entry->rec_len;
        }
        
        offset += fs->block_size;
    }
    
    kfree(block_buf);
    return -1;
}

static vfs_node_t *ext4_lookup(vfs_node_t *node, const char *name) {
    ext4_fs_t *fs = ext4_mount_data;
    if (!fs) return NULL;
    
    ext4_inode_t inode;
    ext4_read_inode(fs, node->inode, &inode);
    
    u8 *block_buf = kmalloc(fs->block_size);
    u64 offset = 0;
    u64 file_size = (u64)inode.size_lo | ((u64)inode.size_hi << 32);
    
    while (offset < file_size) {
        u32 block = ext4_get_inode_block(fs, &inode, offset);
        if (!block) break;
        
        ext4_read_block(fs, block, block_buf);
        
        u64 block_offset = 0;
        while (block_offset < fs->block_size) {
            ext4_dir_entry_t *entry = (ext4_dir_entry_t *)(block_buf + block_offset);
            
            if (entry->inode && entry->name_len == strlen(name) &&
                memcmp(entry->name, name, entry->name_len) == 0) {
                
                ext4_inode_t child_inode;
                ext4_read_inode(fs, entry->inode, &child_inode);
                
                vfs_node_t *new_node = kmalloc(sizeof(vfs_node_t));
                memset(new_node, 0, sizeof(vfs_node_t));
                memcpy(new_node->name, name, entry->name_len);
                new_node->name[entry->name_len] = 0;
                new_node->inode = entry->inode;
                new_node->type = entry->file_type == 2 ? FT_DIRECTORY : FT_REGULAR;
                new_node->size = (u64)child_inode.size_lo | ((u64)child_inode.size_hi << 32);
                new_node->uid = child_inode.uid;
                new_node->gid = child_inode.gid;
                new_node->mode = child_inode.mode;
                new_node->nlinks = child_inode.links_count;
                spinlock_init(&new_node->lock);
                
                kfree(block_buf);
                return new_node;
            }
            
            block_offset += entry->rec_len;
        }
        
        offset += fs->block_size;
    }
    
    kfree(block_buf);
    return NULL;
}

void ext4_init(void) {
    static filesystem_t ext4_fs = {
        .name = "ext4",
        .read = ext4_read,
        .write = NULL,
        .readdir = ext4_readdir,
        .lookup = ext4_lookup,
        .mkdir = NULL,
        .create = NULL,
        .unlink = NULL,
        .truncate = NULL,
        .close = NULL
    };
    
    vfs_register_fs(&ext4_fs);
    
    /* Try to mount EXT4 from second ATA device */
    ata_device_t *dev = ata_get_device(1);
    if (!dev) dev = ata_get_device(0);
    
    if (dev) {
        u8 sector_buf[512];
        
        /* Read superblock at offset 1024 */
        if (ata_read(dev, 2, sector_buf, 1) == 0) {
            ext4_superblock_t *sb = (ext4_superblock_t *)sector_buf;
            
            if (sb->magic == EXT4_MAGIC && sb->rev_level >= 1) {
                ext4_fs_t *fs = kmalloc(sizeof(ext4_fs_t));
                memset(fs, 0, sizeof(ext4_fs_t));
                memcpy(&fs->sb, sb, sizeof(ext4_superblock_t));
                fs->device = dev;
                fs->block_size = 1024 << sb->log_block_size;
                fs->inode_size = sb->inode_size ? sb->inode_size : 128;
                fs->blocks_per_group = sb->blocks_per_group;
                fs->inodes_per_group = sb->inodes_per_group;
                fs->num_groups = (sb->blocks_count + sb->blocks_per_group - 1) / sb->blocks_per_group;
                
                /* Read group descriptors */
                u32 gdt_size = fs->num_groups * sizeof(ext4_group_desc_t);
                fs->group_desc = kmalloc(gdt_size);
                
                u32 gdt_sector = (fs->block_size == 1024) ? 2 : 1;
                u32 gdt_sectors = (gdt_size + 511) / 512;
                ata_read(dev, gdt_sector, (u8 *)fs->group_desc, gdt_sectors);
                
                spinlock_init(&fs->lock);
                ext4_mount_data = fs;
                
                vfs_mount("/mnt/ext4", "/dev/sda2", "ext4");
                kprintf("[EXT4] Mounted EXT4 volume: %s\n", sb->volume_name);
            }
        }
    }
    
    kprintf("[EXT4] Driver initialized\n");
}
