/* ZaroOS - HTTP Client */
#include "types.h"
#include "net.h"
#include "mm.h"

/* Parse URL into hostname, port, and path */
static s32 parse_url(const char *url, char *hostname, u32 host_size,
                     u16 *port, char *path, u32 path_size) {
    const char *p = url;
    
    /* Skip scheme */
    if (strncmp(p, "http://", 7) == 0) {
        p += 7;
        *port = 80;
    } else if (strncmp(p, "https://", 8) == 0) {
        p += 8;
        *port = 443;
    } else {
        return -1;
    }
    
    /* Parse hostname */
    u32 i = 0;
    while (*p && *p != '/' && *p != ':' && i < host_size - 1) {
        hostname[i++] = *p++;
    }
    hostname[i] = 0;
    
    /* Parse port if specified */
    if (*p == ':') {
        p++;
        *port = 0;
        while (*p >= '0' && *p <= '9') {
            *port = *port * 10 + (*p - '0');
            p++;
        }
    }
    
    /* Parse path */
    if (*p == '/') {
        i = 0;
        while (*p && i < path_size - 1) {
            path[i++] = *p++;
        }
        path[i] = 0;
    } else {
        path[0] = '/';
        path[1] = 0;
    }
    
    return 0;
}

s32 http_get(const char *url, char **response, u64 *size) {
    if (!url || !response || !size) return -1;
    
    char hostname[256];
    char path[1024];
    u16 port;
    
    if (parse_url(url, hostname, sizeof(hostname), &port, path, sizeof(path)) < 0) {
        return -1;
    }
    
    /* Resolve hostname */
    u32 server_ip = 0;
    if (dns_resolve(hostname, &server_ip) < 0) {
        /* Default to localhost for testing */
        server_ip = 0x0100007F;
    }
    
    /* Create socket */
    s64 sockfd = sys_socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (sockfd < 0) return -1;
    
    /* Connect */
    sockaddr_in_t addr;
    addr.sin_family = AF_INET;
    addr.sin_port = htons(port);
    addr.sin_addr = server_ip;
    
    if (sys_connect(sockfd, (sockaddr_t *)&addr, sizeof(addr)) < 0) {
        sys_close_socket(sockfd);
        return -1;
    }
    
    /* Build HTTP request */
    char request[2048];
    snprintf(request, sizeof(request),
             "GET %s HTTP/1.1\r\n"
             "Host: %s\r\n"
             "User-Agent: ZaroOS/1.0\r\n"
             "Accept: */*\r\n"
             "Connection: close\r\n"
             "\r\n",
             path, hostname);
    
    /* Send request */
    sys_send(sockfd, request, strlen(request), 0);
    
    /* Read response */
    u32 buf_capacity = 65536;
    char *buf = kmalloc(buf_capacity);
    if (!buf) {
        sys_close_socket(sockfd);
        return -1;
    }
    
    u32 total_read = 0;
    char recv_buf[4096];
    
    for (;;) {
        s64 n = sys_recv(sockfd, recv_buf, sizeof(recv_buf), 0);
        if (n <= 0) break;
        
        if (total_read + n > buf_capacity) {
            buf_capacity *= 2;
            char *new_buf = krealloc(buf, buf_capacity);
            if (!new_buf) break;
            buf = new_buf;
        }
        
        memcpy(buf + total_read, recv_buf, n);
        total_read += n;
    }
    
    buf[total_read] = 0;
    
    sys_close_socket(sockfd);
    
    *response = buf;
    *size = total_read;
    
    return 0;
}

s32 http_post(const char *url, const char *body, char **response, u64 *size) {
    if (!url || !body || !response || !size) return -1;
    
    char hostname[256];
    char path[1024];
    u16 port;
    
    if (parse_url(url, hostname, sizeof(hostname), &port, path, sizeof(path)) < 0) {
        return -1;
    }
    
    u32 server_ip = 0;
    if (dns_resolve(hostname, &server_ip) < 0) {
        server_ip = 0x0100007F;
    }
    
    s64 sockfd = sys_socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (sockfd < 0) return -1;
    
    sockaddr_in_t addr;
    addr.sin_family = AF_INET;
    addr.sin_port = htons(port);
    addr.sin_addr = server_ip;
    
    if (sys_connect(sockfd, (sockaddr_t *)&addr, sizeof(addr)) < 0) {
        sys_close_socket(sockfd);
        return -1;
    }
    
    u32 body_len = strlen(body);
    
    char request[4096];
    snprintf(request, sizeof(request),
             "POST %s HTTP/1.1\r\n"
             "Host: %s\r\n"
             "User-Agent: ZaroOS/1.0\r\n"
             "Content-Type: application/json\r\n"
             "Content-Length: %u\r\n"
             "Connection: close\r\n"
             "\r\n"
             "%s",
             path, hostname, body_len, body);
    
    sys_send(sockfd, request, strlen(request), 0);
    
    char *buf = kmalloc(65536);
    u32 total_read = 0;
    char recv_buf[4096];
    
    for (;;) {
        s64 n = sys_recv(sockfd, recv_buf, sizeof(recv_buf), 0);
        if (n <= 0) break;
        if (total_read + n > 65535) break;
        
        memcpy(buf + total_read, recv_buf, n);
        total_read += n;
    }
    
    buf[total_read] = 0;
    sys_close_socket(sockfd);
    
    *response = buf;
    *size = total_read;
    
    return 0;
}
