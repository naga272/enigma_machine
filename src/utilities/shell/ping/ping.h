#ifndef PING_H
#define PING_H

#include "config.h"


u8 ping(void);

// il layer icmp la chiama per ogni echo reply (type 0), id e seq in ordine host
void ping_reply(u32 src, u16 id, u16 seq);

#endif
