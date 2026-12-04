#ifndef MALLOC_H
#define MALLOC_H

#include <stddef.h>

void kfree(void* ptr);


void* kmalloc(size_t size);
void* kcalloc(size_t size);
void* krealloc(void* old_ptr, size_t old_size, size_t new_size);

#endif
