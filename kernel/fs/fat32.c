/* ZaroOS - FAT32 Filesystem Driver */
#include "types.h"
#include "vfs.h"
#include "drivers.h"

/* FAT32 BPB */
typedef struct __attribute__((packed)) {
    u8  jmp[3];
    u8  oem[8];
    u16 bytes_per_sector;
    u8  sectors_per_cluster;
    u16 reserved_sectors;
    u8  num_fats;
    u16 root_entries;
    u16 total_sectors_16;
    u8  media;
    u16 sectors_per_fat_16;
    u16 sectors_per_track;
    u16 num_heads;
    u32 hidden_sectors;
    u32 total_sectors_32;
    
    /* FAT32 Extended BPB */
    u32 sectors_per_fat;
    u16 flags;
    u16 version;
    u32 root_cluster;
    u16 fs_info_sector;
    u16 backup_boot_sector;
    u8  reserved[12];
    u8  drive_number;
    u8  reserved1;
    u8  boot_signature;
    u32 volume_id;
    u8  volume_label[11];
    u8  fs_type[8];
    u8  boot_code[420];
    u16 boot_sector_signature;
} fat32_bpb_t;

/* FAT32 directory entry */
typedef struct __attribute__((packed)) {
    u8  name[11];
    u8  attributes;
    u8  reserved;
    u8  creation_time_tenths;
    u16 creation_time;
    u16 creation_date;
    u16 access_date;
    u16 first_cluster_high;
    u16 modification_time;
    u16 modification_date;
    u16 first_cluster_low;
    u32 file_size;
} fat32_dir_entry_t;

/* Long filename entry */
typedef struct __attribute__((packed)) {
    u8  order;
    u16 name1[5];
    u8  attributes;
    u8  type;
    u8  checksum;
    u16 name2[6];
    u16 zero;
    u16 name3[2];
} fat32_lfn_entry_t;

typedef struct {
    ata_device_t *device;
    fat32_bpb_t bpb;
    u32 fat_start;
    u32 data_start;
    u32 root_cluster;
    u32 sectors_per_cluster;
    u32 cluster_size;
    u8 *fat_cache;
    spinlock_t lock;
} fat32_fs_t;

static fat32_fs_t *fat32_mount_data = NULL;

static u32 fat32_get_cluster(fat32_fs_t *fs, u32 cluster) {
    if (cluster < 2) return 0;
    
    u32 fat_offset = cluster * 4;
    u32 fat_sector = fs->fat_start + (fat_offset / fs->bpb.bytes_per_sector);
    u32 ent_offset = fat_offset % fs->bpb.bytes_per_sector;
    
    u8 sector_buf[512];
    ata_read(fs->device, fat_sector, sector_buf, 1);
    
    return *(u32 *)&sector_buf[ent_offset] & 0x0FFFFFFF;
}

static u32 fat32_set_cluster(fat32_fs_t *fs, u32 cluster, u32 value) {
    if (cluster < 2) return 0;
    
    u32 fat_offset = cluster * 4;
    u32 fat_sector = fs->fat_start + (fat_offset / fs->bpb.bytes_per_sector);
    u32 ent_offset = fat_offset % fs->bpb.bytes_per_sector;
    
    u8 sector_buf[512];
    ata_read(fs->device, fat_sector, sector_buf, 1);
    *(u32 *)&sector_buf[ent_offset] = (*(u32 *)&sector_buf[ent_offset] & 0xF0000000) | (value & 0x0FFFFFFF);
    ata_write(fs->device, fat_sector, sector_buf, 1);
    
    return 0;
}

static u32 fat32_find_free_cluster(fat32_fs_t *fs) {
    u32 total_clusters = (fs->bpb.total_sectors_32 - fs->data_start) / fs->sectors_per_cluster;
    
    for (u32 i = 2; i < total_clusters; i++) {
        if (fat32_get_cluster(fs, i) == 0) {
            fat32_set_cluster(fs, i, 0x0FFFFFFF); /* Mark as end-of-chain */
            return i;
        }
    }
    return 0;
}

static u32 fat32_cluster_to_sector(fat32_fs_t *fs, u32 cluster) {
    return fs->data_start + (cluster - 2) * fs->sectors_per_cluster;
}

static void fat32_read_cluster(fat32_fs_t *fs, u32 cluster, u8 *buf) {
    u32 sector = fat32_cluster_to_sector(fs, cluster);
    for (u32 i = 0; i < fs->sectors_per_cluster; i++) {
        ata_read(fs->device, sector + i, buf + i * 512, 1);
    }
}

static void fat32_write_cluster(fat32_fs_t *fs, u32 cluster, const u8 *buf) {
    u32 sector = fat32_cluster_to_sector(fs, cluster);
    for (u32 i = 0; i < fs->sectors_per_cluster; i++) {
        ata_write(fs->device, sector + i, buf + i * 512, 1);
    }
}

static void fat32_name_to_dos(const char *name, u8 *dos_name) {
    memset(dos_name, ' ', 11);
    
    const char *dot = strrchr(name, '.');
    u32 name_len = dot ? (u32)(dot - name) : strlen(name);
    u32 ext_len = dot ? strlen(dot + 1) : 0;
    
    /* Name (8 chars) */
    for (u32 i = 0; i < name_len && i < 8; i++) {
        char c = name[i];
        if (c >= 'a' && c <= 'z') c -= 32;
        dos_name[i] = c;
    }
    
    /* Extension (3 chars) */
    for (u32 i = 0; i < ext_len && i < 3; i++) {
        char c = dot[i + 1];
        if (c >= 'a' && c <= 'z') c -= 32;
        dos_name[8 + i] = c;
    }
}

/* FAT32 filesystem operations */
static s64 fat32_read(vfs_node_t *node, void *buf, u64 offset, u64 size) {
    fat32_fs_t *fs = (fat32_fs_t *)node->fs_data;
    if (!fs) return -1;
    
    u32 start_cluster = (u32)(u64)node;
    if (start_cluster < 2) return -1;
    
    spinlock_acquire(&fs->lock);
    
    u64 bytes_read = 0;
    u32 cluster = start_cluster;
    
    /* Skip to offset */
    u32 cluster_skip = offset / fs->cluster_size;
    for (u32 i = 0; i < cluster_skip && cluster >= 2 && cluster < 0x0FFFFFF8; i++) {
        cluster = fat32_get_cluster(fs, cluster);
    }
    
    u64 cluster_offset = offset % fs->cluster_size;
    u8 *cluster_buf = kmalloc(fs->cluster_size);
    
    while (bytes_read < size && cluster >= 2 && cluster < 0x0FFFFFF8) {
        fat32_read_cluster(fs, cluster, cluster_buf);
        
        u64 to_copy = fs->cluster_size - cluster_offset;
        if (to_copy > size - bytes_read) to_copy = size - bytes_read;
        
        memcpy((u8 *)buf + bytes_read, cluster_buf + cluster_offset, to_copy);
        bytes_read += to_copy;
        cluster_offset = 0;
        
        cluster = fat32_get_cluster(fs, cluster);
    }
    
    kfree(cluster_buf);
    spinlock_release(&fs->lock);
    return bytes_read;
}

static s64 fat32_write(vfs_node_t *node, const void *buf, u64 offset, u64 size) {
    fat32_fs_t *fs = (fat32_fs_t *)node->fs_data;
    if (!fs) return -1;
    
    spinlock_acquire(&fs->lock);
    
    /* Simple write - read-modify-write clusters */
    u32 start_cluster = (u32)(u64)node;
    u32 cluster = start_cluster;
    u8 *cluster_buf = kmalloc(fs->cluster_size);
    
    /* Skip to offset cluster */
    u32 cluster_skip = offset / fs->cluster_size;
    for (u32 i = 0; i < cluster_skip && cluster >= 2 && cluster < 0x0FFFFFF8; i++) {
        u32 next = fat32_get_cluster(fs, cluster);
        if (next >= 0x0FFFFFF8 && i < cluster_skip - 1) {
            /* Need to extend file */
            next = fat32_find_free_cluster(fs);
            fat32_set_cluster(fs, cluster, next);
        }
        cluster = next;
    }
    
    u64 cluster_off = offset % fs->cluster_size;
    u64 bytes_written = 0;
    
    while (bytes_written < size && cluster >= 2 && cluster < 0x0FFFFFFF) {
        fat32_read_cluster(fs, cluster, cluster_buf);
        
        u64 to_copy = fs->cluster_size - cluster_off;
        if (to_copy > size - bytes_written) to_copy = size - bytes_written;
        
        memcpy(cluster_buf + cluster_off, (u8 *)buf + bytes_written, to_copy);
        fat32_write_cluster(fs, cluster, cluster_buf);
        
        bytes_written += to_copy;
        cluster_off = 0;
        
        u32 next = fat32_get_cluster(fs, cluster);
        if (next >= 0x0FFFFFF8 && bytes_written < size) {
            next = fat32_find_free_cluster(fs);
            fat32_set_cluster(fs, cluster, next);
        }
        cluster = next;
    }
    
    kfree(cluster_buf);
    spinlock_release(&fs->lock);
    return bytes_written;
}

static s64 fat32_readdir(vfs_node_t *node, u64 index, dirent_t *dirent) {
    fat32_fs_t *fs = (fat32_fs_t *)node->fs_data;
    if (!fs) return -1;
    
    spinlock_acquire(&fs->lock);
    
    u32 cluster = (u32)(u64)node;
    u8 *cluster_buf = kmalloc(fs->cluster_size);
    u32 ents_per_cluster = fs->cluster_size / sizeof(fat32_dir_entry_t);
    u64 total_idx = 0;
    
    while (cluster >= 2 && cluster < 0x0FFFFFF8) {
        fat32_read_cluster(fs, cluster, cluster_buf);
        fat32_dir_entry_t *entries = (fat32_dir_entry_t *)cluster_buf;
        
        for (u32 i = 0; i < ents_per_cluster; i++) {
            if (entries[i].name[0] == 0) {
                kfree(cluster_buf);
                spinlock_release(&fs->lock);
                return -1; /* End of directory */
            }
            if (entries[i].name[0] == 0xE5) continue; /* Deleted */
            if (entries[i].attributes == 0x0F) continue; /* LFN entry */
            
            if (total_idx == index) {
                /* Convert DOS name */
                u32 j = 0;
                for (u32 k = 0; k < 8 && entries[i].name[k] != ' '; k++) {
                    dirent->name[j++] = entries[i].name[k] >= 'A' && entries[i].name[k] <= 'Z' ?
                                        entries[i].name[k] + 32 : entries[i].name[k];
                }
                if (entries[i].name[8] != ' ') {
                    dirent->name[j++] = '.';
                    for (u32 k = 8; k < 11 && entries[i].name[k] != ' '; k++) {
                        dirent->name[j++] = entries[i].name[k] >= 'A' && entries[i].name[k] <= 'Z' ?
                                            entries[i].name[k] + 32 : entries[i].name[k];
                    }
                }
                dirent->name[j] = 0;
                dirent->type = (entries[i].attributes & 0x10) ? FT_DIRECTORY : FT_REGULAR;
                dirent->inode = entries[i].first_cluster_low | ((u64)entries[i].first_cluster_high << 16);
                
                kfree(cluster_buf);
                spinlock_release(&fs->lock);
                return 0;
            }
            total_idx++;
        }
        
        cluster = fat32_get_cluster(fs, cluster);
    }
    
    kfree(cluster_buf);
    spinlock_release(&fs->lock);
    return -1;
}

static vfs_node_t *fat32_lookup(vfs_node_t *node, const char *name) {
    fat32_fs_t *fs = (fat32_fs_t *)node->fs_data;
    if (!fs) return NULL;
    
    u32 cluster = (u32)(u64)node;
    u8 *cluster_buf = kmalloc(fs->cluster_size);
    u8 dos_name[11];
    fat32_name_to_dos(name, dos_name);
    
    while (cluster >= 2 && cluster < 0x0FFFFFF8) {
        fat32_read_cluster(fs, cluster, cluster_buf);
        fat32_dir_entry_t *entries = (fat32_dir_entry_t *)cluster_buf;
        
        for (u32 i = 0; i < fs->cluster_size / sizeof(fat32_dir_entry_t); i++) {
            if (entries[i].name[0] == 0) {
                kfree(cluster_buf);
                return NULL;
            }
            if (entries[i].name[0] == 0xE5 || entries[i].attributes == 0x0F) continue;
            
            if (memcmp(entries[i].name, dos_name, 11) == 0) {
                u32 first_cluster = entries[i].first_cluster_low | ((u64)entries[i].first_cluster_high << 16);
                
                vfs_node_t *new_node = kmalloc(sizeof(vfs_node_t));
                memset(new_node, 0, sizeof(vfs_node_t));
                strncpy(new_node->name, name, VFS_MAX_NAME - 1);
                new_node->type = (entries[i].attributes & 0x10) ? FT_DIRECTORY : FT_REGULAR;
                new_node->inode = first_cluster;
                new_node->size = entries[i].file_size;
                new_node->fs = node->fs;
                new_node->fs_data = fs;
                new_node->nlinks = 1;
                spinlock_init(&new_node->lock);
                
                kfree(cluster_buf);
                return new_node;
            }
        }
        cluster = fat32_get_cluster(fs, cluster);
    }
    
    kfree(cluster_buf);
    return NULL;
}

/* Initialize FAT32 filesystem driver */
void fat32_init(void) {
    static filesystem_t fat32_fs = {
        .name = "fat32",
        .read = fat32_read,
        .write = fat32_write,
        .readdir = fat32_readdir,
        .lookup = fat32_lookup,
        .mkdir = NULL,
        .create = NULL,
        .unlink = NULL,
        .truncate = NULL,
        .close = NULL
    };
    
    vfs_register_fs(&fat32_fs);
    
    /* Try to mount first ATA device as FAT32 */
    ata_device_t *dev = ata_get_device(0);
    if (dev) {
        u8 sector_buf[512];
        if (ata_read(dev, 0, sector_buf, 1) == 0) {
            fat32_bpb_t *bpb = (fat32_bpb_t *)sector_buf;
            
            /* Verify FAT32 signature */
            if (bpb->boot_sector_signature == 0xAA55 &&
                memcmp(bpb->fs_type, "FAT32   ", 8) == 0) {
                
                fat32_fs_t *fs = kmalloc(sizeof(fat32_fs_t));
                memset(fs, 0, sizeof(fat32_fs_t));
                memcpy(&fs->bpb, bpb, sizeof(fat32_bpb_t));
                fs->device = dev;
                fs->fat_start = bpb->reserved_sectors;
                fs->sectors_per_cluster = bpb->sectors_per_cluster;
                fs->cluster_size = bpb->bytes_per_sector * bpb->sectors_per_cluster;
                fs->data_start = fs->fat_start + bpb->num_fats * bpb->sectors_per_fat;
                fs->root_cluster = bpb->root_cluster;
                spinlock_init(&fs->lock);
                
                fat32_mount_data = fs;
                
                vfs_mount("/mnt/fat32", "/dev/sda1", "fat32");
                kprintf("[FAT32] Mounted FAT32 volume: %s\n", bpb->volume_label);
            }
        }
    }
    
    kprintf("[FAT32] Driver initialized\n");
}
