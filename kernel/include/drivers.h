/* ZaroOS - Device Drivers */
#ifndef ZAROOS_DRIVERS_H
#define ZAROOS_DRIVERS_H

#include "types.h"

/* ============================================================
 * Keyboard Driver
 * ============================================================ */
#define KEYBOARD_PORT       0x60
#define KEYBOARD_STATUS     0x64
#define KEYBOARD_BUFFER_SIZE 256

/* Key codes */
#define KEY_ESC        0x01
#define KEY_1          0x02
#define KEY_2          0x03
#define KEY_3          0x04
#define KEY_4          0x05
#define KEY_5          0x06
#define KEY_6          0x07
#define KEY_7          0x08
#define KEY_8          0x09
#define KEY_9          0x0A
#define KEY_0          0x0B
#define KEY_MINUS      0x0C
#define KEY_EQUAL      0x0D
#define KEY_BACKSPACE  0x0E
#define KEY_TAB        0x0F
#define KEY_Q          0x10
#define KEY_W          0x11
#define KEY_E          0x12
#define KEY_R          0x13
#define KEY_T          0x14
#define KEY_Y          0x15
#define KEY_U          0x16
#define KEY_I          0x17
#define KEY_O          0x18
#define KEY_P          0x19
#define KEY_LBRACKET   0x1A
#define KEY_RBRACKET   0x1B
#define KEY_ENTER      0x1C
#define KEY_LCTRL      0x1D
#define KEY_A          0x1E
#define KEY_S          0x1F
#define KEY_D          0x20
#define KEY_F          0x21
#define KEY_G          0x22
#define KEY_H          0x23
#define KEY_J          0x24
#define KEY_K          0x25
#define KEY_L          0x26
#define KEY_SEMICOLON  0x27
#define KEY_QUOTE      0x28
#define KEY_TILDE      0x29
#define KEY_LSHIFT     0x2A
#define KEY_BACKSLASH  0x2B
#define KEY_Z          0x2C
#define KEY_X          0x2D
#define KEY_C          0x2E
#define KEY_V          0x2F
#define KEY_B          0x30
#define KEY_N          0x31
#define KEY_M          0x32
#define KEY_COMMA      0x33
#define KEY_PERIOD     0x34
#define KEY_SLASH      0x35
#define KEY_RSHIFT     0x36
#define KEY_KP_STAR    0x37
#define KEY_LALT       0x38
#define KEY_SPACE      0x39
#define KEY_CAPSLOCK   0x3A
#define KEY_F1         0x3B
#define KEY_F2         0x3C
#define KEY_F3         0x3D
#define KEY_F4         0x3E
#define KEY_F5         0x3F
#define KEY_F6         0x40
#define KEY_F7         0x41
#define KEY_F8         0x42
#define KEY_F9         0x43
#define KEY_F10        0x44
#define KEY_NUMLOCK    0x45
#define KEY_SCROLLLOCK 0x46
#define KEY_KP_7       0x47
#define KEY_KP_8       0x48
#define KEY_KP_9       0x49
#define KEY_KP_MINUS   0x4A
#define KEY_KP_4       0x4B
#define KEY_KP_5       0x4C
#define KEY_KP_6       0x4D
#define KEY_KP_PLUS    0x4E
#define KEY_KP_1       0x4F
#define KEY_KP_2       0x50
#define KEY_KP_3       0x51
#define KEY_KP_0       0x52
#define KEY_KP_PERIOD  0x53
#define KEY_F11        0x57
#define KEY_F12        0x58
#define KEY_KP_ENTER   0x9C
#define KEY_RCTRL      0x9D
#define KEY_KP_SLASH   0xB5
#define KEY_RALT       0xB8
#define KEY_HOME       0xC7
#define KEY_UP         0xC8
#define KEY_PGUP       0xC9
#define KEY_LEFT       0xCB
#define KEY_RIGHT      0xCD
#define KEY_END        0xCF
#define KEY_DOWN       0xD0
#define KEY_PGDN       0xD1
#define KEY_INSERT     0xD2
#define KEY_DELETE     0xD3
#define KEY_LGUI       0xDB
#define KEY_RGUI       0xDC
#define KEY_MENU       0xDD

/* Modifier flags */
#define MOD_LSHIFT    (1 << 0)
#define MOD_RSHIFT    (1 << 1)
#define MOD_LCTRL     (1 << 2)
#define MOD_RCTRL     (1 << 3)
#define MOD_LALT      (1 << 4)
#define MOD_RALT      (1 << 5)
#define MOD_LGUI      (1 << 6)
#define MOD_RGUI      (1 << 7)
#define MOD_CAPSLOCK  (1 << 8)
#define MOD_NUMLOCK   (1 << 9)
#define MOD_SCROLLLOCK (1 << 10)

typedef struct {
    u8 scancode;
    u8 ascii;
    u8 flags; /* 0 = press, 1 = release */
    u16 modifiers;
} key_event_t;

typedef void (*keyboard_callback_t)(key_event_t *event);

void keyboard_init(void);
void keyboard_register_callback(keyboard_callback_t cb);
u8    keyboard_get_modifiers(void);
bool  keyboard_is_key_pressed(u8 scancode);
char  keyboard_scancode_to_ascii(u8 scancode, u16 modifiers);

/* ============================================================
 * Mouse Driver (PS/2)
 * ============================================================ */
#define MOUSE_PORT        0x60
#define MOUSE_STATUS      0x64
#define MOUSE_CMD         0x64
#define MOUSE_DATA_PORT   0x60

typedef struct {
    s32 x, y;        /* Absolute position */
    s32 dx, dy;      /* Delta movement */
    u8  buttons;     /* Button state: bit0=left, bit1=right, bit2=middle */
    u8  scroll;      /* Scroll wheel delta */
} mouse_event_t;

typedef void (*mouse_callback_t)(mouse_event_t *event);

void mouse_init(void);
void mouse_register_callback(mouse_callback_t cb);
void mouse_get_position(s32 *x, s32 *y);
u8   mouse_get_buttons(void);

/* ============================================================
 * Disk Driver (ATA/IDE)
 * ============================================================ */
#define ATA_PRIMARY      0x1F0
#define ATA_SECONDARY    0x170
#define ATA_REG_DATA     0
#define ATA_REG_ERROR    1
#define ATA_REG_COUNT    2
#define ATA_REG_LBA_LO   3
#define ATA_REG_LBA_MID  4
#define ATA_REG_LBA_HI   5
#define ATA_REG_DRIVE    6
#define ATA_REG_CMD      7
#define ATA_REG_STATUS   7
#define ATA_REG_ALT_STATUS 0x3F6

#define ATA_CMD_READ     0x20
#define ATA_CMD_WRITE    0x30
#define ATA_CMD_IDENTIFY 0xEC

#define SECTOR_SIZE      512

typedef struct {
    u16 base_port;
    u16 alt_port;
    u8  master;
    u32 total_sectors;
    char model[41];
    char serial[21];
    spinlock_t lock;
} ata_device_t;

void ata_init(void);
s64 ata_read(ata_device_t *dev, u64 lba, u8 *buf, u32 sectors);
s64 ata_write(ata_device_t *dev, u64 lba, const u8 *buf, u32 sectors);
ata_device_t *ata_get_device(u32 idx);

/* ============================================================
 * USB Driver (UHCI/OHCI/EHCI/xHCI)
 * ============================================================ */
#define USB_MAX_DEVICES   32
#define USB_DESC_DEVICE   1
#define USB_DESC_CONFIG   2
#define USB_DESC_STRING   3
#define USB_DESC_INTERFACE 4
#define USB_DESC_ENDPOINT 5

typedef struct __attribute__((packed)) {
    u8  length;
    u8  descriptor_type;
    u16 usb_version;
    u8  device_class;
    u8  device_subclass;
    u8  device_protocol;
    u8  max_packet_size;
    u16 vendor_id;
    u16 product_id;
    u16 device_version;
    u8  manufacturer_idx;
    u8  product_idx;
    u8  serial_idx;
    u8  num_configurations;
} usb_device_desc_t;

typedef struct usb_device {
    u32 idx;
    u8  address;
    u8  port;
    u32 speed; /* low=1, full=2, high=3, super=4 */
    usb_device_desc_t desc;
    void *hc_private; /* Host controller private data */
    struct usb_device *next;
} usb_device_t;

void usb_init(void);
usb_device_t *usb_get_device(u32 idx);
s64 usb_control_transfer(usb_device_t *dev, u8 request_type, u8 request,
                         u16 value, u16 index, void *data, u16 length);
s64 usb_bulk_transfer(usb_device_t *dev, u8 endpoint, void *data, u32 length);
s64 usb_interrupt_transfer(usb_device_t *dev, u8 endpoint, void *data, u32 length);

/* ============================================================
 * Network Interface Card (E1000)
 * ============================================================ */
#define E1000_VENDOR    0x8086
#define E1000_DEVICE    0x100E
#define E1000_NUM_RX_DESC 256
#define E1000_NUM_TX_DESC 256

void e1000_init(void);
s64 e1000_send(net_device_t *dev, const void *data, u64 size);
s64 e1000_receive(net_device_t *dev, void *buf, u64 size);

/* ============================================================
 * Wi-Fi Driver (based on RTL8139/Intel Wireless)
 * ============================================================ */
typedef enum {
    WIFI_DISCONNECTED,
    WIFI_SCANNING,
    WIFI_CONNECTING,
    WIFI_CONNECTED,
    WIFI_ERROR
} wifi_state_t;

typedef struct {
    char ssid[33];
    char bssid[18];
    s32 signal_strength; /* dBm */
    u8  channel;
    u8  security; /* 0=open, 1=WEP, 2=WPA, 3=WPA2, 4=WPA3 */
} wifi_network_t;

void wifi_init(void);
s32  wifi_scan(wifi_network_t *networks, u32 max_count);
s32  wifi_connect(const char *ssid, const char *password);
void wifi_disconnect(void);
wifi_state_t wifi_get_state(void);
s32  wifi_get_signal(void);

#endif
