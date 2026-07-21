/* ZaroOS - E1000 Network Interface Card Driver */
#include "types.h"
#include "drivers.h"
#include "net.h"
#include "mm.h"

/* E1000 PCI registers */
#define E1000_REG_CTRL      0x0000
#define E1000_REG_STATUS    0x0008
#define E1000_REG_EERD      0x0014
#define E1000_REG_RDBAL     0x2800
#define E1000_REG_RDBAH     0x2804
#define E1000_REG_RDLEN     0x2808
#define E1000_REG_RDH       0x2810
#define E1000_REG_RDT       0x2818
#define E1000_REG_TDBAL     0x3800
#define E1000_REG_TDBAH     0x3804
#define E1000_REG_TDLEN     0x3808
#define E1000_REG_TDH       0x3810
#define E1000_REG_TDT       0x3818
#define E1000_REG_RCTL      0x0100
#define E1000_REG_TCTL      0x0400
#define E1000_REG_RAL       0x5400
#define E1000_REG_RAH       0x5404
#define E1000_REG_IMS       0x00D0
#define E1000_REG_ICR       0x00C0

/* E1000 descriptor */
typedef struct {
    u64 addr;
    u16 length;
    u16 checksum;
    u8  status;
    u8  errors;
    u16 special;
} e1000_rx_desc_t;

typedef struct {
    u64 addr;
    u16 length;
    u8  cso;
    u8  cmd;
    u8  status;
    u8  css;
    u16 special;
} e1000_tx_desc_t;

/* E1000 device state */
typedef struct {
    u32 mmio_base;
    u8  mac[6];
    e1000_rx_desc_t *rx_descs;
    e1000_tx_desc_t *tx_descs;
    u8  **rx_buffers;
    u8  **tx_buffers;
    u32 rx_index;
    u32 tx_index;
    spinlock_t lock;
} e1000_dev_t;

static e1000_dev_t e1000_dev;
static net_device_t *e1000_netdev = NULL;
static bool e1000_initialized = false;

/* MMIO helpers */
static inline u32 e1000_read(e1000_dev_t *dev, u32 reg) {
    return *(volatile u32 *)((u64)dev->mmio_base + reg);
}

static inline void e1000_write(e1000_dev_t *dev, u32 reg, u32 value) {
    *(volatile u32 *)((u64)dev->mmio_base + reg) = value;
}

/* Read MAC from EEPROM */
static void e1000_read_mac(e1000_dev_t *dev) {
    u32 low = e1000_read(dev, E1000_REG_RAL);
    u32 high = e1000_read(dev, E1000_REG_RAH);
    
    dev->mac[0] = low & 0xFF;
    dev->mac[1] = (low >> 8) & 0xFF;
    dev->mac[2] = (low >> 16) & 0xFF;
    dev->mac[3] = (low >> 24) & 0xFF;
    dev->mac[4] = high & 0xFF;
    dev->mac[5] = (high >> 8) & 0xFF;
}

/* Initialize receive descriptors */
static void e1000_init_rx(e1000_dev_t *dev) {
    dev->rx_descs = (e1000_rx_desc_t *)kmalloc(
        sizeof(e1000_rx_desc_t) * E1000_NUM_RX_DESC + 16);
    dev->rx_descs = (e1000_rx_desc_t *)ALIGN_UP((u64)dev->rx_descs, 16);
    
    dev->rx_buffers = kmalloc(sizeof(u8 *) * E1000_NUM_RX_DESC);
    
    for (u32 i = 0; i < E1000_NUM_RX_DESC; i++) {
        dev->rx_buffers[i] = kmalloc(ETH_MTU + 16);
        memset(dev->rx_buffers[i], 0, ETH_MTU + 16);
        
        dev->rx_descs[i].addr = (u64)(u64)dev->rx_buffers[i];
        dev->rx_descs[i].status = 0;
    }
    
    u64 desc_phys = (u64)dev->rx_descs;
    e1000_write(dev, E1000_REG_RDBAL, desc_phys & 0xFFFFFFFF);
    e1000_write(dev, E1000_REG_RDBAH, (desc_phys >> 32) & 0xFFFFFFFF);
    e1000_write(dev, E1000_REG_RDLEN, sizeof(e1000_rx_desc_t) * E1000_NUM_RX_DESC);
    
    /* Set head/tail pointers */
    e1000_write(dev, E1000_REG_RDH, 0);
    e1000_write(dev, E1000_REG_RDT, E1000_NUM_RX_DESC - 1);
    dev->rx_index = 0;
    
    /* Enable receiver */
    u32 rctl = e1000_read(dev, E1000_REG_RCTL);
    rctl |= (1 << 1);  /* Enable */
    rctl |= (1 << 3);  /* Store bad packets */
    rctl |= (1 << 4);  /* Long packet reception */
    rctl |= (1 << 15); /* Broadcast accept mode */
    rctl |= (1 << 26); /* Strip CRC */
    e1000_write(dev, E1000_REG_RCTL, rctl);
}

/* Initialize transmit descriptors */
static void e1000_init_tx(e1000_dev_t *dev) {
    dev->tx_descs = (e1000_tx_desc_t *)kmalloc(
        sizeof(e1000_tx_desc_t) * E1000_NUM_TX_DESC + 16);
    dev->tx_descs = (e1000_tx_desc_t *)ALIGN_UP((u64)dev->tx_descs, 16);
    
    dev->tx_buffers = kmalloc(sizeof(u8 *) * E1000_NUM_TX_DESC);
    
    for (u32 i = 0; i < E1000_NUM_TX_DESC; i++) {
        dev->tx_buffers[i] = kmalloc(ETH_MTU + 16);
        memset(dev->tx_buffers[i], 0, ETH_MTU + 16);
        
        dev->tx_descs[i].addr = (u64)(u64)dev->tx_buffers[i];
        dev->tx_descs[i].cmd = 0;
        dev->tx_descs[i].status = 1; /* Descriptor done */
    }
    
    u64 desc_phys = (u64)dev->tx_descs;
    e1000_write(dev, E1000_REG_TDBAL, desc_phys & 0xFFFFFFFF);
    e1000_write(dev, E1000_REG_TDBAH, (desc_phys >> 32) & 0xFFFFFFFF);
    e1000_write(dev, E1000_REG_TDLEN, sizeof(e1000_tx_desc_t) * E1000_NUM_TX_DESC);
    
    e1000_write(dev, E1000_REG_TDH, 0);
    e1000_write(dev, E1000_REG_TDT, 0);
    dev->tx_index = 0;
    
    /* Enable transmitter */
    u32 tctl = e1000_read(dev, E1000_REG_TCTL);
    tctl |= (1 << 1);  /* Enable */
    tctl |= (1 << 3);  /* Pad short packets */
    tctl |= (0x0F << 4); /* Collision threshold */
    tctl |= (0x40 << 12); /* Collision distance */
    e1000_write(dev, E1000_REG_TCTL, tctl);
}

s64 e1000_send(net_device_t *ndev, const void *data, u64 size) {
    e1000_dev_t *dev = (e1000_dev_t *)ndev->priv;
    if (!dev || !e1000_initialized || size > ETH_MTU) return -1;
    
    spinlock_acquire(&dev->lock);
    
    /* Wait for current TX descriptor to be done */
    u32 timeout = 100000;
    while (!(dev->tx_descs[dev->tx_index].status & 0x1) && timeout--) {
        cpu_relax();
    }
    
    if (timeout == 0) {
        spinlock_release(&dev->lock);
        return -1;
    }
    
    dev->tx_descs[dev->tx_index].status = 0;
    
    /* Copy data */
    memcpy(dev->tx_buffers[dev->tx_index], data, size);
    if (size < 60) {
        memset(dev->tx_buffers[dev->tx_index] + size, 0, 60 - size);
        size = 60;
    }
    
    dev->tx_descs[dev->tx_index].length = size;
    dev->tx_descs[dev->tx_index].cmd = 0x0B; /* EOP, IFCS, RS */
    
    /* Advance tail */
    u32 old_index = dev->tx_index;
    dev->tx_index = (dev->tx_index + 1) % E1000_NUM_TX_DESC;
    e1000_write(dev, E1000_REG_TDT, dev->tx_index);
    
    spinlock_release(&dev->lock);
    return size;
}

s64 e1000_receive(net_device_t *ndev, void *buf, u64 size) {
    e1000_dev_t *dev = (e1000_dev_t *)ndev->priv;
    if (!dev || !e1000_initialized) return 0;
    
    spinlock_acquire(&dev->lock);
    
    /* Check if there's a packet ready */
    if (!(dev->rx_descs[dev->rx_index].status & 0x1)) {
        spinlock_release(&dev->lock);
        return 0;
    }
    
    u16 pkt_len = dev->rx_descs[dev->rx_index].length;
    
    if (pkt_len > 0 && pkt_len <= size) {
        memcpy(buf, dev->rx_buffers[dev->rx_index], MIN(pkt_len, size));
    }
    
    /* Clear descriptor status */
    dev->rx_descs[dev->rx_index].status = 0;
    
    /* Advance tail */
    u32 old_index = dev->rx_index;
    dev->rx_index = (dev->rx_index + 1) % E1000_NUM_RX_DESC;
    e1000_write(dev, E1000_REG_RDT, (old_index + E1000_NUM_RX_DESC - 1) % E1000_NUM_RX_DESC);
    
    spinlock_release(&dev->lock);
    return pkt_len;
}

void e1000_init(void) {
    memset(&e1000_dev, 0, sizeof(e1000_dev));
    spinlock_init(&e1000_dev.lock);
    
    /* In QEMU, the E1000 is typically at PCI bus 0, device 3, function 0 */
    /* MMIO base address is typically at BAR0. We'll probe PCI. */
    
    /* Simplified: use known QEMU E1000 MMIO base */
    /* E1000 typically at 0xFEB00000 in QEMU with -device e1000 */
    e1000_dev.mmio_base = 0xFEB00000; /* + KERNEL_BASE mapping */
    
    /* Check if E1000 is present by reading MAC */
    u32 reg_check = e1000_read(&e1000_dev, E1000_REG_STATUS);
    if (reg_check == 0xFFFFFFFF || reg_check == 0) {
        /* Try alternate base */
        e1000_dev.mmio_base = 0xFEA00000;
    }
    
    e1000_read_mac(&e1000_dev);
    
    /* Check for valid MAC */
    bool has_mac = false;
    for (int i = 0; i < 6; i++) {
        if (e1000_dev.mac[i] != 0 && e1000_dev.mac[i] != 0xFF) {
            has_mac = true;
            break;
        }
    }
    
    if (!has_mac) {
        /* Use a default MAC for testing */
        e1000_dev.mac[0] = 0x52;
        e1000_dev.mac[1] = 0x54;
        e1000_dev.mac[2] = 0x00;
        e1000_dev.mac[3] = 0x12;
        e1000_dev.mac[4] = 0x34;
        e1000_dev.mac[5] = 0x56;
    }
    
    /* Create network device */
    e1000_netdev = kmalloc(sizeof(net_device_t));
    memset(e1000_netdev, 0, sizeof(net_device_t));
    strncpy(e1000_netdev->name, "eth0", 15);
    memcpy(e1000_netdev->mac, e1000_dev.mac, 6);
    e1000_netdev->mtu = ETH_MTU;
    e1000_netdev->send = e1000_send;
    e1000_netdev->recv = e1000_receive;
    e1000_netdev->priv = &e1000_dev;
    
    /* Initialize RX/TX */
    e1000_init_rx(&e1000_dev);
    e1000_init_tx(&e1000_dev);
    
    /* Enable interrupts */
    e1000_write(&e1000_dev, E1000_REG_IMS, 0x1F6DC);
    e1000_write(&e1000_dev, E1000_REG_IMS, 0xFF & ~4);
    
    e1000_initialized = true;
    
    net_register_device(e1000_netdev);
    
    kprintf("[E1000] NIC initialized (MAC: %02X:%02X:%02X:%02X:%02X:%02X)\n",
            e1000_dev.mac[0], e1000_dev.mac[1], e1000_dev.mac[2],
            e1000_dev.mac[3], e1000_dev.mac[4], e1000_dev.mac[5]);
}
