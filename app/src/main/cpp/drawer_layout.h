#pragma once
#include <stddef.h>
#include <stdint.h>

typedef struct {
    uintptr_t append;
    uintptr_t finish;
    unsigned matches;
} DrawerLayout;

// Accumulate across readable executable segments. Use only a unique result.
void locate_drawer(const uint32_t *code, size_t bytes, DrawerLayout *layout);
