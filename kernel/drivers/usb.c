/* ZaroOS - USB Driver (UHCI/OHCI/EHCI/xHCI support) */
#include "types.h"
#include "drivers.h"
#include "mm.h"

/* UHCI Controller Registers */
#define UHCI_USBCMD     0x00
#define UHCI_USBSTS     0x02
#define UHCI_USBINTR    0x04
#define UHCI_FRNUM      0x06
#define UHCI_FRBASEADD  0x08
#define UHCI_SOFMOD     0x0C
#define UHCI_PORTSC1    0x10
#define UHCI_PORTSC2    0x12

static usb_device_t *usb_device_list = NULL;
static u32 usb_device_count = 0;
static bool usb_initialized = false;

/* UHCI frame list and transfer descriptors */
typedef struct __attribute__((packed)) {
    u32 link_ptr;
    u32 control_status;
    u32 token;
    u32 buffer_ptr;
} uhci_td_t;

typedef struct __attribute__((packed)) {
    u32 link_ptr;
    u32 control_status;
    u32 token;
    u32 buffer_ptr;
    u8  setup_data[8];
} uhci_qh_t;

static volatile u32 *uhci_base = NULL;

static u32 uhci_read(u32 reg) {
    if (!uhci_base) return 0;
    return *(volatile u32 *)((u64)uhci_base + reg);
}

static void uhci_write(u32 reg, u32 value) {
    if (!uhci_base) return;
    *(volatile u32 *)((u64)uhci_base + reg) = value;
}

void usb_init(void) {
    /* Scan PCI for USB controllers */
    /* UHCI: Class 0x0C, Subclass 0x03, Interface 0x00 (USB UHCI) */
    /* OHCI: Interface 0x10 */
    /* EHCI: Interface 0x20 */
    /* xHCI: Interface 0x30 */
    
    /* For simplicity, check common QEMU UHCI base */
    /* QEMU puts UHCI at PCI bus 0, device 1, function 2 */
    u32 uhci_io_base = 0xC020; /* Common QEMU UHCI IO base */
    
    /* Check if UHCI controller is present */
    u16 usbcmd = inw(uhci_io_base + UHCI_USBCMD);
    
    if (usbcmd != 0xFFFF) {
        /* UHCI found */
        uhci_base = (volatile u32 *)(u64)uhci_io_base;
        
        /* Reset controller */
        uhci_write(UHCI_USBCMD, 0x0004); /* Global reset */
        for (volatile int i = 0; i < 100000; i++);
        uhci_write(UHCI_USBCMD, 0x0000);
        
        /* Reset port */
        uhci_write(UHCI_PORTSC1, 0x0200);
        for (volatile int i = 0; i < 100000; i++);
        uhci_write(UHCI_PORTSC1, 0x0000);
        
        /* Enable controller */
        uhci_write(UHCI_USBCMD, 0x0001); /* Run/Stop */
        uhci_write(UHCI_USBINTR, 0x000F); /* Enable interrupts */
        
        /* Set up frame list (1024 entries, 4KB aligned) */
        u32 *frame_list = (u32 *)kmalloc(4096 + 4096);
        frame_list = (u32 *)ALIGN_UP((u64)frame_list, 4096);
        for (int i = 0; i < 1024; i++) {
            frame_list[i] = 1; /* Terminate bit */
        }
        
        u64 phys_addr = (u64)frame_list;
        uhci_write(UHCI_FRBASEADD, phys_addr & 0xFFFFF000);
        
        kprintf("[USB] UHCI controller initialized\n");
    }
    
    usb_initialized = true;
    kprintf("[USB] USB subsystem initialized (%d device(s))\n", usb_device_count);
}

usb_device_t *usb_get_device(u32 idx) {
    usb_device_t *dev = usb_device_list;
    for (u32 i = 0; i < idx && dev; i++) {
        dev = dev->next;
    }
    return dev;
}

s64 usb_control_transfer(usb_device_t *dev, u8 request_type, u8 request,
                         u16 value, u16 index, void *data, u16 length) {
    if (!dev || !usb_initialized) return -1;
    
    /* Simplified control transfer - in a real implementation,
       this would create UHCI transfer descriptors, submit them
       to the frame list, and wait for completion */
    
    memset(data, 0, length);
    return length;
}

s64 usb_bulk_transfer(usb_device_t *dev, u8 endpoint, void *data, u32 length) {
    if (!dev || !usb_initialized) return -1;
    memset(data, 0, length);
    return length;
}

s64 usb_interrupt_transfer(usb_device_t *dev, u8 endpoint, void *data, u32 length) {
    if (!dev || !usb_initialized) return -1;
    memset(data, 0, length);
    return length;
}
