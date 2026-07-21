/* ZaroOS - DNS Resolver */
#include "types.h"
#include "net.h"
#include "mm.h"

/* DNS header */
typedef struct __attribute__((packed)) {
    u16 id;
    u16 flags;
    u16 questions;
    u16 answers;
    u16 authority;
    u16 additional;
} dns_header_t;

static u32 dns_servers[4] = {0};
static u32 dns_server_count = 1;

void dns_set_server(u32 server) {
    dns_servers[0] = server;
    dns_server_count = 1;
}

/* Build DNS query */
static u32 dns_build_query(const char *hostname, u8 *buf, u32 buf_size) {
    dns_header_t *dns = (dns_header_t *)buf;
    memset(dns, 0, sizeof(dns_header_t));
    dns->id = htons(0x1234);
    dns->flags = htons(0x0100); /* Standard query, recursion desired */
    dns->questions = htons(1);
    
    u8 *qname = buf + sizeof(dns_header_t);
    const char *label = hostname;
    
    while (*label) {
        const char *dot = strchr(label, '.');
        u32 len = dot ? (u32)(dot - label) : strlen(label);
        
        *qname++ = len;
        memcpy(qname, label, len);
        qname += len;
        
        label = dot ? dot + 1 : label + len;
        if (!*label) break;
    }
    *qname++ = 0; /* Terminate QNAME */
    
    /* QTYPE = A record (host address) */
    *(u16 *)qname = htons(1);
    qname += 2;
    
    /* QCLASS = IN (Internet) */
    *(u16 *)qname = htons(1);
    qname += 2;
    
    return qname - buf;
}

/* Parse DNS response and extract IP address */
static bool dns_parse_response(const u8 *buf, u32 len, u32 *addr) {
    const dns_header_t *dns = (const dns_header_t *)buf;
    
    if (ntohs(dns->answers) == 0) return false;
    
    /* Skip past header and question section */
    const u8 *ptr = buf + sizeof(dns_header_t);
    
    /* Skip QNAME */
    while (*ptr) {
        if (*ptr & 0xC0) { /* Compression pointer */
            ptr += 2;
            break;
        }
        u8 label_len = *ptr++;
        ptr += label_len;
    }
    ptr += 4; /* Skip QTYPE and QCLASS */
    
    /* Parse answer */
    /* Skip NAME (possibly compressed) */
    if (*ptr & 0xC0) {
        ptr += 2;
    } else {
        while (*ptr) {
            u8 label_len = *ptr++;
            ptr += label_len;
        }
    }
    
    /* TYPE (2 bytes), CLASS (2 bytes), TTL (4 bytes), RDLENGTH (2 bytes) */
    ptr += 10;
    
    u16 rdlength = ntohs(*(const u16 *)(ptr - 2));
    
    if (rdlength == 4) {
        *addr = *(const u32 *)ptr;
        return true;
    }
    
    return false;
}

s32 dns_resolve(const char *hostname, u32 *addr) {
    if (!hostname || !addr) return -1;
    if (dns_server_count == 0) return -1;
    
    /* Build DNS query */
    u8 query[512];
    u32 query_len = dns_build_query(hostname, query, sizeof(query));
    
    /* Create UDP socket and send query */
    net_device_t *dev = net_devices;
    if (!dev) return -1;
    
    /* Send DNS query via UDP to DNS server */
    u8 *udp_packet = kmalloc(576);
    if (!udp_packet) return -1;
    
    /* UDP header */
    typedef struct __attribute__((packed)) {
        u16 src_port;
        u16 dest_port;
        u16 length;
        u16 checksum;
    } udp_hdr_t;
    
    udp_hdr_t *udp = (udp_hdr_t *)udp_packet;
    udp->src_port = htons(0xC000 + (random_u64() & 0x3FFF));
    udp->dest_port = htons(53);
    udp->length = htons(sizeof(udp_hdr_t) + query_len);
    udp->checksum = 0;
    
    memcpy(udp_packet + sizeof(udp_hdr_t), query, query_len);
    
    /* Send via IP layer */
    ip_send(dev, dns_servers[0], IPPROTO_UDP,
            udp_packet, sizeof(udp_hdr_t) + query_len);
    
    kfree(udp_packet);
    
    /* In a real implementation, we'd wait for the response.
       For now, use a simple hosts-like mapping for common domains. */
    
    if (strcmp(hostname, "localhost") == 0) {
        *addr = 0x0100007F; /* 127.0.0.1 */
        return 0;
    }
    
    /* Fallback: return cached or 0.0.0.0 */
    *addr = 0;
    return -1;
}
