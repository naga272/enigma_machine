#ifndef CONVERSION_H
#define CONVERSION_H

#include "config.h"

u32 htons_32b(u32);
u16 htons_16b(u16);
u32 ip_to_u32(u8 a, u8 b, u8 c, u8 d);
u8 mask_to_prefix(u32 mask);
u32 prefix_to_mask(u8 prefix);


#define IP4(a, b, c, d) (((u32)(a) << 24) | ((u32)(b) << 16) | ((u32)(c) << 8) | (u32)(d))

#endif