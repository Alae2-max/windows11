/* ZaroOS - ATA/IDE Disk Driver */
#include "types.h"
#include "drivers.h"

static ata_device_t ata_devices[4];
static u32 ata_device_count = 0;

static void ata_wait(ata_device_t *dev) {
    /* Wait 400ns by reading status port 4 times */
    for (int i = 0; i < 4; i++) {
        inb(dev->base_port + ATA_REG_STATUS);
    }
}

static bool ata_wait_ready(ata_device_t *dev) {
    /* Wait up to 30 seconds */
    for (u32 timeout = 300000; timeout > 0; timeout--) {
        u8 status = inb(dev->base_port + ATA_REG_STATUS);
        
        if (status & 0x01) { /* ERR */
            return false;
        }
        if (status & 0x20) { /* DRQ - data ready */
            return true;
        }
        if (status & 0x40) { /* DRDY - drive ready */
            if (!(status & 0x80)) { /* BSY cleared */
                return true;
            }
        }
        
        /* Small delay */
        for (volatile int i = 0; i < 1000; i++);
    }
    return false;
}

static bool ata_wait_busy(ata_device_t *dev) {
    for (u32 timeout = 300000; timeout > 0; timeout--) {
        u8 status = inb(dev->base_port + ATA_REG_STATUS);
        if (!(status & 0x80)) break; /* BSY cleared */
        if (status & 0x01) return false; /* ERR */
    }
    return true;
}

s64 ata_read(ata_device_t *dev, u64 lba, u8 *buf, u32 sectors) {
    if (!dev || sectors == 0) return -1;
    
    spinlock_acquire(&dev->lock);
    
    /* Wait for drive to be ready */
    if (!ata_wait_busy(dev)) {
        spinlock_release(&dev->lock);
        return -1;
    }
    
    /* Select drive and LBA */
    u8 drive_byte = 0xE0 | (dev->master ? 0 : 0x10);
    
    outb(dev->base_port + ATA_REG_DRIVE, drive_byte | ((lba >> 24) & 0x0F));
    outb(dev->base_port + ATA_REG_COUNT, (sectors >> 8) & 0xFF);
    outb(dev->base_port + ATA_REG_LBA_LO, (lba >> 24) & 0xFF);
    outb(dev->base_port + ATA_REG_LBA_MID, 0);
    outb(dev->base_port + ATA_REG_LBA_HI, 0);
    
    outb(dev->base_port + ATA_REG_COUNT, sectors & 0xFF);
    outb(dev->base_port + ATA_REG_LBA_LO, lba & 0xFF);
    outb(dev->base_port + ATA_REG_LBA_MID, (lba >> 8) & 0xFF);
    outb(dev->base_port + ATA_REG_LBA_HI, (lba >> 16) & 0xFF);
    outb(dev->base_port + ATA_REG_CMD, ATA_CMD_READ);
    
    /* Read data */
    for (u32 i = 0; i < sectors; i++) {
        if (!ata_wait_ready(dev)) {
            spinlock_release(&dev->lock);
            return -1;
        }
        
        /* Read 256 words (512 bytes) */
        u16 *buf16 = (u16 *)(buf + i * SECTOR_SIZE);
        for (u32 j = 0; j < 256; j++) {
            buf16[j] = inw(dev->base_port + ATA_REG_DATA);
        }
        
        ata_wait(dev);
    }
    
    spinlock_release(&dev->lock);
    return 0;
}

s64 ata_write(ata_device_t *dev, u64 lba, const u8 *buf, u32 sectors) {
    if (!dev || sectors == 0) return -1;
    
    spinlock_acquire(&dev->lock);
    
    if (!ata_wait_busy(dev)) {
        spinlock_release(&dev->lock);
        return -1;
    }
    
    u8 drive_byte = 0xE0 | (dev->master ? 0 : 0x10);
    
    outb(dev->base_port + ATA_REG_DRIVE, drive_byte | ((lba >> 24) & 0x0F));
    outb(dev->base_port + ATA_REG_COUNT, (sectors >> 8) & 0xFF);
    outb(dev->base_port + ATA_REG_LBA_LO, (lba >> 24) & 0xFF);
    outb(dev->base_port + ATA_REG_LBA_MID, 0);
    outb(dev->base_port + ATA_REG_LBA_HI, 0);
    
    outb(dev->base_port + ATA_REG_COUNT, sectors & 0xFF);
    outb(dev->base_port + ATA_REG_LBA_LO, lba & 0xFF);
    outb(dev->base_port + ATA_REG_LBA_MID, (lba >> 8) & 0xFF);
    outb(dev->base_port + ATA_REG_LBA_HI, (lba >> 16) & 0xFF);
    outb(dev->base_port + ATA_REG_CMD, ATA_CMD_WRITE);
    
    for (u32 i = 0; i < sectors; i++) {
        if (!ata_wait_ready(dev)) {
            spinlock_release(&dev->lock);
            return -1;
        }
        
        const u16 *buf16 = (const u16 *)(buf + i * SECTOR_SIZE);
        for (u32 j = 0; j < 256; j++) {
            outw(dev->base_port + ATA_REG_DATA, buf16[j]);
        }
        
        ata_wait(dev);
    }
    
    /* Flush cache */
    outb(dev->base_port + ATA_REG_CMD, 0xE7);
    ata_wait_busy(dev);
    
    spinlock_release(&dev->lock);
    return 0;
}

static bool ata_identify(ata_device_t *dev) {
    /* Select drive */
    outb(dev->base_port + ATA_REG_DRIVE, dev->master ? 0xA0 : 0xB0);
    outb(dev->base_port + ATA_REG_COUNT, 0);
    outb(dev->base_port + ATA_REG_LBA_LO, 0);
    outb(dev->base_port + ATA_REG_LBA_MID, 0);
    outb(dev->base_port + ATA_REG_LBA_HI, 0);
    outb(dev->base_port + ATA_REG_CMD, ATA_CMD_IDENTIFY);
    
    /* Check if drive exists */
    u8 status = inb(dev->base_port + ATA_REG_STATUS);
    if (status == 0) return false;
    
    /* Wait for BSY to clear */
    if (!ata_wait_busy(dev)) {
        /* Might be ATAPI - skip */
        return false;
    }
    
    /* Check for DRQ */
    if (!(inb(dev->base_port + ATA_REG_STATUS) & 0x08)) {
        return false;
    }
    
    /* Read identify data */
    u16 identify[256];
    for (int i = 0; i < 256; i++) {
        identify[i] = inw(dev->base_port + ATA_REG_DATA);
    }
    
    /* Extract model (words 27-46, byte-swapped) */
    char *model = (char *)&identify[27];
    for (int i = 0; i < 40; i += 2) {
        char temp = model[i];
        model[i] = model[i + 1];
        model[i + 1] = temp;
    }
    model[40] = 0;
    
    /* Trim trailing spaces */
    for (int i = 39; i >= 0; i--) {
        if (model[i] == ' ') model[i] = 0;
        else break;
    }
    
    strncpy(dev->model, model, 40);
    dev->model[40] = 0;
    
    /* Check for LBA48 support (word 83 bit 10) */
    bool lba48 = (identify[83] & (1 << 10)) != 0;
    
    /* Get total sectors */
    if (lba48) {
        dev->total_sectors = *(u64 *)&identify[100];
    } else {
        dev->total_sectors = *(u32 *)&identify[60];
    }
    
    return true;
}

void ata_init(void) {
    /* Probe primary and secondary channels */
    u16 ports[] = {ATA_PRIMARY, ATA_SECONDARY, 0x1E8, 0x168};
    
    for (u32 i = 0; i < 4 && ata_device_count < 4; i++) {
        /* Master */
        ata_device_t *dev = &ata_devices[ata_device_count];
        dev->base_port = ports[i];
        dev->alt_port = ports[i] == ATA_PRIMARY ? 0x3F6 : (ports[i] + 0x206);
        dev->master = true;
        spinlock_init(&dev->lock);
        
        if (ata_identify(dev)) {
            kprintf("[ATA] Found %s (%d MB, LBA sectors: %d)\n",
                    dev->model,
                    (u32)(dev->total_sectors * 512 / (1024 * 1024)),
                    dev->total_sectors);
            ata_device_count++;
        }
        
        if (ata_device_count >= 4) break;
        
        /* Slave */
        ata_device_t *dev2 = &ata_devices[ata_device_count];
        dev2->base_port = ports[i];
        dev2->alt_port = dev->alt_port;
        dev2->master = false;
        spinlock_init(&dev2->lock);
        
        if (ata_identify(dev2)) {
            kprintf("[ATA] Found %s (%d MB, LBA sectors: %d)\n",
                    dev2->model,
                    (u32)(dev2->total_sectors * 512 / (1024 * 1024)),
                    dev2->total_sectors);
            ata_device_count++;
        }
    }
    
    kprintf("[ATA] Initialized %d ATA device(s)\n", ata_device_count);
}

ata_device_t *ata_get_device(u32 idx) {
    if (idx < ata_device_count) {
        return &ata_devices[idx];
    }
    return NULL;
}
