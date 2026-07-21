/* ZaroOS - Network Stack */
#ifndef ZAROOS_NET_H
#define ZAROOS_NET_H

#include "types.h"

/* Ethernet */
#define ETH_ALEN       6
#define ETH_HLEN       14
#define ETH_MTU        1500
#define ETH_P_IP       0x0800
#define ETH_P_ARP      0x0806
#define ETH_P_IPv6     0x86DD

/* IP Protocol */
#define IPPROTO_ICMP   1
#define IPPROTO_TCP    6
#define IPPROTO_UDP    17

/* TCP States */
#define TCP_CLOSED     0
#define TCP_LISTEN     1
#define TCP_SYN_SENT   2
#define TCP_SYN_RCVD   3
#define TCP_ESTABLISHED 4
#define TCP_FIN_WAIT1  5
#define TCP_FIN_WAIT2  6
#define TCP_CLOSE_WAIT 7
#define TCP_CLOSING    8
#define TCP_LAST_ACK   9
#define TCP_TIME_WAIT  10

/* Socket */
#define AF_INET        2
#define AF_INET6       10
#define SOCK_STREAM    1
#define SOCK_DGRAM     2
#define SOCK_RAW       3

#define SOL_SOCKET     1
#define SO_REUSEADDR   2
#define SO_KEEPALIVE   9
#define SO_BROADCAST   6

typedef u16 sa_family_t;

typedef struct {
    sa_family_t sa_family;
    char sa_data[14];
} sockaddr_t;

typedef struct {
    sa_family_t sin_family;
    u16 sin_port;
    u32 sin_addr;
    u8  sin_zero[8];
} sockaddr_in_t;

typedef struct {
    u8  addr[4];
    u16 port;
} in_addr_port_t;

/* Ethernet frame */
typedef struct __attribute__((packed)) {
    u8  dest[ETH_ALEN];
    u8  src[ETH_ALEN];
    u16 ethertype;
} eth_hdr_t;

/* IP header */
typedef struct __attribute__((packed)) {
    u8  ihl : 4, version : 4;
    u8  tos;
    u16 len;
    u16 id;
    u16 flags : 3, frag_offset : 13;
    u8  ttl;
    u8  protocol;
    u16 checksum;
    u32 src;
    u32 dest;
} ip_hdr_t;

/* TCP header */
typedef struct __attribute__((packed)) {
    u16 src_port;
    u16 dest_port;
    u32 seq_num;
    u32 ack_num;
    u8  data_offset : 4, reserved : 3, ns : 1;
    u8  flags;
    u16 window;
    u16 checksum;
    u16 urgent_ptr;
} tcp_hdr_t;

/* UDP header */
typedef struct __attribute__((packed)) {
    u16 src_port;
    u16 dest_port;
    u16 length;
    u16 checksum;
} udp_hdr_t;

/* ARP */
typedef struct __attribute__((packed)) {
    u16 htype;
    u16 ptype;
    u8  hlen;
    u8  plen;
    u16 oper;
    u8  sha[ETH_ALEN];
    u32 spa;
    u8  tha[ETH_ALEN];
    u32 tpa;
} arp_packet_t;

/* Network Interface */
typedef struct net_device {
    char name[16];
    u8  mac[ETH_ALEN];
    u32 ip_addr;
    u32 netmask;
    u32 gateway;
    u32 dns_server;
    u32 mtu;
    u8  flags;
    
    /* Driver operations */
    s64 (*send)(struct net_device *dev, const void *data, u64 size);
    s64 (*recv)(struct net_device *dev, void *buf, u64 size);
    void (*init)(struct net_device *dev);
    
    void *priv;
    struct net_device *next;
} net_device_t;

/* Socket */
typedef struct socket {
    u32 fd;
    sa_family_t family;
    u32 type;
    u32 protocol;
    
    u32 local_addr;
    u16 local_port;
    u32 remote_addr;
    u16 remote_port;
    
    u32 state;
    
    /* Receive buffer */
    u8  *recv_buf;
    u64 recv_head, recv_tail;
    u64 recv_size;
    spinlock_t recv_lock;
    
    /* TCP state */
    u32 tcp_seq;
    u32 tcp_ack;
    
    u32 refcount;
    struct socket *next;
} socket_t;

/* Network stack API */
void net_init(void);
net_device_t *net_register_device(net_device_t *dev);
void net_unregister_device(net_device_t *dev);
net_device_t *net_get_device(const char *name);
s64 net_send_packet(net_device_t *dev, const void *data, u64 size, u16 ethertype,
                    const u8 *dest_mac, u32 dest_ip, u16 dest_port, u8 protocol);
void net_receive_packet(net_device_t *dev, const void *data, u64 size);

/* Socket API */
s64  sys_socket(u32 family, u32 type, u32 protocol);
s64  sys_bind(s64 sockfd, const sockaddr_t *addr, u32 addrlen);
s64  sys_listen(s64 sockfd, s32 backlog);
s64  sys_accept(s64 sockfd, sockaddr_t *addr, u32 *addrlen);
s64  sys_connect(s64 sockfd, const sockaddr_t *addr, u32 addrlen);
s64  sys_send(s64 sockfd, const void *buf, u64 len, u32 flags);
s64  sys_recv(s64 sockfd, void *buf, u64 len, u32 flags);
s64  sys_sendto(s64 sockfd, const void *buf, u64 len, u32 flags,
               const sockaddr_t *dest, u32 addrlen);
s64  sys_recvfrom(s64 sockfd, void *buf, u64 len, u32 flags,
                  sockaddr_t *src, u32 *addrlen);
s64  sys_close_socket(s64 sockfd);
s64  sys_setsockopt(s64 sockfd, s32 level, s32 optname, const void *optval, u32 optlen);

/* DNS */
s32 dns_resolve(const char *hostname, u32 *addr);
void dns_set_server(u32 server);

/* DHCP */
s32 dhcp_configure(net_device_t *dev);

/* HTTP */
s32 http_get(const char *url, char **response, u64 *size);
s32 http_post(const char *url, const char *body, char **response, u64 *size);

#endif
