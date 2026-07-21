/* ZaroOS - Firewall (Packet Filter) - Stub included in perms.c */
/* This file is intentionally minimal since firewall code lives in perms.c */

#include "types.h"
#include "security.h"

/* The primary firewall implementation is in perms.c */
/* This file provides additional packet-filtering hooks */

bool firewall_check_packet(u32 src_addr, u16 src_port, u32 dst_addr, u16 dst_port, u8 protocol);
