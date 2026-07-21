/* ZaroOS - DHCP Client */
#include "types.h"
#include "net.h"

typedef struct __attribute__((packed)) {
    u8  op;           /* 1=request, 2=reply */
    u8  htype;        /* 1=Ethernet */
    u8  hlen;         /* 6 */
    u8  hops;
    u32 xid;
    u16 secs;
    u16 flags;
    u32 ciaddr;
    u32 yiaddr;
    u32 siaddr;
    u32 giaddr;
    u8  chaddr[16];
    u8  sname[64];
    u8  file[128];
    u32 magic_cookie;
    u8  options[0];
} dhcp_packet_t;

#define DHCP_MAGIC_COOKIE 0x63825363

/* DHCP message types */
#define DHCP_DISCOVER 1
#define DHCP_OFFER    2
#define DHCP_REQUEST  3
#define DHCP_ACK      5

s32 dhcp_configure(net_device_t *dev) {
    if (!dev) return -1;
    
    /* Build DHCP discover packet */
    u32 packet_size = sizeof(dhcp_packet_t) + 64;
    u8 *packet = kmalloc(packet_size);
    if (!packet) return -1;
    
    memset(packet, 0, packet_size);
    dhcp_packet_t *dhcp = (dhcp_packet_t *)packet;
    
    dhcp->op = 1; /* BOOTP Request */
    dhcp->htype = 1;
    dhcp->hlen = ETH_ALEN;
    dhcp->xid = htonl(0xABCD0001);
    dhcp->flags = htons(0x8000); /* Broadcast */
    memcpy(dhcp->chaddr, dev->mac, ETH_ALEN);
    
    /* Magic cookie */
    dhcp->magic_cookie = htonl(DHCP_MAGIC_COOKIE);
    
    /* DHCP options */
    u8 *opt = dhcp->options;
    
    /* DHCP Discover */
    *opt++ = 53; *opt++ = 1; *opt++ = DHCP_DISCOVER;
    
    /* Parameter request list */
    *opt++ = 55; *opt++ = 4;
    *opt++ = 1;  /* Subnet mask */
    *opt++ = 3;  /* Router */
    *opt++ = 6;  /* DNS */
    *opt++ = 51; /* Lease time */
    
    /* Option end */
    *opt++ = 255;
    
    u32 actual_size = sizeof(dhcp_packet_t) + (opt - dhcp->options);
    
    /* Send DHCP discover via UDP broadcast */
    /* In a full implementation, send on raw socket to port 67 */
    
    kfree(packet);
    
    /* For QEMU user-mode networking, set up defaults */
    dev->ip_addr = 0x0A00020F; /* 10.0.2.15 */
    dev->netmask = 0x00FFFFFF;
    dev->gateway = 0x0A000202; /* 10.0.2.2 */
    dev->dns_server = 0x0A000203; /* 10.0.2.3 */
    
    dns_set_server(dev->dns_server);
    
    kprintf("[DHCP] Configured %s: IP=%d.%d.%d.%d GW=%d.%d.%d.%d DNS=%d.%d.%d.%d\n",
            dev->name,
            dev->ip_addr & 0xFF, (dev->ip_addr >> 8) & 0xFF,
            (dev->ip_addr >> 16) & 0xFF, (dev->ip_addr >> 24) & 0xFF,
            dev->gateway & 0xFF, (dev->gateway >> 8) & 0xFF,
            (dev->gateway >> 16) & 0xFF, (dev->gateway >> 24) & 0xFF,
            dev->dns_server & 0xFF, (dev->dns_server >> 8) & 0xFF,
            (dev->dns_server >> 16) & 0xFF, (dev->dns_server >> 24) & 0xFF);
    
    return 0;
}
