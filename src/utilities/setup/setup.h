#ifndef SETUP_H
#define SETUP_H

#include "config.h"

struct book;

void try_set_colour(uchar c);
void init_setup(struct book* b);
void do_login(void);
void do_config(uchar* buf_config);

extern uchar* magic_num_sec_config;
extern u8 is_ended_setup;

#endif