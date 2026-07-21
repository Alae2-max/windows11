/* ZaroOS - TCP/IP Network Stack */
#include "types.h"
#include "net.h"
#include "mm.h"

static net_device_t *net_devices = NULL;
static socket_t *socket_list = NULL;
static u32 next_socket_fd = 1;
static spinlock_t net_lock;
static bool net_initialized = false;

/* ARP table */
#define ARP_TABLE_SIZE 64
typedef struct {
    u32 ip;
    u8  mac[ETH_ALEN];
    u64 timestamp;
    bool valid;
} arp_entry_t;

static arp_entry_t arp_table[ARP_TABLE_SIZE];
static u32 arp_table_count = 0;

/* Routing table */
#define ROUTE_TABLE_SIZE 16
typedef struct {
    u32 dest;
    u32 mask;
    u32 gateway;
    u32 interface_idx;
} route_entry_t;

static route_entry_t route_table[ROUTE_TABLE_SIZE];
static u32 route_count = 0;

/* Checksum calculation */
static u16 checksum(const void *data, u32 len) {
    const u16 *ptr = (const u16 *)data;
    u32 sum = 0;
    
    for (u32 i = 0; i < len / 2; i++) {
        sum += ptr[i];
    }
    
    if (len & 1) {
        sum += ((u8 *)data)[len - 1];
    }
    
    while (sum >> 16) {
        sum = (sum & 0xFFFF) + (sum >> 16);
    }
    
    return ~sum;
}

/* IP checksum (header only) */
static u16 ip_checksum(const ip_hdr_t *ip) {
    return checksum(ip, (ip->ihl & 0xF) * 4);
}

/* Find ARP entry */
static u8 *arp_lookup(u32 ip) {
    for (u32 i = 0; i < arp_table_count; i++) {
        if (arp_table[i].valid && arp_table[i].ip == ip) {
            return arp_table[i].mac;
        }
    }
    return NULL;
}

/* Add ARP entry */
static void arp_add(u32 ip, const u8 *mac) {
    for (u32 i = 0; i < arp_table_count; i++) {
        if (arp_table[i].ip == ip) {
            memcpy(arp_table[i].mac, mac, ETH_ALEN);
            arp_table[i].timestamp = 0;
            arp_table[i].valid = true;
            return;
        }
    }
    
    if (arp_table_count < ARP_TABLE_SIZE) {
        arp_table[arp_table_count].ip = ip;
        memcpy(arp_table[arp_table_count].mac, mac, ETH_ALEN);
        arp_table[arp_table_count].valid = true;
        arp_table[arp_table_count].timestamp = 0;
        arp_table_count++;
    }
}

/* Send ARP request */
static void arp_request(net_device_t *dev, u32 target_ip) {
    u8 packet[sizeof(eth_hdr_t) + sizeof(arp_packet_t)];
    memset(packet, 0, sizeof(packet));
    
    eth_hdr_t *eth = (eth_hdr_t *)packet;
    arp_packet_t *arp = (arp_packet_t *)(packet + sizeof(eth_hdr_t));
    
    /* Ethernet header: broadcast */
    memset(eth->dest, 0xFF, ETH_ALEN);
    memcpy(eth->src, dev->mac, ETH_ALEN);
    eth->ethertype = htons(ETH_P_ARP);
    
    /* ARP packet */
    arp->htype = htons(1);     /* Ethernet */
    arp->ptype = htons(0x0800); /* IPv4 */
    arp->hlen = ETH_ALEN;
    arp->plen = 4;
    arp->oper = htons(1);      /* Request */
    memcpy(arp->sha, dev->mac, ETH_ALEN);
    arp->spa = dev->ip_addr;
    memset(arp->tha, 0, ETH_ALEN);
    arp->tpa = target_ip;
    
    if (dev->send) {
        dev->send(dev, packet, sizeof(packet));
    }
}

/* Process received ARP packet */
static void arp_process(net_device_t *dev, const arp_packet_t *arp) {
    u16 oper = ntohs(arp->oper);
    
    /* Add sender to ARP table */
    arp_add(arp->spa, arp->sha);
    
    /* If it's a request for us, send reply */
    if (oper == 1 && arp->tpa == dev->ip_addr) {
        u8 packet[sizeof(eth_hdr_t) + sizeof(arp_packet_t)];
        eth_hdr_t *eth = (eth_hdr_t *)packet;
        arp_packet_t *reply = (arp_packet_t *)(packet + sizeof(eth_hdr_t));
        
        memcpy(eth->dest, arp->sha, ETH_ALEN);
        memcpy(eth->src, dev->mac, ETH_ALEN);
        eth->ethertype = htons(ETH_P_ARP);
        
        memcpy(reply, arp, sizeof(arp_packet_t));
        reply->oper = htons(2); /* Reply */
        memcpy(reply->tha, arp->sha, ETH_ALEN);
        reply->tpa = arp->spa;
        memcpy(reply->sha, dev->mac, ETH_ALEN);
        reply->spa = dev->ip_addr;
        
        if (dev->send) {
            dev->send(dev, packet, sizeof(packet));
        }
    }
}

/* IP send */
static s64 ip_send(net_device_t *dev, u32 dest_ip, u8 protocol,
                   const void *payload, u16 payload_len) {
    u8 *dest_mac = arp_lookup(dest_ip);
    
    if (!dest_mac) {
        /* Send ARP request */
        arp_request(dev, dest_ip);
        return -1; /* ARP resolution pending */
    }
    
    u32 total_len = sizeof(ip_hdr_t) + payload_len;
    u8 *packet = kmalloc(sizeof(eth_hdr_t) + total_len);
    if (!packet) return -1;
    
    eth_hdr_t *eth = (eth_hdr_t *)packet;
    ip_hdr_t *ip = (ip_hdr_t *)(packet + sizeof(eth_hdr_t));
    
    /* Ethernet */
    memcpy(eth->dest, dest_mac, ETH_ALEN);
    memcpy(eth->src, dev->mac, ETH_ALEN);
    eth->ethertype = htons(ETH_P_IP);
    
    /* IP header */
    memset(ip, 0, sizeof(ip_hdr_t));
    ip->version = 4;
    ip->ihl = 5;
    ip->tos = 0;
    ip->len = htons(total_len);
    ip->id = htons(0);
    ip->ttl = 64;
    ip->protocol = protocol;
    ip->src = dev->ip_addr;
    ip->dest = dest_ip;
    ip->checksum = ip_checksum(ip);
    
    /* Copy payload */
    memcpy(packet + sizeof(eth_hdr_t) + sizeof(ip_hdr_t), payload, payload_len);
    
    s64 ret = dev->send(dev, packet, sizeof(eth_hdr_t) + total_len);
    kfree(packet);
    return ret;
}

/* Network initialization */
void net_init(void) {
    spinlock_init(&net_lock);
    memset(arp_table, 0, sizeof(arp_table));
    memset(route_table, 0, sizeof(route_table));
    arp_table_count = 0;
    route_count = 0;
    
    net_initialized = true;
    kprintf("[NET] Network stack initialized\n");
}

net_device_t *net_register_device(net_device_t *dev) {
    if (!dev) return NULL;
    
    spinlock_acquire(&net_lock);
    dev->next = net_devices;
    net_devices = dev;
    spinlock_release(&net_lock);
    
    kprintf("[NET] Registered device: %s (MAC: %02X:%02X:%02X:%02X:%02X:%02X)\n",
            dev->name, dev->mac[0], dev->mac[1], dev->mac[2],
            dev->mac[3], dev->mac[4], dev->mac[5]);
    
    return dev;
}

void net_unregister_device(net_device_t *dev) {
    if (!dev) return;
    
    spinlock_acquire(&net_lock);
    net_device_t **prev = &net_devices;
    while (*prev && *prev != dev) prev = &(*prev)->next;
    if (*prev) *prev = dev->next;
    spinlock_release(&net_lock);
}

net_device_t *net_get_device(const char *name) {
    net_device_t *dev = net_devices;
    while (dev) {
        if (strcmp(dev->name, name) == 0) return dev;
        dev = dev->next;
    }
    return NULL;
}

/* Process received packet */
void net_receive_packet(net_device_t *dev, const void *data, u64 size) {
    if (size < sizeof(eth_hdr_t)) return;
    
    const eth_hdr_t *eth = (const eth_hdr_t *)data;
    u16 ethertype = ntohs(eth->ethertype);
    
    if (ethertype == ETH_P_ARP) {
        const arp_packet_t *arp = (const arp_packet_t *)(eth + 1);
        arp_process(dev, arp);
    } else if (ethertype == ETH_P_IP) {
        const ip_hdr_t *ip = (const ip_hdr_t *)(eth + 1);
        
        /* Verify checksum */
        if (ip_checksum(ip) != 0) return;
        
        /* Check if packet is for us */
        if (ip->dest != dev->ip_addr && ip->dest != 0xFFFFFFFF) return;
        
        const u8 *payload = (const u8 *)(ip + 1);
        u16 payload_len = ntohs(ip->len) - sizeof(ip_hdr_t);
        
        /* Deliver to appropriate socket based on protocol */
        if (ip->protocol == IPPROTO_TCP) {
            const tcp_hdr_t *tcp = (const tcp_hdr_t *)payload;
            u16 dest_port = ntohs(tcp->dest_port);
            u16 src_port = ntohs(tcp->src_port);
            
            /* Find matching socket */
            socket_t *sock = socket_list;
            while (sock) {
                if (sock->local_port == dest_port &&
                    sock->remote_addr == ip->src &&
                    sock->remote_port == src_port) {
                    
                    /* Copy data to receive buffer */
                    u16 data_offset = (tcp->data_offset >> 4) * 4;
                    const u8 *tcp_data = payload + data_offset;
                    u16 data_len = payload_len - data_offset;
                    
                    if (data_len > 0 && sock->recv_buf) {
                        spinlock_acquire(&sock->recv_lock);
                        u64 space = sock->recv_size - (sock->recv_head - sock->recv_tail);
                        if (data_len < space) {
                            memcpy(sock->recv_buf + sock->recv_head % sock->recv_size,
                                   tcp_data, data_len);
                            sock->recv_head += data_len;
                        }
                        sock->tcp_ack = tcp->seq_num + data_len;
                        spinlock_release(&sock->recv_lock);
                    }
                    break;
                }
                sock = sock->next;
            }
        } else if (ip->protocol == IPPROTO_UDP) {
            const udp_hdr_t *udp = (const udp_hdr_t *)payload;
            u16 dest_port = ntohs(udp->dest_port);
            
            /* Find matching socket */
            socket_t *sock = socket_list;
            while (sock) {
                if (sock->local_port == dest_port && sock->recv_buf) {
                    spinlock_acquire(&sock->recv_lock);
                    const u8 *udp_data = (const u8 *)(udp + 1);
                    u16 data_len = ntohs(udp->length) - sizeof(udp_hdr_t);
                    memcpy(sock->recv_buf + sock->recv_head % sock->recv_size,
                           udp_data, data_len);
                    sock->recv_head += data_len;
                    spinlock_release(&sock->recv_lock);
                    break;
                }
                sock = sock->next;
            }
        } else if (ip->protocol == IPPROTO_ICMP) {
            /* Handle ICMP echo request (ping) */
        }
    }
}

/* Socket system calls */
s64 sys_socket(u32 family, u32 type, u32 protocol) {
    socket_t *sock = kmalloc(sizeof(socket_t));
    if (!sock) return -1;
    
    memset(sock, 0, sizeof(socket_t));
    sock->fd = next_socket_fd++;
    sock->family = family;
    sock->type = type;
    sock->protocol = protocol;
    sock->state = TCP_CLOSED;
    
    /* Allocate receive buffer */
    sock->recv_size = 65536;
    sock->recv_buf = kmalloc(sock->recv_size);
    sock->recv_head = 0;
    sock->recv_tail = 0;
    spinlock_init(&sock->recv_lock);
    
    spinlock_acquire(&net_lock);
    sock->next = socket_list;
    socket_list = sock;
    spinlock_release(&net_lock);
    
    return sock->fd;
}

s64 sys_bind(s64 sockfd, const sockaddr_t *addr, u32 addrlen) {
    socket_t *sock = socket_list;
    while (sock) {
        if (sock->fd == sockfd) {
            const sockaddr_in_t *addr_in = (const sockaddr_in_t *)addr;
            sock->local_addr = addr_in->sin_addr;
            sock->local_port = ntohs(addr_in->sin_port);
            return 0;
        }
        sock = sock->next;
    }
    return -1;
}

s64 sys_listen(s64 sockfd, s32 backlog) {
    socket_t *sock = socket_list;
    while (sock) {
        if (sock->fd == sockfd) {
            sock->state = TCP_LISTEN;
            return 0;
        }
        sock = sock->next;
    }
    return -1;
}

s64 sys_accept(s64 sockfd, sockaddr_t *addr, u32 *addrlen) {
    /* Simplified: create a new socket for the connection */
    socket_t *server = socket_list;
    while (server) {
        if (server->fd == sockfd && server->state == TCP_LISTEN) break;
        server = server->next;
    }
    if (!server) return -1;
    
    socket_t *client = kmalloc(sizeof(socket_t));
    memset(client, 0, sizeof(socket_t));
    client->fd = next_socket_fd++;
    client->family = server->family;
    client->type = server->type;
    client->protocol = server->protocol;
    client->state = TCP_ESTABLISHED;
    client->recv_size = 65536;
    client->recv_buf = kmalloc(client->recv_size);
    spinlock_init(&client->recv_lock);
    
    client->next = socket_list;
    socket_list = client;
    
    if (addr) {
        sockaddr_in_t *addr_in = (sockaddr_in_t *)addr;
        addr_in->sin_family = AF_INET;
        addr_in->sin_addr = client->remote_addr;
        addr_in->sin_port = htons(client->remote_port);
    }
    
    return client->fd;
}

s64 sys_connect(s64 sockfd, const sockaddr_t *addr, u32 addrlen) {
    const sockaddr_in_t *addr_in = (const sockaddr_in_t *)addr;
    u32 target_ip = addr_in->sin_addr;
    u16 target_port = ntohs(addr_in->sin_port);
    
    socket_t *sock = socket_list;
    while (sock) {
        if (sock->fd == sockfd) {
            sock->remote_addr = target_ip;
            sock->remote_port = target_port;
            
            if (sock->type == SOCK_STREAM) {
                sock->state = TCP_SYN_SENT;
                /* TCP handshake would go here in a full implementation */
                sock->state = TCP_ESTABLISHED;
            }
            
            /* Use first available network device */
            net_device_t *dev = net_devices;
            if (dev && !sock->local_addr) {
                sock->local_addr = dev->ip_addr;
            }
            
            return 0;
        }
        sock = sock->next;
    }
    return -1;
}

s64 sys_send(s64 sockfd, const void *buf, u64 len, u32 flags) {
    socket_t *sock = socket_list;
    while (sock) {
        if (sock->fd == sockfd && sock->state == TCP_ESTABLISHED) {
            net_device_t *dev = net_devices;
            if (!dev) return -1;
            return ip_send(dev, sock->remote_addr, IPPROTO_TCP, buf, len);
        }
        sock = sock->next;
    }
    return -1;
}

s64 sys_recv(s64 sockfd, void *buf, u64 len, u32 flags) {
    socket_t *sock = socket_list;
    while (sock) {
        if (sock->fd == sockfd) {
            spinlock_acquire(&sock->recv_lock);
            
            u64 available = sock->recv_head - sock->recv_tail;
            if (available == 0) {
                spinlock_release(&sock->recv_lock);
                return 0;
            }
            
            u64 to_copy = MIN(len, available);
            memcpy(buf, sock->recv_buf + (sock->recv_tail % sock->recv_size), to_copy);
            sock->recv_tail += to_copy;
            
            spinlock_release(&sock->recv_lock);
            return to_copy;
        }
        sock = sock->next;
    }
    return -1;
}

s64 sys_sendto(s64 sockfd, const void *buf, u64 len, u32 flags,
               const sockaddr_t *dest, u32 addrlen) {
    const sockaddr_in_t *addr_in = (const sockaddr_in_t *)dest;
    u32 target_ip = addr_in->sin_addr;
    u16 target_port = ntohs(addr_in->sin_port);
    
    net_device_t *dev = net_devices;
    if (!dev) return -1;
    
    return ip_send(dev, target_ip, IPPROTO_UDP, buf, len);
}

s64 sys_recvfrom(s64 sockfd, void *buf, u64 len, u32 flags,
                 sockaddr_t *src, u32 *addrlen) {
    return sys_recv(sockfd, buf, len, flags);
}

s64 sys_close_socket(s64 sockfd) {
    spinlock_acquire(&net_lock);
    
    socket_t **prev = &socket_list;
    while (*prev && (*prev)->fd != sockfd) prev = &(*prev)->next;
    
    if (*prev) {
        socket_t *sock = *prev;
        *prev = sock->next;
        
        if (sock->recv_buf) kfree(sock->recv_buf);
        kfree(sock);
    }
    
    spinlock_release(&net_lock);
    return 0;
}

s64 sys_setsockopt(s64 sockfd, s32 level, s32 optname, const void *optval, u32 optlen) {
    return 0; /* Simplified */
}

/* Helper: network byte order */
u16 htons(u16 host) {
    return ((host & 0xFF) << 8) | ((host >> 8) & 0xFF);
}

u16 ntohs(u16 net) {
    return htons(net);
}

u32 htonl(u32 host) {
    return ((host & 0xFF) << 24) | ((host & 0xFF00) << 8) |
           ((host >> 8) & 0xFF00) | ((host >> 24) & 0xFF);
}

u32 ntohl(u32 net) {
    return htonl(net);
}
